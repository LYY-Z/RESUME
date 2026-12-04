/**
  ******************************************************************************
  * @file    bsp_nose.h
  * @brief   鼻子按键底层驱动
  ******************************************************************************
  */
#ifndef __BSP_NOSE_H
#define __BSP_NOSE_H

#include "main.h"
#include <stdbool.h>

void BSP_Nose_Init(void);
bool BSP_Nose_Read(void);

#endif
