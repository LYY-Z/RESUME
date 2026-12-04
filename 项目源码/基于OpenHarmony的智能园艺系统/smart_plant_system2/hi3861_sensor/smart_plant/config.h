/*
 * 智慧花盆系统配置文件
 * 修改此文件以配置WiFi和服务器参数
 */

#ifndef CONFIG_H
#define CONFIG_H

// WiFi配置
#ifndef PARAM_HOTSPOT_SSID
#define PARAM_HOTSPOT_SSID "lyy"   // 修改为您的WiFi名称
#endif

#ifndef PARAM_HOTSPOT_PSK
#define PARAM_HOTSPOT_PSK  "12345678"  // 修改为您的WiFi密码
#endif

#ifndef PARAM_HOTSPOT_TYPE
#define PARAM_HOTSPOT_TYPE WIFI_SEC_TYPE_PSK
#endif

// 服务器配置
#ifndef PARAM_SERVER_ADDR
#define PARAM_SERVER_ADDR "10.161.224.164"  // 修改为服务器IP地址
#endif

#ifndef PARAM_SERVER_PORT
#define PARAM_SERVER_PORT 5000  // 服务器端口
#endif

// 传感器配置
#define SENSOR_READ_INTERVAL_S  5   // 传感器读取间隔(秒)

// 水泵控制参数
#define AUTO_WATERING_ENABLED   1   // 是否启用自动浇水
#define MANUAL_WATERING_TIME_MS 3000  // 手动浇水持续时间(毫秒)

#endif  // CONFIG_H
