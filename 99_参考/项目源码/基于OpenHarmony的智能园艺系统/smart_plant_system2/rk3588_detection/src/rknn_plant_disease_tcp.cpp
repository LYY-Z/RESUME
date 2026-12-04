#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <signal.h>
#include <opencv2/opencv.hpp>
#include "rknn_api.h"
#include "postprocess.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
#include <sys/time.h>
#include <errno.h>

// TCP 客户端全局变量
int tcp_client_fd = -1;
bool tcp_connected = false;
const char* g_server_ip = nullptr;
int g_server_port = 0;

// 位置记录和去重相关
std::map<std::string, std::pair<int, time_t>> location_records;
const int LOCATION_SEND_INTERVAL = 30;
const int DETECTION_INTERVAL = 30; // 降低检测频率
const int JPEG_QUALITY = 80;

// 简单的JSON构建函数（修复参数类型）
std::string build_simple_json(const std::string& location_id, 
                             const std::string& detection_json,  // 改为string类型
                             size_t image_size) {
    std::string json = "{";
    json += "\"type\":\"detection_result\",";
    json += "\"location_id\":\"" + location_id + "\",";
    json += "\"timestamp\":" + std::to_string(time(nullptr)) + ",";
    json += "\"image_size\":" + std::to_string(image_size) + ",";
    json += "\"detection_data\":" + detection_json;
    json += "}";
    return json;
}

// 生成检测结果的JSON
std::string generate_detection_json(const detect_result_group_t& detect_result) {
    std::string json = "{\"detections\":[";
    
    for (int i = 0; i < detect_result.count; i++) {
        const detect_result_t *det = &detect_result.results[i];
        char buf[512];
        snprintf(buf, sizeof(buf), 
                 "{\"class\":\"%s\",\"confidence\":%.3f,\"bbox\":{\"left\":%d,\"top\":%d,\"right\":%d,\"bottom\":%d}}%s",
                 det->name, det->prop, 
                 det->box.left, det->box.top, det->box.right, det->box.bottom,
                 (i == detect_result.count - 1) ? "" : ",");
        json += buf;
    }
    
    json += "],\"count\":" + std::to_string(detect_result.count);
    json += ",\"timestamp\":" + std::to_string(time(nullptr));
    json += "}";
    
    return json;
}

// TCP 发送数据函数
bool tcp_send_data(const void* data, size_t length) {
    if (tcp_client_fd < 0 || !tcp_connected) {
        return false;
    }
    
    uint32_t data_len = htonl(length);
    ssize_t sent = send(tcp_client_fd, &data_len, sizeof(data_len), MSG_NOSIGNAL);
    if (sent != sizeof(data_len)) {
        tcp_connected = false;
        close(tcp_client_fd);
        tcp_client_fd = -1;
        return false;
    }
    
    const char* byte_data = static_cast<const char*>(data);
    size_t total_sent = 0;
    while (total_sent < length) {
        sent = send(tcp_client_fd, byte_data + total_sent, length - total_sent, MSG_NOSIGNAL);
        if (sent <= 0) {
            tcp_connected = false;
            close(tcp_client_fd);
            tcp_client_fd = -1;
            return false;
        }
        total_sent += sent;
    }
    
    return true;
}

