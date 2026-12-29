# AGENTS.md — Pedale di espressione MIDI USB (ESP32)

Informazioni vitali sul progetto, l'hardware, il firmware e il debug già fatto.
Leggere prima di modificare qualsiasi cosa.

## Progetto

- Firmware per ESP32 che legge un pedale di espressione (M-Audio EX-P, pot 10k)
  e invia la posizione come **MIDI CC 11 (Expression), canale 1, 0-127** via
  **cavo USB** (nessun Bluetooth: il pedale prima era BLE, ora è wired).
- L'ESP32-WROOM-32 **non ha USB nativo** (la micro-USB passa da un chip
  USB-seriale): il firmware scrive byte MIDI standard (`0xB0 <cc> <valore>`)
  sulla seriale USB a 115200 baud, e un bridge Python sul Mac
  (`tools/midi-bridge/bridge.py`) li inoltra a una **porta MIDI virtuale
  macOS** chiamata `Pedale Expr` (CoreMIDI, visibile ad AmpliTube e MIDI
  Monitor). Il bridge gira come LaunchAgent `com.daniele.pedale-midi`
  (parte al login, si ricollega da solo alla scheda), log in
  `~/Library/Logs/pedale-midi-bridge.log`.
- Il bridge manda un heartbeat `0xF8` alla scheda ogni 500 ms: il firmware
  considera "collegato" se ha ricevuto un byte negli ultimi 2000 ms.
- Display OLED 0,96" I2C 128x64 (SSD1306, 0x3C, funziona col driver SSD1306
  di U8g2): se bridge non attivo mostra solo `USB: in attesa`; se collegato
  mostra stato wah in grande (`ACCESO` / `SPENTO`) e valore MIDI corrente in
  piccolo (`MIDI 64`, oppure `MIDI --` se spento), senza stato collegamento.
- Ricevente: MacBook, **AmpliTube 5 standalone**, controllo wah via MIDI Learn.
- Repo GitHub: https://github.com/danibarttt/midi-pedal-usb (branch `main`,
  account `danibarttt`). In precedenza si chiamava `midi-pedal-bt`
  (versione Bluetooth, abbandonata).
- Cartella locale: `/Users/daniele/Dev/midi-pedal-usb`.
- Sketch principale: `esp32-expression-pedal/esp32-expression-pedal.ino`.
- Bridge: `tools/midi-bridge/` (`bridge.py`, `run.sh`, `install.sh`,
  `requirements.txt`).
- Utente: Daniele, italiano; rispondere in italiano. Commenti e README in
  italiano.

## Hardware e cablaggio (NON cambiare i pin)

Board: LAFVIN ESP32 ESP-WROOM-32 DevKit, 30 pin, micro-USB, alimentata e
collegata al MacBook con un cavo micro-USB **dati** (non più power bank).

| Collegamento | Pin ESP32 |
| --- | --- |
| Display OLED VCC | 3V3 |
| Display OLED GND | GND |
| Display OLED SDA | GPIO21 |
| Display OLED SCL | GPIO22 |
| Potenziometro cursore (filo **rosso**) | GPIO34 (ADC1_CH6, input only) |
| Potenziometro estremo (filo **bianco**) | 3V3 |
| Potenziometro estremo (filo **nero**) | GND |
| Condensatore 100 nF (opzionale) | GPIO34–GND |

- I colori sono quelli del cavo del pedale di Daniele: **rosso = cursore**,
  bianco = 3V3, nero = GND. Verificato funzionante.
- Il display inizialmente restava nero per un **cavo/jumper difettoso**, non
  per il codice: dopo la sostituzione ha funzionato subito con SSD1306 0x3C.
- La scansione I2C va fatta con `Wire.begin(21, 22)` e una write di almeno
  1 byte (`Wire.write(0x00)`) oppure con `Wire.endTransmission()` dopo write;
  un probe vuoto su core 3.x può dare risultati strani.
- Se il display resta nero/immagine spostata, l'alternativa è il driver SH1106
  (riga commentata nello sketch).
- Chip verificato con esptool: **ESP32-D0WD-V3 rev 3.1**, 4 MB flash, MAC
  `4c:c3:82:e2:ec:90`. Porta seriale: `/dev/cu.usbserial-0001` (CP2102).

