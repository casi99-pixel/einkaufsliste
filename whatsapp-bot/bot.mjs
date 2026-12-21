#!/usr/bin/env node
// Einkaufsliste-WhatsApp-Bot: schickt die offenen Artikel einer Liste nach Zeitplan per WhatsApp.
// Inoffiziell über WhatsApp Web (Baileys). Absender ist das gekoppelte Konto.
//
//   node bot.mjs pair            einmalig koppeln (QR-Code im Terminal)
//   node bot.mjs pair 4917…      einmalig koppeln per Kopplungscode statt QR
//   node bot.mjs lists           Listen im Gist anzeigen
//   node bot.mjs preview         Text anzeigen, nichts senden
//   node bot.mjs send-now        sofort senden (Test)
//   node bot.mjs run             Dienst: nach Zeitplan senden (Standard)

import fs from 'node:fs';
import path from 'node:path';
import { parseData, findList, liveLists, buildText } from './text.mjs';
import { parseSchedule, berlinNow, dueSlot } from './schedule.mjs';

export const VERSION = '1.0.0';

/* ---------- Einstellungen ---------- */
// Werte kommen aus der Umgebung (systemd: EnvironmentFile). Für Aufrufe von Hand wird
// ENV_FILE (Standard /etc/einkaufsliste-bot.env) gelesen, ohne gesetzte Variablen zu überschreiben.
function loadEnvFile(file) {
  if (!fs.existsSync(file)) return;
  for (const line of fs.readFileSync(file, 'utf8').split('\n')) {
    const m = line.match(/^\s*([A-Z0-9_]+)\s*=\s*(.*?)\s*$/);
    if (!m) continue;
    let v = m[2];
    if (/^(['"]).*\1$/.test(v)) v = v.slice(1, -1);
    if (process.env[m[1]] === undefined) process.env[m[1]] = v;
  }
}
loadEnvFile(process.env.ENV_FILE || '/etc/einkaufsliste-bot.env');

const env = process.env;
const CFG = {
  gistId: (env.GIST_ID || '').trim(),
  token: (env.GITHUB_TOKEN || '').trim(),
  list: (env.LIST || '').trim(),
  to: (env.TO || '').split(/[,;\s]+/).map(x => x.replace(/\D/g, '')).filter(Boolean),
  schedule: env.SEND_TIMES || 'Mo-Fr 07:00, Sa 09:00',
  catchupMin: +(env.CATCHUP_MIN || 60),
  sendEmpty: env.SEND_EMPTY === '1',
  withMsg: env.WITH_MSG !== '0',
  dataDir: env.DATA_DIR || '/var/lib/einkaufsliste-bot',
};
const AUTH_DIR = path.join(CFG.dataDir, 'auth');
const STATE_FILE = path.join(CFG.dataDir, 'state.json');
const GIST_FILE = 'einkaufsliste.json';

const log = (...a) => console.log(new Date().toISOString(), ...a);
const die = msg => { console.error('Fehler: ' + msg); process.exit(1); };

/* ---------- Gist lesen ---------- */
async function readGist() {
  if (!CFG.gistId) die('GIST_ID fehlt in der .env');
  const headers = { Accept: 'application/vnd.github+json', 'User-Agent': 'einkaufsliste-bot' };
  if (CFG.token) headers.Authorization = 'Bearer ' + CFG.token;
  const r = await fetch('https://api.github.com/gists/' + encodeURIComponent(CFG.gistId), { headers });
  if (!r.ok) throw new Error(r.status === 401 ? 'GitHub-Token ungültig' : r.status === 404 ? 'Gist nicht gefunden (GIST_ID oder Token prüfen)' : 'GitHub-Fehler ' + r.status);
  const g = await r.json();
  const f = g.files?.[GIST_FILE];
  if (!f) throw new Error(`Datei ${GIST_FILE} fehlt im Gist`);
  let c = f.content || '{}';
  if (f.truncated) c = await (await fetch(f.raw_url, { headers })).text();
  return parseData(c);
}

async function currentText() {
  const data = await readGist();
  const list = findList(data, CFG.list);
  if (!list) throw new Error(`Liste "${CFG.list}" nicht gefunden. Vorhanden: ${liveLists(data).map(l => l.name).join(', ')}`);
  return { list, ...buildText(data, list, { withMsg: CFG.withMsg }) };
}

/* ---------- WhatsApp ---------- */
let sock = null, ready = false, stopping = false;
const waiters = [];

async function connect({ pairNumber = null, showQr = false } = {}) {
  const baileys = await import('baileys');
  const makeWASocket = baileys.default;
  const { useMultiFileAuthState, DisconnectReason, Browsers, fetchLatestBaileysVersion } = baileys;
  const { default: pino } = await import('pino');
  fs.mkdirSync(AUTH_DIR, { recursive: true, mode: 0o700 });
  const { state, saveCreds } = await useMultiFileAuthState(AUTH_DIR);
  if (!state.creds.registered && !showQr && !pairNumber) die('Noch nicht gekoppelt. Erst "node bot.mjs pair" ausführen.');

  let version;
  try { ({ version } = await fetchLatestBaileysVersion({ signal: AbortSignal.timeout(10_000) })); } catch { /* Standardversion von Baileys */ }

  sock = makeWASocket({
    ...(version ? { version } : {}),
    auth: state,
    logger: pino({ level: env.LOG_LEVEL || 'silent' }),
    browser: Browsers.ubuntu('Einkaufsliste'),
    markOnlineOnConnect: false,
    syncFullHistory: false,
  });
  sock.ev.on('creds.update', saveCreds);

  let pairRequested = false;
  sock.ev.on('connection.update', async u => {
    if (u.qr && !state.creds.registered) {
      if (pairNumber && !pairRequested) {
        pairRequested = true;
        const code = await sock.requestPairingCode(pairNumber);
        console.log(`\nKopplungscode: ${code}\nWhatsApp > Einstellungen > Verknüpfte Geräte > Gerät hinzufügen > „Stattdessen mit Telefonnummer verknüpfen“.\n`);
      } else if (showQr && !pairNumber) {
        const { default: qrt } = await import('qrcode-terminal');
        console.log('\nQR-Code scannen: WhatsApp > Einstellungen > Verknüpfte Geräte > Gerät hinzufügen\n');
        qrt.generate(u.qr, { small: true });
      }
    }
    if (u.connection === 'open') {
      ready = true;
      log('WhatsApp verbunden als', sock.user?.id?.split(':')[0] || '?');
      while (waiters.length) waiters.shift()();
    }
    if (u.connection === 'close') {
      ready = false;
      const code = u.lastDisconnect?.error?.output?.statusCode;
      if (code === DisconnectReason.loggedOut) {
        console.error('WhatsApp hat die Kopplung beendet (abgemeldet oder gesperrt). Neu koppeln: node bot.mjs pair');
        process.exit(2);   // systemd startet bei Code 2 nicht neu
      }
      if (stopping) return;
      const delay = code === DisconnectReason.restartRequired ? 0 : 10_000;
      log(`Verbindung getrennt (Code ${code ?? '?'}), neuer Versuch in ${delay / 1000} s`);
      setTimeout(() => connect({ pairNumber, showQr }).catch(e => log('Verbinden fehlgeschlagen:', e.message)), delay);
    }
  });
}

const waitReady = (ms = 120_000) => ready ? Promise.resolve() : new Promise((res, rej) => {
  const t = setTimeout(() => rej(new Error('Keine WhatsApp-Verbindung')), ms);
  waiters.push(() => { clearTimeout(t); res(); });
});

const jids = new Map();
async function jidFor(num) {
  if (jids.has(num)) return jids.get(num);
  const r = await sock.onWhatsApp(num);
  if (!r?.[0]?.exists) throw new Error(`+${num} ist nicht bei WhatsApp`);
  jids.set(num, r[0].jid);
  return r[0].jid;
}

async function sendToAll(text) {
  if (!CFG.to.length) die('TO fehlt in der .env (Nummern mit Ländervorwahl, z. B. 4917012345678)');
  await waitReady();
  let ok = 0;
  for (const num of CFG.to) {
    try {
      await sock.sendMessage(await jidFor(num), { text });
      ok++;
      log(`gesendet an …${num.slice(-4)}`);
    } catch (e) { log(`Senden an …${num.slice(-4)} fehlgeschlagen: ${e.message}`); }
    await new Promise(r => setTimeout(r, 1500 + Math.random() * 2000));   // nicht im Takt senden
  }
  return ok;
}

/* ---------- Zustand (zuletzt gesendeter Termin) ---------- */
const loadState = () => { try { return JSON.parse(fs.readFileSync(STATE_FILE, 'utf8')); } catch { return {}; } };
const saveState = s => { fs.mkdirSync(CFG.dataDir, { recursive: true }); fs.writeFileSync(STATE_FILE, JSON.stringify(s)); };

/* ---------- Befehle ---------- */
async function cmdRun() {
  const schedule = parseSchedule(CFG.schedule);
  if (!CFG.to.length) die('TO fehlt in der .env');
  log(`Einkaufsliste-Bot ${VERSION}, Zeitplan: ${schedule.map(s => s.label).join(', ')} (Europe/Berlin), Liste: ${CFG.list || '(erste)'}, Empfänger: ${CFG.to.length}`);
  await connect();
  let busy = false;
  const tick = async () => {
    if (busy) return;
    const slot = dueSlot(schedule, berlinNow(), CFG.catchupMin);
    if (!slot || loadState().lastSlot === slot) return;
    busy = true;
    try {
      const { text, count, list } = await currentText();
      if (!count && !CFG.sendEmpty) {
        log(`${slot}: "${list.name}" hat keine offenen Artikel, nichts gesendet`);
        saveState({ ...loadState(), lastSlot: slot });
      } else {
        const ok = await sendToAll(text);
        log(`${slot}: "${list.name}" mit ${count} Artikeln an ${ok}/${CFG.to.length} gesendet`);
        // bei Teilerfolg nicht wiederholen, damit niemand die Nachricht doppelt bekommt
        if (ok > 0) saveState({ ...loadState(), lastSlot: slot, lastSent: new Date().toISOString() });
      }
    } catch (e) { log(`${slot}: ${e.message} (nächster Versuch in 1 min)`); }
    busy = false;
  };
  setInterval(tick, 60_000);
  setTimeout(tick, 15_000);
  for (const sig of ['SIGTERM', 'SIGINT']) process.on(sig, () => { stopping = true; try { sock?.end(); } catch {} process.exit(0); });
}

async function cmdPair(num) {
  const pairNumber = num ? num.replace(/\D/g, '') : null;
  await connect({ showQr: true, pairNumber });
  await waitReady(5 * 60_000).catch(() => die('Kopplung nicht abgeschlossen (5 min). Nochmal versuchen.'));
  console.log('\nGekoppelt. Jetzt den Dienst starten: systemctl restart einkaufsliste-bot');
  await new Promise(r => setTimeout(r, 5000));   // Schlüssel fertig speichern
  stopping = true; sock.end(); process.exit(0);
}

async function main() {
  const [cmd = 'run', arg] = process.argv.slice(2);
  if (cmd === '--version' || cmd === 'version') return console.log(VERSION);
  if (cmd === 'pair') return cmdPair(arg);
  if (cmd === 'lists') {
    const data = await readGist();
    for (const l of liveLists(data)) console.log(`${l.name}  (id: ${l.id})`);
    return;
  }
  if (cmd === 'preview') {
    const { text, count } = await currentText();
    console.log(text + `\n\n(${count} offene Artikel, Empfänger: ${CFG.to.length})`);
    return;
  }
  if (cmd === 'send-now') {
    const { text, count } = await currentText();
    await connect();
    const ok = await sendToAll(text);
    console.log(`${count} Artikel an ${ok}/${CFG.to.length} gesendet`);
    await new Promise(r => setTimeout(r, 3000));
    stopping = true; sock.end(); process.exit(ok ? 0 : 1);
  }
  if (cmd === 'run') return cmdRun();
  die(`Unbekannter Befehl "${cmd}". Möglich: pair, lists, preview, send-now, run`);
}

main().catch(e => die(e.message));