// TCP 发送检测结果（图片+JSON）
// 修改TCP发送检测结果函数
bool tcp_send_detection_result(const std::string& location_id, 
                              const cv::Mat& detection_image, 
                              const std::string& json_result) {
    // 编码图片为JPEG
    std::vector<uchar> jpeg_buffer;
    std::vector<int> compression_params;
    compression_params.push_back(cv::IMWRITE_JPEG_QUALITY);
    compression_params.push_back(JPEG_QUALITY);
    
    if (!cv::imencode(".jpg", detection_image, jpeg_buffer, compression_params)) {
        printf("Failed to encode image to JPEG\n");
        return false;
    }

    // 先发送JSON数据
    uint32_t data_type = htonl(1); // 1表示JSON数据
    if (!tcp_send_data(&data_type, sizeof(data_type))) {
        return false;
    }
    
    uint32_t json_len = htonl(json_result.length());
    if (!tcp_send_data(&json_len, sizeof(json_len))) {
        return false;
    }
    if (!tcp_send_data(json_result.c_str(), json_result.length())) {
        return false;
    }
    
    // 再发送图片数据
    data_type = htonl(2); // 2表示图片数据
    if (!tcp_send_data(&data_type, sizeof(data_type))) {
        return false;
    }
    
    uint32_t img_len = htonl(jpeg_buffer.size());
    if (!tcp_send_data(&img_len, sizeof(img_len))) {
        return false;
    }
    if (!tcp_send_data(jpeg_buffer.data(), jpeg_buffer.size())) {
        return false;
    }
    
    printf("Successfully sent detection result for location %s (image: %zu bytes)\n", 
           location_id.c_str(), jpeg_buffer.size());
    return true;
}

// TCP 连接函数
bool tcp_connect(const char* server_ip, int server_port) {
    if (tcp_connected && tcp_client_fd >= 0) {
        close(tcp_client_fd);
        tcp_connected = false;
    }
    
    tcp_client_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_client_fd < 0) {
        perror("socket creation failed");
        return false;
    }
    
    int opt = 1;
    setsockopt(tcp_client_fd, SOL_SOCKET, SO_KEEPALIVE, &opt, sizeof(opt));
    
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(server_port);
    
    if (inet_pton(AF_INET, server_ip, &serv_addr.sin_addr) <= 0) {
        perror("invalid address");
        close(tcp_client_fd);
        tcp_client_fd = -1;
        return false;
    }
    
    struct timeval timeout;
    timeout.tv_sec = 5;
    timeout.tv_usec = 0;
    setsockopt(tcp_client_fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    setsockopt(tcp_client_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    
    if (connect(tcp_client_fd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("connection failed");
        close(tcp_client_fd);
        tcp_client_fd = -1;
        return false;
    }
    
    tcp_connected = true;
    printf("TCP connected to %s:%d\n", server_ip, server_port);
    return true;
}

// 改进的TCP连接检查
bool check_tcp_connection() {
    if (!tcp_connected || tcp_client_fd < 0) {
        return false;
    }
    
    int error = 0;
    socklen_t len = sizeof(error);
    if (getsockopt(tcp_client_fd, SOL_SOCKET, SO_ERROR, &error, &len) < 0) {
        return false;
    }
    
    return (error == 0);
}

// TCP连接管理函数
bool ensure_tcp_connection(const char* server_ip, int server_port, int max_retries = 3) {
    if (check_tcp_connection()) {
        return true;
    }
    
    printf("Attempting to connect to %s:%d...\n", server_ip, server_port);
    
    for (int attempt = 0; attempt < max_retries; attempt++) {
        if (tcp_connect(server_ip, server_port)) {
            printf("TCP connection established to %s:%d\n", server_ip, server_port);
            return true;
        }
        
        if (attempt < max_retries - 1) {
            printf("Connection attempt %d failed, retrying in 2 seconds...\n", attempt + 1);
            sleep(2);
        }
    }
    
    printf("Failed to establish TCP connection after %d attempts\n", max_retries);
    return false;
}

// 位置去重检查
bool should_send_location(const std::string& location_id) {
    auto it = location_records.find(location_id);
    time_t current_time = time(nullptr);
    
    // 清理过期记录（超过2倍间隔时间）
    for (auto iter = location_records.begin(); iter != location_records.end(); ) {
        if (current_time - iter->second.second > LOCATION_SEND_INTERVAL * 2) {
            iter = location_records.erase(iter);
        } else {
            ++iter;
        }
    }
    
    if (it == location_records.end()) {
        // 新位置，记录并发送
        location_records[location_id] = std::make_pair(1, current_time);
        return true;
    }
    
    // 检查是否在发送间隔内
    if (current_time - it->second.second < LOCATION_SEND_INTERVAL) {
        it->second.first++; // 增加计数但不发送
        return false;
    }
    
    // 超过间隔时间，更新记录并发送
    it->second.first++;
    it->second.second = current_time;
    return true;
}

// 时间戳函数
double __get_us(struct timeval t) { 
    return (t.tv_sec * 1000000 + t.tv_usec); 
}

// 应用上下文结构
typedef struct {
    rknn_context rknn_ctx;
    rknn_input_output_num io_num;
    rknn_tensor_attr *input_attrs;
    rknn_tensor_attr *output_attrs;
    int model_channel;
    int model_width;
    int model_height;
} rknn_app_context_t;

// V4L2缓冲区结构
struct Buffer {
    void *start;
    size_t length;
};

// 全局摄像头尺寸
static int g_cap_w = 0;
static int g_cap_h = 0;

// 文件读取函数
static unsigned char *read_file_data(const char *filename, int *model_size) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        printf("Open file %s failed.\n", filename);
        return NULL;
    }

    fseek(fp, 0, SEEK_END);
    int size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    unsigned char *data = (unsigned char *)malloc(size);
    if (!data) {
        fclose(fp);
        return NULL;
    }
    
    size_t read_size = fread(data, 1, size, fp);
    fclose(fp);
    
    if (read_size != (size_t)size) {
        free(data);
        return NULL;
    }
    
    *model_size = size;
    return data;
}

