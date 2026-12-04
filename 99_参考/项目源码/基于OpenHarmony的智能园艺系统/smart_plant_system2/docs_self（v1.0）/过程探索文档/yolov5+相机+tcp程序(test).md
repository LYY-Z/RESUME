# YOLOV5+相机检测，检测结果TCP发送到服务器

## 一、在rknn_yolov5_demo的src下添加main_camera_v4l2.cpp

- 包含相机代码、TCP代码
- 没有用rga，用的纯opencv

# 二、编译

```sh
./build-linux_RK3588.sh
```

# 三、准备可执行文件和第三方库

- 将build文件夹下的rknn_yolov5_video_demo复制到install/rknn_yolov5_demo_Linux下

- 将rknpu2/example/3rdparty/opencv/opencv-linux-aarch64/lib下的所有预编译库复制到install/rknn_yolov5_demo_Linux/lib下

# 四、部署到unionpi whale

### 4.1 传输到Windows

将rknn_yolov5_demo_Linux文件夹下载到window的hdc.exe同级目录下

### 4.2 连接开发板
在 hdc.exe 所在目录下，打开终端，在 Windows cmd 中：
```cmd
# 检查连接
hdc list targets
# 应该显示设备ID
```
### 4.3 传输文件到开发板
```cmd
# 传输到开发板
hdc file send rknn_yolov5_camera /data/rknn_yolov5_camera

# 验证传输
hdc shell "ls -la /data/rknn_yolov5_camera"
```
### 4.4 运行 yolov5 家养植物病虫害识别程序 + 相机 +TCP

##### PC端

- 查看本机ip

  ```
  ipconfig
  ```

- 运行TCP服务器，监听端口

##### 开发板端

```cmd
# 进入开发板shell
hdc shell

# 进入程序目录
cd /data/rknn_yolov5_camera

# 添加执行权限
chmod +x rknn_yolov5_camera_demo
chmod +x rknn_plant_disease_tcp

# 设置库路径
export LD_LIBRARY_PATH=./lib:$LD_LIBRARY_PATH

# 运行程序，ip地址和端口要与PC端对应
./rknn_yolov5_camera_demo model/RK3588/yolov5s-640-640_rk3588.rknn /dev/video21 10.154.6.164 8080 640 480
./rknn_plant_disease_tcp model/RK3588/yolov5s-640-640_rk3588.rknn /dev/video21 172.20.10.2 5000 640 480
```

# 五、CMakeList.txt

```txt
cmake_minimum_required(VERSION 3.4.1)

project(rknn_yolov5_demo)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# skip 3rd-party lib dependencies
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--allow-shlib-undefined")

# install target and libraries
set(CMAKE_INSTALL_PREFIX ${CMAKE_SOURCE_DIR}/install/rknn_yolov5_demo_${CMAKE_SYSTEM_NAME})

set(CMAKE_SKIP_INSTALL_RPATH FALSE)
set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
set(CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_PREFIX}/lib")

if(CMAKE_C_COMPILER MATCHES "aarch64")
  set(LIB_ARCH aarch64)
else()
  set(LIB_ARCH armhf)
endif()

include_directories(${CMAKE_SOURCE_DIR})

# rknn api
set(RKNN_API_PATH ${CMAKE_SOURCE_DIR}/../../runtime//${CMAKE_SYSTEM_NAME}/librknn_api)

if(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(RKNN_RT_LIB ${RKNN_API_PATH}/${CMAKE_ANDROID_ARCH_ABI}/librknnrt.so)
else()
  set(RKNN_RT_LIB ${RKNN_API_PATH}/${LIB_ARCH}/librknnrt.so)
endif()

include_directories(${RKNN_API_PATH}/include)
include_directories(${CMAKE_SOURCE_DIR}/../3rdparty)

# opencv
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(OpenCV_DIR ${CMAKE_SOURCE_DIR}/../3rdparty/opencv/OpenCV-android-sdk/sdk/native/jni/abi-${CMAKE_ANDROID_ARCH_ABI})
else()
  if(LIB_ARCH STREQUAL "armhf")
    set(OpenCV_DIR ${CMAKE_SOURCE_DIR}/../3rdparty/opencv/opencv-linux-armhf/share/OpenCV)
  else()
    set(OpenCV_DIR ${CMAKE_SOURCE_DIR}/../3rdparty/opencv/opencv-linux-aarch64/share/OpenCV)
  endif()
endif()

find_package(OpenCV REQUIRED)

# rga
# comes from https://github.com/airockchip/librga
set(RGA_PATH ${CMAKE_SOURCE_DIR}/../3rdparty/rga/)
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(RGA_LIB ${RGA_PATH}/libs/AndroidNdk/${CMAKE_ANDROID_ARCH_ABI}/librga.so)
else()
  if(CMAKE_C_COMPILER MATCHES "aarch64")
    set(LIB_ARCH aarch64)
  else()
    set(LIB_ARCH armhf)
  endif()

  set(RGA_LIB ${RGA_PATH}/libs/Linux//gcc-${LIB_ARCH}/librga.so)
endif()
include_directories( ${RGA_PATH}/include)

# mpp
set(MPP_PATH ${CMAKE_CURRENT_SOURCE_DIR}/../3rdparty/mpp)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(MPP_LIBS ${MPP_PATH}/${CMAKE_SYSTEM_NAME}/${LIB_ARCH}/librockchip_mpp.so)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(MPP_LIBS ${MPP_PATH}/${CMAKE_SYSTEM_NAME}/${CMAKE_ANDROID_ARCH_ABI}/libmpp.so)
endif()

include_directories(${MPP_PATH}/include)

# zlmediakit
set(ZLMEDIAKIT_PATH ${CMAKE_SOURCE_DIR}/../3rdparty/zlmediakit)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  include_directories(${ZLMEDIAKIT_PATH}/include)
  set(ZLMEDIAKIT_LIBS ${ZLMEDIAKIT_PATH}/${LIB_ARCH}/libmk_api.so)
endif()

if(ZLMEDIAKIT_LIBS)
  add_definitions(-DBUILD_VIDEO_RTSP)
endif()

set(CMAKE_INSTALL_RPATH "lib")

# rknn_yolov5_demo
include_directories(${CMAKE_SOURCE_DIR}/include)

add_executable(rknn_yolov5_demo
  src/main.cc
  src/preprocess.cc
  src/postprocess.cc
)

target_link_libraries(rknn_yolov5_demo
  ${RKNN_RT_LIB}
  ${RGA_LIB}
  ${OpenCV_LIBS}
)

if(MPP_LIBS)
  add_executable(rknn_yolov5_video_demo
    src/main_video.cc
    src/postprocess.cc
    utils/mpp_decoder.cpp
    utils/mpp_encoder.cpp
    utils/drawing.cpp
  )
  target_link_libraries(rknn_yolov5_video_demo
    ${RKNN_RT_LIB}
    ${RGA_LIB}
    ${OpenCV_LIBS}
    ${MPP_LIBS}
    ${ZLMEDIAKIT_LIBS}
  )
endif()

# V4L2 camera demo (capture from /dev/videoN and run inference)
add_executable(rknn_yolov5_camera_demo
  src/main_camera_v4l2.cc
  src/postprocess.cc
)
target_link_libraries(rknn_yolov5_camera_demo
  ${RKNN_RT_LIB}
  ${RGA_LIB}
  ${OpenCV_LIBS}
)

# install target and libraries
set(CMAKE_INSTALL_PREFIX ${CMAKE_SOURCE_DIR}/install/rknn_yolov5_demo_${CMAKE_SYSTEM_NAME})
install(TARGETS rknn_yolov5_demo DESTINATION ./)

install(PROGRAMS ${RKNN_RT_LIB} DESTINATION lib)
install(PROGRAMS ${RGA_LIB} DESTINATION lib)
install(DIRECTORY model/${TARGET_SOC} DESTINATION ./model)
file(GLOB IMAGE_FILES "model/*.jpg")
file(GLOB LABEL_FILE "model/*.txt")
install(FILES ${IMAGE_FILES} DESTINATION ./model/)
install(FILES ${LABEL_FILE} DESTINATION ./model/)

if(MPP_LIBS)
  install(TARGETS rknn_yolov5_video_demo DESTINATION ./)
  install(PROGRAMS ${MPP_LIBS} DESTINATION lib)
endif()

if(ZLMEDIAKIT_LIBS)
  install(PROGRAMS ${ZLMEDIAKIT_LIBS} DESTINATION lib)
endif()
```

