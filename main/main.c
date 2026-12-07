/*
 * Estacao ambiental com ESP32 - reproducao parcial da Estacao Netatmo
 * Trabalho 2 - Fundamentos de Sistemas Embarcados (FGA/UnB)
 *
 * Sensores: DHT22 (temperatura e umidade), BMP280 (pressao), KY-038 (ruido)
 * Atuadores: 3 LEDs (barra de luz: verde, amarelo, vermelho)
 * Envio: Wi-Fi + MQTT para o ThingsBoard (desligado no modo teste)
 */
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "dht22.h"
#include "bmp280.h"
#include "ky038.h"
#include "leds.h"
#include "wifi.h"
#include "mqtt_tb.h"

static const char *TAG = "estacao";

/* ---------- Pinos (iguais ao esquematico) ---------- */
#define PINO_DHT22        GPIO_NUM_27
#define PINO_I2C_SDA      GPIO_NUM_21
#define PINO_I2C_SCL      GPIO_NUM_22
#define KY038_CANAL       ADC_CHANNEL_6   /* GPIO34 = ADC1 canal 6 */
#define PINO_LED_VERDE    GPIO_NUM_18
#define PINO_LED_AMARELO  GPIO_NUM_19
#define PINO_LED_VERMELHO GPIO_NUM_23

/* ---------- Faixas de conforto (ajuste conforme o ambiente) ---------- */
#define TEMP_BOM_MIN   20.0f
#define TEMP_BOM_MAX   26.0f
#define TEMP_RUIM_MIN  18.0f
#define TEMP_RUIM_MAX  28.0f
#define UMID_BOM_MIN   40.0f
#define UMID_BOM_MAX   60.0f
#define UMID_RUIM_MIN  30.0f
#define UMID_RUIM_MAX  70.0f
#define RUIDO_ATENCAO  10   /* % da escala do KY-038 - calibre olhando o Monitor Serial */
#define RUIDO_RUIM     25

typedef struct {
    float temperatura;      /* DHT22 */
    float umidade;          /* DHT22 */
    bool dht_ok;
    float temperatura_bmp;  /* BMP280 */
    float pressao;          /* BMP280, hPa */
    bool bmp_ok;
    float ruido_media;      /* KY-038, % da escala (media movel) */
    int ruido_pico;         /* KY-038, maior valor desde o ultimo envio */
} leituras_t;

static leituras_t s_leituras;
static SemaphoreHandle_t s_mutex;
static bool s_bmp_presente = false;

