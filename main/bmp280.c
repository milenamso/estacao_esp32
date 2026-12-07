#include "bmp280.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "bmp280";

#define REG_ID        0xD0
#define REG_CALIB     0x88
#define REG_CTRL_MEAS 0xF4
#define REG_CONFIG    0xF5
#define REG_DADOS     0xF7

static i2c_master_dev_handle_t s_dev;

static struct {
    uint16_t T1;
    int16_t T2, T3;
    uint16_t P1;
    int16_t P2, P3, P4, P5, P6, P7, P8, P9;
} c;

static esp_err_t ler_regs(uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, buf, len, 100);
}

static esp_err_t escrever_reg(uint8_t reg, uint8_t valor)
{
    uint8_t b[2] = {reg, valor};
    return i2c_master_transmit(s_dev, b, sizeof(b), 100);
}

#define U16(i) ((uint16_t)((cal[(i) + 1] << 8) | cal[(i)]))
#define S16(i) ((int16_t)U16(i))

esp_err_t bmp280_init(gpio_num_t sda, gpio_num_t scl)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus), TAG, "falha ao criar o barramento I2C");

    /* O BMP280 responde em 0x76 (SDO no GND) ou 0x77 (SDO no 3V3) */
    uint8_t endereco = 0;
    if (i2c_master_probe(bus, 0x76, 100) == ESP_OK) {
        endereco = 0x76;
    } else if (i2c_master_probe(bus, 0x77, 100) == ESP_OK) {
        endereco = 0x77;
    } else {
        ESP_LOGE(TAG, "nenhum sensor respondeu em 0x76 nem em 0x77");
        return ESP_ERR_NOT_FOUND;
    }
    ESP_LOGI(TAG, "sensor encontrado no endereco 0x%02X", endereco);

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = endereco,
        .scl_speed_hz = 100000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev_cfg, &s_dev), TAG, "falha ao adicionar o sensor");

    uint8_t id = 0;
    ESP_RETURN_ON_ERROR(ler_regs(REG_ID, &id, 1), TAG, "falha ao ler o chip ID");
    if (id == 0x60) {
        ESP_LOGI(TAG, "chip ID 0x60: e um BME280 (temperatura e pressao funcionam igual)");
    } else if (id != 0x58) {
        ESP_LOGE(TAG, "chip ID inesperado: 0x%02X (BMP280 = 0x58)", id);
        return ESP_ERR_NOT_FOUND;
    }

    uint8_t cal[24];
    ESP_RETURN_ON_ERROR(ler_regs(REG_CALIB, cal, sizeof(cal)), TAG, "falha ao ler a calibracao");
    c.T1 = U16(0);  c.T2 = S16(2);  c.T3 = S16(4);
    c.P1 = U16(6);  c.P2 = S16(8);  c.P3 = S16(10); c.P4 = S16(12); c.P5 = S16(14);
    c.P6 = S16(16); c.P7 = S16(18); c.P8 = S16(20); c.P9 = S16(22);

    /* config: espera de 500 ms entre medidas, filtro x16 */
    ESP_RETURN_ON_ERROR(escrever_reg(REG_CONFIG, 0x90), TAG, "config");
    /* ctrl_meas: temperatura x2, pressao x16, modo normal (mede continuamente) */
    ESP_RETURN_ON_ERROR(escrever_reg(REG_CTRL_MEAS, 0x57), TAG, "ctrl_meas");
    return ESP_OK;
}

/* Formulas de compensacao do datasheet da Bosch (versao inteira). */
esp_err_t bmp280_ler(float *temperatura_c, float *pressao_hpa)
{
    uint8_t b[6];
    ESP_RETURN_ON_ERROR(ler_regs(REG_DADOS, b, sizeof(b)), TAG, "falha na leitura");
    int32_t adc_P = ((int32_t)b[0] << 12) | ((int32_t)b[1] << 4) | (b[2] >> 4);
    int32_t adc_T = ((int32_t)b[3] << 12) | ((int32_t)b[4] << 4) | (b[5] >> 4);

    int32_t var1 = ((((adc_T >> 3) - ((int32_t)c.T1 << 1))) * ((int32_t)c.T2)) >> 11;
    int32_t var2 = (((((adc_T >> 4) - ((int32_t)c.T1)) * ((adc_T >> 4) - ((int32_t)c.T1))) >> 12) *
                    ((int32_t)c.T3)) >> 14;
    int32_t t_fine = var1 + var2;
    int32_t T = (t_fine * 5 + 128) >> 8;

    int64_t v1 = ((int64_t)t_fine) - 128000;
    int64_t v2 = v1 * v1 * (int64_t)c.P6;
    v2 = v2 + ((v1 * (int64_t)c.P5) << 17);
    v2 = v2 + (((int64_t)c.P4) << 35);
    v1 = ((v1 * v1 * (int64_t)c.P3) >> 8) + ((v1 * (int64_t)c.P2) << 12);
    v1 = (((((int64_t)1) << 47) + v1)) * ((int64_t)c.P1) >> 33;
    if (v1 == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    int64_t p = 1048576 - adc_P;
    p = (((p << 31) - v2) * 3125) / v1;
    v1 = (((int64_t)c.P9) * (p >> 13) * (p >> 13)) >> 25;
    v2 = (((int64_t)c.P8) * p) >> 19;
    p = ((p + v1 + v2) >> 8) + (((int64_t)c.P7) << 4);

    *temperatura_c = T / 100.0f;
    *pressao_hpa = (p / 256.0f) / 100.0f;
    return ESP_OK;
}
