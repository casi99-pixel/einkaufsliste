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

// Status-LED: GPIO der Onboard-LED (V2: 25, V3: 35), -1 = aus. Ohne diese Zeile gilt die Board-LED.
// #define LED_PIN 25
