// =====================================================
// TESTE DO RECEPTOR IR - ler o sinal do controle do ar
//
// Ligacao do receptor:
//   VCC (+)        -> 3V3 do ESP32
//   GND (-)        -> GND
//   OUT / S / DATA -> GPIO 7
//
// Como usar:
// 1. Grave e abra o Serial Monitor (115200).
// 2. Aponte o controle para o receptor (uns 20 cm) e aperte
//    ON/OFF uma vez. Espere aparecer o resultado.
// 3. Copie TUDO o que apareceu e mande para analise.
// =====================================================
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRutils.h>
#include <IRac.h>
#include <IRtext.h>

const uint16_t PINO_RECEPTOR = 7;

// Sinais de ar-condicionado sao longos: buffer grande
// e tempo de espera maior que o padrao
const uint16_t TAMANHO_BUFFER = 1024;
const uint8_t  TEMPO_ESPERA   = 50;  // ms

IRrecv receptor(PINO_RECEPTOR, TAMANHO_BUFFER, TEMPO_ESPERA, true);
decode_results resultado;

void setup() {
  Serial.begin(115200);
  delay(1500);
  receptor.setTolerance(25);
  receptor.enableIRIn();
  Serial.println("\n=== TESTE DO RECEPTOR IR ===");
  Serial.println("Aponte o controle do ar para o receptor e aperte ON/OFF.");
}

void loop() {
  if (receptor.decode(&resultado)) {
    Serial.println("\n================ SINAL RECEBIDO ================");

    // Protocolo, quantidade de bits e codigo
    Serial.print(resultToHumanReadableBasic(&resultado));

    // Se for um protocolo de ar conhecido, mostra as configuracoes
    String ar = IRAcUtils::resultAcToString(&resultado);
    if (ar.length()) Serial.println("Configuracao do ar: " + ar);

    // Sinal bruto (serve para repetir exatamente igual)
    Serial.println(resultToSourceCode(&resultado));
    Serial.println("================================================");

    receptor.resume();  // pronto para o proximo sinal
  }
}
