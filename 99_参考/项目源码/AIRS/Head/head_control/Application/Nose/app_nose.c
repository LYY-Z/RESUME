/**
  ******************************************************************************
  * @file    app_nose.c
  * @brief   鼻子按键应用层实现 (消抖与上报)
  ******************************************************************************
  */
#include "app_nose.h"
#include "bsp_nose.h"
#include "app_comm.h"
#include "main.h"
#include <stdio.h>

static bool last_state = false;
static uint32_t last_debounce_time = 0;
static bool current_stable_state = false;

#define DEBOUNCE_DELAY 50 // 50ms 消抖

void App_Nose_Init(void) {
    BSP_Nose_Init();
    current_stable_state = BSP_Nose_Read();
    last_state = current_stable_state;
}

void App_Nose_Process(void) {
    bool reading = BSP_Nose_Read();
    
    if (reading != last_state) {
        last_debounce_time = HAL_GetTick();
    }
    
    if ((HAL_GetTick() - last_debounce_time) > DEBOUNCE_DELAY) {
        if (reading != current_stable_state) {
            current_stable_state = reading;
            
            // 状态改变，上报
            printf("[Nose] State: %s\r\n", current_stable_state ? "PRESSED" : "RELEASED");
            App_Comm_SendNoseState(current_stable_state);
        }
    }
    
    last_state = reading;
}
