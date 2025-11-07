#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_slave.h"
#include "esp_log.h"

#define I2C_SLAVE_ADDR 0x08
#define SDA_PIN 6
#define SCL_PIN 7

static const char *TAG = "I2C_SLAVE";

static bool slave_request_cb(i2c_slave_dev_handle_t chan, const i2c_slave_request_event_data_t *edata, void *user_data)
{
    // Data harus static atau global agar tetap valid
    static const uint8_t tx_buffer[] = "Halo Master!";
    uint32_t written = 0;
    size_t len = sizeof(tx_buffer) - 1;

    esp_err_t ret = i2c_slave_write(chan, tx_buffer, len, &written, 500);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Gagal kirim data: %s", esp_err_to_name(ret));
    }
    return false;
}

void app_main(void)
{
    i2c_slave_config_t config = {
        .sda_io_num = SDA_PIN,
        .scl_io_num = SCL_PIN,
        .slave_addr = I2C_SLAVE_ADDR,
        .addr_bit_len = I2C_ADDR_BIT_LEN_7,
        .send_buf_depth = 32,
        .receive_buf_depth = 32,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = 0,
    };

    i2c_slave_dev_handle_t slave_handle;
    ESP_ERROR_CHECK(i2c_new_slave_device(&config, &slave_handle));

    i2c_slave_event_callbacks_t cbs = {
        .on_request = slave_request_cb,
        .on_receive = NULL,
    };
    ESP_ERROR_CHECK(i2c_slave_register_event_callbacks(slave_handle, &cbs, NULL));

    ESP_LOGI(TAG, "I2C Slave siap di alamat 0x%02X", I2C_SLAVE_ADDR);

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}