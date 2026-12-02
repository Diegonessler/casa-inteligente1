// =====================================================
// Casa Inteligente - N3 IoT
// ESP32-S3 + DHT22 + LED infravermelho (controla o ar)
//          + LED comum no GPIO 6 (mostra o estado do ar)
//
// - Le temperatura e umidade e publica no broker MQTT
// - Recebe do dashboard dois valores:
//     LIMITE (desejada) -> acima dele da ALERTA e, no AUTO, liga o ar
//     TEMPERATURA DO AR -> em quantos graus o ar vai trabalhar
// - Liga/desliga o ar-condicionado por INFRAVERMELHO:
//     MANUAL -> so quando o usuario manda (ON / OFF)
//     AUTO   -> liga sozinho acima da desejada
// - Reconecta sozinho ao Wi-Fi e ao broker
// - Broker na nuvem (EMQX Serverless) com TLS + usuario/senha
// - Plano B: se o DHT22 parar, usa o sensor interno do chip
//
// Fluxo do loop() (nada trava, tudo usa millis()):
//   verificarWifi()  -> reconecta o Wi-Fi a cada 10 s se cair
//   verificarMqtt()  -> reconecta ao broker a cada 5 s se cair
//   mqtt.loop()      -> recebe os comandos do dashboard
//   lerSensor()      -> le a temperatura a cada 5 s e publica
// =====================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Preferences.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include "config.h"
#include "ca_cert.h"

// ---------- Pinos (ESP32-S3) ----------
#define PINO_DHT 4    // fio azul -> pino 2 do DHT22
#define PINO_IR  5    // fio marrom -> resistor 1k -> base do transistor BC338
                      // (o transistor liga o LED infravermelho com mais
                      //  corrente, para o sinal chegar mais longe)
#define PINO_LED 6    // LED comum (visivel) -> mostra "ar ligado"
#define TIPO_DHT DHT22

// Plano B: se o DHT22 falhar, usa o sensor interno do ESP32-S3.
// O chip esquenta, entao a leitura fica acima do ambiente. Ajuste este
// valor comparando com um termometro (ex.: chip 42 C, quarto 26 C -> -16.0).
#define AJUSTE_SENSOR_INTERNO -15.0

// ---------- Ar-condicionado (Electrolux, controle R51E/BG) ----------
// Protocolo COOLIX, descoberto com o receptor IR (teste_receptor).
// Codigo lido do controle: LIGAR a 24 C = 0xB2BF40, DESLIGAR = 0xB27BE0.
//   0xB2       -> cabecalho fixo do COOLIX
//   0xBF       -> ventilador automatico
//   0x?0       -> temperatura (4 bits de cima) + modo frio (00)
const uint64_t CODIGO_DESLIGAR  = 0xB27BE0;
const uint64_t CODIGO_BASE_FRIO = 0xB2BF00;  // so falta a temperatura
// Como o COOLIX escreve cada temperatura (17 a 30 C), tabela da
// biblioteca IRremoteESP8266 (kCoolixTempMap). 24 C = 0b0100 -> 0xB2BF40
const uint8_t TABELA_TEMP_COOLIX[14] = {
  0b0000, 0b0001, 0b0011, 0b0010, 0b0110, 0b0111, 0b0101,  // 17 a 23 C
  0b0100, 0b1100, 0b1101, 0b1001, 0b1000, 0b1010, 0b1011   // 24 a 30 C
};

// ---------- Limite (temperatura desejada) ----------
// Acima dele: alerta e, no modo AUTO, o ar liga.
const float DESEJADA_PADRAO = 27.0;  // usada na primeira vez
const float DESEJADA_MIN    = 16.0;
const float DESEJADA_MAX    = 32.0;

// ---------- Temperatura do ar ----------
// Em quantos graus o ar trabalha. O ar aceita de 17 a 30 C, de 1 em 1.
const int TEMP_AR_PADRAO = 22;
const int TEMP_AR_MIN    = 17;
const int TEMP_AR_MAX    = 30;
// No modo AUTO, liga acima da desejada e so desliga quando
// cair HISTERESE graus abaixo dela (evita liga-desliga sem parar)
const float HISTERESE = 1.5;

// ---------- Intervalos (em milissegundos) ----------
const unsigned long INTERVALO_LEITURA = 5000;
const unsigned long INTERVALO_WIFI    = 10000;
const unsigned long INTERVALO_MQTT    = 5000;