# 六、看看怎么传图片，需不需要jsoncpp这个库！Cmake已经被修改，添加了这个第三方库

```cpp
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

// TCP 客户端全局变量
int tcp_client_fd = -1;
bool tcp_connected = false;
const char* g_server_ip = nullptr;
int g_server_port = 0;

// 位置记录和去重相关
std::map<std::string, std::pair<int, time_t>> location_records;
const int LOCATION_SEND_INTERVAL = 30;
const int DETECTION_INTERVAL = 5;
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

    // 初始化摄像头
    int fd = open_device(dev);
    if (fd < 0) {
        printf("Camera open failed\n");
        release_model(&app_ctx);
        return -1;
    }

    Buffer *buffers = NULL;
    int nbuffers = 0;
    int is_mjpeg = 0;
    if (init_v4l2(fd, cap_w, cap_h, &is_mjpeg, &buffers, &nbuffers) < 0) {
        printf("V4L2 initialization failed\n");
        close(fd);
        release_model(&app_ctx);
        return -1;
    }

    printf("Starting main loop...\n");
    printf("Detection interval: every %d frames\n", DETECTION_INTERVAL);
    printf("Location send interval: %d seconds\n", LOCATION_SEND_INTERVAL);

    int frame_count = 0;
    int detection_count = 0;
    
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
            continue;
        }

        cv::Mat frame_bgr;
        if (read_frame(fd, buffers, nbuffers, is_mjpeg, frame_bgr) < 0) {
            printf("Frame read failed\n");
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

        // 处理检测结果
        if (detect_result.count > 0) {
            printf("Frame %d: Detected %d objects\n", frame_count, detect_result.count);
            
            // 生成位置ID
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
        } else {
            printf("Frame %d: No detections\n", frame_count);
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

    // 清理资源
    if (tcp_client_fd >= 0) {
        close(tcp_client_fd);
    }
    if (buffers) {
        for (int i = 0; i < nbuffers; ++i) {
            if (buffers[i].start != MAP_FAILED) {
                munmap(buffers[i].start, buffers[i].length);
            }
        }
        free(buffers);
    }
    close(fd);
    release_model(&app_ctx);
    
    printf("Application exited\n");
    return 0;
}
```

### TCP服务器代码

