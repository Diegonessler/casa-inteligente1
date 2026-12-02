# Casa Inteligente — N3 IoT

Sistema IoT que mede a temperatura de um cômodo, avisa quando passa da temperatura desejada e liga ou desliga o ar-condicionado de verdade (por infravermelho) a partir de um dashboard no celular.

**Dashboard:** https://diegonessler.github.io/casa-inteligente1/

## Como funciona

```
                         EMQX Serverless (broker MQTT na nuvem)
                         TLS + usuário e senha
                    ┌──────────────────────────────────────┐
  ESP32-S3          │                                      │      Dashboard (navegador/celular)
  DHT22 (sensor) ──►│  casa/quarto/temperatura   ─────────►│──►  temperatura, umidade
  LED IR (ar)       │  casa/quarto/umidade       ─────────►│──►  "Dispositivo online/offline"
  LED comum         │  casa/quarto/status (Last Will)  ───►│──►  alerta "acima da desejada"
                    │  casa/quarto/alerta        ─────────►│──►  "Ar-condicionado: LIGADO"
                    │  casa/quarto/desejada      ─────────►│
                    │  casa/quarto/ar/estado     ─────────►│
                    │  casa/quarto/ar/modo       ─────────►│
                    │                                      │
                 ◄──│  casa/quarto/ar/comando    ◄─────────│◄──  botões Ligar / Desligar / Automático
                 ◄──│  casa/quarto/desejada/definir ◄──────│◄──  termostato (limite)
                 ◄──│  casa/quarto/ar/temperatura/definir ◄│◄──  − / + do ar
                    └──────────────────────────────────────┘
        porta 8883 (MQTT + TLS)                  porta 8084 (WebSocket + TLS)
```

| Tópico | Sentido | Valores | Retain |
|---|---|---|---|
| `casa/<comodo>/temperatura` | ESP32 → dashboard | ex. `26.1` (°C) | sim |
| `casa/<comodo>/umidade` | ESP32 → dashboard | ex. `71.8` (%) | sim |
| `casa/<comodo>/status` | ESP32 → dashboard | `online` / `offline` (Last Will) | sim |
| `casa/<comodo>/alerta` | ESP32 → dashboard | `ACIMA` / `NORMAL` | sim |
| `casa/<comodo>/sensor` | ESP32 → dashboard | `dht22` / `interno` (qual sensor está em uso) | sim |
| `casa/<comodo>/desejada` | ESP32 → dashboard | limite confirmado, ex. `27.0` | sim |
| `casa/<comodo>/ar/temperatura` | ESP32 → dashboard | temperatura do ar confirmada, ex. `22.0` | sim |
| `casa/<comodo>/ar/estado` | ESP32 → dashboard | `LIGADO` / `DESLIGADO` | sim |
| `casa/<comodo>/ar/modo` | ESP32 → dashboard | `MANUAL` / `AUTO` | sim |
| `casa/<comodo>/ar/comando` | dashboard → ESP32 | `ON` / `OFF` / `AUTO` / `MANUAL` | **não** |
| `casa/<comodo>/desejada/definir` | dashboard → ESP32 | limite, ex. `27.0` (16 a 32) | **não** |
| `casa/<comodo>/ar/temperatura/definir` | dashboard → ESP32 | temperatura do ar, ex. `22` (17 a 30) | **não** |

O estado do ar mostrado no dashboard vem sempre do ESP32 (que confirma o que fez), e não do botão. O infravermelho só vai num sentido, então "LIGADO" significa que o ESP32 enviou o comando.

## Por que o EMQX Serverless

O broker precisava funcionar fora de casa (na apresentação o ESP32 e o celular ficam em outra rede, sem o PC). O Mosquitto local só funciona na mesma rede do PC. O EMQX Serverless tem plano gratuito, conexão criptografada (TLS) e usuário/senha, então só a equipe acessa. O limite de gastos está em US$ 0.

## Hardware

| Peça | Pino do ESP32-S3 |
|---|---|
| DHT22 — pino 1 (VCC) | 3V3 |
| DHT22 — pino 2 (dados) + resistor 10 kΩ para o 3V3 | GPIO 4 |
| DHT22 — pino 4 (GND) | GND |
| Transistor BC338 (parte reta para você: C, B, E) — base por resistor 1 kΩ | GPIO 5 |
| LED infravermelho: 3V3 → resistor 120 Ω → LED (+) ; LED (−) → coletor (C) ; emissor (E) → GND | — |
| LED comum + resistor 120 Ω ("ar ligado") | GPIO 6 |
| Receptor IR (só para descobrir os códigos do controle) | GPIO 7 |

