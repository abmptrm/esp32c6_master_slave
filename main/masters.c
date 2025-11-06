// master.c
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

#define I2C_SLAVE_ADDR 0x08
#define SDA_PIN 6
#define SCL_PIN 7

static const char *TAG = "I2C_MASTER";

void app_main(void)
{
    // --- Inisialisasi I2C Master ---
    i2c_master_bus_config_t bus_cfg = {
        .sda_io_num = SDA_PIN,
        .scl_io_num = SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = 0,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus_handle;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus_handle));

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = I2C_SLAVE_ADDR,
        .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t dev_handle;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_cfg, &dev_handle));

    // --- Verifikasi slave terdeteksi ---
    esp_err_t probe_err = i2c_master_probe(bus_handle, I2C_SLAVE_ADDR, 100);
    if (probe_err != ESP_OK) {
        ESP_LOGE(TAG, "Slave TIDAK terdeteksi di 0x%02X!", I2C_SLAVE_ADDR);
        return;
    }
    ESP_LOGI(TAG, "Slave terdeteksi di 0x%02X", I2C_SLAVE_ADDR);

    char cmd[32];
    uint8_t response[32];

    while (1) {
        // === Kirim perintah "M5:CW" ===
        strcpy(cmd, "M5:CW");
        esp_err_t err = i2c_master_transmit(dev_handle, (uint8_t*)cmd, strlen(cmd), 1000);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Gagal kirim perintah CW: %s", esp_err_to_name(err));
        } else {
            ESP_LOGI(TAG, "Perintah CW terkirim");
        }
        
        vTaskDelay(pdMS_TO_TICKS(3000)); // Delay kecil sebelum baca

        // === Kirim perintah "M5:CCW" ===
        strcpy(cmd, "M5:CCW");
        err = i2c_master_transmit(dev_handle, (uint8_t*)cmd, strlen(cmd), 1000);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Gagal kirim perintah CW: %s", esp_err_to_name(err));
        } else {
            ESP_LOGI(TAG, "Perintah CCW terkirim");
        }
        

        // // === Baca respons ===
        // int len = i2c_master_receive(dev_handle, response, sizeof(response) - 1, 1000);
        // if (len > 0) {
        //     response[len] = '\0';
        //     ESP_LOGI(TAG, "Respons: %s", response);
        // } else {
        //     ESP_LOGW(TAG, "Tidak ada respons dari slave");
        // }

        vTaskDelay(pdMS_TO_TICKS(3000));

        // === Kirim perintah "M5:STOP" ===
        strcpy(cmd, "M5:STOP");
        err = i2c_master_transmit(dev_handle, (uint8_t*)cmd, strlen(cmd), 1000);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Gagal kirim perintah STOP: %s", esp_err_to_name(err));
        } else {
            ESP_LOGI(TAG, "Perintah STOP terkirim");
        }
        

        // len = i2c_master_receive(dev_handle, response, sizeof(response) - 1, 1000);
        // if (len > 0) {
        //     response[len] = '\0';
        //     ESP_LOGI(TAG, "Respons: %s", response);
        // } else {
        //     ESP_LOGW(TAG, "Tidak ada respons dari slave");
        // }

        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}