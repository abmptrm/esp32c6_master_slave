#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

// === PIN DEFINISI ===
#define EN_PIN   0
#define STEP_PIN 1
#define DIR_PIN  2

#define UART_PORT UART_NUM_1
#define TX_PIN   16
#define RX_PIN   17

#define I2C_SDA_PIN 4
#define I2C_SCL_PIN 3
#define INA226_ADDR 0x42

#define TMC2209_ADDRESS 0x00

static const char *TAG = "STEPPER_INA226";

// === Fungsi TMC2209 ===
void tmc_send(uart_port_t uart_num, uint8_t reg, uint32_t value) {
    uint8_t datagram[8];
    datagram[0] = TMC2209_ADDRESS;
    datagram[1] = reg | 0x80;
    datagram[2] = (value >> 24) & 0xFF;
    datagram[3] = (value >> 16) & 0xFF;
    datagram[4] = (value >> 8)  & 0xFF;
    datagram[5] = value & 0xFF;

    // CRC-8 (polinomial 0x07)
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

// === Fungsi INA226 ===

// esp_err_t ina226_write_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint16_t value) {
//     uint8_t data[3] = {reg, (value >> 8) & 0xFF, value & 0xFF};
//     return i2c_master_transmit(dev, data, 3, 100);
// }

esp_err_t ina226_read_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint16_t *value) {
    uint8_t data[2];
    esp_err_t ret = i2c_master_transmit_receive(dev, &reg, 1, data, 2, 100);
    if (ret == ESP_OK) {
        *value = (data[0] << 8) | data[1];
    }
    return ret;
}

void read_ina226(i2c_master_dev_handle_t dev) {
    uint16_t val;
    float voltage_V = 0.0f, 
    current_mA = 0.0f, 
    power_mW = 0.0f;

    if (ina226_read_reg(dev, 0x02, &val) == ESP_OK) {
        voltage_V = (float)val * 1.25f / 1000.0f;
        // ESP_LOGI(TAG, "Bus Voltage: %.3f V", v);
    }

    if (ina226_read_reg(dev, 0x01, &val) == ESP_OK) {
        // Asumsi calibration = 4096 → 10 µA/LSB → 0.01 mA/LSB
        current_mA = (int16_t)val * 0.025f;
        // ESP_LOGI(TAG, "Current: %.3f mA", i);
        // int16_t shunt_raw = (int16_t)val;                  // signed!
        // float shunt_uV = shunt_raw * 2.5f;                 // µV
        // current_mA = shunt_uV / 1000.0f / 0.1f;            // / Rshunt (0.1 Ω) → mA
    }

    // if (ina226_read_reg(dev, 0x03, &val) == ESP_OK) {
    //     // power_mW = (int16_t)val * 25.0f;  // 200 µW/LSB → 0.2 mW
    //     // ESP_LOGI(TAG, "Power: %.3f mW", p);
    //     power_mW = (int16_t)val * 25.0f;
    // }

    power_mW = voltage_V * current_mA;

    ESP_LOGI(TAG, "V:%.3f|I:%.3f|P:%.3f", voltage_V, -(current_mA), -(power_mW));

}

// === Tugas Utama ===
void app_main(void)
{
    // --- Inisialisasi GPIO STEP/DIR/EN ---
    gpio_set_direction(EN_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(STEP_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(DIR_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(EN_PIN, 1); // disable

    // --- UART untuk TMC2209 ---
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

    // --- I2C untuk INA226 ---
    i2c_master_bus_config_t i2c_bus_cfg = {
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_0,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t i2c_bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_cfg, &i2c_bus));

    i2c_device_config_t ina_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = INA226_ADDR,
        .scl_speed_hz = 100000,
    };
    
    i2c_master_dev_handle_t ina_dev;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(i2c_bus, &ina_cfg, &ina_dev));

    // // --- Kalibrasi INA226 ---
    // ESP_LOGI(TAG, "Mengatur kalibrasi INA226...");
    // ESP_ERROR_CHECK(ina226_write_reg(ina_dev, 0x05, 4096)); // Cal = 4096

    // Set Calibration = 4096 → Current LSB = 1.25 mA
    uint8_t cal_cmd[3] = {0x05, 0x10, 0x00};
    i2c_master_transmit(ina_dev, cal_cmd, 3, 100);

    // --- Konfigurasi TMC2209 ---
    ESP_LOGI(TAG, "Mengonfigurasi TMC2209...");
    tmc_send(UART_PORT, 0x00, 0x00000000); // GCONF
    tmc_send(UART_PORT, 0x10, (5 << 16) | (15 << 8) | 6); // IHOLD_IRUN
    tmc_send(UART_PORT, 0x6C, (3 << 0) | (4 << 4) | (1 << 7) | (2 << 15)); // CHOPCONF
    tmc_send(UART_PORT, 0x70, (1 << 18) | (3 << 16) | (4 << 8) | 12); // PWMCONF
    ESP_LOGI(TAG, "TMC2209 siap.");

    ESP_LOGI(TAG, "INA226 siap di 0x%02X", INA226_ADDR);

    while (1) {
        // Gerak motor
        gpio_set_level(EN_PIN, 0);
        vTaskDelay(pdMS_TO_TICKS(10));

        ESP_LOGI(TAG, "Motor maju...");
        gpio_set_level(DIR_PIN, 1);
        for (int i = 0; i < 2000; i++) {
            gpio_set_level(STEP_PIN, 1);
            esp_rom_delay_us(2);
            gpio_set_level(STEP_PIN, 0);
            esp_rom_delay_us(500);

            // Baca arus setiap N langkah (misal: setiap 100 langkah)
            if (i % 10 == 0) {
                read_ina226(ina_dev);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(500));

        ESP_LOGI(TAG, "Motor mundur...");
        gpio_set_level(DIR_PIN, 0);
        for (int i = 0; i < 2000; i++) {
            gpio_set_level(STEP_PIN, 1);
            esp_rom_delay_us(2);
            gpio_set_level(STEP_PIN, 0);
            esp_rom_delay_us(500);

            // Baca arus setiap N langkah (misal: setiap 100 langkah)
            if (i % 10 == 0) {
                read_ina226(ina_dev);
            }
        }

        gpio_set_level(EN_PIN, 1);
        ESP_LOGI(TAG, "Motor selesai.");

        vTaskDelay(pdMS_TO_TICKS(2000)); // Tunggu 2 detik sebelum siklus berikutnya
    }
}