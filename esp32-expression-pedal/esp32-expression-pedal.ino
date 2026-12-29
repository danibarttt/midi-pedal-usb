// Pedale di espressione MIDI via cavo USB con ESP32 e display OLED 0,96" I2C
// Libreria necessaria (Gestione librerie di Arduino IDE):
//   - "U8g2" di olikraus
//
// La scheda (ESP32-WROOM-32) non ha USB nativo: i messaggi MIDI escono come
// byte MIDI standard sulla porta seriale USB (115200 baud) e vengono
// trasformati in una porta MIDI virtuale di macOS dal piccolo bridge
// "tools/midi-bridge/bridge.py", che gira sul Mac.
// Il bridge invia anche un heartbeat (0xF8) ogni 500 ms: quando il firmware
// lo riceve capisce di essere collegato e il display mostra lo stato del wah.
//
// Collegamenti (ESP32 DevKit classico):
//   potenziometro estremo 1 -> 3V3
//   potenziometro estremo 2 -> GND
//   potenziometro cursore   -> GPIO34
//   consigliato: condensatore da 100 nF tra GPIO34 e GND
//   display OLED: GND -> GND, VCC -> 3V3, SDA -> GPIO21, SCL -> GPIO22

#include <U8g2lib.h>
#include <Wire.h>

// Se lo schermo resta nero o l'immagine e' spostata, il controller potrebbe
// essere un SH1106: sostituisci la riga sotto con
// U8G2_SH1106_128X64_NONAME_F_HW_I2C display(U8G2_R0, U8X8_PIN_NONE);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(U8G2_R0, U8X8_PIN_NONE);

const int PIN_PEDALE = 34;      // ADC1, solo ingresso
const int MIDI_CHANNEL = 0;     // canale 1 (la libreria conta da 0)
const int MIDI_CC = 11;         // CC 11 = Expression
const int MIDI_CC_WAH = 20;     // CC per accendere/spegnere il wah (parametro "Wah Bypass" di AmpliTube)
// In AmpliTube "Wah Bypass" e' invertito rispetto allo stato del wah:
// 0 = non bypassato (wah acceso), 127 = bypassato (wah spento).
const int VALORE_WAH_ON = 0;
const int VALORE_WAH_OFF = 127;
const unsigned long TEMPO_ZERO_WAH = 1000; // ms a fondo corsa prima di spegnere
const int SOGLIA_FONDO = 1;     // valore MIDI considerato fondo corsa
// Il bridge sul Mac manda un heartbeat ogni 500 ms: se non arriva nulla per
// questo tempo si considera il pedale scollegato (bridge non attivo).
const unsigned long TIMEOUT_HEARTBEAT = 2000;

// Calibrazione: leggi min e max sul display muovendo il pedale
// tutto su e tutto giu, poi scrivili qui
int ADC_MIN = 0;
int ADC_MAX = 3825;
const bool INVERTI = false;     // true se il pedale funziona al contrario

float filtrato = 0;
int ultimoValore = -1;
int valore = 0;
unsigned long ultimoDisegno = 0;

// Stato del wah: si spegne dopo >1 s a fondo corsa e si riaccende appena
// il pedale esce dal fondo corsa (auto-engage)
bool wahAttivo = true;
bool inviatoStatoWah = false;
bool inZero = false;
bool zeroGiaTrig = false;
unsigned long inizioZero = 0;
// Gestione connessione: rinvia lo stato del wah poco dopo il collegamento
// (il primo messaggio puo' andare perso mentre il bridge si aggancia).
bool connessoPrec = false;
bool reinvioStatoWah = false;
unsigned long oraConnessione = 0;
// Istante dell'ultimo byte ricevuto dal Mac (heartbeat del bridge)
unsigned long ultimoHeartbeat = 0;

// Invia un Control Change come byte MIDI standard (3 byte) sulla seriale USB
void inviaCC(int cc, int v) {
  Serial.write((uint8_t)(0xB0 | MIDI_CHANNEL));
  Serial.write((uint8_t)cc);
  Serial.write((uint8_t)v);
}

// Il pedale e' collegato se il bridge sul Mac sta inviando gli heartbeat
bool leggiConnessione() {
  while (Serial.available() > 0) {
    Serial.read();
    ultimoHeartbeat = millis();
  }
  return ultimoHeartbeat != 0 && (millis() - ultimoHeartbeat) < TIMEOUT_HEARTBEAT;
}

