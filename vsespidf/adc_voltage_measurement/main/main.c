#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/adc.h"
#include "esp_adc_cal.h"
#include "esp_log.h"

// 接线，esp32 adc最大量程2.5v以下，所以需要把锂电池分压到2.5v以下，否则会烧坏esp32
//   VBAT (3.0V ~ 4.2V)
//     │
//     ├── [ 1kΩ ] ──┬── [ 1kΩ ] ──┬──> 接 ESP32-C3 ADC 引脚 (如 GPIO0)
//     │             │             │
//     │             │           [ 1kΩ ]
//     │             │             │
//     │             │             │
//    GND           GND           GND
//   VBAT（并联多一路led，用于消耗电池）
//    │
//    │──  [ 1kΩ ] ──── [led 1.8v]-GND 消耗锂电池电路

#define DEFAULT_VREF 1100  // 默认参考电压（mV），无 eFuse 校准数据时使用
#define NO_OF_SAMPLES 16   // 软件滤波采样次数
#define DIVIDER_RATIO 3.0f // 硬件分压比例（例如三个 100kΩ 电阻 1/3 分压，比例为 3，目的是把电压降到2.5V以下进行测量）

static const char *TAG = "BATTERY_ADC";

// 定义 ADC 配置参数
// 注意：ESP32-C3 的 ADC1 通道对应 GPIO0~GPIO4，这里以 GPIO0 (ADC1_CHANNEL_0) 为例
static const adc1_channel_t channel = ADC1_CHANNEL_4;
static const adc_atten_t atten = ADC_ATTEN_DB_11; // 11dB 衰减，扩展量程至约 2.5V
static const adc_unit_t unit = ADC_UNIT_1;

void app_main(void)
{
    // 1. 配置 ADC1 宽度和通道衰减
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(channel, atten);

    // 2. 获取 ADC 校准特征（读取 eFuse 出厂校准数据）
    esp_adc_cal_characteristics_t *adc_chars = calloc(1, sizeof(esp_adc_cal_characteristics_t));
    esp_adc_cal_value_t val_type = esp_adc_cal_characterize(unit, atten, ADC_WIDTH_BIT_12, DEFAULT_VREF, adc_chars);

    // 打印校准类型，方便排查硬件问题
    if (val_type == ESP_ADC_CAL_VAL_EFUSE_TP)
    {
        ESP_LOGI(TAG, "Characterized using Two Point Value");
    }
    else if (val_type == ESP_ADC_CAL_VAL_EFUSE_VREF)
    {
        ESP_LOGI(TAG, "Characterized using eFuse Vref");
    }
    else
    {
        ESP_LOGW(TAG, "Characterized using Default Vref (No eFuse calibration data)");
    }

    // 3. 循环采样与处理
    while (1)
    {
        uint32_t adc_reading = 0;

        // 多次采样求和，进行软件均值滤波，消除射频和电源底噪
        for (int i = 0; i < NO_OF_SAMPLES; i++)
        {
            adc_reading += adc1_get_raw(channel);
            vTaskDelay(pdMS_TO_TICKS(1)); // 稍微延时，让 ADC 采样电容充分充放电
        }

        // 计算平均值
        adc_reading /= NO_OF_SAMPLES;

        // 将原始 ADC 值转换为校准后的电压值（单位：mV）
        uint32_t voltage_mv = esp_adc_cal_raw_to_voltage(adc_reading, adc_chars);

        // 还原硬件分压比例，计算实际电池电压
        float battery_voltage = (voltage_mv * DIVIDER_RATIO) / 1000.0f;

        // 剩余电量百分比，3-4.2伏为有效工作电压，当电池到3伏电压时，电量为0
        float battery_percentage = (battery_voltage - 3.0) / (4.2 - 3.0) * 100.0;

        ESP_LOGI(TAG, "Raw Avg: %lu, Calibrated: %lu mV, Battery: %.3f V, Battery Percentage: %.2f%%", adc_reading, voltage_mv, battery_voltage, battery_percentage);

        // 降低采样频率，节省功耗（例如每 2 秒测一次）
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}