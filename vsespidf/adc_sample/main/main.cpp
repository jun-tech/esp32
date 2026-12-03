#include <cstdio>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/adc.h"

static const char *TAG = "ADC Example";

static const float max_voltage = 3.3; // 测量最大电压（adc只能测3.3v以下，不然电流会倒灌损坏芯片）

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "Starting ADC Example");
    // 初始化ADC
    adc1_config_width(ADC_WIDTH_BIT_12);                        // 12位宽度相当于2^12 = 4096个不同的值
    adc1_config_channel_atten(ADC1_CHANNEL_4, ADC_ATTEN_DB_11); // 配置通道4（GPIO4 ESP32C3）的衰减，电压范围为0-3.3V
    while (1)
    {
        // 测试读取方法，使用3脚电位器中间脚接adc引脚，旋转左-右，读取值会变化0-4095（4096个不同的值）
        int adc_reading = adc1_get_raw(ADC1_CHANNEL_4); // 读取ADC值
        ESP_LOGI(TAG, "ADC Reading: %d", adc_reading);

        // 数值转换为电压，计算公式为：电压 = (adc_reading / 4095.0) * 3.3V
        float voltage = (adc_reading / 4095.0) * max_voltage;
        ESP_LOGI(TAG, "Voltage: %.2f V", voltage);

        // 后续业务，比如测试18650锂电池3.7v，由于电池的电量范围在3.0V-4.2V（充满电）之间，不符合adc的0-3.3V范围，
        // 因此，需要使用分压电路将电池电压降到0-3.3V范围内，才能正确读取电池电量百分比。
        // 推荐分压设计： VB+ ---- R1 (20kΩ) ----+---- R2 (10kΩ) ---- GND |----- C1 (100nF) ---| IO2 (ADC 输入引脚) R1 和 R2：将电池电压缩小到三分之一。 C1：去耦电容，用于滤除高频干扰，确保 ADC 读取稳定。
        // 需要将电压值转换为电量百分比，计算公式为：电量百分比 = (电压 - 3.0) / (4.2 - 3.0) * 100%
        // 下面电池电压值是经过分压电路后的值，缩小30%，实际电池电压 = 电压 * 3
        float battery_voltage = voltage * 3; // 还原实际电池电压
        float battery_percentage = (battery_voltage - 3.0) / (4.2 - 3.0) * 100.0;
        if (battery_percentage < 0)
        {
            battery_percentage = 0;
        }
        else if (battery_percentage > 100)
        {
            battery_percentage = 100;
        }
        ESP_LOGI(TAG, "Battery Voltage: %.2f V, Battery Percentage: %.2f%%", battery_voltage, battery_percentage);

        vTaskDelay(pdMS_TO_TICKS(1000)); // 延时1秒
    }
}