void disegna(bool connesso) {
  char buf[16];
  display.clearBuffer();

  // Se il cavo/bridge non e' collegato mostra solo lo stato USB
  if (!connesso) {
    display.setFont(u8g2_font_6x10_tf);
    display.drawStr(25, 36, "USB: in attesa");
    display.sendBuffer();
    return;
  }

  // Stato del wah in grande
  display.setFont(u8g2_font_10x20_tf);
  display.drawStr(0, 38, wahAttivo ? "ACCESO" : "SPENTO");

  // Valore MIDI corrente in piccolo (solo se il wah e' acceso)
  display.setFont(u8g2_font_6x10_tf);
  if (wahAttivo) {
    snprintf(buf, sizeof(buf), "MIDI %d", valore);
  } else {
    snprintf(buf, sizeof(buf), "MIDI --");
  }
  display.drawStr(0, 60, buf);

  display.sendBuffer();
}

void setup() {
  Serial.begin(115200);

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_PEDALE, ADC_11db);
  filtrato = analogRead(PIN_PEDALE);

  display.begin();
  display.setBusClock(400000);
}

void loop() {
  // Media mobile esponenziale per eliminare il tremolio
  int grezzo = analogRead(PIN_PEDALE);
  filtrato = filtrato * 0.85f + grezzo * 0.15f;

  int f = (int)filtrato;

  if (ADC_MAX > ADC_MIN) {
    valore = map(f, ADC_MIN, ADC_MAX, 0, 127);
  } else {
    // Evita la divisione per zero di map() se la calibrazione non e' valida
    valore = 0;
  }
  valore = constrain(valore, 0, 127);
  if (INVERTI) valore = 127 - valore;
  // Aggancia a 0 i valori minimi: evita che il rumore dell'ADC a fondo corsa
  // invii CC 11 a raffica (0/1), cosa che confonde il MIDI Learn di AmpliTube
  if (valore <= SOGLIA_FONDO) valore = 0;

  bool connesso = leggiConnessione();
  unsigned long ora = millis();
  if (connesso && !connessoPrec) {
    oraConnessione = ora;
    reinvioStatoWah = true;
  }
  connessoPrec = connesso;

  // Auto-engage del wah: appena il pedale esce dal fondo corsa (valore > 0)
  // invia SEMPRE CC20 = ON (0), anche se lo stato interno e' gia' ON: cosi'
  // il ricevitore non resta disallineato se ha perso un messaggio.
  // Restando a fondo corsa per piu' di 1 secondo invia CC20 = OFF (127).
  if (valore > 0) {
    bool uscitaDaZero = inZero;
    inZero = false;
    zeroGiaTrig = false;
    if (!wahAttivo || uscitaDaZero) {
      wahAttivo = true;
      if (connesso) {
        inviaCC(MIDI_CC_WAH, VALORE_WAH_ON);
        inviatoStatoWah = true;
      }
    }
  } else {
    if (!inZero) {
      inZero = true;
      inizioZero = ora;
      zeroGiaTrig = false;
    } else if (!zeroGiaTrig && ora - inizioZero >= TEMPO_ZERO_WAH) {
      zeroGiaTrig = true;
      if (wahAttivo) {
        wahAttivo = false;
        if (connesso) {
          inviaCC(MIDI_CC_WAH, VALORE_WAH_OFF);
          inviatoStatoWah = true;
        }
      }
    }
  }

  if (!connesso) {
    // Alla riconnessione rimanda subito il valore corrente e lo stato del wah
    ultimoValore = -1;
    inviatoStatoWah = false;
  } else {
    if (valore != ultimoValore) {
      inviaCC(MIDI_CC, valore);
      ultimoValore = valore;
    }
    if (!inviatoStatoWah) {
      inviaCC(MIDI_CC_WAH, wahAttivo ? VALORE_WAH_ON : VALORE_WAH_OFF);
      inviatoStatoWah = true;
    }
    // Rinvia stato e posizione 500 ms dopo la connessione, per essere sicuri
    // che il bridge sia pronto a inoltrare i messaggi alla porta MIDI virtuale.
    if (reinvioStatoWah && ora - oraConnessione > 500) {
      inviaCC(MIDI_CC_WAH, wahAttivo ? VALORE_WAH_ON : VALORE_WAH_OFF);
      inviaCC(MIDI_CC, valore);
      ultimoValore = valore;
      inviatoStatoWah = true;
      reinvioStatoWah = false;
    }
  }

  // Il display si aggiorna ogni 60 ms per non rallentare l'invio MIDI
  if (ora - ultimoDisegno > 60) {
    disegna(connesso);
    ultimoDisegno = ora;
  }

  delay(5);
}