// ---------- Objetos ----------
WiFiClientSecure espClient;  // conexao criptografada (TLS) com o broker
PubSubClient mqtt(espClient);
DHT dht(PINO_DHT, TIPO_DHT);
IRsend emissorIR(PINO_IR);
Preferences memoria;  // guarda a desejada e o modo mesmo sem energia

// ---------- Estado do sistema ----------
bool  arLigado            = false;
bool  modoAutomatico      = false;  // padrao: so avisa, o usuario decide
bool  alertaAtivo         = false;
float temperaturaDesejada = DESEJADA_PADRAO;  // limite
int   temperaturaAr       = TEMP_AR_PADRAO;   // temperatura do ar
float ultimaTemperatura   = NAN;
float ultimaUmidade       = NAN;

unsigned long ultimaLeitura       = 0;
unsigned long ultimaTentativaWifi = 0;
unsigned long ultimaTentativaMqtt = 0;

// -----------------------------------------------------
// Monta o topico do comodo: casa/<COMODO>/<sufixo>
// Ex.: topico("temperatura") -> "casa/quarto/temperatura"
// -----------------------------------------------------
String topico(const char* sufixo) {
  return String("casa/") + COMODO + "/" + sufixo;
}

// Publica um texto no topico do comodo. retain = true faz o broker
// guardar a ultima mensagem, para o dashboard ver o valor ao abrir.
void publicar(const char* sufixo, const char* valor, bool retain = true) {
  if (!mqtt.connected()) return;
  mqtt.publish(topico(sufixo).c_str(), valor, retain);
}

// Publica um numero com 1 casa decimal (ex.: 26.1)
void publicarNumero(const char* sufixo, float valor) {
  char texto[10];
  snprintf(texto, sizeof(texto), "%.1f", valor);
  publicar(sufixo, texto);
}

// -----------------------------------------------------
// Publica tudo o que o dashboard precisa saber
// (retain = true: quem abrir o dashboard depois ja ve)
// -----------------------------------------------------
void publicarEstado() {
  publicar("ar/estado", arLigado ? "LIGADO" : "DESLIGADO");
  publicar("ar/modo", modoAutomatico ? "AUTO" : "MANUAL");
  publicarNumero("desejada", temperaturaDesejada);
  publicarNumero("ar/temperatura", temperaturaAr);
  publicar("alerta", alertaAtivo ? "ACIMA" : "NORMAL");
}

// -----------------------------------------------------
// Monta o codigo COOLIX de LIGAR na temperatura do ar
// Ex.: 24 C -> 0xB2BF00 | (0b0100 << 4) = 0xB2BF40
// -----------------------------------------------------
uint64_t codigoLigar(int temperatura) {
  if (temperatura < 17) temperatura = 17;
  if (temperatura > 30) temperatura = 30;
  return CODIGO_BASE_FRIO | ((uint64_t)TABELA_TEMP_COOLIX[temperatura - 17] << 4);
}

// -----------------------------------------------------
// Manda o comando infravermelho para o ar-condicionado
// -----------------------------------------------------
void enviarAr(bool ligar) {
  if (ligar) {
    emissorIR.sendCOOLIX(codigoLigar(temperaturaAr));
    Serial.printf("Infravermelho enviado: ar LIGADO a %d C\n", temperaturaAr);
  } else {
    emissorIR.sendCOOLIX(CODIGO_DESLIGAR);
    Serial.println("Infravermelho enviado: ar DESLIGADO");
  }
  arLigado = ligar;
  digitalWrite(PINO_LED, arLigado ? HIGH : LOW);  // atuador visivel
  publicar("ar/estado", arLigado ? "LIGADO" : "DESLIGADO");
}

// -----------------------------------------------------
// Alerta: temperatura acima da desejada?
// So publica quando muda, para nao repetir a mesma mensagem
// -----------------------------------------------------
void atualizarAlerta() {
  if (isnan(ultimaTemperatura)) return;
  bool acima = ultimaTemperatura > temperaturaDesejada;
  if (acima == alertaAtivo) return;

  alertaAtivo = acima;
  Serial.printf("ALERTA: %s (%.1f C / desejada %.1f C)\n",
                acima ? "ACIMA da desejada" : "normal",
                ultimaTemperatura, temperaturaDesejada);
  publicar("alerta", alertaAtivo ? "ACIMA" : "NORMAL");
}

