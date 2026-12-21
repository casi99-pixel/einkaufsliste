// Zeitplan wie "Mo-Fr 07:00, Sa 09:00" (Zeitzone Europe/Berlin, unabhängig von der Container-Zeitzone)

const TZ = 'Europe/Berlin';
const DAYS = ['so', 'mo', 'di', 'mi', 'do', 'fr', 'sa'];   // Index = Date.getDay()

/** @returns {{days:Set<number>, min:number, label:string}[]} */
export function parseSchedule(s) {
  const out = [];
  for (const part of String(s).split(/[,;]/).map(x => x.trim()).filter(Boolean)) {
    const m = part.match(/^([a-zA-Z]{2})(?:\s*-\s*([a-zA-Z]{2}))?\s+(\d{1,2}):(\d{2})$/);
    if (!m) throw new Error(`Zeitplan nicht verstanden: "${part}" (Beispiel: "Mo-Fr 07:00, Sa 09:00")`);
    const a = DAYS.indexOf(m[1].toLowerCase()), b = m[2] ? DAYS.indexOf(m[2].toLowerCase()) : a;
    if (a < 0 || b < 0) throw new Error(`Unbekannter Wochentag in "${part}" (Mo Di Mi Do Fr Sa So)`);
    const h = +m[3], mi = +m[4];
    if (h > 23 || mi > 59) throw new Error(`Ungültige Uhrzeit in "${part}"`);
    const days = new Set();
    // Mo=1 … So=0 als 7 behandeln, damit "Mo-So" funktioniert
    const n = d => (d === 0 ? 7 : d);
    for (let d = n(a); d <= n(b); d++) days.add(d % 7);
    out.push({ days, min: h * 60 + mi, label: part });
  }
  if (!out.length) throw new Error('Zeitplan ist leer');
  return out;
}

/** Ortszeit in Berlin als {date:'2026-12-21', dow:1, min:420} */
export function berlinNow(d = new Date()) {
  const p = Object.fromEntries(new Intl.DateTimeFormat('en-CA', {
    timeZone: TZ, year: 'numeric', month: '2-digit', day: '2-digit', hour: '2-digit', minute: '2-digit', weekday: 'short', hourCycle: 'h23',
  }).formatToParts(d).map(x => [x.type, x.value]));
  const dow = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'].indexOf(p.weekday);
  return { date: `${p.year}-${p.month}-${p.day}`, dow, min: +p.hour * 60 + +p.minute };
}

/**
 * Fälliger Termin oder null. Ein Termin ist fällig von seiner Uhrzeit an bis catchupMin Minuten danach
 * (falls der Dienst gerade neu gestartet ist oder keine Verbindung hatte).
 * @returns {string|null} Schlüssel wie "2026-12-21 07:00"
 */
export function dueSlot(schedule, now = berlinNow(), catchupMin = 60) {
  for (const s of schedule) {
    if (!s.days.has(now.dow)) continue;
    if (now.min >= s.min && now.min < s.min + catchupMin) {
      const hh = String(Math.floor(s.min / 60)).padStart(2, '0'), mm = String(s.min % 60).padStart(2, '0');
      return `${now.date} ${hh}:${mm}`;
    }
  }
  return null;
}
