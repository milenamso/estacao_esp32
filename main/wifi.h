#pragma once
#include <stdbool.h>

void wifi_iniciar(const char *ssid, const char *senha);
bool wifi_aguardar_conexao(int timeout_ms);
