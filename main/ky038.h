#pragma once
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"

/* Sensor de som KY-038, saida analogica A0. */
esp_err_t ky038_init(adc_channel_t canal);

/* Amostra o microfone por 'janela_ms' e devolve a amplitude pico a pico (0 a 4095). */
int ky038_amplitude(int janela_ms);
