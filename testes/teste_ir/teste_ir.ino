// =====================================================
// TESTE DO INFRAVERMELHO - descobrir o protocolo do ar
// Controle remoto: R51E/BG (Electrolux / familia Midea)
//
// Como usar:
// 1. Grave e ligue o ESP32 a 30-50 cm do ar, com o LED
//    apontado para o receptor (perto do display do ar).
// 2. Inicie um cronometro NO MESMO MOMENTO em que ligar.
// 3. Cada tentativa dura 15 s: LIGAR no inicio, DESLIGAR 10 s depois.
//    Tentativa N comeca em 5 + (N-1) x 15 segundos.
// 4. Anote o tempo em que o ar apitou ou ligou.
// =====================================================
#include <IRremoteESP8266.h>
#include <IRac.h>
#include <IRutils.h>

const uint16_t PINO_IR = 5;  // mesmo pino do LED infravermelho

IRac ar(PINO_IR);

const decode_type_t PROTOCOLOS[] = {
  decode_type_t::COOLIX,        //  1 -> 0:05
  decode_type_t::MIDEA,         //  2 -> 0:20
  decode_type_t::GREE,          //  3 -> 0:35
  decode_type_t::ELECTRA_AC,    //  4 -> 0:50
  decode_type_t::TCL112AC,      //  5 -> 1:05
  decode_type_t::KELVINATOR,    //  6 -> 1:20
  decode_type_t::HAIER_AC,      //  7 -> 1:35
  decode_type_t::LG,            //  8 -> 1:50
  decode_type_t::SAMSUNG_AC,    //  9 -> 2:05
  decode_type_t::WHIRLPOOL_AC   // 10 -> 2:20
};
const int TOTAL = sizeof(PROTOCOLOS) / sizeof(PROTOCOLOS[0]);

// LED colorido da placa (se existir): verde = LIGAR, vermelho = DESLIGAR
void corPlaca(uint8_t r, uint8_t g, uint8_t b) {
#ifdef RGB_BUILTIN
  rgbLedWrite(RGB_BUILTIN, r, g, b);
#endif
}

void enviar(decode_type_t protocolo, bool ligar) {
  ar.next.protocol = protocolo;
  ar.next.model    = -1;
  ar.next.power    = ligar;
  ar.next.mode     = stdAc::opmode_t::kCool;
  ar.next.celsius  = true;
  ar.next.degrees  = 22;
  ar.next.fanspeed = stdAc::fanspeed_t::kAuto;
  ar.next.swingv   = stdAc::swingv_t::kOff;
  ar.next.swingh   = stdAc::swingh_t::kOff;
  ar.next.light    = true;
  ar.next.beep     = true;
  ar.next.econo    = false;
  ar.next.filter   = false;
  ar.next.turbo    = false;
  ar.next.quiet    = false;
  ar.next.clean    = false;
  ar.next.sleep    = -1;
  ar.next.clock    = -1;
  ar.sendAc();
}

void setup() {
  Serial.begin(115200);
  corPlaca(0, 0, 0);
  delay(5000);  // tempo de posicionar; a tentativa 1 comeca em 0:05
}

void loop() {
  for (int i = 0; i < TOTAL; i++) {
    String nome = typeToString(PROTOCOLOS[i]);

    Serial.printf("\nTentativa %d (%s) -> LIGAR\n", i + 1, nome.c_str());
    corPlaca(0, 40, 0);
    enviar(PROTOCOLOS[i], true);
    delay(10000);

    Serial.printf("Tentativa %d (%s) -> DESLIGAR\n", i + 1, nome.c_str());
    corPlaca(40, 0, 0);
    enviar(PROTOCOLOS[i], false);
    delay(5000);
    corPlaca(0, 0, 0);
  }
  Serial.println("\n--- Fim da rodada. Recomecando ---");
  delay(5000);
}
