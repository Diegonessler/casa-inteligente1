// =====================================================
// TESTE DO LED INFRAVERMELHO (usando o proprio receptor)
//
// O ESP32 manda o codigo de LIGAR do ar pelo LED IR (GPIO 5)
// e o receptor (GPIO 7) tenta ler. Se o receptor ler o mesmo
// codigo, o LED esta funcionando.
//
// Monte: dobre o LED IR para ficar APONTADO para o receptor,
// a uns 5 cm. Depois teste afastando aos poucos.
// =====================================================
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRrecv.h>
#include <IRutils.h>

const uint16_t PINO_IR       = 5;
const uint16_t PINO_RECEPTOR = 7;
const uint64_t CODIGO_LIGAR  = 0xB2BF40;  // lido do controle do ar

IRsend emissor(PINO_IR);
IRrecv receptor(PINO_RECEPTOR, 1024, 50, true);
decode_results resultado;

void setup() {
  Serial.begin(115200);
  delay(1500);
  emissor.begin();
  receptor.setTolerance(25);
  receptor.enableIRIn();
  Serial.println("\n=== TESTE DO LED IR (com o receptor) ===");
}

void loop() {
  Serial.print("\nEnviando COOLIX 0xB2BF40... ");
  emissor.sendCOOLIX(CODIGO_LIGAR);
  delay(300);

  if (receptor.decode(&resultado)) {
    if (resultado.decode_type == decode_type_t::COOLIX && resultado.value == CODIGO_LIGAR) {
      Serial.println("RECEBIDO CERTO! O LED esta funcionando.");
    } else {
      Serial.printf("recebeu algo diferente: %s 0x%llX\n",
                    typeToString(resultado.decode_type).c_str(),
                    (unsigned long long)resultado.value);
    }
    receptor.resume();
  } else {
    Serial.println("NADA recebido.");
  }
  delay(3000);
}
