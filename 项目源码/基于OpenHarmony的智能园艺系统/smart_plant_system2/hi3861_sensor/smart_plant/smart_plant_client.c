/*
 * 智慧花盆 - Hi3861传感器客户端 (基于参考代码重构)
 * 功能：采集土壤湿度、温湿度、光照强度，控制水泵，通过TCP发送数据到服务器
 */

#include "aht20.h"
#include "bh1750.h"
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "ohos_init.h"
#include "cmsis_os2.h"

#include "wifi_connecter.h"
#include "net_params.h"
#include "hi_gpio.h"
#include "hi_io.h"
#include "hi_adc.h"
#include "hi_errno.h"
#include "iot_gpio.h"
#include "hi_i2c.h"
#include "lwip/sockets.h"
#include <fcntl.h> // Added for fcntl

// GPIO定义
#define WATER_PUMP_GPIO    0      // 水泵控制GPIO (GPIO 0)
#define GPIO_VOICE_TRIGGER 8      // 语音触发GPIO (Renamed to avoid conflict)

// I2C配置
#define I2C_DATA_RATE     (400 * 1000)  // 400K

// 延时定义
#define DELAY_S           (1)
#define DELAY_US          (100000)

// GPIO电平
#define GPIO_HIGH         (1)
#define GPIO_LOW          (0)

// 土壤湿度阈值 (参考代码)
#define SOIL_MOISTURE_LOW_THRESHOLD  56   // 低于此值需要浇水
#define SOIL_MOISTURE_HIGH_THRESHOLD 65   // 高于此值停止浇水

// 全局变量
static int g_watering_flag = 0;
static int g_manual_control = 0; // 手动控制标志 (1: Manual Mode, 0: Auto Mode)

/**
 * @brief 初始化硬件设备
 */
static void InitHardware(void)
{
    // 初始化水泵GPIO (GPIO 0)
    hi_io_set_func(HI_IO_NAME_GPIO_0, HI_IO_FUNC_GPIO_0_GPIO);
    IoTGpioInit(WATER_PUMP_GPIO);
    IoTGpioSetDir(WATER_PUMP_GPIO, IOT_GPIO_DIR_OUT);
    IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_HIGH); // 默认关闭 (低电平触发，所以高电平是关)
    
    // 初始化语音触发GPIO
    IoTGpioInit(GPIO_VOICE_TRIGGER);
    IoTGpioSetDir(GPIO_VOICE_TRIGGER, IOT_GPIO_DIR_IN);
    
    // 初始化I2C0用于AHT20温湿度传感器 (GPIO 13/14)
    // 注意：参考代码中使用的是GPIO 13/14作为I2C0
    hi_io_set_func(HI_IO_NAME_GPIO_13, HI_IO_FUNC_GPIO_13_I2C0_SDA);
    hi_io_set_func(HI_IO_NAME_GPIO_14, HI_IO_FUNC_GPIO_14_I2C0_SCL);
    hi_i2c_init(HI_I2C_IDX_0, I2C_DATA_RATE);
    
    // 初始化ADC用于土壤湿度传感器 (GPIO 5)
    hi_gpio_init();
    hi_io_set_func(HI_GPIO_IDX_5, HI_IO_FUNC_GPIO_5_GPIO);
    hi_gpio_set_dir(HI_GPIO_IDX_5, HI_GPIO_DIR_IN);
    
    // 校准AHT20传感器
    uint32_t ret = AHT20_Calibrate();
    printf("[Init] AHT20 Calibrate: %u\r\n", ret);
    
    // 初始化BH1750光照传感器 (使用bh1750.c中的配置，通常是I2C1 GPIO 0/4)
    BH1750_Init();
}

/**
 * @brief 读取土壤湿度（百分比）
 * @return 土壤湿度百分比（0-100）
 */
static int16_t ReadSoilMoisture(void)
{
    hi_u16 adc_value;
    int16_t moisture;
    
    if (hi_adc_read(HI_ADC_CHANNEL_2, &adc_value,
        HI_ADC_EQU_MODEL_2, HI_ADC_CUR_BAIS_DEFAULT, 0) != HI_ERR_SUCCESS) {
        printf("[ERROR] ADC read failed!\n");
        return -1;
    }
    
    // 根据ADC值计算土壤湿度百分比 (参考代码公式)
    // water = value*(-0.05)+147.52;
    moisture = (int16_t)(adc_value * (-0.05) + 147.52);
    
    // 限制在0-100范围内
    if (moisture > 100) moisture = 100;
    if (moisture < 0) moisture = 0;
    
    return moisture;
}

/**
 * @brief 读取空气温湿度
 * @param temp 输出温度
 * @param humi 输出湿度
 * @return 0成功，非0失败
 */