// 模型初始化函数
static int init_model(const char *model_path, rknn_app_context_t *app_ctx) {
    int ret;
    int model_data_size = 0;
    
    printf("Loading model %s...\n", model_path);
    unsigned char *model_data = read_file_data(model_path, &model_data_size);
    if (!model_data) {
        return -1;
    }

    ret = rknn_init(&app_ctx->rknn_ctx, model_data, model_data_size, 0, NULL);
    free(model_data);
    if (ret < 0) {
        printf("rknn_init error ret=%d\n", ret);
        return -1;
    }

    rknn_sdk_version version;
    ret = rknn_query(app_ctx->rknn_ctx, RKNN_QUERY_SDK_VERSION, &version, sizeof(version));
    if (ret < 0) {
        printf("rknn_query SDK_VERSION error ret=%d\n", ret);
        return -1;
    }
    printf("SDK version: %s, Driver version: %s\n", version.api_version, version.drv_version);

    ret = rknn_query(app_ctx->rknn_ctx, RKNN_QUERY_IN_OUT_NUM, &app_ctx->io_num, sizeof(app_ctx->io_num));
    if (ret < 0) {
        printf("rknn_query IN_OUT_NUM error ret=%d\n", ret);
        return -1;
    }
    printf("Model input num: %d, output num: %d\n", app_ctx->io_num.n_input, app_ctx->io_num.n_output);

    app_ctx->input_attrs = (rknn_tensor_attr *)malloc(app_ctx->io_num.n_input * sizeof(rknn_tensor_attr));
    for (int i = 0; i < app_ctx->io_num.n_input; i++) {
        app_ctx->input_attrs[i].index = i;
        ret = rknn_query(app_ctx->rknn_ctx, RKNN_QUERY_INPUT_ATTR, &app_ctx->input_attrs[i], sizeof(rknn_tensor_attr));
        if (ret < 0) {
            printf("rknn_query INPUT_ATTR error ret=%d\n", ret);
            return -1;
        }
    }

    app_ctx->output_attrs = (rknn_tensor_attr *)malloc(app_ctx->io_num.n_output * sizeof(rknn_tensor_attr));
    for (int i = 0; i < app_ctx->io_num.n_output; i++) {
        app_ctx->output_attrs[i].index = i;
        ret = rknn_query(app_ctx->rknn_ctx, RKNN_QUERY_OUTPUT_ATTR, &app_ctx->output_attrs[i], sizeof(rknn_tensor_attr));
        if (ret < 0) {
            printf("rknn_query OUTPUT_ATTR error ret=%d\n", ret);
            return -1;
        }
    }

    if (app_ctx->input_attrs[0].fmt == RKNN_TENSOR_NCHW) {
        app_ctx->model_channel = app_ctx->input_attrs[0].dims[1];
        app_ctx->model_height = app_ctx->input_attrs[0].dims[2];
        app_ctx->model_width = app_ctx->input_attrs[0].dims[3];
    } else {
        app_ctx->model_height = app_ctx->input_attrs[0].dims[1];
        app_ctx->model_width = app_ctx->input_attrs[0].dims[2];
        app_ctx->model_channel = app_ctx->input_attrs[0].dims[3];
    }
    
    printf("Model input: %dx%dx%d\n", app_ctx->model_width, app_ctx->model_height, app_ctx->model_channel);
    return 0;
}

