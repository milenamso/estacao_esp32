#pragma once
#include "driver/gpio.h"
#include "esp_err.h"

/* Sensor de temperatura e umidade DHT22 (protocolo de 1 fio proprio). */
esp_err_t dht22_init(gpio_num_t pino);

/* Faz uma leitura. Respeite no minimo 2 s entre leituras. */
esp_err_t dht22_ler(float *temperatura_c, float *umidade_pct);