## Ambiente e versioni testate

- macOS (arm64), `arduino-cli` 1.6.1 (Homebrew)
- Core `esp32:esp32` **3.3.12** (FQBN `esp32:esp32:esp32`, ESP32 Dev Module)
- Libreria `U8g2` **2.36.19** (unica libreria del firmware; BLE MIDI e
  NimBLE-Arduino non servono più)
- Bridge: Python 3.9 di sistema, `pyserial` 3.5, `python-rtmidi` 1.5.8 in
  `tools/midi-bridge/.venv` (ignorato da git)
- Le versioni sono pinnate anche in `esp32-expression-pedal/sketch.yaml`
  (profilo `pedale`).
- Lo sketch compila senza errori né warning con core 3.3.12: **non** serve
  downgrade a 2.0.17.

## Comandi

Porta seriale attuale della scheda: `/dev/cu.usbserial-0001` (verificare con
`arduino-cli board list`).

```bash
# compila
cd /Users/daniele/Dev/midi-pedal-usb
arduino-cli compile --fqbn esp32:esp32:esp32 esp32-expression-pedal

# carica
arduino-cli upload -p /dev/cu.usbserial-0001 --fqbn esp32:esp32:esp32 esp32-expression-pedal

# bridge: avvio manuale (il servizio LaunchAgent parte già da solo)
tools/midi-bridge/run.sh

# installa/riavvia il servizio LaunchAgent (venv + plist in ~/Library/LaunchAgents)
tools/midi-bridge/install.sh

# verifica stato servizio e log
launchctl list | grep pedale
tail -f ~/Library/Logs/pedale-midi-bridge.log
```

Dopo l'upload la scheda si riavvia: il bridge perde la seriale per qualche
secondo e si ricollega da solo, il firmware rivede l'heartbeat e mostra di
nuovo lo stato del wah. Suite di test non serve riconnettersi a nulla a mano.

### Monitor seriale (attenzione)

**Ora la porta seriale è occupata dal bridge** (che la apre con
`dtr=False, rts=False`). Per leggere/scrivere a mano va prima fermato il
servizio:

```bash
launchctl unload -w ~/Library/LaunchAgents/com.daniele.pedale-midi.plist   # ferma
launchctl load -w ~/Library/LaunchAgents/com.daniele.pedale-midi.plist     # riavvia
```