static uint32_t ReadAirTempHumi(float *temp, float *humi)
{
    uint32_t ret = AHT20_StartMeasure();
    if (ret != HI_ERR_SUCCESS) {
        printf("[ERROR] AHT20 start measure failed: %u\r\n", ret);
        return ret;
    }
    
    ret = AHT20_GetMeasureResult(temp, humi);
    if (ret != HI_ERR_SUCCESS) {
        printf("[ERROR] AHT20 get result failed: %u\r\n", ret);
        return ret;
    }
    
    return HI_ERR_SUCCESS;
}

/**
 * @brief 控制水泵
 * @param moisture 当前土壤湿度
 */
static void ControlWaterPump(int16_t moisture)
{
    // 如果处于手动控制模式，不进行自动控制
    if (g_manual_control) {
        return;
    }

    if (moisture < SOIL_MOISTURE_LOW_THRESHOLD) {
        // 土壤过干，开启水泵 (低电平触发 -> 输出LOW)
        IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_LOW);
        g_watering_flag = 1;
    } else {
        // 停止浇水 (关闭 -> HIGH)
        // 只要不满足开启条件，就应该关闭（包括 > HIGH_THRESHOLD 或者 在中间区间但之前没开启的情况）
        // 之前的逻辑是 > HIGH_THRESHOLD 才关，中间区间保持。
        // 这里简化逻辑：如果 > HIGH_THRESHOLD，肯定关。
        // 如果在 LOW 和 HIGH 之间，保持原状。
        
        if (moisture > SOIL_MOISTURE_HIGH_THRESHOLD) {
             IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_HIGH);
             g_watering_flag = 0;
        }
        // 如果在中间区间 (LOW <= moisture <= HIGH)，保持 g_watering_flag 状态
        // 但如果 g_watering_flag 是 0，确保是关闭的
        else if (g_watering_flag == 0) {
             IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_HIGH);
        }
    }
}

/**
 * @brief 检查语音触发
 */
static void CheckVoiceTrigger(void)
{
    int level;
    IoTGpioGetInputVal(GPIO_VOICE_TRIGGER, &level);
    
    if (level) {
        printf("[Voice] Voice trigger detected!\n");
        // 语音触发浇水 (开启 -> LOW)
        IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_LOW);
        g_watering_flag = 1;
        g_manual_control = 1; // 进入手动模式
        
        // 简单的延时逻辑，实际应用可能需要更复杂的去抖动
        osDelay(50);
        
        // 等待信号消失
        while(level) {
             IoTGpioGetInputVal(GPIO_VOICE_TRIGGER, &level);
             osDelay(10);
        }
        
        // 停止浇水 (关闭 -> HIGH)
        IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_HIGH);
        g_watering_flag = 0;
        g_manual_control = 0; // 恢复自动模式
    }
}

/**
 * @brief 构建JSON格式的数据包
 */
static void BuildJsonData(char *buffer, size_t buf_size, 
                          int16_t moisture, float temp, float humi, float light, int watering)
{
    snprintf(buffer, buf_size,
        "{\"type\":\"sensor\",\"device\":\"hi3861\","
        "\"data\":{\"soil_moisture\":%d,\"air_temp\":%.1f,"
        "\"air_humidity\":%.1f,\"light_intensity\":%.1f,\"watering\":%d},"
        "\"timestamp\":%ld}",
        moisture, temp, humi, light, watering, (long)0); // time(NULL)可能不可用，暂填0
}

/**
 * @brief 处理服务器命令
 */
static void HandleServerCommand(const char *cmd)
{
    printf("[CMD] Received: %s\n", cmd);
    
    if (strstr(cmd, "manual_mode_on")) {
        g_manual_control = 1;
        printf("[CMD] Manual Mode ON\n");
    } else if (strstr(cmd, "manual_mode_off")) {
        g_manual_control = 0;
        printf("[CMD] Manual Mode OFF\n");
    } else if (strstr(cmd, "water_on")) {
        if (g_manual_control) {
            g_watering_flag = 1;
            IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_LOW); // ON -> LOW
            printf("[CMD] Water ON (Manual)\n");
        } else {
            printf("[CMD] Ignored water_on (Auto Mode)\n");
        }
    } else if (strstr(cmd, "water_off")) {
        if (g_manual_control) {
            g_watering_flag = 0;
            IoTGpioSetOutputVal(WATER_PUMP_GPIO, GPIO_HIGH); // OFF -> HIGH
            printf("[CMD] Water OFF (Manual)\n");
        } else {
            printf("[CMD] Ignored water_off (Auto Mode)\n");
        }
    }
}