// -----------------------------------------------------
// Modo automatico: o proprio ESP32 decide
// -----------------------------------------------------
void controleAutomatico() {
  if (!modoAutomatico) return;
  if (isnan(ultimaTemperatura)) return;

  if (!arLigado && ultimaTemperatura > temperaturaDesejada) {
    enviarAr(true);
  } else if (arLigado && ultimaTemperatura <= temperaturaDesejada - HISTERESE) {
    enviarAr(false);
  }
}

// -----------------------------------------------------
// Mensagens que chegam do dashboard
// -----------------------------------------------------
void aoReceberMensagem(char* topicoRecebido, byte* payload, unsigned int tamanho) {
  String msg;
  for (unsigned int i = 0; i < tamanho; i++) msg += (char)payload[i];
  msg.trim();
  String t = topicoRecebido;
  Serial.printf("Recebido [%s]: %s\n", topicoRecebido, msg.c_str());

  // ---- Comando do ar: ON / OFF / AUTO / MANUAL ----
  if (t == topico("ar/comando")) {
    msg.toUpperCase();
    if (msg == "ON") {
      modoAutomatico = false;   // comando manual tira do automatico
      enviarAr(true);
    } else if (msg == "OFF") {
      modoAutomatico = false;
      enviarAr(false);
    } else if (msg == "AUTO") {
      modoAutomatico = true;
      controleAutomatico();     // ja decide com a ultima temperatura
    } else if (msg == "MANUAL") {
      modoAutomatico = false;
    } else {
      Serial.println("Comando desconhecido, ignorado.");
      return;
    }
    memoria.putBool("auto", modoAutomatico);
    publicarEstado();
    return;
  }

  // ---- Novo limite (temperatura desejada) ----
  if (t == topico("desejada/definir")) {
    float valor = msg.toFloat();  // texto invalido vira 0 e cai fora da faixa
    if (valor < DESEJADA_MIN || valor > DESEJADA_MAX) {
      Serial.println("Limite fora da faixa, ignorado.");
      return;
    }
    temperaturaDesejada = valor;
    memoria.putFloat("desejada", temperaturaDesejada);
    Serial.printf("Novo limite: %.1f C\n", temperaturaDesejada);
    atualizarAlerta();
    controleAutomatico();
    publicarEstado();  // confirma para o dashboard
    return;
  }

  // ---- Nova temperatura do ar ----
  if (t == topico("ar/temperatura/definir")) {
    int valor = (int)round(msg.toFloat());  // o ar so aceita graus inteiros
    if (valor < TEMP_AR_MIN || valor > TEMP_AR_MAX) {  // texto invalido vira 0
      Serial.println("Temperatura do ar fora da faixa, ignorada.");
      return;
    }
    temperaturaAr = valor;
    memoria.putInt("tempAr", temperaturaAr);
    Serial.printf("Nova temperatura do ar: %d C\n", temperaturaAr);
    // Se o ar ja esta ligado, muda a temperatura dele na hora
    // (igual a apertar as setas do controle)
    if (arLigado) enviarAr(true);
    publicarEstado();  // confirma para o dashboard
  }
}

// -----------------------------------------------------
// Le o sensor sem travar o loop
// -----------------------------------------------------
void lerSensor() {
  if (millis() - ultimaLeitura < INTERVALO_LEITURA) return;
  ultimaLeitura = millis();

  float temperatura = dht.readTemperature();
  float umidade     = dht.readHumidity();

  if (isnan(temperatura) || isnan(umidade)) {
    // Plano B: o DHT22 nao respondeu, usa o sensor interno do chip ESP32-S3.
    // Ele mede a temperatura do chip (fica acima do ambiente), por isso o ajuste.
    temperatura = temperatureRead() + AJUSTE_SENSOR_INTERNO;
    ultimaTemperatura = temperatura;
    Serial.printf("DHT22 sem resposta -> sensor interno: %.1f C | Limite: %.1f C\n",
                  temperatura, temperaturaDesejada);
    publicar("sensor", "interno", true);
    publicarNumero("temperatura", temperatura);
    atualizarAlerta();
    controleAutomatico();
    return;
  }

  ultimaTemperatura = temperatura;
  ultimaUmidade     = umidade;
  Serial.printf("Temperatura: %.1f C | Umidade: %.1f %% | Limite: %.1f C\n",
                temperatura, umidade, temperaturaDesejada);

  publicar("sensor", "dht22", true);
  publicarNumero("temperatura", temperatura);
  publicarNumero("umidade", umidade);

  // Funcionam mesmo sem broker: a decisao e tomada aqui no ESP32
  atualizarAlerta();
  controleAutomatico();
}