`arduino-cli monitor` in background/non-TTY non ha prodotto output utile e il
leggere/scrivere sulla seriale è influenzato da DTR/RTS. Metodo affidabile:
pyserial in `/tmp/venvser` (venv creato con `pip install pyserial`), aprire la
porta e impostare `dtr`/`rts`; le combinazioni che hanno funzionato sono
`dtr=False, rts=False` e `dtr=True, rts=True` a seconda del momento (se esce
garbage, riprovare con l'altra o resettare). Gli sketch di test devono stampare
in loop, non una sola volta in setup.

Script di lettura usato spesso:

```python
import serial, time
s = serial.Serial('/dev/cu.usbserial-0001', 115200, timeout=0.2)
s.dtr = False; s.rts = False
time.sleep(0.5); s.reset_input_buffer(); time.sleep(1.5)
print(s.read(8000).decode(errors='replace')); s.close()
```

## Comportamento del firmware attuale

- Calibrazione attuale: `ADC_MIN = 0`, `ADC_MAX = 3825`, `INVERTI = false`.
  Valori misurati sul pedale: `min 0`, fondo corsa raw oscillante 3828-3832.
  Con `ADC_MAX = 3828` il valore oscillava 126/127 per il troncamento di
  `filtrato`; con 3825 si stabilizza su 127.
- Filtro: media mobile esponenziale `0.85 * vecchio + 0.15 * nuovo`; `f =
  (int)filtrato`.
- `map()` protetta contro `ADC_MAX <= ADC_MIN` (evita divisione per zero).
- I valori MIDI <= 1 vengono agganciati a 0 (`valore = 0`) per evitare raffiche
  CC 11 0/1 dovute al rumore ADC a fondo corsa (questo confondeva il MIDI
  Learn di AmpliTube).
- **CC 11** (Expression) canale 1 inviato solo quando cambia; alla riconnessione
  viene reinviato subito il valore corrente (`ultimoValore = -1` quando
  disconnesso).
- **Auto-engage wah (bypass)** su **CC 20** canale 1, assegnato in AmpliTube
  al parametro **Wah Bypass** (CONTROL → CONTROL CHANGE → PRESET, riga
  `Wah Bypass`, CC 20, Receive Channel 1, min 0% max 100%).
  **CC 20 = 0 → wah acceso**, **CC 20 = 127 → wah spento** (quindi
  `VALORE_WAH_ON = 0`, `VALORE_WAH_OFF = 127`).
  - Appena il pedale esce dal fondo corsa (valore > 0) il firmware invia
    **sempre** CC 20 = 0 (anche se lo stato interno è già ON), così il
    ricevitore non resta disallineato se perde un messaggio.
  - Restando a fondo corsa (valore 0) per più di **1000 ms** invia
    CC 20 = 127 (spento).
  - Alla connessione (rilevata dall'heartbeat del bridge) invia subito lo
    stato e lo **rinvia dopo 500 ms**, perché il bridge/MIDI virtuale potrebbe
    agganciarsi un attimo dopo.
  - Al boot il wah parte ON; se il pedale è già a 0 dopo 1 s si spegne, e si
    riaccende al primo movimento.
  - Display: se bridge non attivo solo `USB: in attesa`; se collegato
    `ACCESO`/`SPENTO` in grande e `MIDI <valore>` in piccolo se acceso
    (`MIDI --` se spento).
- Display ridisegnato ogni ~60 ms; loop con `delay(5)`; nessun overflow noto.
- Non serve più nessun `delay` tra CC 20 e CC 11 (era un problema solo delle
  notifiche BLE); i byte vanno in fila sulla seriale.

## Bridge macOS: cose imparate

- `rtmidi.MidiOut().open_virtual_port("Pedale Expr")`: in python-rtmidi 1.5.8
  `rtmidi.midiutil.open_midioutput()` **non** accetta `virtual=True`, usare
  `open_virtual_port` direttamente.
- La porta virtuale CoreMIDI esiste solo finché il bridge è vivo; AmpliTube la
  vede tra i MIDI Input anche come `ANY`.
- Apertura seriale **senza resettare la scheda**: `dsrdtr=False, rtscts=False`
  e poi `dtr=False; rts=False` (come per il monitor). Se si alza DTR/RTS si
  manda l'ESP32 in reset/bootloader.
- Alla prima apertura la scheda può emettere byte di boot non MIDI: il parser
  ignora tutto finché non vede uno status byte `0xB0-0xBF` (i real-time
  `0xF8-0xFF` sono ignorati).
- Test fatto: bridge in esecuzione + `rtmidi.MidiIn` che apre `Pedale Expr`;
  mandando SIGSTOP/SIGCONT al bridge per >2 s il firmware vede cadere e
  tornare l'heartbeat e reinvia CC 20 e CC 11 (verificato: `[176,20,127]`,
  `[176,11,0]`).
- Se il display resta `USB: in attesa`: controllare
  `launchctl list | grep pedale` e `~/Library/Logs/pedale-midi-bridge.log`.

## AmpliTube 5 / macOS: cose imparate

- In AmpliTube 5: **AUDIO/MIDI → MIDI Input = ANY** funziona (oppure
  `Pedale Expr`).
- MIDI Learn del pedale: tasto destro sul controllo → Learn / pannello
  CONTROL; muovendo il pedale si impara il **CC 11** e il wah segue (verificato
  funzionante).
- **Problema MIDI Learn del CC 20**: AmpliTube cattura il primo CC che arriva;
  muovendo il pedale arriva subito il CC 11 e Learn si chiude. Per imparare il
  CC 20 usare lo sketch temporaneo **`tools/learn_cc20`** (invia solo CC 20
  via seriale, 127/0 alternati ogni 1 s, nessun CC 11; display spento), poi
  fare Learn aspettando 2-3 s senza toccare il pedale, **salvare il preset di
  AmpliTube** (le assegnazioni MIDI sono legate al preset!), e ricaricare il
  firmware principale. Comandi:
  ```bash
  arduino-cli compile --fqbn esp32:esp32:esp32 tools/learn_cc20
  arduino-cli upload -p /dev/cu.usbserial-0001 --fqbn esp32:esp32:esp32 tools/learn_cc20
  ```
- Il selettore `AUTO / ON / OFF` del modello di wah in AmpliTube è un controllo
  a **3 stati** (AUTO = posizione centrale): assegnandogli il CC 20 la levetta
  finisce in mezzo, non su OFF. Non è un bypass a due stati. Il bypass vero è
  nella catena/pannello CONTROL ("Bypass").
- MIDI Monitor (Snoize, `brew install --cask midi-monitor`) usato per verificare
  CC 11 e CC 20: funziona, la porta `Pedale Expr` è condivisa tra app.
- **Assegnazione confermata da screenshot AmpliTube** (Impostazioni → CONTROL →
  CONTROL CHANGE → PRESET, Receive Channel 1):
  - `Wah Wah` → CC 11, Min 0%, Max 100%, Curve 5, Latch OFF
  - `Wah Bypass` → CC 20, Min 0%, Max 100%, Curve 5, Latch OFF
  - `Wah Bypass` è **invertito**: 0% = non bypassato (wah acceso),
    100% = bypassato (wah spento). Per questo il firmware invia **0 = ON** e
    **127 = OFF**.
  - Nella finestra CONTROL CHANGE c'è il pulsante **LEARN** in basso a
    sinistra; le assegnazioni per-preset sono sotto la sotto-scheda **PRESET**
    (GLOBAL è l'altra).
- **Skill Pi per riconfigurare il bypass**: `.pi/skills/wah-bypass/SKILL.md`
  (comando `/skill:wah-bypass`), con guida utente e procedura completa;
  include il trucco dello sketch `tools/learn_cc20` per il MIDI Learn del
  CC 20 e il ripristino del firmware principale.

## Stato attuale / TODO

- Firmware principale completo e funzionante: lettura pedale, calibrazione,
  display, MIDI via USB seriale + bridge macOS (porta virtuale `Pedale Expr`),
  CC 11 wah, auto-engage wah su CC 20 (0 = ON, 127 = OFF).
- Transizione BLE → USB completata: rimossi `ESP32-BLE-MIDI` e
  `NimBLE-Arduino` da sketch e `sketch.yaml`; repo rinominato
  `midi-pedal-usb`.
- Assegnazione AmpliTube verificata: PRESET controlla `Wah Wah` = CC 11 e
  `Wah Bypass` = CC 20. Il preset AmpliTube va salvato dopo ogni modifica.
- Bridge installato come LaunchAgent sul Mac di Daniele
  (`com.daniele.pedale-midi`): parte da solo al login.
- Non ancora fatto: enclosure 3D (fuori ambito finché non richiesto; servono
  misure col calibro), uso prolungato.
- Dopo modifiche al codice: compilare, ricaricare, aggiornare README,
  committare e pushare su `main`.

## Troubleshooting rapido

- Display nero: quasi sempre cavo/jumper del display difettoso o VCC/GND
  invertiti; verificare scan I2C (deve trovare 0x3C su SDA=21/SCL=22).
- Display acceso ma valore MIDI fermo: filo del potenziometro allentato
  (rosso su GPIO34, bianco 3V3, nero GND); controllare i fili con USB staccata.
- `USB: in attesa`: il bridge non gira o non vede la porta. Controllare
  `launchctl list | grep pedale`, il log `~/Library/Logs/pedale-midi-bridge.log`,
  e che il cavo USB sia **dati** (non solo ricarica).
- In AmpliTube non compare `Pedale Expr`: bridge non attivo oppure AmpliTube
  era già aperto prima del bridge (riavviare AmpliTube o impostare MIDI Input
  su ANY).
- Bypass che commuta da solo: è lo sketch `tools/learn_cc20` caricato; ricaricare
  il firmware principale.
- Upload fallito / porta occupata: fermare il LaunchAgent
  (`launchctl unload -w ~/Library/LaunchAgents/com.daniele.pedale-midi.plist`)
  e ricaricarlo dopo.
