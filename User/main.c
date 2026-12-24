#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "BME280.h"

/* Print two decimal places without printf floating-point support. */
static void ShowDecimal(uint8_t line, uint8_t column,
                        uint32_t value100, uint8_t integer_digits)
{
    OLED_ShowNum(line, column, value100 / 100, integer_digits);
    OLED_ShowChar(line, column + integer_digits, '.');
    OLED_ShowNum(line, column + integer_digits + 1, value100 % 100, 2);
}

static void ShowReadings(const BME_Data *data)
{
    uint32_t magnitude;
    OLED_ShowString(1, 1, "BME280 0x77  OK ");
    OLED_ShowString(2, 1, "T:              ");
    OLED_ShowChar(2, 4, data->temperature_c100 < 0 ? '-' : '+');
    magnitude = (uint32_t)(data->temperature_c100 < 0 ?
                          -data->temperature_c100 : data->temperature_c100);
    ShowDecimal(2, 5, magnitude, 3);
    OLED_ShowChar(2, 12, 'C');
    OLED_ShowString(3, 1, "H:              ");
    ShowDecimal(3, 4, data->humidity_rh100, 3);
    OLED_ShowChar(3, 11, '%');
    OLED_ShowString(4, 1, "P:              ");
    /* pressure_pa is also pressure in hPa multiplied by 100. */
    ShowDecimal(4, 4, data->pressure_pa, 4);
    OLED_ShowString(4, 12, "hPa");
}

static void ShowError(BME_Status status)
{
    OLED_ShowString(1, 1, "BME280 ERROR    ");
    OLED_ShowString(2, 1, "Code:           ");
    OLED_ShowNum(2, 7, (uint32_t)status, 1);
    OLED_ShowString(3, 1, "                ");
    if (status == BME_NO_ACK) OLED_ShowString(3, 1, "NO ACK");
    else if (status == BME_SCL_LOW) OLED_ShowString(3, 1, "SCL LOW");
    else if (status == BME_SDA_LOW) OLED_ShowString(3, 1, "SDA LOW");
    else if (status == BME_WRONG_ID) OLED_ShowString(3, 1, "WRONG CHIP ID");
    else if (status == BME_TIMEOUT) OLED_ShowString(3, 1, "TIMEOUT");
    else if (status == BME_BAD_CALIBRATION) OLED_ShowString(3, 1, "BAD CALIBRATION");
    else OLED_ShowString(3, 1, "BAD DATA");
    OLED_ShowString(4, 1, "Retry in 1 sec  ");
}

int main(void)
{
    BME_Status status;
    BME_Data data;
    uint8_t ready = 0;
    OLED_Init();
    OLED_ShowString(1, 1, "BME280 STARTING");
    while (1)
    {
        if (!ready)
        {
            status = BME280_Init();
            if (status != BME_OK)
            {
                ShowError(status);
                Delay_ms(1000);
                continue;
            }
            ready = 1;
        }
        status = BME280_Read(&data);
        if (status == BME_OK)
            ShowReadings(&data);
        else
        {
            ShowError(status);
            ready = 0;
        }
        Delay_ms(1000);
    }
}
