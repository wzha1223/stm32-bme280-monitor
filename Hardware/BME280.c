#include "BME280.h"
#include "Delay.h"

#define BME_ADDRESS 0x77
#define SCL_PIN GPIO_Pin_8
#define SDA_PIN GPIO_Pin_9

typedef struct
{
    uint16_t t1, p1;
    int16_t t2, t3, p2, p3, p4, p5, p6, p7, p8, p9;
    uint8_t h1, h3;
    int16_t h2, h4, h5;
    int8_t h6;
} BME_Calibration;

static BME_Calibration calibration;
static uint8_t initialized;

/* Open-drain outputs release the line when written with 1. */
static void SDA_Write(uint8_t value)
{
    GPIO_WriteBit(GPIOB, SDA_PIN, value ? Bit_SET : Bit_RESET);
    Delay_us(5);
}

static void SCL_Low(void)
{
    GPIO_ResetBits(GPIOB, SCL_PIN);
    Delay_us(5);
}

static BME_Status SCL_High(void)
{
    uint16_t count;
    GPIO_SetBits(GPIOB, SCL_PIN);
    for (count = 0; count < 200; count++)
    {
        if (GPIO_ReadInputDataBit(GPIOB, SCL_PIN) == Bit_SET)
        {
            Delay_us(5);
            return BME_OK;
        }
        Delay_us(5);
    }
    return BME_SCL_LOW;
}

static void Bus_Init(void)
{
    GPIO_InitTypeDef gpio;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    GPIO_SetBits(GPIOB, SCL_PIN | SDA_PIN);
    gpio.GPIO_Pin = SCL_PIN | SDA_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_OD;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &gpio);
    Delay_ms(5);
}

static BME_Status Bus_Start(void)
{
    BME_Status result;
    SDA_Write(1);
    result = SCL_High();
    if (result != BME_OK) return result;
    if (GPIO_ReadInputDataBit(GPIOB, SDA_PIN) == Bit_RESET)
        return BME_SDA_LOW;
    SDA_Write(0);
    SCL_Low();
    return BME_OK;
}

static BME_Status Bus_Stop(void)
{
    BME_Status result;
    SCL_Low();
    SDA_Write(0);
    result = SCL_High();
    SDA_Write(1);
    if (result != BME_OK) return result;
    if (GPIO_ReadInputDataBit(GPIOB, SDA_PIN) == Bit_RESET)
        return BME_SDA_LOW;
    return BME_OK;
}

static BME_Status Bus_Write(uint8_t value)
{
    uint8_t bit, nack;
    BME_Status result;
    for (bit = 0; bit < 8; bit++)
    {
        SDA_Write((value & 0x80) != 0);
        result = SCL_High();
        if (result != BME_OK) return result;
        SCL_Low();
        value <<= 1;
    }
    SDA_Write(1);
    result = SCL_High();
    if (result != BME_OK) return result;
    nack = GPIO_ReadInputDataBit(GPIOB, SDA_PIN);
    SCL_Low();
    return nack ? BME_NO_ACK : BME_OK;
}

static BME_Status Bus_Read(uint8_t *value, uint8_t last)
{
    uint8_t bit;
    BME_Status result;
    *value = 0;
    SDA_Write(1);
    for (bit = 0; bit < 8; bit++)
    {
        result = SCL_High();
        if (result != BME_OK) return result;
        *value = (uint8_t)((*value << 1) |
                         GPIO_ReadInputDataBit(GPIOB, SDA_PIN));
        SCL_Low();
    }
    /* ACK all bytes except the final byte, which gets a NACK. */
    SDA_Write(last ? 1 : 0);
    result = SCL_High();
    SCL_Low();
    SDA_Write(1);
    return result;
}

