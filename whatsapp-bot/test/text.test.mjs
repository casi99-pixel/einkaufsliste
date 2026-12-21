import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { parseData, findList, buildText } from '../text.mjs';
import { parseSchedule, berlinNow, dueSlot } from '../schedule.mjs';

const data = parseData(fs.readFileSync(new URL('./fixture.json', import.meta.url), 'utf8'));
const date = new Date('2026-12-21T06:00:00Z');   // Montag, 7:00 in Berlin

test('Text wie Web-App: nur offene, nach Kategorie, Notiz', () => {
  const { text, count } = buildText(data, findList(data, ''), { date });
  assert.equal(count, 5);
  assert.equal(text, [
    '🛒 *Einkaufsliste*', 'Montag, 21. Dezember', '',
    '*Jutta*', '• Kaffee (500 g)', '• Äpfel (1,5 kg)', '',
    '*Markt*', '• Brot', '',
    '*Ohne Kategorie*', '• Milch (2 Stk)', '• Salz (1 Pck)', '',
    '📝 Bitte auch Blumen',
  ].join('\n'));
});

test('Liste per Name (ohne Groß/Klein) oder ID, gelöschte nicht', () => {
  assert.equal(findList(data, 'drogerie').id, 'l2');
  assert.equal(findList(data, 'l2').name, 'Drogerie');
  assert.equal(findList(data, 'Alt'), null);
  const { text, count } = buildText(data, findList(data, 'Drogerie'), { date, withMsg: false });
  assert.equal(count, 1);
  assert.equal(text, '🛒 *Drogerie*\nMontag, 21. Dezember\n\n• Zahnpasta');
});

test('Zeitplan Mo-Fr 07:00, Sa 09:00, So nie', () => {
  const s = parseSchedule('Mo-Fr 07:00, Sa 09:00');
  const at = iso => dueSlot(s, berlinNow(new Date(iso)), 60);
  assert.equal(at('2026-12-21T06:00:00Z'), '2026-12-21 07:00');   // Mo 7:00 MEZ
  assert.equal(at('2026-12-21T06:59:00Z'), '2026-12-21 07:00');   // Nachholfenster
  assert.equal(at('2026-12-21T07:00:00Z'), null);                 // Mo 8:00
  assert.equal(at('2026-12-21T05:59:00Z'), null);                 // Mo 6:59
  assert.equal(at('2026-12-26T08:00:00Z'), '2026-12-26 09:00');   // Sa 9:00
  assert.equal(at('2026-12-26T06:00:00Z'), null);                 // Sa 7:00
  assert.equal(at('2026-12-27T06:00:00Z'), null);                 // So
  assert.equal(at('2026-12-27T08:00:00Z'), null);                 // So
  assert.equal(at('2027-07-05T05:00:00Z'), '2027-07-05 07:00');   // Sommerzeit
  assert.throws(() => parseSchedule('Montag 7 Uhr'));
});