```py
#!/usr/bin/env python3
import socket
import json
import struct
import cv2
import numpy as np
import os
import time
from datetime import datetime
import threading

class StablePlantDiseaseReceiver:
    def __init__(self, host='0.0.0.0', port=8080, save_dir="plant_disease_detections"):
        self.host = host
        self.port = port
        self.save_dir = save_dir
        self.received_locations = set()
        
        # 创建保存目录
        os.makedirs(save_dir, exist_ok=True)
        
    def start_server(self):
        """启动TCP服务器"""
        server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server_socket.bind((self.host, self.port))
        server_socket.listen(5)
        
        print(f"稳定版植物病害检测服务器启动在 {self.host}:{self.port}")
        print(f"检测结果将保存到: {os.path.abspath(self.save_dir)}")
        print("等待客户端连接...")
        
        try:
            while True:
                client_socket, addr = server_socket.accept()
                print(f"新的客户端连接: {addr}")
                
                # 为每个客户端创建新线程
                client_thread = threading.Thread(
                    target=self.handle_client,
                    args=(client_socket, addr)
                )
                client_thread.daemon = True
                client_thread.start()
                
        except KeyboardInterrupt:
            print("\n服务器正在关闭...")
        finally:
            server_socket.close()
    
    def recv_all(self, sock, length):
        """接收指定长度的数据"""
        data = b''
        while len(data) < length:
            try:
                chunk = sock.recv(length - len(data))
                if not chunk:
                    return None
                data += chunk
            except socket.timeout:
                continue
            except Exception as e:
                print(f"接收数据时出错: {e}")
                return None
        return data
    
    def handle_client(self, client_socket, addr):
        """处理客户端连接"""
        client_id = f"{addr[0]}:{addr[1]}"
        print(f"开始处理客户端 {client_id} 的数据")
        
        # 设置较长的超时时间
        client_socket.settimeout(30.0)
        
        try:
            while True:
                # 接收数据包头（4字节长度）
                header_data = self.recv_all(client_socket, 4)
                if not header_data:
                    print(f"客户端 {client_id} 断开连接")
                    break
                
                # 解析数据包长度
                packet_length = struct.unpack('!I', header_data)[0]
                print(f"接收到数据包，长度: {packet_length} 字节")
                
                if packet_length > 10 * 1024 * 1024:  # 10MB限制
                    print(f"数据包过大: {packet_length} 字节，跳过")
                    continue
                
                # 接收完整数据包
                packet_data = self.recv_all(client_socket, packet_length)
                if not packet_data:
                    print(f"数据包不完整，期望 {packet_length} 字节")
                    break
                
                # 处理数据包
                self.process_packet(packet_data, client_id, addr)
                    
        except socket.timeout:
            print(f"客户端 {client_id} 连接超时")
        except ConnectionResetError:
            print(f"客户端 {client_id} 连接重置")
        except Exception as e:
            print(f"处理客户端 {client_id} 时出错: {e}")
        finally:
            client_socket.close()
            print(f"客户端 {client_id} 已断开")
    
    def process_packet(self, packet_data, client_id, addr):
        """处理数据包"""
        try:
            # 尝试查找JSON和图片的分隔符
            if b'<JSON_START>' in packet_data and b'<IMG_START>' in packet_data:
                # 分离JSON和图片数据
                json_start = packet_data.find(b'<JSON_START>') + len(b'<JSON_START>')
                img_start = packet_data.find(b'<IMG_START>') + len(b'<IMG_START>')
                json_end = packet_data.find(b'<IMG_START>')
                
                json_data = packet_data[json_start:json_end]
                image_data = packet_data[img_start:]
                
                # 处理JSON数据
                try:
                    detection_info = json.loads(json_data.decode('utf-8'))
                    self.process_detection_result(client_id, detection_info, image_data)
                except json.JSONDecodeError as e:
                    print(f"JSON解析错误: {e}")
                    
            else:
                # 可能是纯JSON或纯图片数据
                self.try_parse_data(packet_data, client_id)
                
        except Exception as e:
            print(f"处理数据包时出错: {e}")
    
    def try_parse_data(self, packet_data, client_id):
        """尝试解析数据"""
        # 尝试解析为JSON
        try:
            detection_info = json.loads(packet_data.decode('utf-8'))
            if 'detections' in detection_info or 'location_id' in detection_info:
                print(f"接收到纯JSON检测数据")
                self.save_detection_info(client_id, detection_info, None)
                return
        except:
            pass
        
        # 尝试解析为图片
        try:
            img_array = np.frombuffer(packet_data, dtype=np.uint8)
            image = cv2.imdecode(img_array, cv2.IMREAD_COLOR)
            if image is not None:
                print(f"接收到纯图片数据，大小: {image.shape}")
                self.save_image(packet_data, client_id, "unknown")
                return
        except:
            pass
        
        print(f"无法识别的数据格式，数据长度: {len(packet_data)}")
    
    def process_detection_result(self, client_id, detection_info, image_data):
        """处理检测结果"""
        try:
            location_id = detection_info.get("location_id", "unknown")
            timestamp = detection_info.get("timestamp", int(time.time()))
            
            # 检查是否重复位置
            location_key = f"{client_id}_{location_id}"
            if location_key in self.received_locations:
                print(f"位置 {location_id} 已接收过，跳过处理")
                return
            
            self.received_locations.add(location_key)
            
            # 保存图片
            image_filename = None
            if image_data and len(image_data) > 0:
                image_filename = self.save_image(image_data, client_id, location_id)
            
            # 保存检测信息
            self.save_detection_info(client_id, detection_info, image_filename)
            
        except Exception as e:
            print(f"处理检测结果时出错: {e}")
    
    def save_image(self, image_data, client_id, location_id):
        """保存图片"""
        try:
            img_array = np.frombuffer(image_data, dtype=np.uint8)
            image = cv2.imdecode(img_array, cv2.IMREAD_COLOR)
            
            if image is not None:
                timestamp_str = datetime.now().strftime("%Y%m%d_%H%M%S")
                filename = f"detection_{client_id.replace(':', '_')}_{location_id}_{timestamp_str}.jpg"
                filepath = os.path.join(self.save_dir, filename)
                
                cv2.imwrite(filepath, image)
                print(f"保存检测图片: {filename}")
                return filename
            else:
                print("图片解码失败")
                return None
                
        except Exception as e:
            print(f"保存图片时出错: {e}")
            return None
    
    def save_detection_info(self, client_id, detection_info, image_filename):
        """保存检测信息"""
        try:
            location_id = detection_info.get("location_id", "unknown")
            timestamp = detection_info.get("timestamp", int(time.time()))
            
            timestamp_str = datetime.fromtimestamp(timestamp).strftime("%Y%m%d_%H%M%S")
            json_filename = f"detection_{client_id.replace(':', '_')}_{location_id}_{timestamp_str}.json"
            json_filepath = os.path.join(self.save_dir, json_filename)
            
            result_data = {
                "client_id": client_id,
                "location_id": location_id,
                "timestamp": timestamp,
                "image_file": image_filename,
                "detection_results": detection_info
            }
            
            with open(json_filepath, 'w', encoding='utf-8') as f:
                json.dump(result_data, f, indent=2, ensure_ascii=False)
            
            print(f"保存检测信息: {json_filename}")
            self.print_detection_info(client_id, location_id, timestamp, detection_info)
            
        except Exception as e:
            print(f"保存检测信息时出错: {e}")
    
    def print_detection_info(self, client_id, location_id, timestamp, detection_data):
        """打印检测信息"""
        timestamp_str = datetime.fromtimestamp(timestamp).strftime("%Y-%m-%d %H:%M:%S")
        
        print("\n" + "="*60)
        print(f"接收到新的植物病害检测结果")
        print(f"客户端: {client_id}")
        print(f"位置ID: {location_id}")
        print(f"时间: {timestamp_str}")
        
        detections = detection_data.get("detections", [])
        count = detection_data.get("count", 0)
        
        if count > 0 or len(detections) > 0:
            actual_count = count if count > 0 else len(detections)
            print(f"检测到 {actual_count} 个目标:")
            
            for i, detection in enumerate(detections):
                class_name = detection.get("class", "unknown")
                confidence = detection.get("confidence", 0)
                bbox = detection.get("bbox", {})
                
                print(f"  {i+1}. {class_name}: {confidence:.1%}")
                if isinstance(bbox, dict):
                    print(f"     位置: [{bbox.get('left', 0)}, {bbox.get('top', 0)}, "
                          f"{bbox.get('right', 0)}, {bbox.get('bottom', 0)}]")
        else:
            print("检测数据为空")
        
        print("="*60 + "\n")

def main():
    # 服务器配置
    HOST = '0.0.0.0'  # 监听所有接口
    PORT = 8080       # 端口号
    SAVE_DIR = "plant_disease_detections"  # 保存检测结果的目录
    
    # 创建并启动服务器
    receiver = StablePlantDiseaseReceiver(HOST, PORT, SAVE_DIR)
    receiver.start_server()

if __name__ == "__main__":
    main()
```



