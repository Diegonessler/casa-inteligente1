// =====================================================
// ARQUIVO DE EXEMPLO - pode ir para o repositorio.
// Copie este arquivo, renomeie para "config.h"
// e preencha com seus dados reais.
// O config.h NAO vai para o Git (esta no .gitignore).
// =====================================================
#pragma once

// ---------- Wi-Fi (precisa ser rede 2.4 GHz) ----------
#define WIFI_SSID   "nome_da_sua_rede"
#define WIFI_SENHA  "sua_senha_aqui"

// ---------- Broker MQTT (EMQX Serverless, na nuvem) ----------
#define MQTT_BROKER  "seu-deployment.ala.us-east-1.emqxsl.com"
#define MQTT_PORTA   8883                 // MQTT com TLS
#define MQTT_USUARIO "esp32-quarto"
#define MQTT_SENHA   "senha_do_usuario_esp32"

// ---------- Comodo deste ESP32 ----------
// Os topicos ficam casa/<COMODO>/... (ex.: casa/quarto/temperatura)
// Outro ESP32 com outro nome aparece sozinho como novo comodo no dashboard
#define COMODO "quarto"

// ---------- Topicos MQTT (montados no codigo) ----------
// casa/<COMODO>/temperatura       ESP32 -> dashboard (C)
// casa/<COMODO>/umidade           ESP32 -> dashboard (%)
// casa/<COMODO>/status            ESP32 -> dashboard (online / offline, Last Will)
// casa/<COMODO>/alerta            ESP32 -> dashboard (ACIMA / NORMAL)
// casa/<COMODO>/desejada          ESP32 -> dashboard (desejada confirmada)
// casa/<COMODO>/desejada/definir  dashboard -> ESP32 (ex.: 25.5)
// casa/<COMODO>/ar/estado         ESP32 -> dashboard (LIGADO / DESLIGADO)
// casa/<COMODO>/ar/modo           ESP32 -> dashboard (AUTO / MANUAL)
// casa/<COMODO>/ar/comando        dashboard -> ESP32 (ON / OFF / AUTO / MANUAL)
