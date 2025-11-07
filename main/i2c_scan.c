#include <stdio.h>
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define I2C_SCL_PIN 3
#define I2C_SDA_PIN 4
#define I2C_PORT    0
#define I2C_FREQ_HZ 100000  // 100 kHz

static const char *TAG = "I2C_SCANNER";

void i2c_scanner(void)
{
    i2c_master_bus_config_t bus_config = {
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_PORT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,  // opsional, tapi external pull-up tetap direkomendasikan
    };

    i2c_master_bus_handle_t bus_handle;
    esp_err_t ret = i2c_new_master_bus(&bus_config, &bus_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Gagal inisialisasi I2C bus: %s", esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(TAG, "Memindai perangkat I2C pada bus...");

    uint8_t found_count = 0;
    for (uint8_t addr = 1; addr < 127; addr++) {
        ret = i2c_master_probe(bus_handle, addr, 100);  // timeout 10 ms
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Perangkat ditemukan di alamat 0x%02X (%d)", addr, addr);
            found_count++;
        }
        // ESP_ERR_NOT_FOUND = tidak ada ACK → lewati
        // ESP_ERR_TIMEOUT = kendala timing → biasanya kabel/pull-up
        vTaskDelay(pdMS_TO_TICKS(1)); // delay 1 ms
    }

    if (found_count == 0) {
        ESP_LOGW(TAG, "Tidak ada perangkat I2C ditemukan.");
    } else {
        ESP_LOGI(TAG, "Ditemukan %u perangkat.", found_count);
    }

    // Opsional: hapus bus
    i2c_del_master_bus(bus_handle);
}

void app_main(void)
{
    i2c_scanner();
}