#pragma once
#include "driver/gpio.h"
#include "esp_err.h"

/* Sensor de pressao e temperatura BMP280 via I2C. */
/* Procura o sensor em 0x76 e depois em 0x77. */
esp_err_t bmp280_init(gpio_num_t sda, gpio_num_t scl);
esp_err_t bmp280_ler(float *temperatura_c, float *pressao_hpa);
