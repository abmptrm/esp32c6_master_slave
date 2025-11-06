// slave.c
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/i2c_slave.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

// --- Pin Stepper ---
#define EN_PIN   0
#define STEP_PIN 1
#define DIR_PIN  2

// --- UART TMC2209 ---
#define UART_PORT UART_NUM_1
#define TX_PIN    16
#define RX_PIN    17

// --- I2C Slave ---
#define I2C_SLAVE_ADDR 0x08
#define SDA_PIN        6
#define SCL_PIN        7

#define TMC2209_ADDRESS 0x00

static const char *TAG = "I2C_SLAVE";

static volatile bool run_motor = false;
static volatile char motor_dir = 'C';
static volatile bool send_response = false;
static char response_buffer[32];
static char current_status[32] = "M5:IDLE"; // Respons default

// === Fungsi TMC2209 ===
void tmc_send(uart_port_t uart_num, uint8_t reg, uint32_t value) {
    uint8_t datagram[8];
    datagram[0] = TMC2209_ADDRESS;
    datagram[1] = reg | 0x80;
    datagram[2] = (value >> 24) & 0xFF;
    datagram[3] = (value >> 16) & 0xFF;
    datagram[4] = (value >> 8) & 0xFF;
    datagram[5] = value & 0xFF;

    uint8_t crc = 0;
    for (int i = 0; i < 6; i++) {
        crc ^= datagram[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0x07;
            else crc <<= 1;
        }
    }
    datagram[6] = crc;
    uart_write_bytes(uart_num, datagram, 7);
    vTaskDelay(pdMS_TO_TICKS(1));
}

// === Task Motor ===
void motor_task(void *arg) {
    while (1) {
        if (run_motor) {
            gpio_set_level(EN_PIN, 0);
            gpio_set_level(DIR_PIN, (motor_dir == 'C') ? 1 : 0);
            for (int i = 0; i < 2000; i++) {
                gpio_set_level(STEP_PIN, 1);
                esp_rom_delay_us(2);
                gpio_set_level(STEP_PIN, 0);
                esp_rom_delay_us(500);
            }
        } else {
            gpio_set_level(EN_PIN, 1);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// Callback saat master MENULIS (menerima perintah)
static bool slave_receive_cb(i2c_slave_dev_handle_t chan, const i2c_slave_rx_done_event_data_t *edata, void *user_data)
{
    uint8_t *rx = edata->buffer;
    int len = 0;
    for (; len < 32; len++) {
        if (rx[len] == '\0' || rx[len] == '\n') break;
    }
    if (len == 0) return false;

    char cmd[32] = {0};
    memcpy(cmd, rx, len);

    if (strncmp(cmd, "M5:CW", 5) == 0) {
        // Aktifkan motor (di task terpisah)
        run_motor = true;
        motor_dir = 'C';
        strcpy(current_status, "M5:CW:ON");
    } else if (strncmp(cmd, "M5:CCW", 6) == 0) {
        run_motor = true;
        motor_dir = 'A';
        strcpy(current_status, "M5:CCW:ON");
    } else if (strcmp(cmd, "M5:STOP") == 0) {
        run_motor = false;
        strcpy(current_status, (motor_dir == 'C') ? "M5:CW:OFF" : "M5:CCW:OFF");
    }
    return false;
}

// Callback saat master MEMBACA (kirim respons)
static bool slave_request_cb(i2c_slave_dev_handle_t chan, const i2c_slave_request_event_data_t *edata, void *user_data)
{
    uint32_t written;
    i2c_slave_write(chan, (uint8_t*)current_status, strlen(current_status), &written, 100);
    return false;
}

void app_main(void)
{
    // --- GPIO Stepper ---
    gpio_set_direction(EN_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(STEP_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(DIR_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(EN_PIN, 1);

    // --- UART TMC2209 ---
    uart_config_t uart_cfg = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };
    uart_param_config(UART_PORT, &uart_cfg);
    uart_set_pin(UART_PORT, TX_PIN, RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_driver_install(UART_PORT, 256, 0, 0, NULL, 0);

    tmc_send(UART_PORT, 0x00, 0x00000000);
    tmc_send(UART_PORT, 0x10, (5 << 16) | (15 << 8) | 6);
    tmc_send(UART_PORT, 0x6C, (3 << 0) | (4 << 4) | (1 << 7) | (2 << 15));
    tmc_send(UART_PORT, 0x70, (1 << 18) | (3 << 16) | (4 << 8) | 12);

    // --- I2C Slave ---
    i2c_slave_config_t config = {
        .sda_io_num = SDA_PIN,
        .scl_io_num = SCL_PIN,
        .slave_addr = I2C_SLAVE_ADDR,
        .addr_bit_len = I2C_ADDR_BIT_LEN_7,
        .send_buf_depth = 64,
        .receive_buf_depth = 64,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = 0,
    };

    i2c_slave_dev_handle_t slave_handle;
    ESP_ERROR_CHECK(i2c_new_slave_device(&config, &slave_handle));

    i2c_slave_event_callbacks_t cbs = {
        .on_receive = slave_receive_cb,
        .on_request = slave_request_cb,
    };
    ESP_ERROR_CHECK(i2c_slave_register_event_callbacks(slave_handle, &cbs, NULL));

    xTaskCreate(motor_task, "motor_task", 2048, NULL, 5, NULL);

    ESP_LOGI(TAG, "Slave siap di alamat 0x%02X", I2C_SLAVE_ADDR);

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}