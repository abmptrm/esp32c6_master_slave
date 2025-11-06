#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

// Pin definisi
#define EN_PIN   0
#define STEP_PIN 1
#define DIR_PIN  2

#define UART_PORT UART_NUM_1
#define TX_PIN   16
#define RX_PIN   17

#define TMC2209_ADDRESS 0x00  // 0b00 << 1 = 0x00 (7-bit addressing)

static const char *TAG = "TMC2209";

// Fungsi bantu: kirim perintah UART ke TMC2209
void tmc_send(uart_port_t uart_num, uint8_t reg, uint32_t value) {
    uint8_t datagram[8];
    datagram[0] = TMC2209_ADDRESS;        // slave address
    datagram[1] = reg | 0x80;             // write command (MSB = 1)
    datagram[2] = (value >> 24) & 0xFF;
    datagram[3] = (value >> 16) & 0xFF;
    datagram[4] = (value >> 8)  & 0xFF;
    datagram[5] = value & 0xFF;

    // Hitung CRC (sederhana, CRC-8, polinomial 0x07)
    uint8_t crc = 0;
    for (int i = 0; i < 6; i++) {
        crc ^= datagram[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x80) {
                crc = (crc << 1) ^ 0x07;
            } else {
                crc <<= 1;
            }
        }
    }
    datagram[6] = crc;

    uart_write_bytes(uart_num, datagram, 7);
    vTaskDelay(pdMS_TO_TICKS(1));
}

void app_main(void)
{
    // --- Inisialisasi GPIO STEP/DIR/EN ---
    gpio_reset_pin(EN_PIN);
    gpio_reset_pin(STEP_PIN);
    gpio_reset_pin(DIR_PIN);
    gpio_set_direction(EN_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(STEP_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(DIR_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(EN_PIN, 1); // disable dulu

    // --- Inisialisasi UART1 untuk TMC2209 ---
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };
    uart_param_config(UART_PORT, &uart_config);
    uart_set_pin(UART_PORT, TX_PIN, RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_driver_install(UART_PORT, 256, 0, 0, NULL, 0);

    // --- Konfigurasi TMC2209 ---
    ESP_LOGI(TAG, "Mengonfigurasi TMC2209...");

    // GCONF: 0x00 → spreadCycle = 0 (stealthChop aktif)
    tmc_send(UART_PORT, 0x00, 0x00000000);

    // IHOLD_IRUN: 0x10 → IHOLD=8, IRUN=21, IHOLDDELAY=6
    tmc_send(UART_PORT, 0x10, (8 << 16) | (21 << 8) | 6);

    // TPOWERDOWN: 0x11 → 20 (standby setelah 20ms idle)
    tmc_send(UART_PORT, 0x11, 20);

    // CHOPCONF: 0x6C → toff=3, hstrt=4, hend=1, tbl=2
    tmc_send(UART_PORT, 0x6C, (3 << 0) | (4 << 4) | (1 << 7) | (2 << 15));

    // PWMCONF: 0x70 → autoscale, freq=3, reg=4, lim=12
    tmc_send(UART_PORT, 0x70, (1 << 18) | (3 << 16) | (4 << 8) | 12);

    ESP_LOGI(TAG, "Konfigurasi selesai.");

    while (1) {
        // Enable driver
        gpio_set_level(EN_PIN, 0); // aktif-low
        vTaskDelay(pdMS_TO_TICKS(10));

        // --- Gerak dasar: 2000 langkah maju, lalu mundur ---
        ESP_LOGI(TAG, "Mulai gerakan...");
        gpio_set_level(DIR_PIN, 1); // maju

        for (int i = 0; i < 2000; i++) {
            gpio_set_level(STEP_PIN, 1);
            esp_rom_delay_us(2);     // pulse width > 1 µs
            gpio_set_level(STEP_PIN, 0);
            esp_rom_delay_us(500);   // delay antar step → kecepatan ~2000 steps/s
        }

        vTaskDelay(pdMS_TO_TICKS(500));

        gpio_set_level(DIR_PIN, 0); // mundur
        for (int i = 0; i < 2000; i++) {
            gpio_set_level(STEP_PIN, 1);
            esp_rom_delay_us(2);   // pulse width > 1 µs (biasanya 1–10 µs cukup)
            gpio_set_level(STEP_PIN, 0);
            esp_rom_delay_us(500); // delay antar step → ~2000 steps/s
        }   

        gpio_set_level(EN_PIN, 1); // disable
        ESP_LOGI(TAG, "Selesai.");

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}