// -----------------------------------------------------
// Reconecta o Wi-Fi SEM travar o loop
// -----------------------------------------------------
void verificarWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    // Acerta o relogio pela internet (NTP) uma unica vez,
    // SO DEPOIS do Wi-Fi conectar (antes disso o ESP32 pode travar)
    static bool relogioConfigurado = false;
    if (!relogioConfigurado) {
      configTime(0, 0, "pool.ntp.org", "time.google.com");
      relogioConfigurado = true;
    }
    return;
  }
  if (millis() - ultimaTentativaWifi < INTERVALO_WIFI) return;

  ultimaTentativaWifi = millis();
  Serial.println("Wi-Fi desconectado. Tentando reconectar...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
}

// -----------------------------------------------------
// Reconecta ao broker MQTT SEM travar o loop
// -----------------------------------------------------
void verificarMqtt() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) return;
  if (millis() - ultimaTentativaMqtt < INTERVALO_MQTT) return;

  ultimaTentativaMqtt = millis();

  // O TLS precisa do relogio certo para validar o certificado.
  // O relogio e acertado pela internet (NTP) logo depois do Wi-Fi.
  if (time(nullptr) < 1700000000) {
    Serial.println("Aguardando acertar o relogio (NTP)...");
    return;
  }

  Serial.print("Conectando ao broker... ");

  String clientId = "esp32-casa-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  String topicoStatus = topico("status");

  // Usuario/senha + Last Will: se o ESP32 cair, o BROKER publica "offline"
  bool ok = mqtt.connect(clientId.c_str(), MQTT_USUARIO, MQTT_SENHA,
                         topicoStatus.c_str(), 1, true, "offline");

  if (ok) {
    Serial.println("conectado!");
    publicar("status", "online");
    // Assina DE NOVO a cada reconexao
    mqtt.subscribe(topico("ar/comando").c_str());
    mqtt.subscribe(topico("desejada/definir").c_str());
    mqtt.subscribe(topico("ar/temperatura/definir").c_str());
    publicarEstado();
    if (!isnan(ultimaTemperatura)) {
      publicarNumero("temperatura", ultimaTemperatura);
      publicarNumero("umidade", ultimaUmidade);
    }
  } else {
    Serial.printf("falhou (codigo %d)\n", mqtt.state());
  }
}

// -----------------------------------------------------
// setup(): roda uma vez ao ligar a placa
// -----------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Casa Inteligente - iniciando ===");

  // Recupera o que foi salvo antes de desligar
  memoria.begin("casa", false);
  temperaturaDesejada = memoria.getFloat("desejada", DESEJADA_PADRAO);
  if (temperaturaDesejada < DESEJADA_MIN || temperaturaDesejada > DESEJADA_MAX) {
    temperaturaDesejada = DESEJADA_PADRAO;
  }
  temperaturaAr = memoria.getInt("tempAr", TEMP_AR_PADRAO);
  if (temperaturaAr < TEMP_AR_MIN || temperaturaAr > TEMP_AR_MAX) {
    temperaturaAr = TEMP_AR_PADRAO;
  }
  modoAutomatico = memoria.getBool("auto", false);
  Serial.printf("Comodo: %s | Limite: %.1f C | Ar: %d C | Modo: %s\n",
                COMODO, temperaturaDesejada, temperaturaAr,
                modoAutomatico ? "AUTO" : "MANUAL");

  pinMode(PINO_LED, OUTPUT);
  digitalWrite(PINO_LED, LOW);  // comeca com o ar desligado

  emissorIR.begin();
  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
  ultimaTentativaWifi = millis();

  espClient.setCACert(CA_CERT);  // so aceita o broker com certificado valido
  mqtt.setServer(MQTT_BROKER, MQTT_PORTA);
  mqtt.setCallback(aoReceberMensagem);
}

// -----------------------------------------------------
// loop(): roda sem parar; cada funcao decide se e a hora dela
// -----------------------------------------------------
void loop() {
  verificarWifi();
  verificarMqtt();
  mqtt.loop();   // processa mensagens recebidas e mantem a conexao
  lerSensor();
}
