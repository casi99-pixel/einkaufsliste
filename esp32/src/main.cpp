/*
 * Einkaufslisten-Drucker fuer Heltec WiFi Kit 32 (V3 oder V2)
 *
 * - holt die Einkaufsliste aus dem GitHub-Gist der Web-App
 * - zeigt die offenen Artikel auf dem OLED
 * - druckt per PRG-Taste (oder externem Taster) oder per Auftrag aus der Web-App
 *   auf den Bluetooth-Thermodrucker "X5" (Cat-Printer-Protokoll)
 *
 * PRG kurz drücken  = offene Artikel drucken
 * PRG lang (2 s)    = Liste sofort neu laden
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <U8g2lib.h>
#include <Adafruit_GFX.h>
#include <NimBLEDevice.h>
#include <ArduinoOTA.h>
#include <vector>
#include <algorithm>
#include <time.h>

#if __has_include("config.h")
#include "config.h"
#else
#warning "include/config.h fehlt - verwende config.example.h (bitte kopieren und anpassen)"
#include "config.example.h"
#endif

// Drucker wachhalten: alle X Minuten kurz verbinden (0 = aus). Fehlt der Wert in config.h, gilt 5.
#ifndef KEEPALIVE_MINUTES
#define KEEPALIVE_MINUTES 5
#endif
// Ist der Drucker beim Wachhalten nicht erreichbar, schneller erneut versuchen (Sekunden),
// damit ein gerade eingeschalteter Drucker sofort gefunden und wachgehalten wird.
#ifndef KEEPALIVE_RETRY_SECONDS
#define KEEPALIVE_RETRY_SECONDS 60
#endif
// 1 = Verbindung zum Drucker dauerhaft halten (zuverlaessigstes Wachhalten). Dann kann aber
// die Web-App nicht mehr selbst per Bluetooth drucken; Druckauftraege gehen weiter ueber den ESP32.
#ifndef PRINTER_STAY_CONNECTED
#define PRINTER_STAY_CONNECTED 0
#endif

// Status-LED (weisse Onboard-LED). -1 = aus. Fehlt der Wert in config.h, gilt die Board-LED.
#ifndef BOARD_C3
#define BOARD_C3 0
#endif
#ifndef LED_PIN
#if BOARD_C3
#define LED_PIN 8                  // ESP32-C3 Super Mini: blaue LED
#elif HELTEC_V3
#define LED_PIN 35
#else
#define LED_PIN 25
#endif
#endif
#ifndef LED_ACTIVE_LOW
#define LED_ACTIVE_LOW BOARD_C3    // C3 Super Mini: LED leuchtet bei LOW
#endif
// WLAN-Sendeleistung: WIFI_TX_POWER (z. B. WIFI_POWER_15dBm) oder WIFI_TX_LOW 1 (= 8,5 dBm).
// C3 Super Mini: Standard 15 dBm (8,5 dBm war zu schwach, Router verlor das Board, 2026-12-21)
#if BOARD_C3 && !defined(WIFI_TX_POWER) && !defined(WIFI_TX_LOW)
#define WIFI_TX_POWER WIFI_POWER_15dBm
#endif
#ifndef WIFI_TX_LOW
#define WIFI_TX_LOW 0
#endif

// OTA-Update per WLAN (ohne Passwort, nur im eigenen WLAN erreichbar). 0 = aus
#ifndef OTA_ENABLE
#define OTA_ENABLE 1
#endif
#ifndef OTA_HOSTNAME
#if BOARD_C3
#define OTA_HOSTNAME "einkaufsliste-c3"
#else
#define OTA_HOSTNAME "einkaufsliste-heltec"
#endif
#endif

static const char *FW_VERSION = "1.13.4";

// ---------- Board-Pins ----------
#if BOARD_C3
// ESP32-C3: optionales externes SH1106-OLED (Standard SDA 5 / SCL 6). Kein Display = laeuft ohne.
// Liegt das OLED auf GPIO 8 (LED) oder 9 (BOOT-Taste), werden LED bzw. Taste automatisch abgeschaltet.
#ifndef OLED_SDA
#define OLED_SDA 5
#endif
#ifndef OLED_SCL
#define OLED_SCL 6
#endif
#ifndef OLED_RST
#define OLED_RST -1
#endif
#ifndef OLED_SH1106
#define OLED_SH1106 1
#endif
#define VEXT_PIN -1
#elif HELTEC_V3
#define OLED_SDA 17
#define OLED_SCL 18
#define OLED_RST 21
#define VEXT_PIN 36
#else
// Heltec V2: eingebautes OLED defekt -> externes SH1106-OLED an GPIO 21 (SDA) / 22 (SCL).
// GPIO 21 ist am V2 sonst Vext; er wird deshalb nicht mehr als Vext geschaltet.
// Abweichende Pins/Treiber lassen sich in config.h setzen (OLED_SDA, OLED_SCL, OLED_RST, OLED_SH1106).
#ifndef OLED_SDA
#define OLED_SDA 21
#endif
#ifndef OLED_SCL
#define OLED_SCL 22
#endif
#ifndef OLED_RST
#define OLED_RST -1
#endif
#ifndef OLED_SH1106
#define OLED_SH1106 1
#endif
#define VEXT_PIN -1
#endif
#ifndef OLED_SH1106
#define OLED_SH1106 0                // SSD1306 (eingebautes Heltec-OLED)
#endif
#if BOARD_C3
#define PRG_PIN 9                  // BOOT-Taste
#else
#define PRG_PIN 0                  // PRG-Taste
#endif
// Pins, die das OLED belegt, nicht zusaetzlich als LED oder Taste nutzen
#if OLED_SDA >= 0 && (LED_PIN == OLED_SDA || LED_PIN == OLED_SCL)
#undef LED_PIN
#define LED_PIN -1
#define LED_OFF_FOR_OLED 1
#endif
#if OLED_SDA >= 0 && (PRG_PIN == OLED_SDA || PRG_PIN == OLED_SCL)
#undef PRG_PIN
#define PRG_PIN -1
#define BTN_OFF_FOR_OLED 1
#endif

U8G2 *oledPtr = nullptr;
#define oled (*oledPtr)
#include <Wire.h>

// Sucht das OLED an den ueblichen Pins (Heltec V1/V2/V3 und verbreitete Nachbauten)
struct OledPins { int sda, scl, rst; bool vext; bool sh1106; };
bool probeOled(const OledPins &p, uint8_t &addr) {
  if (VEXT_PIN >= 0) {
    if (p.vext) { pinMode(VEXT_PIN, OUTPUT); digitalWrite(VEXT_PIN, LOW); }
    else if (VEXT_PIN == p.sda || VEXT_PIN == p.scl) pinMode(VEXT_PIN, INPUT);
  }
  if (p.rst >= 0) { pinMode(p.rst, OUTPUT); digitalWrite(p.rst, LOW); delay(20); digitalWrite(p.rst, HIGH); delay(20); }
  Wire.begin(p.sda, p.scl);
  bool found = false;
  for (uint8_t a : {0x3C, 0x3D}) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { addr = a; found = true; break; }
  }
  Wire.end();
  Serial.printf("OLED-Suche SDA=%d SCL=%d RST=%d: %s\n", p.sda, p.scl, p.rst, found ? "gefunden" : "-");
  return found;
}

void initOled() {
#ifdef LED_OFF_FOR_OLED
  Serial.println("Status-LED aus: ihr Pin wird vom OLED belegt");
#endif
#ifdef BTN_OFF_FOR_OLED
  Serial.println("BOOT/PRG-Taste aus: ihr Pin wird vom OLED belegt (EXTERNAL_BUTTON_PIN nutzen)");
#endif
  const OledPins cands[] = {
    {OLED_SDA, OLED_SCL, OLED_RST, VEXT_PIN >= 0, (bool)OLED_SH1106},   // laut Board-Version / config.h
#if HELTEC_V3
    {4, 15, 16, true, false},               // Heltec V1/V2
    {17, 18, 21, true, false},              // Heltec V3
    {5, 4, -1, false, false},               // verbreitete Nachbauten (Wemos/Lolin-Stil)
    {21, 22, -1, false, false},             // Standard-I2C des ESP32
    {4, 15, -1, false, false},
#endif
  };
  OledPins use = cands[0];
  uint8_t addr = 0x3C;
  bool found = false;
  for (auto &c : cands) {
    if (c.sda == 17 && !HELTEC_V3) continue;   // Pins 17/18 gibt es nur am S3 sinnvoll
    if (probeOled(c, addr)) { use = c; found = true; break; }
  }
  if (!found) { Serial.println("Kein Display gefunden - weiter ohne"); return; }
  // Software-I2C: steuert die Pins direkt, unabhaengig vom I2C-Treiber des ESP32-Cores
  uint8_t rst = use.rst < 0 ? U8X8_PIN_NONE : use.rst;
  if (use.sh1106) oledPtr = new U8G2_SH1106_128X64_NONAME_F_SW_I2C(U8G2_R0, use.scl, use.sda, rst);
  else            oledPtr = new U8G2_SSD1306_128X64_NONAME_F_SW_I2C(U8G2_R0, use.scl, use.sda, rst);
  Serial.printf("OLED-Treiber: %s\n", use.sh1106 ? "SH1106" : "SSD1306");
  oled.setI2CAddress(addr * 2);
}
Preferences prefs;

// ---------- Daten ----------
struct ListInfo {
  String id;
  String name;
};
std::vector<ListInfo> lists;       // nur nicht geloeschte Listen, "main" zuerst
String curListId = "main";         // Liste auf dem Display / fuer die Taste
struct Item {
  String l;                        // Listen-ID
  String t;
  double q;                        // Menge (auch mit Komma, z. B. 1,5)
  bool d;
  double o;                        // Reihenfolge aus der Web-App
  String e;                        // Einheit: Stk, g, kg, ml, l, Pck
  String k;                        // Kategorie-ID ("" = ohne Kategorie)
};
struct CatInfo {
  String id;
  String name;
};
std::vector<CatInfo> cats;         // nur nicht geloeschte Kategorien, nach ID sortiert (= Reihenfolge der Web-App)

// Position der Kategorie; ohne/unbekannte Kategorie kommt zuletzt
int catRank(const String &k) {
  for (size_t j = 0; j < cats.size(); j++) if (cats[j].id == k) return j;
  return cats.size();
}
// Kategorie-ID, "" wenn keine oder geloeschte
String catOf(const Item &i) { return catRank(i.k) < (int)cats.size() ? i.k : String(""); }
String catName(const String &k) {
  for (auto &c : cats) if (c.id == k) return c.name;
  return "Ohne Kategorie";
}
// die ersten n Zeichen (UTF-8-sicher)
String utf8Prefix(const String &s, int n) {
  int i = 0;
  while (i < (int)s.length() && n > 0) {
    i++;
    while (i < (int)s.length() && (s[i] & 0xC0) == 0x80) i++;
    n--;
  }
  return s.substring(0, i);
}

// "2 Stk", "1,5 kg", "500 g"
String fmtQty(const Item &i) {
  String n;
  double r = round(i.q * 100.0) / 100.0;
  if (r == floor(r)) n = String((long)r);
  else {
    n = String(r, 2);
    while (n.endsWith("0")) n.remove(n.length() - 1);
    n.replace(".", ",");
  }
  return n + " " + (i.e.length() ? i.e : String("Stk"));
}
std::vector<Item> items;           // nur nicht geloeschte Artikel
String message;                    // Nachricht aus der Web-App
String gistId = GIST_ID;
String etag;
String lastJobId;                  // zuletzt ausgefuehrter Druckauftrag
String statusLine = "Start ...";
uint32_t statusUntil = 0;           // Meldung so lange stehen lassen
bool printing = false;
bool errSync = false, errPrinter = false;   // fuer die Status-LED
uint32_t flashUntil = 0;                    // kurzes Aufblitzen nach erfolgreichem Abruf
uint32_t lastPrinterContact = 0;     // letzter Kontakt zum Drucker (Druck oder Wachhalten)
uint32_t lastKeepTry = 0;            // letzter Wachhalte-Versuch
bool keepFailed = true;              // letzter Wachhalte-Versuch ohne Erfolg (Start: bald versuchen)
bool forceFetch = true;
uint32_t lastFetch = 0, lastPage = 0;
int page = 0;
time_t lastSync = 0;

static const char *GIST_DESC = "einkaufsliste-x5 (Daten der Einkaufslisten-App)";
static const char *GIST_FILE = "einkaufsliste.json";

// ---------- Anzeige ----------
const ListInfo &curList() {
  for (auto &l : lists) if (l.id == curListId) return l;
  static ListInfo fallback{"main", "Einkaufsliste"};
  return lists.empty() ? fallback : lists[0];
}

std::vector<const Item *> openItems() {
  std::vector<const Item *> v;
  const String &lid = curList().id;
  for (auto &i : items) if (!i.d && i.l == lid) v.push_back(&i);
  return v;
}

void nextList() {
  if (lists.size() < 2) return;
  size_t k = 0;
  for (size_t j = 0; j < lists.size(); j++) if (lists[j].id == curList().id) k = j;
  curListId = lists[(k + 1) % lists.size()].id;
  prefs.putString("list", curListId);
}

void drawDisplay() {
  if (!oledPtr) return;            // ohne Display
  auto open = openItems();
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  // Kopfzeile
  // Listenname links, Anzahl offener Artikel rechts
  char cnt[12];
  snprintf(cnt, sizeof(cnt), "%u%s", (unsigned)open.size(), WiFi.status() == WL_CONNECTED ? "" : " !");
  int cw = oled.getUTF8Width(cnt);
  String name = curList().name;
  if (lists.size() > 1) name += " >";   // Hinweis: es gibt weitere Listen (Doppelklick)
  while (oled.getUTF8Width(name.c_str()) > 124 - cw && name.length() > 1) {
    name.remove(name.length() - 1);
    while (name.length() && (name[name.length() - 1] & 0xC0) == 0x80) name.remove(name.length() - 1);
  }
  oled.drawUTF8(0, 10, name.c_str());
  oled.drawUTF8(128 - cw, 10, cnt);
  oled.drawHLine(0, 13, 128);

  const int perPage = 3;
  int pages = max(1, (int)((open.size() + perPage - 1) / perPage));
  if (page >= pages) page = 0;
  if (open.empty()) {
    oled.drawUTF8(0, 30, "Alles erledigt :)");
  } else {
    for (int k = 0; k < perPage; k++) {
      int idx = page * perPage + k;
      if (idx >= (int)open.size()) break;
      String line = fmtQty(*open[idx]) + " " + open[idx]->t;   // "500 g Mehl"
      String cat = catOf(*open[idx]);
      if (cat.length()) line = utf8Prefix(catName(cat), 2) + " " + line;   // "Ju 500 g Mehl"
      // auf Displaybreite kuerzen (UTF-8-sicher ueber Pixelbreite)
      while (oled.getUTF8Width(line.c_str()) > 126 && line.length() > 3) {
        line.remove(line.length() - 1);
        while (line.length() && (line[line.length() - 1] & 0xC0) == 0x80) line.remove(line.length() - 1);
      }
      oled.drawUTF8(0, 26 + k * 12, line.c_str());
    }
    if (pages > 1) {
      char p[8];
      snprintf(p, sizeof(p), "%d/%d", page + 1, pages);
      oled.drawUTF8(128 - oled.getUTF8Width(p), 62, p);
    }
  }
  // Statuszeile
  oled.drawHLine(0, 51, 128);
  String s = statusLine;
  while (oled.getUTF8Width(s.c_str()) > (pages > 1 ? 100 : 128) && s.length() > 3) s.remove(s.length() - 1);
  oled.drawUTF8(0, 62, s.c_str());
  oled.sendBuffer();
}

// ---------- Status-LED ----------
// an          = druckt gerade
// kurz blitzen = Liste erfolgreich abgerufen (alle 15 s, "lebt")
// schnell blinken = kein WLAN oder Sync-Fehler
// langsam blinken = Drucker nicht erreichbar
void ledSet(bool on) { if (LED_PIN >= 0) digitalWrite(LED_PIN, (on != (bool)LED_ACTIVE_LOW) ? HIGH : LOW); }
void updateLed() {
  if (LED_PIN < 0 || printing) return;
  uint32_t t = millis();
  if (WiFi.status() != WL_CONNECTED || errSync) ledSet((t / 125) % 2);     // 4x pro Sekunde
  else if (errPrinter) ledSet((t / 500) % 2);                             // 1x pro Sekunde
  else ledSet((int32_t)(flashUntil - t) > 0);
}

void setStatus(const String &s) {
  statusLine = s;
  statusUntil = millis() + 8000;
  Serial.println(s);
  drawDisplay();
}

// ---------- GitHub ----------
bool githubGet(const String &url, JsonDocument &doc, JsonDocument &filter, int &code, bool useEtag, bool buffered = false) {
  WiFiClientSecure client;
  client.setInsecure();  // Hinweis: kein Zertifikatsabgleich
  HTTPClient http;
  if (!buffered) http.useHTTP10(true);  // Stream-Parsing nur ohne Chunked-Encoding
  http.setTimeout(15000);
  if (!http.begin(client, url)) { code = -1; return false; }
  http.addHeader("Accept", "application/vnd.github+json");
  http.addHeader("Authorization", String("Bearer ") + GITHUB_TOKEN);
  http.addHeader("User-Agent", "einkaufsliste-esp32");
  if (useEtag && etag.length()) http.addHeader("If-None-Match", etag);
  const char *hdrs[] = {"ETag"};
  http.collectHeaders(hdrs, 1);
  code = http.GET();
  bool ok = false;
  if (code == 200) {
    if (useEtag) etag = http.header("ETag");
    DeserializationError err;
    if (buffered) {
      String body = http.getString();   // komplette Antwort laden (robuster als der TLS-Stream)
      Serial.printf("Antwort: %u Bytes\n", (unsigned)body.length());
      err = deserializeJson(doc, body, DeserializationOption::Filter(filter));
    } else {
      err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
    }
    ok = !err;
    if (err) Serial.printf("JSON-Fehler: %s\n", err.c_str());
  }
  http.end();
  return ok;
}

// Liest die Gist-Antwort Stueck fuer Stueck und behaelt nur den Wert von "content"
// (die eigentliche Liste, wenige KB). Der Rest der Antwort (v. a. die lange Aenderungs-
// historie) wird verworfen, so bleibt der Speicherbedarf klein.
class ContentGrabber : public Stream {   // HTTPClient::writeToStream erwartet einen Stream
 public:
  String out;
  bool done = false;
  int available() override { return 0; }   // wird nur beschrieben, nie gelesen
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
  size_t write(uint8_t c) override { feed(c); return 1; }
  size_t write(const uint8_t *b, size_t n) override { for (size_t i = 0; i < n; i++) feed(b[i]); return n; }
 private:
  const char *key = "\"content\"";
  uint8_t ki = 0;
  int st = 0;           // 0 Schluessel suchen, 1 ':' erwarten, 2 '"' erwarten, 3 Wert lesen
  bool esc = false;
  void feed(uint8_t c) {
    if (done) return;
    switch (st) {
      case 0:
        if (c == (uint8_t)key[ki]) { if (key[++ki] == 0) { st = 1; ki = 0; } }
        else ki = (c == (uint8_t)key[0]) ? 1 : 0;
        break;
      case 1: if (c == ':') st = 2; else if (!isspace(c)) st = 0; break;
      case 2: if (c == '"') { st = 3; out.reserve(4096); } else if (!isspace(c)) st = 0; break;
      case 3:   // Wert lesen und JSON-Escapes direkt aufloesen (spart eine zweite Kopie im Speicher)
        if (uLeft) {
          int h = hexVal(c);
          if (h < 0) { uLeft = 0; break; }
          uVal = (uVal << 4) | h;
          if (--uLeft == 0) putCodepoint(uVal);
        } else if (esc) {
          esc = false;
          switch (c) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': uLeft = 4; uVal = 0; break;
            default: out += (char)c;   // \" \\ \/
          }
        }
        else if (c == '\\') esc = true;
        else if (c == '"') done = true;
        else out += (char)c;
        break;
    }
  }
  uint8_t uLeft = 0;
  uint32_t uVal = 0;
  uint32_t hiSur = 0;   // erste Haelfte eines Surrogat-Paars (Emoji)
  static int hexVal(uint8_t c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  }
  void putCodepoint(uint32_t cp) {
    if (cp >= 0xD800 && cp <= 0xDBFF) { hiSur = cp; return; }
    if (cp >= 0xDC00 && cp <= 0xDFFF) {
      if (!hiSur) return;
      cp = 0x10000 + ((hiSur - 0xD800) << 10) + (cp - 0xDC00);
    }
    hiSur = 0;
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
  }
};

// Holt den Inhalt der Listen-Datei. code: HTTP-Status (304 = unveraendert)
bool githubGetContent(const String &url, String &content, int &code) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, url)) { code = -1; return false; }
  http.addHeader("Accept", "application/vnd.github+json");
  http.addHeader("Authorization", String("Bearer ") + GITHUB_TOKEN);
  http.addHeader("User-Agent", "einkaufsliste-esp32");
  if (etag.length()) http.addHeader("If-None-Match", etag);
  const char *hdrs[] = {"ETag"};
  http.collectHeaders(hdrs, 1);
  code = http.GET();
  if (code < 0) Serial.printf("HTTP-Fehler %d (%s), WLAN-Status %d, RSSI %d, freier Speicher %u, groesster Block %u\n", code,
                              http.errorToString(code).c_str(), (int)WiFi.status(), (int)WiFi.RSSI(), (unsigned)ESP.getFreeHeap(),
                              (unsigned)ESP.getMaxAllocHeap());
  bool ok = false;
  if (code == 200) {
    ContentGrabber g;
    int n = http.writeToStream(&g);   // kuemmert sich auch um Chunked-Encoding
    Serial.printf("Antwort: %d Bytes, Liste: %u Bytes, freier Speicher: %u\n", n, (unsigned)g.out.length(), (unsigned)ESP.getFreeHeap());
    if (g.done) {
      content = std::move(g.out);   // Escapes sind schon aufgeloest, keine Kopie noetig
      etag = http.header("ETag");
      ok = true;
    } else Serial.println("Inhalt nicht gefunden");
  }
  http.end();
  return ok;
}

bool findGist() {
  if (gistId.length()) return true;
  for (int p = 1; p <= 5; p++) {
    JsonDocument filter;
    filter[0]["id"] = true;
    filter[0]["description"] = true;
    JsonDocument doc;
    int code;
    if (!githubGet("https://api.github.com/gists?per_page=100&page=" + String(p), doc, filter, code, false)) {
      setStatus("GitHub-Fehler " + String(code));
      return false;
    }
    JsonArray arr = doc.as<JsonArray>();
    for (JsonObject g : arr) {
      if (String((const char *)(g["description"] | "")) == GIST_DESC) {
        gistId = (const char *)g["id"];
        prefs.putString("gist", gistId);
        return true;
      }
    }
    if (arr.size() < 100) break;
  }
  setStatus("Liste nicht gefunden");
  return false;
}

void printList(bool onlyOpen, bool withMsg = true, bool msgOnly = false, const String &listId = "", const String &catId = "");

// Holt die Liste. Liefert true, wenn sich etwas geaendert hat.
bool fetchList() {
  if (WiFi.status() != WL_CONNECTED) return false;
  if (!findGist()) { errSync = true; return false; }

  String content;
  int code;
  bool ok = githubGetContent("https://api.github.com/gists/" + gistId, content, code);
  if (code == 304) { time(&lastSync); errSync = false; flashUntil = millis() + 80; return false; }   // unveraendert (zaehlt nicht gegen das Limit)
  if (!ok) {
    errSync = true;
    setStatus(code == 401 ? "Token ungueltig" : "Sync-Fehler " + String(code));
    if (code == 404) { gistId = ""; prefs.remove("gist"); }
    return false;
  }
  // Nur die Felder behalten, die der ESP32 braucht (spart viel Speicher)
  JsonDocument filter;
  filter["lists"][0]["id"] = true; filter["lists"][0]["name"] = true; filter["lists"][0]["del"] = true;
  filter["cats"][0]["id"] = true;  filter["cats"][0]["name"] = true;  filter["cats"][0]["del"] = true;
  for (const char *f : {"l", "t", "q", "d", "o", "e", "k", "del"}) filter["items"][0][f] = true;
  filter["msg"]["t"] = true;
  filter["print"] = true;
  JsonDocument list;
  DeserializationError jerr = deserializeJson(list, content, DeserializationOption::Filter(filter));
  content = String();   // Rohtext sofort freigeben
  if (jerr) {
    etag = "";   // sonst kaeme danach nur noch 304 und die Liste bliebe kaputt
    Serial.printf("Liste unlesbar: %s, freier Speicher %u\n", jerr.c_str(), (unsigned)ESP.getFreeHeap());
    setStatus("Liste unlesbar");
    return false;
  }

  lists.clear();
  for (JsonObject l : list["lists"].as<JsonArray>()) {
    if (l["del"] | false) continue;
    lists.push_back({String((const char *)(l["id"] | "")), String((const char *)(l["name"] | "Liste"))});
  }
  if (lists.empty()) lists.push_back({"main", "Einkaufsliste"});   // altes Format ohne Listen
  std::sort(lists.begin(), lists.end(), [](const ListInfo &a, const ListInfo &b) {
    if (a.id == "main") return b.id != "main";
    if (b.id == "main") return false;
    return a.id < b.id;
  });

  cats.clear();
  for (JsonObject c : list["cats"].as<JsonArray>()) {
    if (c["del"] | false) continue;
    cats.push_back({String((const char *)(c["id"] | "")), String((const char *)(c["name"] | ""))});
  }
  std::sort(cats.begin(), cats.end(), [](const CatInfo &a, const CatInfo &b) { return a.id < b.id; });

  items.clear();
  for (JsonObject i : list["items"].as<JsonArray>()) {
    if (i["del"] | false) continue;
    items.push_back({String((const char *)(i["l"] | "main")), String((const char *)(i["t"] | "")), i["q"] | 1.0, i["d"] | false, i["o"] | 0.0,
                     String((const char *)(i["e"] | "Stk")), String((const char *)(i["k"] | ""))});
  }
  // wie in der Web-App: nach Kategorie gruppiert ("Ohne Kategorie" zuletzt), darin nach Position
  std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
    int ra = catRank(a.k), rb = catRank(b.k);
    if (ra != rb) return ra < rb;
    return a.o < b.o;
  });
  message = (const char *)(list["msg"]["t"] | "");
  message.trim();
  time(&lastSync);
  errSync = false;
  flashUntil = millis() + 80;

  // Druckauftrag aus der Web-App?
  JsonObject job = list["print"];
  if (!job.isNull()) {
    String id = (const char *)(job["id"] | "");
    double at = job["at"] | 0.0;                    // ms seit 1970
    double nowMs = (double)time(nullptr) * 1000.0;
    if (id.length() && id != lastJobId) {
      lastJobId = id;
      prefs.putString("job", id);
      // nur frische Auftraege drucken (nicht alte nach einem Neustart)
      if (nowMs > 1.6e12 && nowMs - at < 120000.0) {
        drawDisplay();
        printList(job["onlyOpen"] | true, job["withMsg"] | true, job["msgOnly"] | false, String((const char *)(job["listId"] | "")),
                  String((const char *)(job["catId"] | "")));
      }
    }
  }
  return true;
}

// ---------- Drucker (Cat-Printer-Protokoll) ----------
static const NimBLEUUID SVC_ADV("af30"), SVC("ae30"), CH_W("ae01"), CH_N("ae02");
NimBLEClient *ble = nullptr;
NimBLERemoteCharacteristic *chW = nullptr;
volatile bool bleBusyPause = false;

uint8_t crc8(const uint8_t *d, size_t n) {
  uint8_t c = 0;
  for (size_t i = 0; i < n; i++) {
    c ^= d[i];
    for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
  }
  return c;
}

void bleWrite(const uint8_t *data, size_t len) {
  while (bleBusyPause) delay(5);
  size_t chunk = ble ? max(20, (int)ble->getMTU() - 3) : 20;
  for (size_t o = 0; o < len; o += chunk) {
    chW->writeValue(data + o, min(chunk, len - o), false);
  }
}

void sendCmd(uint8_t cmd, const uint8_t *data, uint16_t len) {
  uint8_t buf[8 + 64];
  buf[0] = 0x51; buf[1] = 0x78; buf[2] = cmd; buf[3] = 0;
  buf[4] = len & 0xFF; buf[5] = len >> 8;
  memcpy(buf + 6, data, len);
  buf[6 + len] = crc8(data, len);
  buf[7 + len] = 0xFF;
  bleWrite(buf, 8 + len);
}

void sendCmd1(uint8_t cmd, uint8_t v) { sendCmd(cmd, &v, 1); }
void sendCmd16(uint8_t cmd, uint16_t v) { uint8_t d[2] = {(uint8_t)(v & 0xFF), (uint8_t)(v >> 8)}; sendCmd(cmd, d, 2); }

void onNotify(NimBLERemoteCharacteristic *, uint8_t *d, size_t n, bool) {
  // Flusskontrolle: 51 78 AE 01 01 00 10 .. = Pause, .. 00 .. = weiter
  if (n >= 7 && d[2] == 0xAE) bleBusyPause = (d[6] == 0x10);
}

bool forceDisconnect = false;
void disconnectPrinter();
void disconnectPrinterFwd() { forceDisconnect = true; disconnectPrinter(); forceDisconnect = false; }

bool printerConnected() { return ble && chW && ble->isConnected(); }

// quiet = ohne Meldungen auf dem Display (fuers Wachhalten); scanIfKnown = auch suchen,
// wenn die gespeicherte Adresse nicht antwortet
bool connectPrinter(bool quiet = false, uint32_t timeoutMs = 8000, bool scanIfKnown = true) {
  if (printerConnected()) return true;
  disconnectPrinterFwd();
  String addr = prefs.getString("printer", "");
  ble = NimBLEDevice::createClient();
  ble->setConnectTimeout(timeoutMs);   // NimBLE 2.x: Millisekunden
  bool ok = false;
  if (addr.length()) ok = ble->connect(NimBLEAddress(std::string(addr.c_str()), prefs.getUChar("ptype", 0)));
  if (!ok && (scanIfKnown || !addr.length())) {
    if (!quiet) setStatus("Suche Drucker ...");
    Serial.println("Drucker: Bluetooth-Suche ...");
    NimBLEScan *scan = NimBLEDevice::getScan();
    scan->setActiveScan(true);
    NimBLEScanResults res = scan->getResults(6000, false);   // blockierend, 6 s
    for (int i = 0; i < res.getCount() && !ok; i++) {
      const NimBLEAdvertisedDevice *dev = res.getDevice(i);
      if (!dev) continue;
      if (dev->getName() == PRINTER_NAME || dev->isAdvertisingService(SVC_ADV)) {
        ok = ble->connect(dev);
        if (ok) {
          prefs.putString("printer", dev->getAddress().toString().c_str());
          prefs.putUChar("ptype", dev->getAddress().getType());
        }
      }
    }
    scan->clearResults();
  }
  if (!ok) { if (!quiet) setStatus("Drucker nicht gefunden"); return false; }
  NimBLERemoteService *svc = ble->getService(SVC);
  if (!svc) { if (!quiet) setStatus("Drucker: Dienst fehlt"); return false; }
  chW = svc->getCharacteristic(CH_W);
  NimBLERemoteCharacteristic *chN = svc->getCharacteristic(CH_N);
  if (chN && chN->canNotify()) chN->subscribe(true, onNotify);
  return chW != nullptr;
}

void disconnectPrinter() {
#if PRINTER_STAY_CONNECTED
  if (!forceDisconnect && printerConnected()) return;   // Verbindung bleibt bestehen
#endif
  if (ble) {
    if (ble->isConnected()) ble->disconnect();
    NimBLEDevice::deleteClient(ble);
  }
  ble = nullptr;
  chW = nullptr;
  bleBusyPause = false;
}

// UTF-8 -> Codepage 437 (Zeichensatz der eingebauten GFX-Schrift, mit Umlauten)
String toCp437(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (c < 0x80) { o += (char)c; continue; }
    if (c == 0xC3 && i + 1 < s.length()) {
      uint8_t n = s[++i];
      switch (n) {
        case 0xA4: o += (char)0x84; break;  // ä
        case 0xB6: o += (char)0x94; break;  // ö
        case 0xBC: o += (char)0x81; break;  // ü
        case 0x84: o += (char)0x8E; break;  // Ä
        case 0x96: o += (char)0x99; break;  // Ö
        case 0x9C: o += (char)0x9A; break;  // Ü
        case 0x9F: o += (char)0xE1; break;  // ß
        case 0xA9: o += (char)0x82; break;  // é
        case 0xA8: o += (char)0x8A; break;  // è
        default: o += '?';
      }
      continue;
    }
    // andere Mehrbyte-Zeichen ueberspringen
    while (i + 1 < s.length() && ((uint8_t)s[i + 1] & 0xC0) == 0x80) i++;
    o += '?';
  }
  return o;
}

std::vector<String> wrapText(const String &s, size_t maxChars) {
  std::vector<String> lines;
  String cur;
  int start = 0;
  while (start <= (int)s.length()) {
    int sp = s.indexOf(' ', start);
    if (sp < 0) sp = s.length();
    String w = s.substring(start, sp);
    while (w.length() > maxChars) {               // ueberlange Woerter hart trennen
      if (cur.length()) { lines.push_back(cur); cur = ""; }
      lines.push_back(w.substring(0, maxChars));
      w = w.substring(maxChars);
    }
    String test = cur.length() ? cur + " " + w : w;
    if (test.length() <= maxChars) cur = test;
    else { lines.push_back(cur); cur = w; }
    start = sp + 1;
  }
  if (cur.length()) lines.push_back(cur);
  return lines;
}

// Sendet einen gerenderten Streifen Zeile fuer Zeile an den Drucker
void sendCanvas(GFXcanvas1 &cv) {
  const uint8_t *buf = cv.getBuffer();
  const int bpr = 384 / 8;
  uint8_t row[bpr];
  for (int y = 0; y < cv.height(); y++) {
    for (int b = 0; b < bpr; b++) {
      uint8_t v = buf[y * bpr + b];
      // GFX: hoechstes Bit = linkes Pixel; Drucker: niedrigstes Bit = linkes Pixel
      v = (v & 0xF0) >> 4 | (v & 0x0F) << 4;
      v = (v & 0xCC) >> 2 | (v & 0x33) << 2;
      v = (v & 0xAA) >> 1 | (v & 0x55) << 1;
      row[b] = v;
    }
    sendCmd(0xA2, row, bpr);
    delay(ROW_DELAY_MS);
  }
}

// catId: "" = alle Kategorien, "-" = nur ohne Kategorie, sonst nur diese Kategorie
void printList(bool onlyOpen, bool withMsg, bool msgOnly, const String &listId, const String &catId) {
  // welche Liste? Auftrag aus der Web-App nennt sie, die Taste nimmt die angezeigte
  String lid = listId.length() ? listId : curList().id;
  String lname = "Einkaufsliste";
  for (auto &l : lists) if (l.id == lid) lname = l.name;
  if (msgOnly && !message.length()) { setStatus("Keine Nachricht"); return; }
  if (msgOnly) withMsg = true;
  if (printing) return;
  printing = true;
  ledSet(true);
  setStatus("Verbinde Drucker ...");
  if (!connectPrinter()) { disconnectPrinterFwd(); printing = false; errPrinter = true; ledSet(false); return; }
  setStatus("Drucke ...");

  static const uint8_t LATTICE_ON[] = {0xAA, 0x55, 0x17, 0x38, 0x44, 0x5F, 0x5F, 0x5F, 0x44, 0x38, 0x2C};
  static const uint8_t LATTICE_OFF[] = {0xAA, 0x55, 0x17, 0, 0, 0, 0, 0, 0, 0, 0x17};
  sendCmd1(0xA3, 0x00); delay(20);
  sendCmd1(0xA4, 0x32); delay(20);
  sendCmd(0xA6, LATTICE_ON, sizeof(LATTICE_ON)); delay(20);
  sendCmd16(0xAF, PRINT_ENERGY); delay(20);
  sendCmd1(0xBE, 0x00); delay(20);
  sendCmd1(0xBD, 32); delay(20);

  // Kopf
  {
    GFXcanvas1 cv(384, 72);
    cv.fillScreen(0);
    cv.cp437(true);
    cv.setTextColor(1);
    String title = toCp437(msgOnly ? String("Nachricht") : lname);
    int ts = title.length() <= 16 ? 4 : 3;       // lange Namen kleiner
    if (title.length() > 21) title = title.substring(0, 21);
    cv.setTextSize(ts);
    cv.setTextWrap(false);
    cv.setCursor(max(0, (384 - (int)title.length() * 6 * ts) / 2), ts == 4 ? 4 : 10);
    cv.print(title);
    static const char *WD[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    char date[40];
    if (now > 1600000000) snprintf(date, sizeof(date), "%s, %02d.%02d.%04d", WD[t.tm_wday], t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
    else date[0] = 0;
    cv.setTextSize(2);
    cv.setCursor((384 - (int)strlen(date) * 12) / 2, 42);
    cv.print(date);
    for (int x = 8; x < 376; x += 14) cv.fillRect(x, 66, 8, 3, 1);
    sendCanvas(cv);
  }
  // nur eine Kategorie: ihren Namen unter den Kopf
  String onlyCat = catId == "-" ? String("") : catId;
  if (!msgOnly && catId.length()) {
    GFXcanvas1 cv(384, 34);
    cv.fillScreen(0);
    cv.cp437(true);
    cv.setTextColor(1);
    cv.setTextWrap(false);
    String n = toCp437(catName(onlyCat));
    if (n.length() > 21) n = n.substring(0, 21);
    cv.setTextSize(3);
    cv.setCursor(max(0, (384 - (int)n.length() * 18) / 2), 6);
    cv.print(n);
    sendCanvas(cv);
  }
  // Ueberschriften nur, wenn mehr als eine Kategorie auf dem Bon steht
  bool grouped = false;
  {
    String first;
    bool any = false;
    for (auto &i : items) {
      if (msgOnly || catId.length() || i.l != lid || (onlyOpen && i.d)) continue;
      String k = catOf(i);
      if (!any) { first = k; any = true; }
      else if (k != first) { grouped = true; break; }
    }
  }
  String lastCat = "\x01";   // noch keine Gruppe

  // Artikel
  int count = 0;
  for (auto &i : items) {
    if (msgOnly) break;
    if (i.l != lid) continue;
    if (onlyOpen && i.d) continue;
    String k = catOf(i);
    if (catId.length() && k != onlyCat) continue;
    if (grouped && k != lastCat) {
      // Kategorie als schwarzer Balken mit weisser Schrift
      lastCat = k;
      GFXcanvas1 cv(384, 46);
      cv.fillScreen(0);
      cv.cp437(true);
      cv.setTextWrap(false);
      cv.fillRect(4, 4, 376, 34, 1);
      cv.setTextColor(0);
      cv.setTextSize(3);
      String n = toCp437(catName(k));
      if (n.length() > 20) n = n.substring(0, 20);
      cv.setCursor(12, 10);
      cv.print(n);
      sendCanvas(cv);
    }
    count++;
    String q = fmtQty(i);
    // Textbreite: 384 px minus Kaestchen (40) und Menge rechts; Groesse 3 = 18 px pro Zeichen
    int maxChars = max(6, (int)((384 - 40 - 12 - (int)q.length() * 18) / 18));
    auto lines = wrapText(toCp437(i.t), maxChars);
    int h = lines.size() * 26 + 10;
    GFXcanvas1 cv(384, h);
    cv.fillScreen(0);
    cv.cp437(true);
    cv.setTextColor(1);
    cv.setTextWrap(false);
    // Kaestchen
    cv.drawRect(8, 4, 22, 22, 1);
    cv.drawRect(9, 5, 20, 20, 1);
    if (i.d) { cv.drawLine(12, 15, 18, 21, 1); cv.drawLine(18, 21, 26, 8, 1); }
    cv.setTextSize(3);
    for (size_t k = 0; k < lines.size(); k++) {
      cv.setCursor(40, 6 + k * 26);
      cv.print(lines[k]);
    }
    cv.setCursor(384 - 6 - (int)q.length() * 18, 6);
    cv.print(q);
    sendCanvas(cv);
  }
  if (!count && !msgOnly) {
    GFXcanvas1 cv(384, 40);
    cv.fillScreen(0);
    cv.setTextColor(1);
    cv.setTextSize(2);
    cv.setCursor(10, 10);
    cv.print("(nichts offen)");
    sendCanvas(cv);
  }

  // Nachricht
  if (withMsg && message.length()) {
    std::vector<String> lines;
    String m = toCp437(message);
    int start = 0;
    while (start <= (int)m.length()) {                 // Absaetze einzeln umbrechen
      int nl = m.indexOf('\n', start);
      if (nl < 0) nl = m.length();
      String par = m.substring(start, nl);
      par.trim();
      if (par.length()) { for (auto &l : wrapText(par, 20)) lines.push_back(l); }   // Groesse 3 = 18 px pro Zeichen
      else lines.push_back("");
      start = nl + 1;
    }
    GFXcanvas1 cv(384, 46 + lines.size() * 28 + 8);
    cv.fillScreen(0);
    cv.cp437(true);
    cv.setTextColor(1);
    cv.setTextWrap(false);
    for (int x = 8; x < 376; x += 14) cv.fillRect(x, 6, 8, 3, 1);
    cv.setTextSize(2);
    cv.setCursor(12, 20);
    cv.print("Nachricht:");
    cv.drawLine(12, 38, 12 + 10 * 12, 38, 1);
    cv.setTextSize(3);
    for (size_t k = 0; k < lines.size(); k++) {
      cv.setCursor(12, 46 + k * 28);
      cv.print(lines[k]);
    }
    sendCanvas(cv);
  }

  sendCmd16(0xA1, 160); delay(80);   // ca. 2 cm Vorschub
  sendCmd(0xA6, LATTICE_OFF, sizeof(LATTICE_OFF));
  delay(1500);                       // Drucker fertig werden lassen
  disconnectPrinter();
  printing = false;
  lastPrinterContact = lastKeepTry = millis();
  keepFailed = false;
  errPrinter = false;
  ledSet(false);
  setStatus("Gedruckt (" + String(count) + ")");
}

// ---------- Drucker wachhalten ----------
// Verbindet sich kurz mit dem Drucker, schickt zwei harmlose Abfragen und trennt wieder
// (bei PRINTER_STAY_CONNECTED bleibt die Verbindung bestehen).
// Kennt der ESP32 den Drucker noch nicht (z. B. frisch geflasht), sucht er ihn per Bluetooth.
void keepPrinterAwake() {
  bool known = prefs.getString("printer", "").length() > 0;
  // Bekannte Adresse: nur direkt verbinden (kurz, blockiert kaum). Unbekannt: suchen.
  bool ok = connectPrinter(true, 4000, false);
  if (ok) {
    sendCmd1(0xA3, 0x00); delay(100);   // Status abfragen
    sendCmd1(0xA8, 0x00); delay(200);   // Geraeteinfo abfragen
  }
  errPrinter = !ok;
  keepFailed = !ok;
  if (ok) lastPrinterContact = millis();
  Serial.printf("Wachhalten: %s\n", ok ? (known ? "ok" : "ok, Drucker gefunden und gespeichert")
                                          : "Drucker nicht erreichbar (aus, zu weit weg oder mit anderem Geraet verbunden)");
  disconnectPrinter();
}

// ---------- Taster ----------
struct Button {
  int pin;
  bool down = false;
  uint32_t since = 0;
  bool longDone = false;
  uint32_t clickAt = 0;            // Zeitpunkt eines Klicks, der noch auf einen zweiten wartet
};
static const uint32_t DOUBLE_MS = 400;
Button btns[2] = {{PRG_PIN}, {EXTERNAL_BUTTON_PIN}};

void handleButtons() {
  for (auto &b : btns) {
    if (b.pin < 0) continue;
    bool pressed = digitalRead(b.pin) == LOW;
    uint32_t now = millis();
    if (pressed && !b.down) { b.down = true; b.since = now; b.longDone = false; }
    if (pressed && b.down && !b.longDone && now - b.since > 2000) {
      b.longDone = true;
      setStatus("Lade Liste ...");
      etag = "";
      forceFetch = true;
    }
    if (!pressed && b.down) {
      b.down = false;
      if (!b.longDone && now - b.since > 40) {
        if (b.clickAt && now - b.clickAt < DOUBLE_MS) {   // Doppelklick: naechste Liste
          b.clickAt = 0;
          nextList();
          page = 0;
          setStatus(curList().name);
        } else {
          b.clickAt = now;                                // erst warten, ob ein zweiter Klick kommt
        }
      }
    }
    if (!b.down && b.clickAt && now - b.clickAt >= DOUBLE_MS) {   // Einzelklick: drucken
      b.clickAt = 0;
      printList(true);
    }
  }
}

// ---------- WLAN ----------
void ensureWifi() {
  static uint32_t lastTry = 0;
  if (WiFi.status() == WL_CONNECTED) return;
  if (millis() - lastTry < 10000 && lastTry) return;
  lastTry = millis();
  setStatus("WLAN ...");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
#if defined(WIFI_TX_POWER)
  WiFi.setTxPower(WIFI_TX_POWER);       // eigener Wert aus config.h, z. B. WIFI_POWER_15dBm
#elif WIFI_TX_LOW
  WiFi.setTxPower(WIFI_POWER_8_5dBm);   // C3-Mini-Boards: sonst oft keine stabile Verbindung
#endif
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(250);
  if (WiFi.status() == WL_CONNECTED) {
    setStatus(WiFi.localIP().toString());
    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
    forceFetch = true;
  } else {
    setStatus("WLAN fehlt");
  }
}

// ---------- OTA (Update per WLAN) ----------
bool otaStarted = false;
volatile bool otaRunning = false;

void otaShow(const String &s) {
  Serial.println(s);
  if (!oledPtr) return;
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawUTF8(0, 28, "Firmware-Update");
  oled.drawUTF8(0, 46, s.c_str());
  oled.sendBuffer();
}

void startOta() {
  if (!OTA_ENABLE || otaStarted || WiFi.status() != WL_CONNECTED) return;
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setTimeout(10000);       // Standard 1 s ist bei knappem WLAN zu kurz (Abbruch "Empfang")
  ArduinoOTA.onStart([]() {
    otaRunning = true;
    disconnectPrinterFwd();
    NimBLEDevice::deinit(true);      // Bluetooth ganz aus: Funk gehoert dem WLAN (Neustart folgt ohnehin)
    WiFi.setTxPower(WIFI_POWER_19_5dBm);   // fuer die Dauer des Updates volle Sendeleistung
    if (LED_PIN >= 0) ledSet(true);
    otaShow("startet ...");
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static int last = -1;
    int pct = total ? (int)(done * 100UL / total) : 0;
    if (pct == last) return;
    last = pct;
    if (pct % 5 == 0) otaShow(String(pct) + " %");
  });
  ArduinoOTA.onEnd([]() { otaShow("fertig, Neustart"); });
  ArduinoOTA.onError([](ota_error_t e) {
    otaRunning = false;
    const char *msg = e == OTA_BEGIN_ERROR ? "kein Platz" :
                      e == OTA_CONNECT_ERROR ? "Verbindung" : e == OTA_RECEIVE_ERROR ? "Empfang" : "Abschluss";
    setStatus(String("OTA-Fehler: ") + msg);
    delay(3000);
    ESP.restart();                   // Bluetooth und Sendeleistung sauber neu starten
  });
  ArduinoOTA.begin();
  otaStarted = true;
  Serial.printf("OTA bereit: %s.local (%s)\n", OTA_HOSTNAME, WiFi.localIP().toString().c_str());
}

// ---------- Setup / Loop ----------
void setup() {
  Serial.begin(115200);
  delay(200);
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
    Serial.printf("WLAN getrennt, Grund %d, freier Speicher %u\n", (int)info.wifi_sta_disconnected.reason, (unsigned)ESP.getFreeHeap());
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  initOled();
  if (PRG_PIN >= 0) pinMode(PRG_PIN, INPUT_PULLUP);
  if (EXTERNAL_BUTTON_PIN >= 0) pinMode(EXTERNAL_BUTTON_PIN, INPUT_PULLUP);
  if (LED_PIN >= 0) { pinMode(LED_PIN, OUTPUT); ledSet(true); }   // an bis zum ersten Abruf

  if (oledPtr) {
    bool ok = oled.begin();
    oled.setPowerSave(0);
    oled.setContrast(255);
    Serial.printf("OLED begin: %s\n", ok ? "ok" : "Fehler");
    // Test: Display 1 s komplett hell
    oled.clearBuffer();
    oled.drawBox(0, 0, 128, 64);
    oled.sendBuffer();
    delay(1000);
    oled.enableUTF8Print();
  }
  setStatus(String("Einkaufsliste v") + FW_VERSION);

  prefs.begin("einkauf", false);
  if (!gistId.length()) gistId = prefs.getString("gist", "");
  lastJobId = prefs.getString("job", "");
  curListId = prefs.getString("list", "main");

  NimBLEDevice::init("");
  NimBLEDevice::setMTU(185);

  ensureWifi();
}

void loop() {
  ensureWifi();
  startOta();
  if (otaStarted) ArduinoOTA.handle();
  if (otaRunning) { delay(1); return; }   // waehrend des Updates nichts anderes tun
  handleButtons();

  if (!printing && (forceFetch || millis() - lastFetch > POLL_SECONDS * 1000UL)) {
    forceFetch = false;
    lastFetch = millis();
    bool changed = fetchList();
    if (changed || lastSync) {
      struct tm t;
      if (lastSync && localtime_r(&lastSync, &t) && (int32_t)(millis() - statusUntil) > 0) {
        char s[24];
        snprintf(s, sizeof(s), "Sync %02d:%02d", t.tm_hour, t.tm_min);
        statusLine = s;
      }
      drawDisplay();
    }
  }

  if (KEEPALIVE_MINUTES > 0 && !printing) {
#if PRINTER_STAY_CONNECTED
    uint32_t interval = printerConnected() ? 60000UL : KEEPALIVE_RETRY_SECONDS * 1000UL;
#else
    uint32_t interval = keepFailed ? KEEPALIVE_RETRY_SECONDS * 1000UL : KEEPALIVE_MINUTES * 60000UL;
#endif
    if (millis() - lastKeepTry > interval) {
      lastKeepTry = millis();
      keepPrinterAwake();
    }
  }

  updateLed();

  if (millis() - lastPage > 4000) {   // Seiten durchblaettern
    lastPage = millis();
    page++;
    drawDisplay();
  }
  delay(10);
}
