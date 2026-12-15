# Einkaufsliste für den X5-Thermodrucker

Web-App für eine Einkaufsliste, die per Knopfdruck auf einem Bluetooth-Thermodrucker gedruckt wird (GOTOOGO C15 / „X5“, Cat-Printer-Protokoll).

## Benutzung

- **Mac/PC:** Seite in Chrome oder Edge öffnen.
- **iPhone/iPad:** Seite im Browser **Bluefy** öffnen. Safari und Chrome auf iOS können kein Web Bluetooth.

Dann auf „Drucker verbinden“ klicken, **X5** wählen und „Drucken“ drücken.

## Liste auf allen Geräten

Über „Sync einrichten“ wird die Liste in einem nicht öffentlichen GitHub-Gist gespeichert. Dafür braucht jedes Gerät einen Fine-grained Token, der nur die Berechtigung **Gists: Read and write** hat. Der Token bleibt im Browser des jeweiligen Geräts und wird nur an api.github.com gesendet.

## Technik

- Eine einzelne `index.html`, ohne Build-Schritt und ohne Server.
- Drucken über Web Bluetooth: Service `0xAE30`, Schreiben auf `0xAE01`, Rückmeldungen über `0xAE02`. Pakete im Format `51 78 | Befehl | 00 | Länge | Daten | CRC8 | FF`.
- Ein Bon ist 384 Pixel breit, 1 Bit pro Pixel, das linke Pixel steht im niedrigsten Bit.
