# Einkaufsliste für den X5-Thermodrucker

Web-App für eine Einkaufsliste, die per Knopfdruck auf einem Bluetooth-Thermodrucker gedruckt wird (GOTOOGO C15 / „X5“, Cat-Printer-Protokoll).

## Benutzung

- **Mac/PC:** Seite in Chrome oder Edge öffnen.
- **iPhone/iPad:** Seite im Browser **Bluefy** öffnen. Safari und Chrome auf iOS können kein Web Bluetooth.

Dann auf „Drucker verbinden“ klicken, **X5** wählen und „Drucken“ drücken.

## Mehrere Listen

Über die Reiter oben legst du weitere Listen an, z. B. „Drogerie“ oder „Baumarkt“. Mit „Umbenennen“ und „Liste löschen“ verwaltest du die gerade geöffnete Liste. Gedruckt wird immer die geöffnete Liste, ihr Name steht als Überschrift auf dem Bon.

## Mengen und Einheiten

Beim Hinzufügen wählst du neben der Menge eine Einheit: Stk, g, kg, ml, l oder Pck. Kommazahlen gehen auch, z. B. 1,5 l. Ein Tipp auf den Namen oder die Menge eines Eintrags öffnet „Eintrag bearbeiten“. Dort änderst du Name, Menge und Einheit. Gleicher Artikel mit gleicher Einheit wird zusammengezählt.

## Kategorien

Kategorien sind frei benennbar, z. B. „Jutta“ für alles, was Jutta besorgt. Sie gelten für alle Listen.

- Beim Hinzufügen wählst du die Kategorie im Auswahlfeld neben der Einheit, mit „+ Neue Kategorie …“ legst du eine an. Die zuletzt gewählte Kategorie bleibt eingestellt.
- In „Eintrag bearbeiten“ änderst du die Kategorie. Du kannst einen Eintrag auch am Griff (≡) unter eine andere Überschrift ziehen.
- Über „Kategorien“ benennst du Kategorien um oder löschst sie. Die Artikel einer gelöschten Kategorie landen bei „Ohne Kategorie“.
- Auf dem Bon steht jede Kategorie als schwarzer Balken. Mit „Kategorie“ in den Druckoptionen druckst du nur eine Kategorie, z. B. einen Bon nur für Jutta.

## Reihenfolge ändern

Jeder Eintrag hat links einen Griff (≡). Daran ziehst du ihn mit Maus oder Finger an eine andere Stelle. Mit der Tastatur geht es so: Griff mit Tab ansteuern, dann die Pfeiltasten hoch und runter. Die Reihenfolge wird synchronisiert und so auch gedruckt.

## Liste auf allen Geräten

Über „Sync einrichten“ wird die Liste in einem nicht öffentlichen GitHub-Gist gespeichert. Dafür braucht jedes Gerät einen Fine-grained Token, der nur die Berechtigung **Gists: Read and write** hat. Der Token bleibt im Browser des jeweiligen Geräts und wird nur an api.github.com gesendet.

Gelöschtes verschwindet sofort aus der Ansicht und nach 10 Minuten aus der Liste. Nur seine ID bleibt 90 Tage in der zweiten Gist-Datei `einkaufsliste.schutz.json`, damit ein Gerät mit altem Stand es nicht zurückbringt. Fehlt etwas im Gist, ohne gelöscht worden zu sein, laden die Geräte es wieder hoch. Ab Version 1.11.0 lädt sich die offene Seite bei einer neuen Version selbst neu.

## Technik

- Eine einzelne `index.html`, ohne Build-Schritt und ohne Server.
- Drucken über Web Bluetooth: Service `0xAE30`, Schreiben auf `0xAE01`, Rückmeldungen über `0xAE02`. Pakete im Format `51 78 | Befehl | 00 | Länge | Daten | CRC8 | FF`.
- Ein Bon ist 384 Pixel breit, 1 Bit pro Pixel, das linke Pixel steht im niedrigsten Bit.

## ESP32-Drucker (Heltec WiFi Kit 32)

Im Ordner [`esp32/`](esp32/) liegt eine Firmware, mit der ein Heltec WiFi Kit 32 die Liste anzeigt und druckt: per Taste am Gerät oder per Button „Auf ESP32-Drucker drucken“ in der Web-App.

## Liste per WhatsApp (Proxmox)

Im Ordner [`whatsapp-bot/`](whatsapp-bot/) liegt ein Dienst für einen LXC-Container, der die offenen Artikel einer Liste nach Zeitplan (Standard Mo–Fr 7:00, Sa 9:00) automatisch per WhatsApp verschickt. Selbst gehostet, ohne externen Dienst. Inoffiziell über WhatsApp Web, daher am besten mit einer Zweitnummer.
