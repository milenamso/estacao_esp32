#pragma once
#include "driver/gpio.h"

typedef enum {
    CONFORTO_BOM = 0,    /* LED verde    */
    CONFORTO_ATENCAO,    /* LED amarelo  */
    CONFORTO_RUIM,       /* LED vermelho */
} nivel_conforto_t;

void leds_init(gpio_num_t verde, gpio_num_t amarelo, gpio_num_t vermelho);
void leds_mostrar(nivel_conforto_t nivel);
void leds_teste(void);   /* acende um por vez ao ligar a placa */
const char *leds_nome(nivel_conforto_t nivel);