static BME_Status ReadRegisters(uint8_t reg, uint8_t *data, uint8_t length)
{
    uint8_t i;
    BME_Status result, stop_result;
    result = Bus_Start();
    if (result == BME_OK) result = Bus_Write(BME_ADDRESS << 1);
    if (result == BME_OK) result = Bus_Write(reg);
    if (result == BME_OK) result = Bus_Start();
    if (result == BME_OK) result = Bus_Write((BME_ADDRESS << 1) | 1);
    for (i = 0; i < length && result == BME_OK; i++)
        result = Bus_Read(&data[i], (uint8_t)(i == length - 1));
    stop_result = Bus_Stop();
    return result == BME_OK ? stop_result : result;
}

static BME_Status WriteRegister(uint8_t reg, uint8_t value)
{
    BME_Status result, stop_result;
    result = Bus_Start();
    if (result == BME_OK) result = Bus_Write(BME_ADDRESS << 1);
    if (result == BME_OK) result = Bus_Write(reg);
    if (result == BME_OK) result = Bus_Write(value);
    stop_result = Bus_Stop();
    return result == BME_OK ? stop_result : result;
}

static BME_Status WaitStatusClear(uint8_t mask)
{
    uint16_t count;
    uint8_t status;
    BME_Status result;
    for (count = 0; count < 100; count++)
    {
        result = ReadRegisters(0xF3, &status, 1);
        if (result != BME_OK) return result;
        if ((status & mask) == 0) return BME_OK;
        Delay_ms(1);
    }
    return BME_TIMEOUT;
}

static uint16_t Unsigned16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static int16_t Signed16(const uint8_t *bytes)
{
    int32_t value = Unsigned16(bytes);
    if (value & 0x8000) value -= 65536;
    return (int16_t)value;
}

static int16_t Signed12(uint16_t value)
{
    return (int16_t)((value & 0x800) ? (int32_t)value - 4096 : value);
}

static void DecodeCalibration(const uint8_t *a, const uint8_t *h)
{
    calibration.t1 = Unsigned16(&a[0]);
    calibration.t2 = Signed16(&a[2]);
    calibration.t3 = Signed16(&a[4]);
    calibration.p1 = Unsigned16(&a[6]);
    calibration.p2 = Signed16(&a[8]);
    calibration.p3 = Signed16(&a[10]);
    calibration.p4 = Signed16(&a[12]);
    calibration.p5 = Signed16(&a[14]);
    calibration.p6 = Signed16(&a[16]);
    calibration.p7 = Signed16(&a[18]);
    calibration.p8 = Signed16(&a[20]);
    calibration.p9 = Signed16(&a[22]);
    calibration.h1 = a[25];
    calibration.h2 = Signed16(&h[0]);
    calibration.h3 = h[2];
    calibration.h4 = Signed12((uint16_t)((h[3] << 4) | (h[4] & 0x0F)));
    calibration.h5 = Signed12((uint16_t)((h[5] << 4) | (h[4] >> 4)));
    calibration.h6 = (int8_t)((h[6] & 0x80) ? (int16_t)h[6] - 256 : h[6]);
}

