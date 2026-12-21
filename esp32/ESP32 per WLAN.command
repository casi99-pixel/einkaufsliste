#!/bin/zsh
# Holt die neueste Firmware von GitHub und spielt sie per WLAN (OTA) auf den Heltec (V2).
# Voraussetzung: Board laeuft schon mit Firmware ab 1.13.0 (einmal per USB geflasht).
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
echo "== git pull =="
git pull || { echo "git pull fehlgeschlagen"; read -k1 "?Taste druecken zum Schliessen"; exit 1; }
echo "== Upload per WLAN an einkaufsliste-heltec.local =="
pio run -e heltec_v2_ota -t upload || {
  echo "Upload fehlgeschlagen. Ist das Board an und im WLAN? Notfalls per IP: pio run -e heltec_v2_ota -t upload --upload-port 192.168.x.y"
  read -k1 "?Taste druecken zum Schliessen"; exit 1; }
echo "== Fertig. Das Board startet neu. =="
read -k1 "?Taste druecken zum Schliessen"
