# ESP32-Drucker für die Einkaufsliste (Heltec WiFi Kit 32 oder ESP32-C3 Mini)

Der Heltec verbindet sich mit dem WLAN, holt die Einkaufsliste aus demselben GitHub-Gist wie die Web-App, zeigt die offenen Artikel auf dem OLED und druckt sie auf den Bluetooth-Thermodrucker **X5**.

## Drucken auslösen

| Auslöser | Aktion |
|---|---|
| **PRG-Taste kurz** | offene Artikel der angezeigten Liste drucken |
| **PRG-Taste doppelt** | zur nächsten Liste wechseln |
| **PRG-Taste lang (2 s)** | Liste sofort neu laden |
| Externer Taster (optional, zwischen Pin und GND) | wie PRG |
| Web-App: **„Auf ESP32-Drucker drucken“** | Druckauftrag über den Gist. Der ESP32 druckt beim nächsten Abruf, standardmäßig nach höchstens 15 s. |

Aufträge, die älter als 2 Minuten sind, werden ignoriert. So druckt der ESP32 nach einem Neustart keine alten Aufträge.

## Einrichten (PlatformIO)

1. `include/config.example.h` nach `include/config.h` kopieren und WLAN, Token und Druckername eintragen. Es ist derselbe Token wie in der Web-App, er braucht nur „Gists: Read and write“.
2. Board wählen:
   - **V3** (ESP32-S3, aktuelles Modell): `pio run -e heltec_v3 -t upload`
   - **V2**: `pio run -e heltec_v2 -t upload`
3. Optional zum Mitlesen: `pio device monitor`

Mit der Arduino IDE: `src/main.cpp` als Sketch verwenden und diese Bibliotheken installieren: NimBLE-Arduino (2.x), U8g2, ArduinoJson (7.x), Adafruit GFX. Board „Heltec WiFi Kit 32 (V3)“ bzw. „(V2)“ wählen und `config.h` neben den Sketch legen.

## Update per WLAN (OTA, ab 1.13.0)

OTA läuft ohne Passwort. Jedes Gerät im eigenen WLAN kann also neue Firmware aufspielen.

1. **Einmalig per USB flashen** (`ESP32 flashen.command` bzw. `ESP32-C3 flashen.command`). Dabei kommt die neue Partitionstabelle `min_spiffs.csv` mit zwei App-Bereichen drauf. Gespeicherte Einstellungen bleiben erhalten.
2. Danach per Doppelklick auf **`ESP32 per WLAN.command`** (Heltec V2, `einkaufsliste-heltec.local`) bzw. **`ESP32-C3 per WLAN.command`** (`einkaufsliste-c3.local`).

Während des Updates zeigt das OLED „Firmware-Update xx %“, die LED leuchtet, und eine Bluetooth-Verbindung zum Drucker wird getrennt. Findet der Mac das Board nicht über den Namen, geht es auch per IP (steht beim Start im Display und im seriellen Monitor): `pio run -e heltec_v2_ota -t upload --upload-port 192.168.x.y`.

## Status-LED (weiße Onboard-LED)

| LED | Bedeutung |
|---|---|
| leuchtet dauerhaft | druckt gerade (beim Start: bis zum ersten Abruf) |
| blitzt kurz alle 15 s | Liste erfolgreich abgerufen, alles in Ordnung |
| blinkt schnell (4× pro Sekunde) | kein WLAN oder Sync-Fehler |
| blinkt langsam (1× pro Sekunde) | Drucker nicht erreichbar (aus oder mit anderem Gerät verbunden) |
| aus | Ruhe zwischen den Abrufen |

## Anzeige

**Heltec V2:** Das eingebaute OLED ist defekt. Die Firmware nutzt ein externes SH1106-OLED (128×64, I2C-Adresse 0x3C oder 0x3D): VCC an 3V3, GND an GND, SDA an GPIO 21, SCL an GPIO 22. Andere Pins oder ein SSD1306 lassen sich in `config.h` einstellen (`OLED_SDA`, `OLED_SCL`, `OLED_SH1106 0`).