### 开发板输出

ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 447,  405,  519,  476), powdery_mildew, conf=0.414
Final detection count: 1
Frame 4190: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4190, total detections: 838
Inference time: 15.67 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 445,  404,  520,  474), black_spot, conf=0.428
Final detection count: 1
Frame 4195: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4195, total detections: 839
Inference time: 15.79 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 444,  403,  521,  475), black_spot, conf=0.427
Final detection count: 1
Frame 4200: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Saved result image: /tmp/plant_detect_0840.jpg
Processed frame 4200, total detections: 840
Inference time: 15.79 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 444,  402,  521,  475), black_spot, conf=0.416
Final detection count: 1
Frame 4205: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4205, total detections: 841
Inference time: 15.58 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 444,  404,  520,  474), black_spot, conf=0.447
Final detection count: 1
Frame 4210: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4210, total detections: 842
Inference time: 15.51 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 447,  405,  519,  476), powdery_mildew, conf=0.440
Final detection count: 1
Frame 4215: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4215, total detections: 843
Inference time: 15.64 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 445,  402,  520,  474), black_spot, conf=0.391
Final detection count: 1
Frame 4220: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4220, total detections: 844
Inference time: 15.74 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 445,  402,  520,  474), black_spot, conf=0.383
Final detection count: 1
Frame 4225: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4225, total detections: 845
Inference time: 15.65 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 445,  405,  520,  474), black_spot, conf=0.430
Final detection count: 1
Frame 4230: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4230, total detections: 846
Inference time: 15.70 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 445,  405,  521,  475), black_spot, conf=0.446
Final detection count: 1
Frame 4235: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4235, total detections: 847
Inference time: 15.58 ms
ValidCount: 12 (stride8: 0, stride16: 6, stride32: 6)
result  0: ( 445,  404,  520,  474), black_spot, conf=0.428
Final detection count: 1
Frame 4240: Detected 1 objects
Location loc_9_8 already sent recently, skipping...
Processed frame 4240, total detections: 848



### TCP 服务器输出