// 模型释放函数
static int release_model(rknn_app_context_t *app_ctx) {
    if (app_ctx->rknn_ctx != 0) {
        rknn_destroy(app_ctx->rknn_ctx);
        app_ctx->rknn_ctx = 0;
    }
    if (app_ctx->input_attrs) {
        free(app_ctx->input_attrs);
        app_ctx->input_attrs = NULL;
    }
    if (app_ctx->output_attrs) {
        free(app_ctx->output_attrs);
        app_ctx->output_attrs = NULL;
    }
    return 0;
}

// 纯OpenCV推理函数
static int inference_model_opencv(rknn_app_context_t *app_ctx, cv::Mat& input_rgb, detect_result_group_t *detect_result) {
    int ret;
    rknn_context ctx = app_ctx->rknn_ctx;
    int model_width = app_ctx->model_width;
    int model_height = app_ctx->model_height;
    int model_channel = app_ctx->model_channel;

    struct timeval start_time, stop_time;
    
    cv::Mat resized_mat;
    cv::resize(input_rgb, resized_mat, cv::Size(model_width, model_height), 0, 0, cv::INTER_LINEAR);
    
    if (!resized_mat.isContinuous()) {
        resized_mat = resized_mat.clone();
    }

    rknn_input inputs[1];
    memset(inputs, 0, sizeof(inputs));
    inputs[0].index = 0;
    inputs[0].type = RKNN_TENSOR_UINT8;
    inputs[0].fmt = RKNN_TENSOR_NHWC;
    inputs[0].size = model_width * model_height * model_channel;
    inputs[0].buf = resized_mat.data;

    gettimeofday(&start_time, NULL);
    
    ret = rknn_inputs_set(ctx, 1, inputs);
    if (ret < 0) {
        printf("rknn_inputs_set failed: %d\n", ret);
        return -1;
    }

    ret = rknn_run(ctx, NULL);
    if (ret < 0) {
        printf("rknn_run failed: %d\n", ret);
        return -1;
    }

    rknn_output outputs[app_ctx->io_num.n_output];
    memset(outputs, 0, sizeof(outputs));
    for (int i = 0; i < app_ctx->io_num.n_output; i++) {
        outputs[i].index = i;
        outputs[i].want_float = 0;
    }

    ret = rknn_outputs_get(ctx, app_ctx->io_num.n_output, outputs, NULL);
    gettimeofday(&stop_time, NULL);
    
    printf("Inference time: %.2f ms\n", (__get_us(stop_time) - __get_us(start_time)) / 1000.0);

    std::vector<float> out_scales;
    std::vector<int32_t> out_zps;
    for (int i = 0; i < app_ctx->io_num.n_output; ++i) {
        out_scales.push_back(app_ctx->output_attrs[i].scale);
        out_zps.push_back(app_ctx->output_attrs[i].zp);
    }

    float scale_w = (float)model_width / input_rgb.cols;
    float scale_h = (float)model_height / input_rgb.rows;
    BOX_RECT pads = {0, 0, 0, 0};

    post_process((int8_t *)outputs[0].buf, (int8_t *)outputs[1].buf, (int8_t *)outputs[2].buf, 
                 model_height, model_width, BOX_THRESH, NMS_THRESH, pads, 
                 scale_w, scale_h, out_zps, out_scales, detect_result);

    rknn_outputs_release(ctx, app_ctx->io_num.n_output, outputs);
    
    return 0;
}

