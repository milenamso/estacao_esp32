#include "dht22.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static gpio_num_t s_pino;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

esp_err_t dht22_init(gpio_num_t pino)
{
    s_pino = pino;
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << pino,
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,   /* dreno aberto: o pull-up mantem a linha em 1 */
        .pull_up_en = GPIO_PULLUP_ENABLE,    /* pull-up interno, alem do resistor de 10 kOhm */
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&cfg);
    gpio_set_level(pino, 1);
    return err;
}

/* Espera a linha ficar no nivel pedido. Retorna o tempo em us, ou -1 no timeout. */
static int esperar_nivel(int nivel, int timeout_us)
{
    int64_t inicio = esp_timer_get_time();
    while (gpio_get_level(s_pino) != nivel) {
        if ((esp_timer_get_time() - inicio) > timeout_us) {
            return -1;
        }
    }
    return (int)(esp_timer_get_time() - inicio);
}

esp_err_t dht22_ler(float *temperatura_c, float *umidade_pct)
{
    uint8_t d[5] = {0};
    esp_err_t res = ESP_OK;

    /* Sinal de inicio: linha em 0 por pelo menos 1 ms. */
    gpio_set_level(s_pino, 0);
    esp_rom_delay_us(1200);

    /* A leitura dos bits depende de tempos de microssegundos: sem interrupcoes. */
    portENTER_CRITICAL(&s_mux);
    gpio_set_level(s_pino, 1);
    esp_rom_delay_us(30);

    /* Resposta do sensor: ~80 us em 0 e ~80 us em 1. */
    if (esperar_nivel(0, 100) < 0 || esperar_nivel(1, 100) < 0 || esperar_nivel(0, 100) < 0) {
        res = ESP_ERR_TIMEOUT;
    } else {
        /* 40 bits: cada bit e ~50 us em 0 seguido de 26-28 us (bit 0) ou ~70 us (bit 1) em 1. */
        for (int i = 0; i < 40; i++) {
            if (esperar_nivel(1, 80) < 0) {
                res = ESP_ERR_TIMEOUT;
                break;
            }
            int tempo_alto = esperar_nivel(0, 100);
            if (tempo_alto < 0) {
                res = ESP_ERR_TIMEOUT;
                break;
            }
            d[i / 8] <<= 1;
            if (tempo_alto > 40) {
                d[i / 8] |= 1;
            }
        }
    }
    portEXIT_CRITICAL(&s_mux);
    gpio_set_level(s_pino, 1);

    if (res != ESP_OK) {
        return res;
    }
    if (((d[0] + d[1] + d[2] + d[3]) & 0xFF) != d[4]) {
        return ESP_ERR_INVALID_CRC;
    }

    *umidade_pct = ((d[0] << 8) | d[1]) / 10.0f;
    int16_t t = ((d[2] & 0x7F) << 8) | d[3];
    if (d[2] & 0x80) {
        t = -t;
    }
    *temperatura_c = t / 10.0f;
    return ESP_OK;
}