```txt
============================================================
接收到新的植物病害检测结果
客户端: 10.161.224.164:61594
位置ID: unknown
时间: 2025-11-23 23:43:44
检测到 1 个目标:
  1. black_spot: 39.8%
     位置: [445, 403, 522, 474]
============================================================

接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 40473 字节
接收到纯图片数据，大小: (480, 640, 3)
保存检测图片: detection_10.161.224.164_61594_unknown_20251123_234346.jpg
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 146 字节
接收到纯JSON检测数据
保存检测信息: detection_10.161.224.164_61594_unknown_20251123_234414.json

============================================================
接收到新的植物病害检测结果
客户端: 10.161.224.164:61594
位置ID: unknown
时间: 2025-11-23 23:44:14
检测到 1 个目标:
  1. black_spot: 38.4%
     位置: [444, 402, 521, 474]
============================================================

接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 40504 字节
接收到纯图片数据，大小: (480, 640, 3)
保存检测图片: detection_10.161.224.164_61594_unknown_20251123_234416.jpg
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 243 字节
接收到纯JSON检测数据
保存检测信息: detection_10.161.224.164_61594_unknown_20251123_234444.json

============================================================
接收到新的植物病害检测结果
客户端: 10.161.224.164:61594
位置ID: unknown
时间: 2025-11-23 23:44:44
检测到 2 个目标:
  1. black_spot: 40.2%
     位置: [445, 403, 519, 474]
  2. black_spot: 28.3%
     位置: [241, 302, 373, 480]
============================================================

接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 42269 字节
接收到纯图片数据，大小: (480, 640, 3)
保存检测图片: detection_10.161.224.164_61594_unknown_20251123_234446.jpg
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 247 字节
接收到纯JSON检测数据
保存检测信息: detection_10.161.224.164_61594_unknown_20251123_234514.json

============================================================
接收到新的植物病害检测结果
客户端: 10.161.224.164:61594
位置ID: unknown
时间: 2025-11-23 23:45:14
检测到 2 个目标:
  1. powdery_mildew: 39.5%
     位置: [448, 405, 519, 476]
  2. black_spot: 25.2%
     位置: [214, 308, 372, 480]
============================================================

接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 41173 字节
接收到纯图片数据，大小: (480, 640, 3)
保存检测图片: detection_10.161.224.164_61594_unknown_20251123_234516.jpg
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 146 字节
接收到纯JSON检测数据
保存检测信息: detection_10.161.224.164_61594_unknown_20251123_234544.json

============================================================
接收到新的植物病害检测结果
客户端: 10.161.224.164:61594
位置ID: unknown
时间: 2025-11-23 23:45:44
检测到 1 个目标:
  1. black_spot: 44.8%
     位置: [443, 403, 520, 475]
============================================================

接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 38073 字节
接收到纯图片数据，大小: (480, 640, 3)
保存检测图片: detection_10.161.224.164_61594_unknown_20251123_234546.jpg
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 146 字节
接收到纯JSON检测数据
保存检测信息: detection_10.161.224.164_61594_unknown_20251123_234614.json


============================================================
============================================================
接收到新的植物病害检测结果
客户端: 10.161.224.164:61594
客户端: 10.161.224.164:61594
位置ID: unknown
时间: 2025-11-23 23:46:14
检测到 1 个目标:
  1. black_spot: 45.9%
     位置: [445, 403, 519, 475]
============================================================

接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 4 字节
无法识别的数据格式，数据长度: 4
接收到数据包，长度: 40090 字节
接收到纯图片数据，大小: (480, 640, 3)
保存检测图片: detection_10.161.224.164_61594_unknown_20251123_234616.jpg
客户端 10.161.224.164:61594 断开连接
客户端 10.161.224.164:61594 已断开
```



### postprocess.cpp

