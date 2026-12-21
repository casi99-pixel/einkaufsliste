// Baut den WhatsApp-Text wie der Button „Per WhatsApp senden“ in der Web-App (index.html, shareText):
// nur offene Artikel, nach Kategorie gruppiert, Notiz unten.

const TZ = 'Europe/Berlin';

const byOrder = (a, b) => (a.o ?? 0) - (b.o ?? 0) || (a.id < b.id ? -1 : a.id > b.id ? 1 : 0);
const fmtQ = i => `${Number(i.q).toLocaleString('de-DE', { maximumFractionDigits: 2 })} ${i.e || 'Stk'}`;

/** Gist-JSON lesen und aufbereiten (gleiche Felder wie die Web-App). */
export function parseData(json) {
  const o = typeof json === 'string' ? JSON.parse(json) : json;
  return {
    lists: o.lists || [],
    cats: o.cats || [],
    items: (o.items || []).map(i => ({ ...i, id: String(i.id), l: i.l || 'main' })),
    msg: o.msg || null,
  };
}

export function liveLists(data) {
  const L = data.lists.filter(l => !l.del).sort((a, b) => (a.id === 'main' ? -1 : b.id === 'main' ? 1 : a.id < b.id ? -1 : 1));
  return L.length ? L : [{ id: 'main', name: 'Einkaufsliste' }];
}

/** Liste per Name (ohne Groß/Klein) oder ID suchen. Leer = erste Liste. */
export function findList(data, wanted) {
  const L = liveLists(data);
  if (!wanted) return L[0];
  const w = wanted.trim().toLowerCase();
  return L.find(l => l.id === wanted.trim()) || L.find(l => (l.name || '').trim().toLowerCase() === w) || null;
}

/**
 * @returns {{text: string, count: number}} count = Anzahl offener Artikel
 */
export function buildText(data, list, { withMsg = true, date = new Date() } = {}) {
  const liveCats = data.cats.filter(c => !c.del).sort((a, b) => (a.id < b.id ? -1 : 1));
  const C = liveCats.map(c => c.id);
  const catOf = i => (i.k && C.includes(i.k) ? i.k : '');
  const catName = k => (k ? liveCats.find(c => c.id === k)?.name || '' : 'Ohne Kategorie');
  const rank = i => { const k = catOf(i); return k ? C.indexOf(k) : C.length; };

  const open = data.items.filter(i => !i.del && i.l === list.id && !i.d).sort(byOrder);
  const sorted = open.map((i, n) => [i, n]).sort((a, b) => rank(a[0]) - rank(b[0]) || a[1] - b[1]).map(x => x[0]);
  const grouped = new Set(sorted.map(catOf)).size > 1;

  const d = date.toLocaleDateString('de-DE', { weekday: 'long', day: 'numeric', month: 'long', timeZone: TZ });
  const out = [`🛒 *${list.name}*`, d, ''];
  let last = null;
  for (const i of sorted) {
    const k = catOf(i);
    if (grouped && k !== last) { if (last !== null) out.push(''); last = k; out.push(`*${catName(k)}*`); }
    const q = Number(i.q) === 1 && (i.e || 'Stk') === 'Stk' ? '' : ` (${fmtQ(i)})`;
    out.push(`• ${i.t}${q}`);
  }
  if (!sorted.length) out.push('(nichts offen)');
  const m = data.msg?.t?.trim();
  if (withMsg && m) out.push('', '📝 ' + m);
  return { text: out.join('\n'), count: sorted.length };
}
