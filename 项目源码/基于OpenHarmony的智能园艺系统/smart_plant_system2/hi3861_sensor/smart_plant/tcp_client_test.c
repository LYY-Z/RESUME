/*
 * Copyright (C) 2021 HiHope Open Source Organization .
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 *
 * limitations under the License.
 */
#include "aht20.h"

#include <stdio.h>
// #include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include "ohos_init.h"
#include "cmsis_os2.h"

#include "net_demo.h"
#include "net_common.h"

#include "hi_gpio.h"
#include "hi_io.h"
#include "hi_adc.h"
#include "hi_errno.h"
#include "iot_gpio.h"
#include "hi_i2c.h"


#define DELAY_TICKS_500 (500)

#define LED_TASK_GPIO 10
#define VOICE_TASK_GPIO 11

#define STACK_SIZE   (4096)
#define DELAY_US     (100000)
#define DELAY_TICKS_50 (50)

#define GPIO_HIGH       (1)
#define GPIO_LOW        (0)

#define I2C_DATA_RATE  (400 * 1000)  // 400K
#define DELAY_S        (1)
#define Drink_Time     (1000)


void TcpClientTest(const char* host, unsigned short port)
{
    int16_t water;
    int flag = 0;
    IoTGpioInit(WATER_TASK_GPIO);
    IoTGpioSetDir(WATER_TASK_GPIO, IOT_GPIO_DIR_OUT);
    hi_u16 value;

    IoTGpioInit(VOICE_TASK_GPIO);
    IoTGpioSetDir(VOICE_TASK_GPIO, IOT_GPIO_DIR_IN);

    hi_gpio_init();
    hi_io_set_func(HI_GPIO_IDX_5, HI_IO_FUNC_GPIO_5_GPIO);
    hi_gpio_set_dir(HI_GPIO_IDX_5, HI_GPIO_DIR_IN);
    
    uint32_t retval = 0;
    hi_io_set_func(HI_IO_NAME_GPIO_10, HI_IO_FUNC_GPIO_10_I2C0_SDA);
    hi_io_set_func(HI_IO_NAME_GPIO_9, HI_IO_FUNC_GPIO_9_I2C0_SCL);

    hi_i2c_init(HI_I2C_IDX_0, I2C_DATA_RATE);

    retval = AHT20_Calibrate();
    printf("AHT20_Calibrate: %u\r\n", retval);
    while (1) {
        int level;
        IoTGpioGetInputVal(VOICE_TASK_GPIO, &level);
        while(level) {
            IoTGpioSetOutputVal(WATER_TASK_GPIO, GPIO_HIGH);
            osDelay(50);
            IoTGpioGetInputVal(VOICE_TASK_GPIO, &level);
        }
        IoTGpioSetOutputVal(WATER_TASK_GPIO, GPIO_LOW);

        printf(" LED_SPARK!\n");
        if (hi_adc_read(HI_ADC_CHANNEL_2, &value,
            HI_ADC_EQU_MODEL_2, HI_ADC_CUR_BAIS_DEFAULT, 0) != HI_ERR_SUCCESS) {
            printf("ADC read error!\n");
        } else {
            water = value*(-0.05)+147.52;
            if(water>100) {
                water = 100;
            }
            printf("ADC_VALUE = %u %\n", water);
            usleep(DELAY_US);
        }
        if(water < 56){
            IoTGpioSetOutputVal(WATER_TASK_GPIO, GPIO_HIGH);
            flag = 1;
        }else if(water > 50 && water < 65 && flag ==1 ) {
            IoTGpioSetOutputVal(WATER_TASK_GPIO, GPIO_HIGH);
        }else {
            IoTGpioSetOutputVal(WATER_TASK_GPIO, GPIO_LOW);
            flag = 0;
        }
        

        float temp = 0.0, humi = 0.0;

        retval = AHT20_StartMeasure();
        printf("AHT20_StartMeasure: %u\r\n", retval);

        retval = AHT20_GetMeasureResult(&temp, &humi);

        char str1[5];
        sprintf(str1, "%d", water);

        char str2[5];
        sprintf(str2, "%d", (int)temp);

        char request[10];
        request[0] = '1';
        request[1] = ',';
        int i ,j, begin = 2;
        for(i=begin;i<sizeof(str1) / sizeof(str1[0]);i++) {
            request[i] = str1[i-begin];
        }
        request[i] = ',';
        for(j=i+1;j<i+1+(sizeof(str2) / sizeof(str2[0]));j++) {
            request[j] = str2[j-i-1]; 
        }
        printf("AHT20_GetMeasureResult: %u, temp = %.2f, humi = %.2f\r\n",
               retval, temp, humi);

        sleep(DELAY_S);

        ssize_t retval = 0;
        int sockfd = socket(AF_INET, SOCK_STREAM, 0); // TCP socket

        struct sockaddr_in serverAddr = {0};
        serverAddr.sin_family = AF_INET;    // AF_INET表示IPv4协议
        serverAddr.sin_port = htons(port);  // 端口号，从主机字节序转为网络字节序
        // 将主机IP地址从“点分十进制”字符串 转化为 标准格式（32位整数）
        if (inet_pton(AF_INET, host, &serverAddr.sin_addr) <= 0) {
            printf("inet_pton failed!\r\n");
            goto do_cleanup;
        }

        // 尝试和目标主机建立连接，连接成功会返回0 ，失败返回 -1
        if (connect(sockfd, (struct sockaddr *)&serverAddr, sizeof(serverAddr)) < 0) {
            printf("connect failed!\r\n");
            goto do_cleanup;
        }
        printf("connect to server %s success!\r\n", host);

        // 建立连接成功之后，这个TCP socket描述符 —— sockfd 就具有了 “连接状态”，
        // 发送、接收 对端都是 connect 参数指定的目标主机和端口
        retval = send(sockfd, request, sizeof(request), 0);
        if (retval < 0) {
            printf("send request failed!\r\n");
            goto do_cleanup;
        }
        printf("send request{%s} %ld to server done!\r\n", request, retval);

        osDelay(DELAY_TICKS_500);


    do_cleanup:
        printf("do_cleanup...\r\n");
        close(sockfd);
    }
}

CLIENT_TEST_DEMO(TcpClientTest);