```cpp
// Copyright (c) 2021 by Rockchip Electronics Co., Ltd. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "postprocess.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include <set>
#include <vector>
#define LABEL_NALE_TXT_PATH "./model/coco_80_labels_list.txt"

static char *labels[OBJ_CLASS_NUM];

const int anchor0[6] = {10, 13, 16, 30, 33, 23};
const int anchor1[6] = {30, 61, 62, 45, 59, 119};
const int anchor2[6] = {116, 90, 156, 198, 373, 326};

inline static int clamp(float val, int min, int max) { return val > min ? (val < max ? val : max) : min; }

char *readLine(FILE *fp, char *buffer, int *len)
{
  int ch;
  int i = 0;
  size_t buff_len = 0;

  buffer = (char *)malloc(buff_len + 1);
  if (!buffer)
    return NULL; // Out of memory

  while ((ch = fgetc(fp)) != '\n' && ch != EOF)
  {
    buff_len++;
    void *tmp = realloc(buffer, buff_len + 1);
    if (tmp == NULL)
    {
      free(buffer);
      return NULL; // Out of memory
    }
    buffer = (char *)tmp;

    buffer[i] = (char)ch;
    i++;
  }
  buffer[i] = '\0';

  *len = buff_len;

  // Detect end
  if (ch == EOF && (i == 0 || ferror(fp)))
  {
    free(buffer);
    return NULL;
  }
  return buffer;
}

int readLines(const char *fileName, char *lines[], int max_line)
{
  FILE *file = fopen(fileName, "r");
  char *s = NULL;  // 修复：初始化为NULL
  int i = 0;
  int n = 0;

  if (file == NULL)
  {
    printf("Open %s fail!\n", fileName);
    return -1;
  }

  while ((s = readLine(file, s, &n)) != NULL)
  {
    lines[i++] = s;
    if (i >= max_line)
      break;
  }
  fclose(file);
  return i;
}

int loadLabelName(const char *locationFilename, char *label[])
{
  printf("loadLabelName %s\n", locationFilename);
  int ret = readLines(locationFilename, label, OBJ_CLASS_NUM);
  printf("Loaded %d labels\n", ret);
  return ret;
}

static float CalculateOverlap(float xmin0, float ymin0, float xmax0, float ymax0, float xmin1, float ymin1, float xmax1,
                              float ymax1)
{
  float w = fmax(0.f, fmin(xmax0, xmax1) - fmax(xmin0, xmin1) + 1.0);
  float h = fmax(0.f, fmin(ymax0, ymax1) - fmax(ymin0, ymin1) + 1.0);
  float i = w * h;
  float u = (xmax0 - xmin0 + 1.0) * (ymax0 - ymin0 + 1.0) + (xmax1 - xmin1 + 1.0) * (ymax1 - ymin1 + 1.0) - i;
  return u <= 0.f ? 0.f : (i / u);
}

static int nms(int validCount, std::vector<float> &outputLocations, std::vector<int> classIds, std::vector<int> &order,
               int filterId, float threshold)
{
  for (int i = 0; i < validCount; ++i)
  {
    if (order[i] == -1 || classIds[i] != filterId)
    {
      continue;
    }
    int n = order[i];
    for (int j = i + 1; j < validCount; ++j)
    {
      int m = order[j];
      if (m == -1 || classIds[i] != filterId)
      {
        continue;
      }
      float xmin0 = outputLocations[n * 4 + 0];
      float ymin0 = outputLocations[n * 4 + 1];
      float xmax0 = outputLocations[n * 4 + 0] + outputLocations[n * 4 + 2];
      float ymax0 = outputLocations[n * 4 + 1] + outputLocations[n * 4 + 3];

      float xmin1 = outputLocations[m * 4 + 0];
      float ymin1 = outputLocations[m * 4 + 1];
      float xmax1 = outputLocations[m * 4 + 0] + outputLocations[m * 4 + 2];
      float ymax1 = outputLocations[m * 4 + 1] + outputLocations[m * 4 + 3];

      float iou = CalculateOverlap(xmin0, ymin0, xmax0, ymax0, xmin1, ymin1, xmax1, ymax1);

      if (iou > threshold)
      {
        order[j] = -1;
      }
    }
  }
  return 0;
}

static int quick_sort_indice_inverse(std::vector<float> &input, int left, int right, std::vector<int> &indices)
{
  float key;
  int key_index;
  int low = left;
  int high = right;
  if (left < right)
  {
    key_index = indices[left];
    key = input[left];
    while (low < high)
    {
      while (low < high && input[high] <= key)
      {
        high--;
      }
      input[low] = input[high];
      indices[low] = indices[high];
      while (low < high && input[low] >= key)
      {
        low++;
      }
      input[high] = input[low];
      indices[high] = indices[low];
    }
    input[low] = key;
    indices[low] = key_index;
    quick_sort_indice_inverse(input, left, low - 1, indices);
    quick_sort_indice_inverse(input, low + 1, right, indices);
  }
  return low;
}

static float sigmoid(float x) { return 1.0 / (1.0 + expf(-x)); }

static float unsigmoid(float y) { return -1.0 * logf((1.0 / y) - 1.0); }

inline static int32_t __clip(float val, float min, float max)
{
  float f = val <= min ? min : (val >= max ? max : val);
  return f;
}

static int8_t qnt_f32_to_affine(float f32, int32_t zp, float scale)
{
  float dst_val = (f32 / scale) + zp;
  int8_t res = (int8_t)__clip(dst_val, -128, 127);
  return res;
}

static float deqnt_affine_to_f32(int8_t qnt, int32_t zp, float scale) { return ((float)qnt - (float)zp) * scale; }

static int process(int8_t *input, int *anchor, int grid_h, int grid_w, int height, int width, int stride,
                   std::vector<float> &boxes, std::vector<float> &objProbs, std::vector<int> &classId, float threshold,
                   int32_t zp, float scale)
{
  int validCount = 0;
  int grid_len = grid_h * grid_w;
  int8_t thres_i8 = qnt_f32_to_affine(threshold, zp, scale);
  for (int a = 0; a < 3; a++)
  {
    for (int i = 0; i < grid_h; i++)
    {
      for (int j = 0; j < grid_w; j++)
      {
        int8_t box_confidence = input[(PROP_BOX_SIZE * a + 4) * grid_len + i * grid_w + j];
        if (box_confidence >= thres_i8)
        {
          int offset = (PROP_BOX_SIZE * a) * grid_len + i * grid_w + j;
          int8_t *in_ptr = input + offset;
          float box_x = (deqnt_affine_to_f32(*in_ptr, zp, scale)) * 2.0 - 0.5;
          float box_y = (deqnt_affine_to_f32(in_ptr[grid_len], zp, scale)) * 2.0 - 0.5;
          float box_w = (deqnt_affine_to_f32(in_ptr[2 * grid_len], zp, scale)) * 2.0;
          float box_h = (deqnt_affine_to_f32(in_ptr[3 * grid_len], zp, scale)) * 2.0;
          box_x = (box_x + j) * (float)stride;
          box_y = (box_y + i) * (float)stride;
          box_w = box_w * box_w * (float)anchor[a * 2];
          box_h = box_h * box_h * (float)anchor[a * 2 + 1];
          box_x -= (box_w / 2.0);
          box_y -= (box_h / 2.0);

          int8_t maxClassProbs = in_ptr[5 * grid_len];
          int maxClassId = 0;
          for (int k = 1; k < OBJ_CLASS_NUM; ++k)
          {
            int8_t prob = in_ptr[(5 + k) * grid_len];
            if (prob > maxClassProbs)
            {
              maxClassId = k;
              maxClassProbs = prob;
            }
          }
          if (maxClassProbs > thres_i8)
          {
            objProbs.push_back((deqnt_affine_to_f32(maxClassProbs, zp, scale)) * (deqnt_affine_to_f32(box_confidence, zp, scale)));
            classId.push_back(maxClassId);
            validCount++;
            boxes.push_back(box_x);
            boxes.push_back(box_y);
            boxes.push_back(box_w);
            boxes.push_back(box_h);
          }
        }
      }
    }
  }
  return validCount;
}

int post_process(int8_t *input0, int8_t *input1, int8_t *input2, int model_in_h, int model_in_w, float conf_threshold,
                 float nms_threshold, BOX_RECT pads, float scale_w, float scale_h, std::vector<int32_t> &qnt_zps,
                 std::vector<float> &qnt_scales, detect_result_group_t *group)
{
  static int init = -1;
  if (init == -1)
  {
    int ret = 0;
    printf("Loading label names...\n");
    ret = loadLabelName(LABEL_NALE_TXT_PATH, labels);
    if (ret < 0)
    {
      printf("Load label names failed, but continue without labels\n");
      // 不返回错误，继续执行但没有标签名称
    }
    else
    {
      printf("Successfully loaded %d labels\n", ret);
    }
    init = 0;
  }
  
  // 初始化group
  memset(group, 0, sizeof(detect_result_group_t));

  std::vector<float> filterBoxes;
  std::vector<float> objProbs;
  std::vector<int> classId;

  // stride 8
  int stride0 = 8;
  int grid_h0 = model_in_h / stride0;
  int grid_w0 = model_in_w / stride0;
  int validCount0 = 0;
  validCount0 = process(input0, (int *)anchor0, grid_h0, grid_w0, model_in_h, model_in_w, stride0, filterBoxes, objProbs,
                        classId, conf_threshold, qnt_zps[0], qnt_scales[0]);

  // stride 16
  int stride1 = 16;
  int grid_h1 = model_in_h / stride1;
  int grid_w1 = model_in_w / stride1;
  int validCount1 = 0;
  validCount1 = process(input1, (int *)anchor1, grid_h1, grid_w1, model_in_h, model_in_w, stride1, filterBoxes, objProbs,
                        classId, conf_threshold, qnt_zps[1], qnt_scales[1]);

  // stride 32
  int stride2 = 32;
  int grid_h2 = model_in_h / stride2;
  int grid_w2 = model_in_w / stride2;
  int validCount2 = 0;
  validCount2 = process(input2, (int *)anchor2, grid_h2, grid_w2, model_in_h, model_in_w, stride2, filterBoxes, objProbs,
                        classId, conf_threshold, qnt_zps[2], qnt_scales[2]);

  int validCount = validCount0 + validCount1 + validCount2;
  printf("ValidCount: %d (stride8: %d, stride16: %d, stride32: %d)\n", validCount, validCount0, validCount1, validCount2);
  
  // no object detect
  if (validCount <= 0)
  {
    return 0;
  }

  std::vector<int> indexArray;
  for (int i = 0; i < validCount; ++i)
  {
    indexArray.push_back(i);
  }

  quick_sort_indice_inverse(objProbs, 0, validCount - 1, indexArray);

  std::set<int> class_set(std::begin(classId), std::end(classId));

  for (auto c : class_set)
  {
    nms(validCount, filterBoxes, classId, indexArray, c, nms_threshold);
  }

  int last_count = 0;
  group->count = 0;
  /* box valid detect target */
  for (int i = 0; i < validCount; ++i)
  {
    if (indexArray[i] == -1 || last_count >= OBJ_NUMB_MAX_SIZE)
    {
      continue;
    }
    int n = indexArray[i];

    float x1 = filterBoxes[n * 4 + 0] - pads.left;
    float y1 = filterBoxes[n * 4 + 1] - pads.top;
    float x2 = x1 + filterBoxes[n * 4 + 2];
    float y2 = y1 + filterBoxes[n * 4 + 3];
    int id = classId[n];
    float obj_conf = objProbs[i];

    // 安全检查
    if (id < 0 || id >= OBJ_CLASS_NUM) {
      printf("Warning: Invalid class id %d, skip\n", id);
      continue;
    }

    group->results[last_count].box.left = (int)(clamp(x1, 0, model_in_w) / scale_w);
    group->results[last_count].box.top = (int)(clamp(y1, 0, model_in_h) / scale_h);
    group->results[last_count].box.right = (int)(clamp(x2, 0, model_in_w) / scale_w);
    group->results[last_count].box.bottom = (int)(clamp(y2, 0, model_in_h) / scale_h);
    group->results[last_count].prop = obj_conf;
    
    // 安全检查标签名称
    if (labels[id] != nullptr) {
      strncpy(group->results[last_count].name, labels[id], OBJ_NAME_MAX_SIZE);
    } else {
      strncpy(group->results[last_count].name, "Unknown", OBJ_NAME_MAX_SIZE);
    }

    printf("result %2d: (%4d, %4d, %4d, %4d), %s, conf=%.3f\n", last_count, 
           group->results[last_count].box.left, group->results[last_count].box.top,
           group->results[last_count].box.right, group->results[last_count].box.bottom, 
           group->results[last_count].name, obj_conf);
    last_count++;
  }
  group->count = last_count;
  printf("Final detection count: %d\n", last_count);

  return 0;
}

void deinitPostProcess()
{
  for (int i = 0; i < OBJ_CLASS_NUM; i++)
  {
    if (labels[i] != nullptr)
    {
      free(labels[i]);
      labels[i] = nullptr;
    }
  }
}
```



