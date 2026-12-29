// Sketch temporaneo: invia solo CC 20 (nessun CC 11) via seriale USB,
// per il MIDI Learn del Wah Bypass in AmpliTube. Display spento: e' normale.
// I byte MIDI vengono inoltrati alla porta MIDI virtuale dal bridge
// tools/midi-bridge/bridge.py (deve essere in esecuzione sul Mac).

void setup() {
  Serial.begin(115200);
  delay(300);
}

void loop() {
  static unsigned long ultimo = 0;
  static int stato = 0;
  if (millis() - ultimo > 1000) {
    ultimo = millis();
    stato = !stato;
    int v = stato ? 127 : 0;
    Serial.write((uint8_t)0xB0); // Control Change, canale 1
    Serial.write((uint8_t)20);
    Serial.write((uint8_t)v);
  }
  delay(10);
}
