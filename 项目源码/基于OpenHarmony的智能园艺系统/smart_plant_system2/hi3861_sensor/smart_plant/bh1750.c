#include "bh1750.h"
#include <unistd.h>

#define BH1750_I2C_IDX HI_I2C_IDX_0 // Changed to I2C0 to match oc_demo/AHT20
#define BH1750_ADDR 0x23

#define WRITE_BIT           0x00
#define READ_BIT            0x01

#define BH1750_PWR_ON       0x01
#define BH1750_RST          0x07
#define BH1750_CON_H        0x10

static int I2C_WriteData(uint8_t slaveAddr, uint8_t *pData, uint16_t dataLen)
{
    int ret;
    hi_i2c_data i2c_data = {0};
    i2c_data.send_buf = pData;
    i2c_data.send_len = dataLen;
    
    ret = hi_i2c_write(BH1750_I2C_IDX, (slaveAddr << 1) | WRITE_BIT, &i2c_data);
    if(ret != 0) {
        printf("[BH1750] Write failed: 0x%x\n", ret);
        return -1;
    }
    return 0;
}

static int I2C_ReadData(uint8_t slaveAddr, uint8_t *pData, uint16_t dataLen)
{
    int ret;
    hi_i2c_data i2c_data = {0};
    i2c_data.receive_buf = pData;
    i2c_data.receive_len = dataLen;
    
    ret = hi_i2c_read(BH1750_I2C_IDX, (slaveAddr << 1) | READ_BIT, &i2c_data);
    if(ret != 0) {
        printf("[BH1750] Read failed: 0x%x\n", ret);
        return -1;
    }
    return 0;
}

void BH1750_Init(void)
{
    // I2C0 is initialized in smart_plant_client.c (GPIO 13/14)
    // We just use it here.
    
    uint8_t data;
    
    // Power On
    data = BH1750_PWR_ON;
    I2C_WriteData(BH1750_ADDR, &data, 1);
    
    // Reset
    data = BH1750_RST;
    I2C_WriteData(BH1750_ADDR, &data, 1);
    
    // Continuous High Res Mode
    data = BH1750_CON_H;
    I2C_WriteData(BH1750_ADDR, &data, 1);
    
    // Wait for measurement
    usleep(180000); // 180ms
    
    printf("[BH1750] Init complete (GPIO 3/4)\n");
}

float BH1750_Read(void)
{
    uint8_t recv_data[2] = {0};
    
    if (I2C_ReadData(BH1750_ADDR, recv_data, 2) != 0) {
        return -1.0f;
    }
    
    float lux = ((recv_data[0] << 8) | recv_data[1]) / 1.2f;
    return lux;
}
