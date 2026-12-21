// Kopiere diese Datei nach config.h und trage deine Daten ein.
// config.h steht in .gitignore und landet nicht auf GitHub.
#pragma once

// WLAN
#define WIFI_SSID     "MeinWLAN"
#define WIFI_PASSWORD "geheim"

// GitHub-Token (Fine-grained, nur "Gists: Read and write"), derselbe wie in der Web-App
#define GITHUB_TOKEN  "github_pat_..."

// Optional: ID des Gists. Leer lassen = automatisch per Beschreibung suchen.
#define GIST_ID       ""

// Firmware-Update per WLAN (OTA, ohne Passwort): optional eigener Netzwerkname (Standard: einkaufsliste-heltec bzw. einkaufsliste-c3)
// #define OTA_HOSTNAME "einkaufsliste-heltec"

// Name des Druckers (Bluetooth)
#define PRINTER_NAME  "X5"

// Zusaetzlicher externer Taster gegen GND (-1 = keiner, nur PRG-Taste)
#define EXTERNAL_BUTTON_PIN -1

// Wie oft die Liste abgefragt wird (Sekunden)
#define POLL_SECONDS  15

// Druckschwaerze 0x1000 (hell) bis 0xFFFF (dunkel)
#define PRINT_ENERGY  0x5000

// Pause pro Pixelzeile in ms (hoeher = langsamer, aber kein Pufferueberlauf)
#define ROW_DELAY_MS  20

// Drucker wachhalten: alle X Minuten kurz verbinden, damit er nicht in den Standby geht (0 = aus)
#define KEEPALIVE_MINUTES 5
// Drucker nicht erreichbar: alle X Sekunden erneut versuchen
// #define KEEPALIVE_RETRY_SECONDS 60
// 1 = Verbindung zum Drucker dauerhaft halten (dann kein Drucken direkt aus der Web-App per Bluetooth)
// #define PRINTER_STAY_CONNECTED 0

// Status-LED: GPIO der Onboard-LED (V2: 25, V3: 35), -1 = aus. Ohne diese Zeile gilt die Board-LED.
// #define LED_PIN 25

// WLAN-Sendeleistung. C3 Standard: 15 dBm. Bricht das WLAN ab, anderen Wert probieren:
// #define WIFI_TX_POWER WIFI_POWER_19_5dBm   // volle Leistung
// #define WIFI_TX_LOW 1                      // 8,5 dBm (frueherer C3-Standard)
// LED schaltet bei LOW (C3 Super Mini: 1)
// #define LED_ACTIVE_LOW 1

// Externes OLED: Heltec V2 Standard SH1106 an SDA 21 / SCL 22, ESP32-C3 Standard SH1106 an SDA 5 / SCL 6.
// Wer am C3 SDA 8 / SCL 9 nimmt, verliert die blaue LED und die BOOT-Taste (dann EXTERNAL_BUTTON_PIN setzen).
// Die Werte gelten fuer das Board, das gerade gebaut wird (V2 oder C3), nicht fuer V3.
// #define OLED_SDA 21
// #define OLED_SCL 22
// #define OLED_RST -1
// #define OLED_SH1106 1   // 0 = SSD1306