// V4L2摄像头函数
static int open_device(const char *devname) {
    int fd = open(devname, O_RDWR | O_NONBLOCK, 0);
    if (fd < 0) {
        perror("open device");
    }
    return fd;
}

static int init_v4l2(int fd, int width, int height, int *is_mjpeg, Buffer **out_buffers, int *out_nbuffers) {
    struct v4l2_capability cap;
    if (ioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) {
        perror("VIDIOC_QUERYCAP");
        return -1;
    }

    printf("Camera driver: %s, card: %s\n", cap.driver, cap.card);

    struct v4l2_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
    fmt.fmt.pix.field = V4L2_FIELD_ANY;
    
    if (ioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
        printf("MJPEG not supported, trying YUYV...\n");
        fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        if (ioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
            perror("VIDIOC_S_FMT");
            return -1;
        }
        *is_mjpeg = 0;
    } else {
        *is_mjpeg = 1;
    }

    struct v4l2_requestbuffers req;
    memset(&req, 0, sizeof(req));
    req.count = 4;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    
    if (ioctl(fd, VIDIOC_REQBUFS, &req) < 0) {
        perror("VIDIOC_REQBUFS");
        return -1;
    }

    Buffer *buffers = (Buffer *)calloc(req.count, sizeof(Buffer));
    if (!buffers) {
        perror("calloc buffers");
        return -1;
    }

    for (int i = 0; i < req.count; ++i) {
        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        
        if (ioctl(fd, VIDIOC_QUERYBUF, &buf) < 0) {
            perror("VIDIOC_QUERYBUF");
            free(buffers);
            return -1;
        }
        
        buffers[i].length = buf.length;
        buffers[i].start = mmap(NULL, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, buf.m.offset);
        if (buffers[i].start == MAP_FAILED) {
            perror("mmap");
            free(buffers);
            return -1;
        }
    }

    for (int i = 0; i < req.count; ++i) {
        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (ioctl(fd, VIDIOC_QBUF, &buf) < 0) {
            perror("VIDIOC_QBUF");
            free(buffers);
            return -1;
        }
    }

    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(fd, VIDIOC_STREAMON, &type) < 0) {
        perror("VIDIOC_STREAMON");
        free(buffers);
        return -1;
    }

    *out_buffers = buffers;
    *out_nbuffers = req.count;
    g_cap_w = fmt.fmt.pix.width;
    g_cap_h = fmt.fmt.pix.height;
    
    printf("Camera initialized: %dx%d, format: %s\n", g_cap_w, g_cap_h, *is_mjpeg ? "MJPEG" : "YUYV");
    return 0;
}

static int read_frame(int fd, Buffer *buffers, int nbuffers, int is_mjpeg, cv::Mat &out_bgr) {
    struct v4l2_buffer buf;
    memset(&buf, 0, sizeof(buf));
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    
    if (ioctl(fd, VIDIOC_DQBUF, &buf) < 0) {
        perror("VIDIOC_DQBUF");
        if (errno == ENODEV || errno == EIO) {
            return -2; // Fatal error: device disconnected
        }
        return -1;
    }

    void *data = buffers[buf.index].start;
    int len = buf.bytesused;

    if (len == 0) {
        printf("Empty frame received\n");
        ioctl(fd, VIDIOC_QBUF, &buf);
        return -1;
    }

    if (is_mjpeg) {
        std::vector<uchar> frame_data((uchar *)data, (uchar *)data + len);
        cv::Mat mjpeg = cv::imdecode(frame_data, cv::IMREAD_COLOR);
        if (mjpeg.empty()) {
            fprintf(stderr, "MJPG decode failed\n");
        } else {
            out_bgr = mjpeg;
        }
    } else {
        if (g_cap_w > 0 && g_cap_h > 0) {
            cv::Mat yuyv(g_cap_h, g_cap_w, CV_8UC2, data);
            cv::cvtColor(yuyv, out_bgr, cv::COLOR_YUV2BGR_YUYV);
        }
    }

    if (ioctl(fd, VIDIOC_QBUF, &buf) < 0) {
        perror("VIDIOC_QBUF");
    }
    
    return out_bgr.empty() ? -1 : 0;
}

