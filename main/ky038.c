#include "ky038.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"

static adc_oneshot_unit_handle_t s_adc;
static adc_channel_t s_canal;

esp_err_t ky038_init(adc_channel_t canal)
{
    s_canal = canal;
    adc_oneshot_unit_init_cfg_t unidade = {
        .unit_id = ADC_UNIT_1,   /* ADC1 continua funcionando com o Wi-Fi ligado */
    };
    esp_err_t err = adc_oneshot_new_unit(&unidade, &s_adc);
    if (err != ESP_OK) {
        return err;
    }
    adc_oneshot_chan_cfg_t cfg = {
        .atten = ADC_ATTEN_DB_12,      /* faixa de leitura ate ~3,1 V */
        .bitwidth = ADC_BITWIDTH_12,   /* valores de 0 a 4095 */
    };
    return adc_oneshot_config_channel(s_adc, s_canal, &cfg);
}

int ky038_amplitude(int janela_ms)
{
    int minimo = 4095, maximo = 0, valor = 0;
    int64_t fim = esp_timer_get_time() + (int64_t)janela_ms * 1000;
    while (esp_timer_get_time() < fim) {
        if (adc_oneshot_read(s_adc, s_canal, &valor) == ESP_OK) {
            if (valor < minimo) minimo = valor;
            if (valor > maximo) maximo = valor;
        }
        esp_rom_delay_us(100);   /* ~10 mil amostras por segundo */
    }
    return (maximo >= minimo) ? (maximo - minimo) : 0;
}