### CMakeList.txt

```txt
cmake_minimum_required(VERSION 3.4.1)

project(rknn_yolov5_demo)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# skip 3rd-party lib dependencies
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--allow-shlib-undefined")

# install target and libraries
set(CMAKE_INSTALL_PREFIX ${CMAKE_SOURCE_DIR}/install/rknn_yolov5_demo_${CMAKE_SYSTEM_NAME})

set(CMAKE_SKIP_INSTALL_RPATH FALSE)
set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
set(CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_PREFIX}/lib")

if(CMAKE_C_COMPILER MATCHES "aarch64")
  set(LIB_ARCH aarch64)
else()
  set(LIB_ARCH armhf)
endif()

include_directories(${CMAKE_SOURCE_DIR})

# rknn api
set(RKNN_API_PATH ${CMAKE_SOURCE_DIR}/../../runtime//${CMAKE_SYSTEM_NAME}/librknn_api)

if(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(RKNN_RT_LIB ${RKNN_API_PATH}/${CMAKE_ANDROID_ARCH_ABI}/librknnrt.so)
else()
  set(RKNN_RT_LIB ${RKNN_API_PATH}/${LIB_ARCH}/librknnrt.so)
endif()

include_directories(${RKNN_API_PATH}/include)
include_directories(${CMAKE_SOURCE_DIR}/../3rdparty)

# opencv
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(OpenCV_DIR ${CMAKE_SOURCE_DIR}/../3rdparty/opencv/OpenCV-android-sdk/sdk/native/jni/abi-${CMAKE_ANDROID_ARCH_ABI})
else()
  if(LIB_ARCH STREQUAL "armhf")
    set(OpenCV_DIR ${CMAKE_SOURCE_DIR}/../3rdparty/opencv/opencv-linux-armhf/share/OpenCV)
  else()
    set(OpenCV_DIR ${CMAKE_SOURCE_DIR}/../3rdparty/opencv/opencv-linux-aarch64/share/OpenCV)
  endif()
endif()

find_package(OpenCV REQUIRED)

# rga
# comes from https://github.com/airockchip/librga
set(RGA_PATH ${CMAKE_SOURCE_DIR}/../3rdparty/rga/)
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(RGA_LIB ${RGA_PATH}/libs/AndroidNdk/${CMAKE_ANDROID_ARCH_ABI}/librga.so)
else()
  if(CMAKE_C_COMPILER MATCHES "aarch64")
    set(LIB_ARCH aarch64)
  else()
    set(LIB_ARCH armhf)
  endif()

  set(RGA_LIB ${RGA_PATH}/libs/Linux//gcc-${LIB_ARCH}/librga.so)
endif()
include_directories( ${RGA_PATH}/include)

# mpp
set(MPP_PATH ${CMAKE_CURRENT_SOURCE_DIR}/../3rdparty/mpp)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(MPP_LIBS ${MPP_PATH}/${CMAKE_SYSTEM_NAME}/${LIB_ARCH}/librockchip_mpp.so)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(MPP_LIBS ${MPP_PATH}/${CMAKE_SYSTEM_NAME}/${CMAKE_ANDROID_ARCH_ABI}/libmpp.so)
endif()

include_directories(${MPP_PATH}/include)

# zlmediakit
set(ZLMEDIAKIT_PATH ${CMAKE_SOURCE_DIR}/../3rdparty/zlmediakit)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  include_directories(${ZLMEDIAKIT_PATH}/include)
  set(ZLMEDIAKIT_LIBS ${ZLMEDIAKIT_PATH}/${LIB_ARCH}/libmk_api.so)
endif()

if(ZLMEDIAKIT_LIBS)
  add_definitions(-DBUILD_VIDEO_RTSP)
endif()

set(CMAKE_INSTALL_RPATH "lib")

# rknn_yolov5_demo
include_directories(${CMAKE_SOURCE_DIR}/include)

add_executable(rknn_yolov5_demo
  src/main.cc
  src/preprocess.cc
  src/postprocess.cc
)

target_link_libraries(rknn_yolov5_demo
  ${RKNN_RT_LIB}
  ${RGA_LIB}
  ${OpenCV_LIBS}
)

if(MPP_LIBS)
  add_executable(rknn_yolov5_video_demo
    src/main_video.cc
    src/postprocess.cc
    utils/mpp_decoder.cpp
    utils/mpp_encoder.cpp
    utils/drawing.cpp
  )
  target_link_libraries(rknn_yolov5_video_demo
    ${RKNN_RT_LIB}
    ${RGA_LIB}
    ${OpenCV_LIBS}
    ${MPP_LIBS}
    ${ZLMEDIAKIT_LIBS}
  )
endif()

# V4L2 camera demo (capture from /dev/videoN and run inference)
add_executable(rknn_yolov5_camera_demo
  src/main_camera_v4l2.cc
  src/postprocess.cc
)
target_link_libraries(rknn_yolov5_camera_demo
  ${RKNN_RT_LIB}
  ${RGA_LIB}
  ${OpenCV_LIBS}
)

# install target and libraries
set(CMAKE_INSTALL_PREFIX ${CMAKE_SOURCE_DIR}/install/rknn_yolov5_demo_${CMAKE_SYSTEM_NAME})
install(TARGETS rknn_yolov5_demo DESTINATION ./)

install(PROGRAMS ${RKNN_RT_LIB} DESTINATION lib)
install(PROGRAMS ${RGA_LIB} DESTINATION lib)
install(DIRECTORY model/${TARGET_SOC} DESTINATION ./model)
file(GLOB IMAGE_FILES "model/*.jpg")
file(GLOB LABEL_FILE "model/*.txt")
install(FILES ${IMAGE_FILES} DESTINATION ./model/)
install(FILES ${LABEL_FILE} DESTINATION ./model/)

if(MPP_LIBS)
  install(TARGETS rknn_yolov5_video_demo DESTINATION ./)
  install(PROGRAMS ${MPP_LIBS} DESTINATION lib)
endif()

if(ZLMEDIAKIT_LIBS)
  install(PROGRAMS ${ZLMEDIAKIT_LIBS} DESTINATION lib)
endif()

# 植物病害检测TCP版本（无jsoncpp依赖）
add_executable(rknn_plant_disease_tcp
  src/rknn_plant_disease_tcp.cpp
  src/postprocess.cc
)

target_link_libraries(rknn_plant_disease_tcp
  ${RKNN_RT_LIB}
  ${OpenCV_LIBS}
  pthread
)

# 安装
install(TARGETS rknn_plant_disease_tcp DESTINATION ./)
```



### build.sh

```sh
set -e

TARGET_SOC="RK3588"
GCC_COMPILER=aarch64-linux-gnu

export LD_LIBRARY_PATH=${TOOL_CHAIN}/lib64:$LD_LIBRARY_PATH
export CC=${GCC_COMPILER}-gcc
export CXX=${GCC_COMPILER}-g++

ROOT_PWD=$( cd "$( dirname $0 )" && cd -P "$( dirname "$SOURCE" )" && pwd )

# build
BUILD_DIR=${ROOT_PWD}/build/build_linux_aarch64

if [[ ! -d "${BUILD_DIR}" ]]; then
  mkdir -p ${BUILD_DIR}
fi

cd ${BUILD_DIR}
cmake ../.. -DCMAKE_SYSTEM_NAME=Linux -DTARGET_SOC=${TARGET_SOC}
make -j4
make install
cd -

```