Ar-condicionado Electrolux, controle R51E/BG: protocolo **COOLIX** (descoberto com `testes/teste_receptor`). Desligar = `0xB27BE0`. Ligar = `0xB2BF00` + temperatura nos 4 bits de cima do último byte (24 °C = `0xB2BF40`, igual ao controle original). São dois valores: o **limite** (termostato, 16 a 32 °C), acima do qual o ESP32 dá alerta e, no modo automático, liga o ar; e a **temperatura do ar** (17 a 30 °C), em que o ar trabalha. Mudar a temperatura do ar com ele ligado envia o novo código na hora.

O transistor serve para o LED infravermelho receber mais corrente do que o pino do ESP32 aguenta: assim o sinal chega ao ar-condicionado de mais longe. O pino 5Vin desta placa não fornece 5 V pelo USB, por isso o LED é alimentado pelo 3V3.

## Passo a passo para montar e ligar

1. Monte o circuito da tabela acima.
2. Na Arduino IDE, instale a placa **esp32 (Espressif)** e escolha **ESP32S3 Dev Module** (USB CDC On Boot: Enabled, Flash 16MB, PSRAM OPI).
3. Instale as bibliotecas **PubSubClient** (Nick O'Leary), **DHT sensor library** (Adafruit) e **IRremoteESP8266** (versão do GitHub, em ZIP).
4. Crie um deployment **EMQX Serverless** e dois usuários em *Access Control → Authentication*: um para o ESP32 e outro para o dashboard.
5. Em `casa_inteligente/`, copie `config.example.h` para `config.h` e preencha Wi-Fi (2.4 GHz), endereço do broker, usuário e senha do ESP32.
6. Abra `casa_inteligente/casa_inteligente.ino` e faça o upload.
7. Abra o dashboard, preencha usuário e senha do dashboard em **Configurar broker** e clique em **Conectar**.

## Reconexão

- Wi-Fi e broker são verificados no `loop()` com `millis()`, sem travar: Wi-Fi a cada 10 s e broker a cada 5 s.
- Ao reconectar, o ESP32 assina os tópicos de novo e republica o estado.
- Se o ESP32 cair, o broker publica `offline` em `status` (Last Will).
- O alerta e o modo automático continuam funcionando sem broker, porque a decisão é tomada no ESP32.

## Explicação do código (`casa_inteligente.ino`)

O código é dividido em funções pequenas, e o `loop()` só chama cada uma delas. Nenhuma usa `delay()`: cada função olha o relógio (`millis()`) e só age quando chegou a hora. Assim o ESP32 nunca trava esperando o Wi-Fi ou o broker.

| Função | O que faz |
|---|---|
| `setup()` | Abre o Serial, recupera da memória (Preferences) o limite, a temperatura do ar e o modo, inicia o sensor, o infravermelho, o Wi-Fi e configura o broker com o certificado (TLS). |
| `verificarWifi()` | Se o Wi-Fi caiu, tenta de novo a cada 10 s. Na primeira conexão, acerta o relógio pela internet (NTP), que o TLS precisa. |
| `verificarMqtt()` | Se o broker caiu, reconecta a cada 5 s com usuário, senha e **Last Will** (`offline`). Ao conectar, assina de novo os 3 tópicos de comando e republica o estado. |
| `lerSensor()` | A cada 5 s lê o DHT22 e publica temperatura e umidade. Se o DHT22 não responder, usa o sensor interno do chip (plano B). Depois chama o alerta e o modo automático. |
| `aoReceberMensagem()` | Trata o que chega do dashboard: `ON`/`OFF`/`AUTO`/`MANUAL`, novo limite e nova temperatura do ar. Valores fora da faixa são ignorados. |
| `enviarAr()` | Monta o código COOLIX e manda pelo LED infravermelho; acende o LED comum e publica `ar/estado`. |
| `codigoLigar()` | Junta o código base do ar com a temperatura escolhida (tabela do COOLIX). |
| `atualizarAlerta()` | Publica `ACIMA`/`NORMAL` só quando muda. |
| `controleAutomatico()` | No modo AUTO, liga o ar acima do limite e desliga 1,5 °C abaixo dele (histerese, para não ficar liga-desliga). |

O dashboard (`dashboard/index.html`) conecta no mesmo broker por WebSocket seguro (porta 8084), assina `casa/+/#` para receber todos os cômodos e publica os comandos sem retain, para um comando antigo nunca ser repetido.

## Estrutura

```
casa_inteligente/   código do ESP32 (config.h fica só no PC, nunca no Git)
dashboard/          página do dashboard (HTML + MQTT.js)
testes/             testes usados para descobrir o protocolo do ar
```