// 生成位置ID（基于检测框位置）
std::string generate_location_id(const detect_result_group_t& detect_result) {
    if (detect_result.count == 0) {
        return "no_detection";
    }
    
    // 使用第一个检测框的位置生成位置ID
    const detect_result_t *det = &detect_result.results[0];
    int center_x = (det->box.left + det->box.right) / 2;
    int center_y = (det->box.top + det->box.bottom) / 2;
    
    // 将画面划分为网格，每个网格代表一个位置
    int grid_size = 50; // 50x50像素的网格
    int grid_x = center_x / grid_size;
    int grid_y = center_y / grid_size;
    
    return "loc_" + std::to_string(grid_x) + "_" + std::to_string(grid_y);
}

// 绘制检测结果到图片（修复const问题）
cv::Mat draw_detections(const cv::Mat& original_frame, const detect_result_group_t& detect_result) {
    cv::Mat result_image = original_frame.clone();
    
    for (int i = 0; i < detect_result.count; i++) {
        const detect_result_t *det = &detect_result.results[i];  // 添加const
        
        // 绘制边界框
        cv::rectangle(result_image, 
                     cv::Point(det->box.left, det->box.top), 
                     cv::Point(det->box.right, det->box.bottom), 
                     cv::Scalar(0, 255, 0), 2);
        
        // 绘制类别和置信度
        char label[128];
        snprintf(label, sizeof(label), "%s %.1f%%", det->name, det->prop * 100);
        
        int baseLine;
        cv::Size label_size = cv::getTextSize(label, cv::FONT_HERSHEY_SIMPLEX, 0.5, 1, &baseLine);
        
        // 绘制标签背景
        cv::rectangle(result_image, 
                     cv::Point(det->box.left, det->box.top - label_size.height - baseLine),
                     cv::Point(det->box.left + label_size.width, det->box.top),
                     cv::Scalar(0, 255, 0), cv::FILLED);
        
        // 绘制标签文字
        cv::putText(result_image, label, 
                   cv::Point(det->box.left, det->box.top - baseLine), 
                   cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 0, 0), 1);
    }
    
    return result_image;
}

