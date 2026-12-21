# Einkaufsliste per WhatsApp (selbst gehostet)

Ein kleiner Dienst für einen LXC-Container auf Proxmox. Er liest die Einkaufsliste aus demselben GitHub-Gist wie die Web-App und schickt die **offenen Artikel einer Liste** nach Zeitplan an feste WhatsApp-Nummern. Der Text sieht aus wie beim Button „Per WhatsApp senden“ in der Web-App (nur offene Artikel, nach Kategorie gruppiert, Notiz unten).

Standard: **Mo–Fr 7:00, Sa 9:00, So nie** (Europe/Berlin). Ist nichts offen, geht nichts raus.

> **Achtung, inoffiziell.** Der Bot meldet sich wie WhatsApp Web als „verknüpftes Gerät“ an (Bibliothek [Baileys](https://github.com/WhiskeySockets/Baileys)). Das verstößt gegen die WhatsApp-Nutzungsbedingungen, WhatsApp kann das Konto sperren. Deshalb eine **eigene Zweitnummer** (z. B. Prepaid-SIM mit WhatsApp auf einem Alt-Handy) koppeln, nicht die Hauptnummer. Die Nachrichten kommen **von diesem Konto**. Die Empfänger sollten die Nummer als Kontakt speichern.

## Einrichten

Der Container `einkaufsliste-wa` (ID 120 auf pve2, Debian 13, 512 MB RAM) ist schon angelegt. Sonst: Debian-13-Vorlage, unprivilegiert, `nesting=1`, 1 CPU, 512 MB RAM, 4 GB Disk.

1. **In den Container:** Proxmox-Weboberfläche > pve2 > **Shell**, dann:
   ```
   pct enter 120
   ```
2. **Installieren** (als root im Container):
   ```
   apt-get update && apt-get install -y curl
   bash <(curl -fsSL https://raw.githubusercontent.com/casi99-pixel/einkaufsliste/main/whatsapp-bot/install.sh)
   ```
3. **Einstellungen eintragen:**
   ```
   nano /etc/einkaufsliste-bot.env
   ```
   - `GIST_ID`: die lange ID aus der Gist-Adresse (gist.github.com/…/**ID**)
   - `GITHUB_TOKEN`: derselbe Token wie in der Web-App (nur „Gists“-Recht)
   - `LIST`: Name der Liste wie in der Web-App, z. B. `Einkaufsliste`
   - `TO`: beide Nummern mit Ländervorwahl, ohne `+`, mit Komma: `4917012345678,4915112345678`
4. **Prüfen**, ohne etwas zu senden:
   ```
   einkaufsliste-bot lists      # welche Listen gibt es?
   einkaufsliste-bot preview    # so sieht die Nachricht aus
   ```
5. **Koppeln** (einmalig) mit dem Handy der Zweitnummer:
   ```
   einkaufsliste-bot pair
   ```
   QR-Code scannen: WhatsApp > Einstellungen > **Verknüpfte Geräte** > Gerät hinzufügen. Ist der QR-Code im Terminal zu groß oder unlesbar, geht es auch per Code: `einkaufsliste-bot pair 49170…` (die Nummer der Zweitnummer), dann „Stattdessen mit Telefonnummer verknüpfen“ und den Code eintippen.
6. **Testnachricht** und Dienst starten:
   ```
   einkaufsliste-bot send-now
   systemctl start einkaufsliste-bot
   journalctl -u einkaufsliste-bot -f    # Log ansehen, Strg+C beendet
   ```

## Bedienung

| Was | Befehl im Container |
|---|---|
| Log ansehen | `journalctl -u einkaufsliste-bot -n 50` |
| Einstellungen ändern | `nano /etc/einkaufsliste-bot.env`, dann `systemctl restart einkaufsliste-bot` |
| Sofort senden | `einkaufsliste-bot send-now` |
| Aktualisieren | Installationsbefehl aus Schritt 2 nochmal ausführen |
| Neu koppeln | `systemctl stop einkaufsliste-bot`, `rm -r /var/lib/einkaufsliste-bot/auth`, `einkaufsliste-bot pair`, `systemctl start einkaufsliste-bot` |

- **Zeitplan ändern:** `SEND_TIMES=Mo-Fr 07:00, Sa 09:00` in der `.env`. Tage `Mo Di Mi Do Fr Sa So`, Bereiche mit `-`, mehrere Termine mit Komma.
- **Verpasster Termin:** War der Dienst um 7:00 nicht verbunden, sendet er bis 8:00 nach (`CATCHUP_MIN`). Pro Termin geht höchstens eine Nachricht raus.
- **Abgemeldet oder gesperrt:** Beendet WhatsApp die Kopplung, stoppt der Dienst (Log: „Kopplung beendet“). Dann neu koppeln.

## Dateien

| Datei | Zweck |
|---|---|
| `bot.mjs` | Dienst und Befehle (pair, lists, preview, send-now, run) |
| `text.mjs` | baut den Text wie die Web-App |
| `schedule.mjs` | Zeitplan in Europe/Berlin |
| `install.sh` | Installation und Update im Container |
| `einkaufsliste-bot.service` | systemd-Dienst (Benutzer `wabot`) |
| `env.example` | Vorlage für `/etc/einkaufsliste-bot.env` |

Geheimnisse (Nummern, Token, Kopplung) liegen nur im Container: `/etc/einkaufsliste-bot.env` und `/var/lib/einkaufsliste-bot/auth/`. Nichts davon kommt ins Repo.

Tests: `npm test` (Text und Zeitplan).
