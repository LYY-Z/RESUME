#ifndef BH1750_H
#define BH1750_H

#include "hi_types.h"
#include <hi_io.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "cmsis_os2.h"
#include "ohos_init.h"
#include "iot_gpio.h"
#include <hi_i2s.h>
#include <hi_i2c.h>
#include "cmsis_os2.h"


/**
 * @brief Initialize BH1750 sensor
 */
void BH1750_Init(void);

/**
 * @brief Read light intensity from BH1750
 * @return Light intensity in Lux
 */
float BH1750_Read(void);

#endif // BH1750_H
