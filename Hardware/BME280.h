#ifndef BME280_H
#define BME280_H
#include "stm32f10x.h"

typedef enum
{
    BME_OK = 0, BME_NO_ACK, BME_SCL_LOW, BME_SDA_LOW,
    BME_WRONG_ID, BME_TIMEOUT, BME_BAD_CALIBRATION, BME_BAD_DATA
} BME_Status;

typedef struct
{
    int32_t temperature_c100; /* 2534 means 25.34 degrees C. */
    uint32_t humidity_rh100;  /* 5067 means 50.67 percent RH. */
    uint32_t pressure_pa;     /* 100653 Pa means 1006.53 hPa. */
} BME_Data;

/* PB8=SCL, PB9=SDA, 7-bit address=0x77. */
BME_Status BME280_Init(void);
BME_Status BME280_Read(BME_Data *data);
#endif
