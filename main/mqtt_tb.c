#include "mqtt_tb.h"
#include "mqtt_client.h"
#include "esp_log.h"

static const char *TAG = "thingsboard";
static esp_mqtt_client_handle_t s_cliente;
static volatile bool s_conectado = false;

#define TOPICO_TELEMETRIA "v1/devices/me/telemetry"

static void ao_evento(void *arg, esp_event_base_t base, int32_t id, void *dados)
{
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
        s_conectado = true;
        ESP_LOGI(TAG, "conectado ao ThingsBoard");
        break;
    case MQTT_EVENT_DISCONNECTED:
        s_conectado = false;
        ESP_LOGW(TAG, "desconectado do ThingsBoard");
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "erro no MQTT (confira o endereco e o access token)");
        break;
    default:
        break;
    }
}

void mqtt_tb_iniciar(const char *uri, const char *token)
{
    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = uri,
        .credentials.username = token,
    };
    s_cliente = esp_mqtt_client_init(&cfg);
    esp_mqtt_client_register_event(s_cliente, (esp_mqtt_event_id_t)ESP_EVENT_ANY_ID, ao_evento, NULL);
    esp_mqtt_client_start(s_cliente);
}

bool mqtt_tb_conectado(void)
{
    return s_conectado;
}

esp_err_t mqtt_tb_publicar_telemetria(const char *json)
{
    if (!s_conectado) {
        return ESP_ERR_INVALID_STATE;
    }
    int id = esp_mqtt_client_publish(s_cliente, TOPICO_TELEMETRIA, json, 0, 1, 0);
    return (id < 0) ? ESP_FAIL : ESP_OK;
}
