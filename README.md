# Estação ambiental com ESP32: firmware (ESP-IDF)

Firmware do Trabalho 2 de FSE: reprodução parcial da Estação Netatmo.

| Componente | Pino na ESP32 | O que faz |
| --- | --- | --- |
| DHT22 (DATA) | D27 | Temperatura e umidade |
| BMP280 (SDA / SCL) | D21 / D22 | Pressão (e temperatura) |
| KY-038 (A0) | D34 | Nível de ruído |
| LED verde / amarelo / vermelho | D18 / D19 / D23 | Barra de luz de conforto |

## Organização do código

| Arquivo | Função |
| --- | --- |
| `main/main.c` | Inicializa tudo, cria as tarefas do FreeRTOS, decide o LED e monta o JSON |
| `main/dht22.c` | Leitura do DHT22 (protocolo de 1 fio) |
| `main/bmp280.c` | Leitura do BMP280 por I²C, com as fórmulas de compensação da Bosch |
| `main/ky038.c` | Leitura do microfone pelo ADC1 (amplitude pico a pico) |
| `main/leds.c` | Controle dos 3 LEDs |
| `main/wifi.c` | Conexão Wi-Fi |
| `main/mqtt_tb.c` | Envio da telemetria ao ThingsBoard por MQTT |
| `main/Kconfig.projbuild` | Opções do `menuconfig` (modo teste, Wi-Fi, ThingsBoard) |
| `dashboard/estacao_esp32_dashboard.json` | Dashboard do ThingsBoard, pronto para importar |

Duas tarefas do FreeRTOS rodam em paralelo: uma lê o DHT22 e o BMP280 a cada 3 s, e outra lê o microfone continuamente. O laço principal junta as leituras a cada 5 s, acende o LED certo, mostra tudo no Monitor Serial e, fora do modo teste, envia ao ThingsBoard.

## Como gravar na placa

1. **Instale o ESP-IDF** (versão 5.3 ou mais nova; recomendado 6.0). O jeito mais fácil é pelo VS Code: instale a extensão **ESP-IDF** da Espressif e siga o assistente de configuração.
2. **Abra esta pasta** no VS Code.
3. Na barra inferior da extensão:
   - escolha o **alvo `esp32`**;
   - escolha a **porta** da placa (COMx no Windows, `/dev/ttyUSB0` no Linux);
   - clique em **Build, Flash and Monitor** (ícone de chama).
4. Pelo terminal, o equivalente é:
   ```bash
   idf.py set-target esp32
   idf.py build
   idf.py -p PORTA flash monitor
   ```
   Para sair do monitor: `Ctrl + ]`.

Se a gravação travar em `Connecting...`, segure o botão **BOOT** da placa até começar a gravar.

No Windows, se a porta não aparecer, instale o driver do chip USB da placa (**CP2102** ou **CH340**, escrito no chip perto do conector USB).

## O que deve aparecer

Ao ligar, os LEDs acendem um por vez (verde, amarelo, vermelho). A cada 5 s aparece no monitor:

```
--- leitura ---
Temperatura (DHT22): 25.3 C | Umidade: 58.0 %
Pressao (BMP280): 887.2 hPa | Temperatura (BMP280): 26.1 C
Ruido (KY-038): media 3 % | pico 12 %
Conforto: bom
JSON: {"ruido":3,"ruido_pico":12,"temperatura":25.3,"umidade":58.0,"pressao":887.2,"temperatura_bmp":26.1,"conforto":"bom"}
```

Em Brasília a pressão fica perto de 880–890 hPa por causa da altitude. Isso é normal.

## Se algo não funcionar

| Mensagem | O que conferir |
| --- | --- |
| `DHT22 sem resposta` | Fio do DATA no D27, resistor de 10 kΩ entre DATA e +, pinos 1 (VCC) e 4 (GND) |
| `BMP280 nao encontrado` | SDA no D21 e SCL no D22 (não inverta), VCC e CSB no +, SDO no − |
| Ruído sempre 0 | A0 no D34; gire o parafuso azul do KY-038 e bata palmas perto dele |
| Um LED não acende | LED invertido (perna longa vai no resistor) ou LED queimado: troque de lugar com outro LED para descobrir |
| LEDs acendem muito fraco | Resistor alto demais: use 220 Ω (vermelho-vermelho-marrom), não 220 kΩ (vermelho-vermelho-amarelo) |

## Ligar o Wi-Fi e o ThingsBoard

1. No ThingsBoard, crie um **dispositivo** e copie o **access token** dele.
2. Rode `idf.py menuconfig` (ou o ícone de engrenagem da extensão) e abra **Estacao ambiental**:
   - desmarque **Modo teste**;
   - preencha **nome e senha do Wi-Fi** (rede de 2,4 GHz);
   - confira o **endereço MQTT** (troque pelo servidor da disciplina, se houver);
   - cole o **access token**.
3. Grave de novo. As chaves `temperatura`, `umidade`, `pressao`, `ruido` e `conforto` aparecem em *Latest telemetry* no ThingsBoard, prontas para montar o dashboard.

## Dashboard no ThingsBoard

![Dashboard da estação no ThingsBoard](docs/dashboard.jpg)

O dashboard mostra, no topo, o estado atual: o quadro de conforto (verde, laranja ou vermelho, igual aos LEDs) e os valores mais recentes de cada sensor. Embaixo ficam os históricos de temperatura e umidade (dois eixos), pressão, ruído e conforto.

A configuração completa está em [`dashboard/estacao_esp32_dashboard.json`](dashboard/estacao_esp32_dashboard.json). Para usar na sua conta do ThingsBoard:

1. Vá em **Dashboards → + → Import dashboard** e escolha o arquivo JSON.
2. Abra o dashboard, entre no modo de edição e, em **Entity aliases**, aponte o alias **Device** para o seu dispositivo.
3. Salve. Os gráficos começam a encher assim que a placa enviar dados.

## Ajustes

Os limites que decidem a cor do LED ficam no início de `main/main.c` (`TEMP_BOM_MIN`, `UMID_BOM_MAX`, `RUIDO_ATENCAO` etc.). Os do ruído dependem do ajuste do parafuso do KY-038: observe os valores no monitor com o ambiente em silêncio e com barulho, e ajuste.