/* Bosch floating-point compensation. Temperature must be calculated first. */
static BME_Status Compensate(uint32_t adc_t, uint32_t adc_p,
                             uint16_t adc_h, BME_Data *data)
{
    double v1, v2, fine, temperature, pressure, humidity;
    if (adc_t == 0x80000 || adc_p == 0x80000 || adc_h == 0x8000)
        return BME_BAD_DATA;
    v1 = ((double)adc_t / 16384.0 - calibration.t1 / 1024.0) * calibration.t2;
    v2 = (double)adc_t / 131072.0 - calibration.t1 / 8192.0;
    v2 = v2 * v2 * calibration.t3;
    fine = v1 + v2;
    temperature = fine / 5120.0;

    v1 = fine / 2.0 - 64000.0;
    v2 = v1 * v1 * calibration.p6 / 32768.0;
    v2 += v1 * calibration.p5 * 2.0;
    v2 = v2 / 4.0 + calibration.p4 * 65536.0;
    v1 = (calibration.p3 * v1 * v1 / 524288.0 + calibration.p2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * calibration.p1;
    if (v1 == 0.0) return BME_BAD_CALIBRATION;
    pressure = (1048576.0 - adc_p - v2 / 4096.0) * 6250.0 / v1;
    v1 = calibration.p9 * pressure * pressure / 2147483648.0;
    v2 = pressure * calibration.p8 / 32768.0;
    pressure += (v1 + v2 + calibration.p7) / 16.0;

    humidity = fine - 76800.0;
    humidity = (adc_h - (calibration.h4 * 64.0 +
                calibration.h5 / 16384.0 * humidity)) *
               (calibration.h2 / 65536.0 *
                (1.0 + calibration.h6 / 67108864.0 * humidity *
                 (1.0 + calibration.h3 / 67108864.0 * humidity)));
    humidity *= 1.0 - calibration.h1 * humidity / 524288.0;
    if (humidity > 100.0) humidity = 100.0;
    if (humidity < 0.0) humidity = 0.0;
    if (!(temperature >= -100.0 && temperature <= 150.0 &&
          pressure > 0.0 && pressure <= 200000.0))
        return BME_BAD_DATA;
    data->temperature_c100 = (int32_t)(temperature * 100.0 +
                                     (temperature < 0.0 ? -0.5 : 0.5));
    data->humidity_rh100 = (uint32_t)(humidity * 100.0 + 0.5);
    data->pressure_pa = (uint32_t)(pressure + 0.5);
    return BME_OK;
}

BME_Status BME280_Init(void)
{
    uint8_t id, a[26], h[7];
    BME_Status result;
    initialized = 0;
    Bus_Init();
    Delay_ms(5);
    result = ReadRegisters(0xD0, &id, 1);
    if (result != BME_OK) return result;
    if (id != 0x60) return BME_WRONG_ID;
    result = WriteRegister(0xE0, 0xB6); /* Soft reset. */
    if (result != BME_OK) return result;
    Delay_ms(5);
    result = WaitStatusClear(0x01); /* Wait for NVM calibration copy. */
    if (result != BME_OK) return result;
    result = ReadRegisters(0x88, a, 26);
    if (result != BME_OK) return result;
    result = ReadRegisters(0xE1, h, 7);
    if (result != BME_OK) return result;
    DecodeCalibration(a, h);
    if (calibration.t1 == 0 || calibration.t1 == 0xFFFF ||
        calibration.p1 == 0 || calibration.p1 == 0xFFFF || calibration.h2 == 0)
        return BME_BAD_CALIBRATION;
    result = WriteRegister(0xF5, 0x00); /* Filter off, SPI 3-wire off. */
    if (result != BME_OK) return result;
    result = WriteRegister(0xF2, 0x01); /* Humidity oversampling x1. */
    if (result != BME_OK) return result;
    result = WriteRegister(0xF4, 0x24); /* T/P x1, sleep. Latch ctrl_hum. */
    if (result == BME_OK) initialized = 1;
    return result;
}

BME_Status BME280_Read(BME_Data *data)
{
    uint8_t raw[8];
    uint32_t adc_p, adc_t;
    uint16_t adc_h;
    BME_Status result;
    if (!initialized) return BME_BAD_CALIBRATION;
    result = WriteRegister(0xF4, 0x25); /* T/P x1, forced measurement. */
    if (result != BME_OK) return result;
    Delay_ms(15); /* x1 T/P/H maximum is approximately 9.3 ms. */
    result = WaitStatusClear(0x08);
    if (result != BME_OK) return result;
    result = ReadRegisters(0xF7, raw, 8);
    if (result != BME_OK) return result;
    adc_p = ((uint32_t)raw[0] << 12) | ((uint32_t)raw[1] << 4) | (raw[2] >> 4);
    adc_t = ((uint32_t)raw[3] << 12) | ((uint32_t)raw[4] << 4) | (raw[5] >> 4);
    adc_h = (uint16_t)(((uint16_t)raw[6] << 8) | raw[7]);
    return Compensate(adc_t, adc_p, adc_h, data);
}