- Kopfzeile mit dem Namen der Liste (`>` = es gibt weitere Listen) und der Anzahl offener Artikel. `!` steht für fehlendes WLAN.
- Drei Artikel pro Seite, die Seiten blättern alle 4 s weiter
- Statuszeile: Uhrzeit des letzten Abrufs, „Drucke …“, Fehlermeldungen

## Hinweise

- **Wachhalten:** Alle `KEEPALIVE_MINUTES` Minuten (Standard 5) verbindet sich der ESP32 kurz mit dem Drucker und fragt dessen Status ab. So geht der X5 nicht in den Standby. Mit `0` ist das ausgeschaltet.
  - Ist der Drucker nicht erreichbar, versucht der ESP32 es alle `KEEPALIVE_RETRY_SECONDS` Sekunden (Standard 60) erneut. Ein frisch eingeschalteter Drucker wird so innerhalb einer Minute gefunden.
  - Kennt der ESP32 den Drucker noch nicht (z. B. nach dem ersten Flashen), sucht er ihn beim Wachhalten per Bluetooth und merkt sich die Adresse. Ein erster Druck ist dafür nicht mehr nötig (ab 1.9.1).
  - Geht der Drucker trotzdem aus: `#define PRINTER_STAY_CONNECTED 1` in `config.h` hält die Verbindung dauerhaft. Dann kann die Web-App aber nicht mehr selbst per Bluetooth drucken; Aufträge laufen weiter über den ESP32.
- Ohne `PRINTER_STAY_CONNECTED` verbindet sich der ESP32 nur während des Drucks und beim kurzen Wachhalten mit dem X5. Danach ist der Drucker wieder frei für Mac und iPhone.
- Beim ersten Druck sucht er den Drucker per Bluetooth-Scan und merkt sich danach dessen Adresse.
- Die HTTPS-Verbindung zu GitHub prüft das Zertifikat nicht (`setInsecure`). Für ein Heimnetz-Projekt ist das üblich, für mehr Sicherheit kann man das GitHub-Root-Zertifikat hinterlegen.
- Bei unsauberem Druck `ROW_DELAY_MS` erhöhen, bei zu blassem Druck `PRINT_ENERGY` erhöhen.

## Variante ESP32-C3 Super Mini

Dieselbe Firmware läuft auch auf einem ESP32-C3 Super Mini, optional mit externem SH1106-OLED (VCC an 3V3, GND an GND, SDA an GPIO 5, SCL an GPIO 6). Ohne Display läuft er wie bisher:

| | Heltec WiFi Kit 32 | ESP32-C3 Super Mini |
|---|---|---|
| PlatformIO-Umgebung | `heltec_v2` / `heltec_v3` | `esp32c3` |
| Taste | PRG (GPIO 0) | BOOT (GPIO 9) |
| Status-LED | weiß, GPIO 25 | blau, GPIO 8 (schaltet bei LOW) |
| Display | V2: externes SH1106-OLED 128×64 an SDA 21 / SCL 22 (V3: eingebautes OLED) | optional: externes SH1106-OLED an SDA 5 / SCL 6 |
| USB-Port am Mac | `/dev/cu.usbserial-…` | `/dev/cu.usbmodem…` |

Flashen:

```
pio run -e esp32c3 -t upload --upload-port /dev/cu.usbmodem*
pio device monitor --port /dev/cu.usbmodem*
```

Klappt der erste Upload nicht: BOOT gedrückt halten, USB-Kabel einstecken, BOOT loslassen. Dann den Upload erneut starten.

Die C3-Mini-Boards haben eine kleine Antenne. Die Firmware sendet dort standardmäßig mit 15 dBm (ab 1.13.2; vorher 8,5 dBm, das war zu schwach). Bricht das WLAN trotzdem ab, in `config.h` einen anderen Wert setzen (`WIFI_TX_POWER` bzw. `WIFI_TX_LOW 1`).
