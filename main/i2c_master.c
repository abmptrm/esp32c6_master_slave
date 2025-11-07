#include <stdio.h>
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define I2C_SLAVE_ADDR 0x08
#define SDA_PIN 6
#define SCL_PIN 7

static const char *TAG = "I2C_MASTER";

void app_main(void) {
    i2c_master_bus_config_t bus_config = {
        .sda_io_num = SDA_PIN,
        .scl_io_num = SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = 0,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    i2c_master_bus_handle_t bus_handle;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = I2C_SLAVE_ADDR,
        .scl_speed_hz = 100000,
    };

    i2c_master_dev_handle_t dev_handle;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config, &dev_handle));

    uint8_t rx_data[20] = {0};

    while (1) {
        esp_err_t ret = i2c_master_receive(dev_handle, rx_data, 13, 1000);
        if (ret == ESP_OK) {
            rx_data[13] = '\0';
            ESP_LOGI(TAG, "Dari Slave: %s", rx_data);
        } else {
            ESP_LOGE(TAG, "Gagal baca dari slave: %s", esp_err_to_name(ret));
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}