int main(int argc, char **argv) {
    if (argc < 5) {
        printf("Usage: %s <rknn_model> <v4l2_device> <server_ip> <server_port> [width height]\n", argv[0]);
        printf("Example: %s plant_disease.rknn /dev/video0 192.168.1.100 8080 640 480\n", argv[0]);
        return -1;
    }

    const char *model_path = argv[1];
    const char *dev = argv[2];
    g_server_ip = argv[3];
    g_server_port = atoi(argv[4]);
    int cap_w = 640, cap_h = 480;
    
    if (argc >= 7) {
        cap_w = atoi(argv[5]);
        cap_h = atoi(argv[6]);
    }

    signal(SIGPIPE, SIG_IGN);

    // 初始化TCP连接
    if (!tcp_connect(g_server_ip, g_server_port)) {
        printf("TCP connection failed, continuing without network...\n");
    }

    // 初始化模型
    rknn_app_context_t app_ctx;
    memset(&app_ctx, 0, sizeof(app_ctx));
    if (init_model(model_path, &app_ctx) != 0) {
        printf("Model initialization failed\n");
        return -1;
    }

    printf("Starting main loop...\n");
    printf("Detection interval: every %d frames\n", DETECTION_INTERVAL);
    printf("Location send interval: %d seconds\n", LOCATION_SEND_INTERVAL);

    int frame_count = 0;
    int detection_count = 0;

    while (1) { // Camera reconnection loop
        // 初始化摄像头
        int fd = open_device(dev);
        if (fd < 0) {
            printf("Camera open failed, retrying in 5s...\n");
            sleep(5);
            continue;
        }

        Buffer *buffers = NULL;
        int nbuffers = 0;
        int is_mjpeg = 0;
        if (init_v4l2(fd, cap_w, cap_h, &is_mjpeg, &buffers, &nbuffers) < 0) {
            printf("V4L2 initialization failed, retrying in 5s...\n");
            close(fd);
            sleep(5);
            continue;
        }

        printf("Camera initialized successfully. Starting capture...\n");
        
        bool camera_error = false;
        
        while (1) {
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(fd, &fds);
            
            struct timeval tv;
            tv.tv_sec = 2;
            tv.tv_usec = 0;
            
            int r = select(fd + 1, &fds, NULL, NULL, &tv);
            if (r <= 0) {
                if (r == 0) {
                    printf("Camera timeout\n");
                } else {
                    perror("select");
                }
                // Timeout is not necessarily fatal, but if persistent it might be.
                // For now, just continue.
                continue;
            }

            cv::Mat frame_bgr;
            int read_ret = read_frame(fd, buffers, nbuffers, is_mjpeg, frame_bgr);
            if (read_ret < 0) {
                printf("Frame read failed\n");
                if (read_ret == -2) {
                    printf("Fatal camera error detected. Reconnecting...\n");
                    camera_error = true;
                    break;
                }
                continue;
            }

            if (frame_bgr.empty()) {
                printf("Empty frame\n");
                continue;
            }

            frame_count++;

            // 降低检测频率：每DETECTION_INTERVAL帧检测一次
            if (frame_count % DETECTION_INTERVAL != 0) {
                usleep(100000); // 100ms延迟
                continue;
            }

            detection_count++;

            cv::Mat img_rgb;
            cv::cvtColor(frame_bgr, img_rgb, cv::COLOR_BGR2RGB);
            if (!img_rgb.isContinuous()) {
                img_rgb = img_rgb.clone();
            }

            detect_result_group_t detect_result;
            memset(&detect_result, 0, sizeof(detect_result_group_t));
            
            if (inference_model_opencv(&app_ctx, img_rgb, &detect_result) != 0) {
                printf("Inference failed\n");
                continue;
            }

            // 处理检测结果 (无论是否有检测到物体，都尝试发送)
            printf("Frame %d: Detected %d objects\n", frame_count, detect_result.count);
            
            // 生成位置ID (如果没有检测到，返回 "no_detection")
            std::string location_id = generate_location_id(detect_result);
            
            // 检查是否应该发送这个位置的结果
            if (should_send_location(location_id)) {
                // 绘制检测结果
                cv::Mat detection_image = draw_detections(frame_bgr, detect_result);
                
                // 生成JSON结果
                std::string json_result = generate_detection_json(detect_result);
                
                // 发送检测结果（图片+JSON）
                if (ensure_tcp_connection(g_server_ip, g_server_port)) {
                    if (tcp_send_detection_result(location_id, detection_image, json_result)) {
                        printf("Successfully sent detection result for location %s\n", location_id.c_str());
                    } else {
                        printf("Failed to send detection result for location %s\n", location_id.c_str());
                    }
                } else {
                    printf("No TCP connection available for sending detection result\n");
                }
            } else {
                printf("Location %s already sent recently, skipping...\n", location_id.c_str());
            }

            // 保存结果图像（可选，用于调试）
            if (detection_count % 10 == 0) { // 每10次检测保存一次
                char outfile[256];
                snprintf(outfile, sizeof(outfile), "/tmp/plant_detect_%04d.jpg", detection_count);
                cv::imwrite(outfile, frame_bgr);
                printf("Saved result image: %s\n", outfile);
            }

            printf("Processed frame %d, total detections: %d\n", frame_count, detection_count);
            
            // 适当的延迟，降低CPU使用率
            usleep(200000); // 200ms
        }

        // 清理资源 (准备重连)
        if (buffers) {
            for (int i = 0; i < nbuffers; ++i) {
                if (buffers[i].start != MAP_FAILED) {
                    munmap(buffers[i].start, buffers[i].length);
                }
            }
            free(buffers);
        }
        close(fd);
        
        if (camera_error) {
            printf("Waiting 5s before reconnecting camera...\n");
            sleep(5);
        }
    }

    release_model(&app_ctx);
    
    printf("Application exited\n");
    return 0;
}