/* ---------- Tarefa: DHT22 e BMP280 ---------- */
static void tarefa_ambiente(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(2000));   /* o DHT22 precisa de ~2 s apos ligar */
    while (true) {
        float t = 0, u = 0, tb = 0, p = 0;
        esp_err_t err_dht = dht22_ler(&t, &u);
        esp_err_t err_bmp = s_bmp_presente ? bmp280_ler(&tb, &p) : ESP_FAIL;

        if (err_dht != ESP_OK) {
            ESP_LOGW(TAG, "DHT22 sem resposta (%s): confira o fio no D27 e o resistor de 10 kOhm",
                     esp_err_to_name(err_dht));
        }

        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_leituras.dht_ok = (err_dht == ESP_OK);
        if (s_leituras.dht_ok) {
            s_leituras.temperatura = t;
            s_leituras.umidade = u;
        }
        s_leituras.bmp_ok = (err_bmp == ESP_OK);
        if (s_leituras.bmp_ok) {
            s_leituras.temperatura_bmp = tb;
            s_leituras.pressao = p;
        }
        xSemaphoreGive(s_mutex);

        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

/* ---------- Tarefa: KY-038 ---------- */
static void tarefa_som(void *arg)
{
    float media = 0;
    while (true) {
        int amplitude = ky038_amplitude(100);
        int pct = amplitude * 100 / 4095;
        media = 0.8f * media + 0.2f * pct;

        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_leituras.ruido_media = media;
        if (pct > s_leituras.ruido_pico) {
            s_leituras.ruido_pico = pct;
        }
        xSemaphoreGive(s_mutex);

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/* ---------- Regras da barra de luz ---------- */
static nivel_conforto_t avaliar_conforto(const leituras_t *l)
{
    nivel_conforto_t nivel = CONFORTO_BOM;

    if (l->dht_ok) {
        if (l->temperatura < TEMP_RUIM_MIN || l->temperatura > TEMP_RUIM_MAX ||
            l->umidade < UMID_RUIM_MIN || l->umidade > UMID_RUIM_MAX) {
            return CONFORTO_RUIM;
        }
        if (l->temperatura < TEMP_BOM_MIN || l->temperatura > TEMP_BOM_MAX ||
            l->umidade < UMID_BOM_MIN || l->umidade > UMID_BOM_MAX) {
            nivel = CONFORTO_ATENCAO;
        }
    }
    if (l->ruido_media >= RUIDO_RUIM) {
        return CONFORTO_RUIM;
    }
    if (l->ruido_media >= RUIDO_ATENCAO) {
        nivel = CONFORTO_ATENCAO;
    }
    return nivel;
}

static void montar_json(const leituras_t *l, nivel_conforto_t nivel, char *buf, size_t tam)
{
    int n = snprintf(buf, tam, "{\"ruido\":%.0f,\"ruido_pico\":%d", l->ruido_media, l->ruido_pico);
    if (l->dht_ok) {
        n += snprintf(buf + n, tam - n, ",\"temperatura\":%.1f,\"umidade\":%.1f",
                      l->temperatura, l->umidade);
    }
    if (l->bmp_ok) {
        n += snprintf(buf + n, tam - n, ",\"pressao\":%.1f,\"temperatura_bmp\":%.1f",
                      l->pressao, l->temperatura_bmp);
    }
    snprintf(buf + n, tam - n, ",\"conforto\":\"%s\"}", leds_nome(nivel));
}

void app_main(void)
{
    /* NVS e necessaria para o Wi-Fi guardar a calibracao do radio */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    s_mutex = xSemaphoreCreateMutex();

    ESP_LOGI(TAG, "teste dos LEDs: verde, amarelo, vermelho");
    leds_init(PINO_LED_VERDE, PINO_LED_AMARELO, PINO_LED_VERMELHO);
    leds_teste();

    ESP_ERROR_CHECK(dht22_init(PINO_DHT22));

    if (bmp280_init(PINO_I2C_SDA, PINO_I2C_SCL) == ESP_OK) {
        s_bmp_presente = true;
        ESP_LOGI(TAG, "BMP280 encontrado");
    } else {
        ESP_LOGE(TAG, "BMP280 nao encontrado: confira SDA no D21, SCL no D22, VCC/CSB no + e SDO no -");
    }

    ESP_ERROR_CHECK(ky038_init(KY038_CANAL));

#ifdef CONFIG_MODO_TESTE
    ESP_LOGI(TAG, "MODO TESTE: so Monitor Serial (Wi-Fi e ThingsBoard desligados)");
#else
    wifi_iniciar(CONFIG_WIFI_SSID, CONFIG_WIFI_SENHA);
    if (wifi_aguardar_conexao(15000)) {
        mqtt_tb_iniciar(CONFIG_TB_URI, CONFIG_TB_TOKEN);
    } else {
        ESP_LOGE(TAG, "nao conectou no Wi-Fi: confira nome e senha no menuconfig");
    }
#endif

    xTaskCreate(tarefa_ambiente, "ambiente", 4096, NULL, 5, NULL);
    xTaskCreate(tarefa_som, "som", 4096, NULL, 4, NULL);

    char json[256];
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(CONFIG_INTERVALO_ENVIO_S * 1000));

        xSemaphoreTake(s_mutex, portMAX_DELAY);
        leituras_t l = s_leituras;
        s_leituras.ruido_pico = 0;
        xSemaphoreGive(s_mutex);

        nivel_conforto_t nivel = avaliar_conforto(&l);
        leds_mostrar(nivel);
        montar_json(&l, nivel, json, sizeof(json));

        printf("\n--- leitura ---\n");
        if (l.dht_ok) {
            printf("Temperatura (DHT22): %.1f C | Umidade: %.1f %%\n", l.temperatura, l.umidade);
        } else {
            printf("DHT22: sem leitura\n");
        }
        if (l.bmp_ok) {
            printf("Pressao (BMP280): %.1f hPa | Temperatura (BMP280): %.1f C\n", l.pressao, l.temperatura_bmp);
        } else {
            printf("BMP280: sem leitura\n");
        }
        printf("Ruido (KY-038): media %.0f %% | pico %d %%\n", l.ruido_media, l.ruido_pico);
        printf("Conforto: %s\n", leds_nome(nivel));
        printf("JSON: %s\n", json);

#ifndef CONFIG_MODO_TESTE
        if (mqtt_tb_publicar_telemetria(json) == ESP_OK) {
            ESP_LOGI(TAG, "enviado ao ThingsBoard");
        } else {
            ESP_LOGW(TAG, "nao enviado (sem conexao com o ThingsBoard)");
        }
#endif
    }
}
