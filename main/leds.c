#include "leds.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static gpio_num_t s_pinos[3];

void leds_init(gpio_num_t verde, gpio_num_t amarelo, gpio_num_t vermelho)
{
    s_pinos[CONFORTO_BOM] = verde;
    s_pinos[CONFORTO_ATENCAO] = amarelo;
    s_pinos[CONFORTO_RUIM] = vermelho;
    for (int i = 0; i < 3; i++) {
        gpio_reset_pin(s_pinos[i]);
        gpio_set_direction(s_pinos[i], GPIO_MODE_OUTPUT);
        gpio_set_level(s_pinos[i], 0);
    }
}

void leds_mostrar(nivel_conforto_t nivel)
{
    for (int i = 0; i < 3; i++) {
        gpio_set_level(s_pinos[i], i == (int)nivel ? 1 : 0);
    }
}

void leds_teste(void)
{
    for (int i = 0; i < 3; i++) {
        leds_mostrar((nivel_conforto_t)i);
        vTaskDelay(pdMS_TO_TICKS(400));
    }
    for (int i = 0; i < 3; i++) {
        gpio_set_level(s_pinos[i], 0);
    }
}

const char *leds_nome(nivel_conforto_t nivel)
{
    switch (nivel) {
    case CONFORTO_BOM:     return "bom";
    case CONFORTO_ATENCAO: return "atencao";
    default:               return "ruim";
    }
}
