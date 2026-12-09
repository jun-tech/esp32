#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

// 定义引脚
#define MUX_SIG_PIN GPIO_NUM_4 // ADC 引脚
#define MUX_S0_PIN GPIO_NUM_7
#define MUX_S1_PIN GPIO_NUM_8
#define MUX_S2_PIN GPIO_NUM_9
#define MUX_S3_PIN GPIO_NUM_10

// c3 adc用io4
#define ADC_UNIT_1_CHANNEL_4 ADC_CHANNEL_4

static const char *TAG = "CD74HC4067";

// ADC 句柄
static adc_oneshot_unit_handle_t adc1_handle;
static adc_cali_handle_t adc1_cali_handle = NULL;

// 初始化 GPIO (S0-S3)
void mux_gpio_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << MUX_S0_PIN) | (1ULL << MUX_S1_PIN) |
                        (1ULL << MUX_S2_PIN) | (1ULL << MUX_S3_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE};
    gpio_config(&io_conf);
    ESP_LOGI(TAG, "GPIO 初始化完成");
}

// 初始化 ADC
void mux_adc_init(void)
{
    // 1. 创建 ADC 单元
    adc_oneshot_unit_init_cfg_t init_config1 = {
        .unit_id = ADC_UNIT_1, // GPIO4 属于 ADC1
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config1, &adc1_handle));

    // 2. 配置 ADC 通道
    adc_oneshot_chan_cfg_t config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12, // 衰减设置，建议 12dB 以测量 0-3.3V
    };
    // GPIO4 对应 ADC1_CHANNEL_4
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, ADC_UNIT_1_CHANNEL_4, &config));

    // 3. 初始化校准 (可选，用于获取真实电压值)
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT_1,
        .chan = ADC_UNIT_1_CHANNEL_4,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_config, &adc1_cali_handle) == ESP_OK)
    {
        ESP_LOGI(TAG, "ADC 校准初始化成功");
    }
    ESP_LOGI(TAG, "ADC 初始化完成");
}

// 选择通道 (0-15)
void mux_select_channel(uint8_t channel)
{
    if (channel > 15)
        return;

    // 定义一个二维数组，用来存储16个通道对应的选择引脚的状态
    // int muxChannel[16][4] = {
    //     {0, 0, 0, 0}, // 通道0
    //     {1, 0, 0, 0}, // 通道1
    //     {0, 1, 0, 0}, // 通道2
    //     {1, 1, 0, 0}, // 通道3
    //     {0, 0, 1, 0}, // 通道4
    //     {1, 0, 1, 0}, // 通道5
    //     {0, 1, 1, 0}, // 通道6
    //     {1, 1, 1, 0}, // 通道7
    //     {0, 0, 0, 1}, // 通道8
    //     {1, 0, 0, 1}, // 通道9
    //     {0, 1, 0, 1}, // 通道10
    //     {1, 1, 0, 1}, // 通道11
    //     {0, 0, 1, 1}, // 通道12
    //     {1, 0, 1, 1}, // 通道13
    //     {0, 1, 1, 1}, // 通道14
    //     {1, 1, 1, 1}  // 通道15
    // };

    // // 循环设置选择引脚的状态，根据通道编号和二维数组的值
    // for (int i = 0; i < 4; i++)
    // {
    //     gpio_set_level(MUX_S0_PIN, muxChannel[channel][i]);
    //     gpio_set_level(MUX_S1_PIN, muxChannel[channel][i]);
    //     gpio_set_level(MUX_S2_PIN, muxChannel[channel][i]);
    //     gpio_set_level(MUX_S3_PIN, muxChannel[channel][i]);
    // }

    // 根据二进制位设置 S0-S3
    // S0 是最低位 (LSB), S3 是最高位 (MSB)
    gpio_set_level(MUX_S0_PIN, (channel >> 0) & 0x01);
    gpio_set_level(MUX_S1_PIN, (channel >> 1) & 0x01);
    gpio_set_level(MUX_S2_PIN, (channel >> 2) & 0x01);
    gpio_set_level(MUX_S3_PIN, (channel >> 3) & 0x01);

    // 切换通道后需要短暂延时等待信号稳定
    // CD74HC4067 切换速度很快，但在高阻抗电路中可能需要微秒级延时
    esp_rom_delay_us(10);
}

// 读取指定通道的原始值
int mux_read_raw(uint8_t channel)
{
    mux_select_channel(channel);
    int raw_data = 0;
    adc_oneshot_read(adc1_handle, ADC_UNIT_1_CHANNEL_4, &raw_data);
    return raw_data;
}

// 读取指定通道的电压值 (mV)
int mux_read_voltage(uint8_t channel)
{
    int raw = mux_read_raw(channel);
    int voltage = 0;
    if (adc1_cali_handle != NULL)
    {
        adc_cali_raw_to_voltage(adc1_cali_handle, raw, &voltage);
    }
    return voltage;
}

void app_main(void)
{
    mux_gpio_init();
    mux_adc_init();

    ESP_LOGI(TAG, "开始扫描 16 个通道...");

    while (1)
    {
        for (int i = 0; i < 16; i++)
        {

            // 设置 GPIO4 为上拉输入，做按键时需上拉
            // gpio_set_pull_mode(GPIO_NUM_4, GPIO_PULLUP_ONLY);

            int raw_val = mux_read_raw(i);
            int volt_val = mux_read_voltage(i);

            ESP_LOGI(TAG, "通道 %2d: 原始值 = %4d, 电压 = %4d mV", i, raw_val, volt_val);
        }
        ESP_LOGI(TAG, "-----------------------------------");
        vTaskDelay(pdMS_TO_TICKS(1000)); // 每秒扫描一次
    }
}