static void WifiConnect(const char *ssid, const char *pwd)
{
    WifiDeviceConfig apConfig = {0};
    strcpy(apConfig.ssid, ssid);
    strcpy(apConfig.preSharedKey, pwd);
    apConfig.securityType = WIFI_SEC_TYPE_PSK;

    int netId = ConnectToHotspot(&apConfig);
    printf("Connected to %s, netId = %d\n", ssid, netId);
    usleep(100000);
}

/**
 * @brief TCP客户端主任务
 */
static void SmartPlantTask(void)
{
    printf("\n========================================\n");
    printf("   Smart Plant System - Hi3861 Client   \n");
    printf("========================================\n");
    
    // 1. 连接WiFi
    // 请根据实际情况修改SSID和密码，或者使用wifi_connecter的默认配置
    WifiConnect(PARAM_HOTSPOT_SSID, PARAM_HOTSPOT_PSK); 
    usleep(100000); // Wait for print
    
    // 2. 初始化硬件
    printf("Initializing Hardware...\n");
    InitHardware();
    printf("Hardware Initialized.\n");
    usleep(100000); // Wait for print
    
    int send_count = 0;
    int sockfd = -1;
    struct sockaddr_in serverAddr = {0};
    
    // 服务器配置
    const char *server_ip = PARAM_SERVER_ADDR; // 请修改为实际服务器IP
    uint16_t server_port = PARAM_SERVER_PORT;

    while (1) {
        // 创建Socket
        if (sockfd < 0) {
            printf("Creating socket...\n");
            sockfd = socket(AF_INET, SOCK_STREAM, 0);
            if (sockfd >= 0) {
                serverAddr.sin_family = AF_INET;
                serverAddr.sin_port = htons(server_port);
                inet_pton(AF_INET, server_ip, &serverAddr.sin_addr);
                
                printf("Connecting to server %s:%d ...\n", server_ip, server_port);
                if (connect(sockfd, (struct sockaddr *)&serverAddr, sizeof(serverAddr)) < 0) {
                    printf("[ERROR] Connect failed, retrying in 2s...\n");
                    close(sockfd);
                    sockfd = -1;
                    sleep(2);
                    continue;
                }
                printf("[TCP] Connected to server\n");
                
                // 设置非阻塞模式以便同时处理发送和接收
                int flags = fcntl(sockfd, F_GETFL, 0);
                fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);
            }
        }
        
        if (sockfd >= 0) {
            // 1. 读取传感器
            int16_t soil_moisture = ReadSoilMoisture();
            float air_temp = 0.0, air_humi = 0.0;
            ReadAirTempHumi(&air_temp, &air_humi);
            float light_lux = BH1750_Read();
            
            // 2. 控制逻辑
            ControlWaterPump(soil_moisture);
            CheckVoiceTrigger();
            
            // 打印传感器数据到终端
            printf("\n[Sensor Data]\n");
            printf("  Soil Moisture: %d%%\n", soil_moisture);
            printf("  Air Temp:      %.1f C\n", air_temp);
            printf("  Air Humidity:  %.1f%%\n", air_humi);
            printf("  Light:         %.1f Lux\n", light_lux);
            printf("  Water Pump:    %s\n", g_watering_flag ? "ON" : "OFF");
            printf("------------------------\n");

            // 3. 发送数据
            char json_data[256];
            BuildJsonData(json_data, sizeof(json_data), 
                         soil_moisture, air_temp, air_humi, light_lux, g_watering_flag);
            
            // 简单发送JSON字符串
            ssize_t sent = send(sockfd, json_data, strlen(json_data), 0);
            if (sent < 0 && errno != EAGAIN) {
                printf("[ERROR] Send failed\n");
                close(sockfd);
                sockfd = -1;
            } else {
                printf("[%d] Sent: %s\n", ++send_count, json_data);
            }
            
            // 4. 接收命令
            char recv_buf[128];
            ssize_t recv_len = recv(sockfd, recv_buf, sizeof(recv_buf)-1, 0);
            if (recv_len > 0) {
                recv_buf[recv_len] = '\0';
                HandleServerCommand(recv_buf);
            } else if (recv_len == 0) {
                printf("[TCP] Server closed connection\n");
                close(sockfd);
                sockfd = -1;
            }
        }
        
        sleep(DELAY_S);
    }
}

static void SmartPlantEntry(void)
{
    osThreadAttr_t attr;
    attr.name = "SmartPlantTask";
    attr.attr_bits = 0U;
    attr.cb_mem = NULL;
    attr.cb_size = 0U;
    attr.stack_mem = NULL;
    attr.stack_size = 10240; // Increased stack size to prevent overflow
    attr.priority = osPriorityNormal;

    if (osThreadNew((osThreadFunc_t)SmartPlantTask, NULL, &attr) == NULL) {
        printf("[ERROR] Failed to create SmartPlantTask!\n");
    }
}

SYS_RUN(SmartPlantEntry);
