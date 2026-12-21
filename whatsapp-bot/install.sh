#!/bin/bash
# Installiert oder aktualisiert den Einkaufsliste-WhatsApp-Bot in einem Debian-13-LXC.
# Aufruf als root im Container:
#   bash <(curl -fsSL https://raw.githubusercontent.com/casi99-pixel/einkaufsliste/main/whatsapp-bot/install.sh)
set -euo pipefail
REPO=https://github.com/casi99-pixel/einkaufsliste.git
DIR=/opt/einkaufsliste
ENVF=/etc/einkaufsliste-bot.env

[ "$(id -u)" = 0 ] || { echo "Bitte als root ausführen"; exit 1; }

echo "== Pakete"
apt-get update -qq
apt-get install -y -qq nodejs npm git ca-certificates curl >/dev/null
NODE_MAJOR=$(node -p 'process.versions.node.split(".")[0]')
[ "$NODE_MAJOR" -ge 20 ] || { echo "Node $NODE_MAJOR ist zu alt (mind. 20). Debian 13 als Vorlage nehmen."; exit 1; }

echo "== Benutzer wabot"
id wabot >/dev/null 2>&1 || useradd --system --home /var/lib/einkaufsliste-bot --shell /usr/sbin/nologin wabot
install -d -o wabot -g wabot -m 700 /var/lib/einkaufsliste-bot

echo "== Code"
if [ -d "$DIR/.git" ]; then git -C "$DIR" pull --ff-only -q; else git clone -q --depth 1 "$REPO" "$DIR"; fi
cd "$DIR/whatsapp-bot"
npm ci --omit=dev --no-audit --no-fund --loglevel=error

echo "== Einstellungen"
if [ ! -f "$ENVF" ]; then
  install -o root -g wabot -m 640 env.example "$ENVF"
  NEW_ENV=1
fi

cat > /usr/local/bin/einkaufsliste-bot <<'SH'
#!/bin/sh
# Befehle des Bots als Benutzer wabot: pair | lists | preview | send-now | version
exec runuser -u wabot -- env ENV_FILE=/etc/einkaufsliste-bot.env /usr/bin/node /opt/einkaufsliste/whatsapp-bot/bot.mjs "$@"
SH
chmod 755 /usr/local/bin/einkaufsliste-bot

install -m 644 einkaufsliste-bot.service /etc/systemd/system/einkaufsliste-bot.service
systemctl daemon-reload
systemctl enable -q einkaufsliste-bot

echo
echo "Version: $(einkaufsliste-bot version)"
if [ "${NEW_ENV:-}" = 1 ]; then
  echo "Jetzt: nano $ENVF ausfüllen, dann: einkaufsliste-bot preview"
elif [ -f /var/lib/einkaufsliste-bot/auth/creds.json ]; then
  systemctl restart einkaufsliste-bot && echo "Dienst neu gestartet."
else
  echo "Noch nicht gekoppelt: einkaufsliste-bot pair"
fi
