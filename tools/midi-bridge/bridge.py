#!/usr/bin/env python3
"""Bridge seriale -> MIDI virtuale per il pedale di espressione ESP32 (USB).

L'ESP32-WROOM-32 non ha USB nativo: sulla porta seriale del cavo USB invia i
messaggi MIDI come byte standard (Control Change, 3 byte). Questo script:

  * apre la porta seriale della scheda (senza resettarla: DTR/RTS disattivati);
  * legge i byte, riconosce i messaggi MIDI e li inoltra a una porta MIDI
    virtuale di macOS chiamata "Pedale Expr" (visibile ad AmpliTube e a
    MIDI Monitor);
  * manda alla scheda un heartbeat (0xF8, MIDI clock, ignorato dagli altri)
    ogni 500 ms: il firmware lo usa per capire di essere collegato e mostra
    lo stato del wah invece di "USB: in attesa".

Si può avviare a mano (`bridge.py`) o come servizio LaunchAgent tramite
`install.sh` (parte da solo a ogni login e si ricollega da solo quando la
scheda viene staccata/riattaccata).
"""

import glob
import os
import sys
import time

import rtmidi
import serial

NOME_PORTA_MIDI = "Pedale Expr"
BAUD = 115200
INTERVALLO_HEARTBEAT = 0.5   # secondi
PAUSA_SCANSIONE = 1.0        # secondi tra un tentativo e l'altro di apertura
HEARTBEAT = 0xF8

# Porte seriali tipiche delle schede ESP32 DevKit su macOS
MOTIVI_PORTA = (
    "/dev/cu.usbserial*",     # CP2102
    "/dev/cu.wchusbserial*",  # CH340
    "/dev/cu.SLAB_USBtoUART*",
    "/dev/cu.usbmodem*",
)


def log(msg):
    print(time.strftime("%H:%M:%S"), msg, flush=True)


def trova_porta():
    for motivo in MOTIVI_PORTA:
        for porta in sorted(glob.glob(motivo)):
            return porta
    return None


def apri_porta(porta):
    # dsrdtr/rtscts disattivati e DTR/RTS a False: evita di resettare la
    # scheda (e di mandarla in bootloader) all'apertura della seriale.
    ser = serial.Serial()
    ser.port = porta
    ser.baudrate = BAUD
    ser.timeout = 0.05
    ser.dsrdtr = False
    ser.rtscts = False
    ser.open()
    ser.dtr = False
    ser.rts = False
    ser.reset_input_buffer()
    return ser


class ParserMIDI:
    """Riconosce i Control Change (0xB0-0xBF) in un flusso di byte."""

    def __init__(self):
        self.stato = 0        # 0: attesa status, 1: atteso controller, 2: atteso valore
        self.status = 0
        self.controller = 0

    def alimenta(self, byte):
        if byte & 0x80:
            # Nuovo status byte (o real-time 0xF8-0xFF, ignorato)
            if (byte & 0xF0) == 0xB0:
                self.status = byte
                self.stato = 1
            else:
                self.stato = 0
            return None
        if self.stato == 1:
            self.controller = byte
            self.stato = 2
            return None
        if self.stato == 2:
            self.stato = 0
            return (self.status, self.controller, byte)
        return None


def main():
    midiout = rtmidi.MidiOut()
    midiout.open_virtual_port(NOME_PORTA_MIDI)
    log(f"porta MIDI virtuale creata: {NOME_PORTA_MIDI}")

    ser = None
    parser = ParserMIDI()
    ultimo_heartbeat = 0.0

    try:
        while True:
            if ser is None:
                porta = trova_porta()
                if porta is None:
                    time.sleep(PAUSA_SCANSIONE)
                    continue
                try:
                    ser = apri_porta(porta)
                    parser = ParserMIDI()
                    ultimo_heartbeat = 0.0
                    log(f"collegato a {porta}")
                except (serial.SerialException, OSError) as e:
                    log(f"impossibile aprire {porta}: {e}")
                    time.sleep(PAUSA_SCANSIONE)
                    continue

            try:
                dati = ser.read(64)
                for b in dati:
                    messaggio = parser.alimenta(b)
                    if messaggio is not None:
                        midiout.send_message(list(messaggio))
            except (serial.SerialException, OSError) as e:
                log(f"seriale persa ({e}), riprovo")
                try:
                    ser.close()
                except Exception:
                    pass
                ser = None
                time.sleep(PAUSA_SCANSIONE)
                continue

            adesso = time.time()
            if adesso - ultimo_heartbeat >= INTERVALLO_HEARTBEAT:
                ultimo_heartbeat = adesso
                try:
                    ser.write(bytes([HEARTBEAT]))
                except (serial.SerialException, OSError) as e:
                    log(f"heartbeat fallito ({e}), riprovo")
                    try:
                        ser.close()
                    except Exception:
                        pass
                    ser = None
                    time.sleep(PAUSA_SCANSIONE)
    except KeyboardInterrupt:
        pass
    finally:
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass
        midiout.close_port()
        log("uscito")


if __name__ == "__main__":
    sys.exit(main())
