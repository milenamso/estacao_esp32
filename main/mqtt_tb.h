#pragma once
#include <stdbool.h>
#include "esp_err.h"

/* Cliente MQTT para o ThingsBoard: o access token do dispositivo e o usuario. */
void mqtt_tb_iniciar(const char *uri, const char *token);
bool mqtt_tb_conectado(void);
esp_err_t mqtt_tb_publicar_telemetria(const char *json);
