#!/bin/zsh
# Holt die neueste Firmware von GitHub und spielt sie per WLAN (OTA) auf den Heltec (V2).
# Voraussetzung: Board laeuft schon mit Firmware ab 1.13.0 (einmal per USB geflasht)
# und OTA_PASSWORD steht in include/config.h.
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
echo "== git pull =="
git pull || { echo "git pull fehlgeschlagen"; read -k1 "?Taste druecken zum Schliessen"; exit 1; }
export OTA_PASSWORD=$(sed -n 's/^[[:space:]]*#define[[:space:]]*OTA_PASSWORD[[:space:]]*"\(.*\)".*/\1/p' include/config.h | head -1)
if [ -z "$OTA_PASSWORD" ]; then
  echo "OTA_PASSWORD fehlt in include/config.h (siehe config.example.h)."
  read -k1 "?Taste druecken zum Schliessen"; exit 1
fi
echo "== Upload per WLAN an einkaufsliste-heltec.local =="
pio run -e heltec_v2_ota -t upload || {
  echo "Upload fehlgeschlagen. Ist das Board an und im WLAN? Notfalls per IP: pio run -e heltec_v2_ota -t upload --upload-port 192.168.x.y"
  read -k1 "?Taste druecken zum Schliessen"; exit 1; }
echo "== Fertig. Das Board startet neu. =="
read -k1 "?Taste druecken zum Schliessen"
