// Desenho da página home, no estilo do FM1.
#include "app.h"
#include <LittleFS.h>
#include <AnimatedGIF.h>
#include <ESP8266WiFi.h>
#include <time.h>

TFT_eSPI tft;
static bool uiReady = false;

// cores
static uint16_t C_ACC, C_ACC2, C_TRK, C_LAV, C_GRY, C_SEP;
static const uint16_t C_W = TFT_WHITE, C_B = TFT_BLACK;

static void setColors() {
  C_ACC = cfg.purple ? tft.color565(181, 124, 255) : tft.color565(24, 206, 115);
  C_ACC2 = cfg.purple ? tft.color565(143, 98, 214) : tft.color565(57, 165, 139);
  C_TRK = cfg.purple ? tft.color565(42, 33, 72) : tft.color565(32, 36, 74);
  C_LAV = cfg.purple ? tft.color565(228, 214, 251) : tft.color565(222, 218, 246);
  C_GRY = tft.color565(111, 109, 123);
  C_SEP = tft.color565(40, 40, 44);
}

static const char* DOW[] = {"DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SAB"};
static const char* DOWL[] = {"DOMINGO", "SEGUNDA-FEIRA", "TERCA-FEIRA", "QUARTA-FEIRA", "QUINTA-FEIRA", "SEXTA-FEIRA", "SABADO"};
static const char* MON[] = {"JAN", "FEV", "MAR", "ABR", "MAI", "JUN", "JUL", "AGO", "SET", "OUT", "NOV", "DEZ"};

// ---------- texto ----------
String asciiUpper(const String& s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    uint16_t cp = c;
    if ((c & 0xE0) == 0xC0 && i + 1 < s.length()) { cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); i++; }
    else if ((c & 0xF0) == 0xE0) { i += 2; o += ' '; continue; }       // emoji/outros: vira espaço
    else if ((c & 0xF8) == 0xF0) { i += 3; continue; }
    char r;
    if (cp < 128) r = cp;
    else if ((cp >= 0xC0 && cp <= 0xC5) || (cp >= 0xE0 && cp <= 0xE5)) r = 'A';
    else if (cp == 0xC7 || cp == 0xE7) r = 'C';
    else if ((cp >= 0xC8 && cp <= 0xCB) || (cp >= 0xE8 && cp <= 0xEB)) r = 'E';
    else if ((cp >= 0xCC && cp <= 0xCF) || (cp >= 0xEC && cp <= 0xEF)) r = 'I';
    else if ((cp >= 0xD2 && cp <= 0xD6) || (cp >= 0xF2 && cp <= 0xF6)) r = 'O';
    else if ((cp >= 0xD9 && cp <= 0xDC) || (cp >= 0xF9 && cp <= 0xFC)) r = 'U';
    else if (cp == 0xD1 || cp == 0xF1) r = 'N';
    else r = ' ';
    o += (char)toupper(r);
  }
  o.trim();
  return o;
}

static void txt(int x, int y, const String& s, uint16_t fg, uint16_t bg = TFT_BLACK, uint8_t size = 1, uint8_t datum = TL_DATUM) {
  tft.setTextSize(size);
  tft.setTextColor(fg, bg);
  tft.setTextDatum(datum);
  tft.drawString(s, x, y);
}

// ---------- GIF ----------
static AnimatedGIF* gif = nullptr;
static File gfile;
static int gifX = 166, gifY = 54;
static uint32_t nextFrameAt = 0;
static char gifMon[16] = "";

static void* gOpen(const char* fname, int32_t* size) {
  gfile = LittleFS.open(fname, "r");
  if (!gfile) return nullptr;
  *size = gfile.size();
  return &gfile;
}
static void gClose(void*) { if (gfile) gfile.close(); }
static int32_t gRead(GIFFILE* f, uint8_t* buf, int32_t len) {
  File* fh = (File*)f->fHandle;
  int32_t r = len;
  if (f->iSize - f->iPos < len) r = f->iSize - f->iPos;
  if (r <= 0) return 0;
  r = fh->read(buf, r);
  f->iPos = fh->position();
  return r;
}
static int32_t gSeek(GIFFILE* f, int32_t pos) {
  File* fh = (File*)f->fHandle;
  fh->seek(pos);
  f->iPos = fh->position();
  return f->iPos;
}
static void gDraw(GIFDRAW* d) {
  static uint16_t line[64];
  int w = d->iWidth;
  if (d->iX + w > 64) w = 64 - d->iX;
  if (w <= 0) return;
  int y = gifY + d->iY + d->y;
  if (d->iY + d->y >= 64) return;
  uint8_t* s = d->pPixels;
  uint16_t* pal = d->pPalette;
  if (!d->ucHasTransparency) {
    for (int x = 0; x < w; x++) line[x] = pal[s[x]];
    tft.pushImage(gifX + d->iX, y, w, 1, line);
    return;
  }
  // desenha só os trechos que não são transparentes
  int x = 0;
  while (x < w) {
    while (x < w && s[x] == d->ucTransparent) x++;
    int start = x, n = 0;
    while (x < w && s[x] != d->ucTransparent) line[n++] = pal[s[x++]];
    if (n) tft.pushImage(gifX + d->iX + start, y, n, 1, line);
  }
}

void uiPauseGif() {
  if (gif) { gif->close(); delete gif; gif = nullptr; }
}

static bool openGif(const char* id) {
  uiPauseGif();
  tft.fillRect(166, 54, 64, 64, C_B);
  if (!id) return false;
  gif = new AnimatedGIF();
  if (!gif) return false;
  gif->begin(GIF_PALETTE_RGB565_LE);
  String p = monPath(id);
  if (!gif->open(p.c_str(), gOpen, gClose, gRead, gSeek, gDraw)) { delete gif; gif = nullptr; return false; }
  int cw = min(64, gif->getCanvasWidth()), ch = min(64, gif->getCanvasHeight());
  gifX = 166 + (64 - cw) / 2;
  gifY = 54 + (64 - ch);
  strlcpy(gifMon, id, sizeof(gifMon));
  nextFrameAt = 0;
  return true;
}

void uiReloadGif() {
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  openGif(currentMonId(t.tm_hour));
}

// ---------- partes da tela ----------
static int lastMin = -1, lastHour = -1, lastDay = -1, lastTask = -1;
static String lastMon = "";
static uint32_t toastUntil = 0;

static bool timeValid() { return time(nullptr) > 1700000000; }

static void drawHeader(const struct tm& t) {
  tft.fillRect(0, 0, 240, 16, C_B);
  tft.fillRect(6, 5, 7, 7, C_W);
  if (timeValid()) txt(18, 5, String(DOW[t.tm_wday]) + " " + t.tm_mday + " " + MON[t.tm_mon], C_W);
  else txt(18, 5, "SINCRONIZANDO", C_GRY);
  String right = apMode ? "AP" : (WiFi.status() == WL_CONNECTED ? "WIFI" : "OFF");
  txt(212, 5, right, apMode ? C_ACC : C_GRY, C_B, 1, TR_DATUM);
  tft.drawRect(216, 4, 15, 8, C_ACC2);
  int bars = WiFi.status() == WL_CONNECTED ? 3 : 0;
  for (int i = 0; i < bars; i++) tft.fillRect(218 + i * 4, 6, 3, 4, C_ACC2);
}

static void tab(int i, const char* label, const String& val, float frac) {
  int x = i * 60;
  tft.fillRect(x + 1, 17, 59, 32, C_B);
  txt(x + 5, 21, label, C_LAV);
  txt(x + 5, 32, val, C_W);
  int d = val.indexOf('`');  // marcador do símbolo de grau
  if (d >= 0) { tft.fillRect(x + 5 + d * 6, 32, 6, 8, C_B); tft.drawCircle(x + 7 + d * 6, 33, 1, C_W); }
  tft.fillRect(x + 5, 44, 50, 2, C_TRK);
  if (frac > 1) frac = 1;
  if (frac > 0) tft.fillRect(x + 5, 44, (int)(50 * frac), 2, C_ACC);
}

static String deg(float v) { return String((int)roundf(v)) + "`C"; }

static void drawTabs(int taskIdx) {
  tft.drawFastHLine(0, 16, 240, C_SEP);
  tft.drawFastHLine(0, 49, 240, C_SEP);
  for (int i = 1; i < 4; i++) tft.drawFastVLine(i * 60, 17, 32, C_SEP);
  tab(0, "TEMP", wx.ok ? deg(wx.temp) : "--", wx.ok ? wx.temp / 40.0f : 0);
  tab(1, "CHUVA", wx.ok ? String(wx.rain0) + "%" : "--", wx.ok ? wx.rain0 / 100.0f : 0);
  tab(2, "AMANHA", wx.ok ? deg(wx.tMax1) : "--", wx.ok ? wx.tMax1 / 40.0f : 0);
  if (taskCount) tab(3, "TAREFAS", String(taskIdx + 1) + "/" + taskCount, (taskIdx + 1) / (float)taskCount);
  else tab(3, "TAREFAS", tasksOk ? "0" : "--", 0);
}

static void drawTime(const struct tm& t) {
  tft.fillRect(8, 56, 156, 44, C_B);
  char buf[8];
  if (timeValid()) snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
  else strcpy(buf, "--:--");
  txt(10, 58, buf, C_W, C_B, 5);
  tft.fillRect(8, 104, 156, 10, C_B);
  if (timeValid()) txt(12, 106, DOWL[t.tm_wday], C_LAV);
}

static void drawLv(const char* id) {
  tft.fillRect(160, 119, 80, 14, C_B);
  Mon* m = id ? findMon(id) : nullptr;
  if (!m) return;
  txt(166, 121, m->type, C_LAV);
  txt(232, 121, String("LV ") + m->lv, C_W, C_B, 1, TR_DATUM);
  tft.fillRect(166, 130, 64, 2, C_TRK);
  int w = (int)(64.0f * m->xp / needXp(m->lv));
  if (w > 0) tft.fillRect(166, 130, min(64, w), 2, C_ACC);
}

static void drawTaskBox(int idx) {
  tft.fillRect(8, 136, 224, 30, C_B);
  tft.drawRect(8, 136, 224, 30, C_SEP);
  if (!taskCount) {
    txt(120, 147, tasksOk ? "NENHUMA TAREFA" : (cfg.token.length() ? "BUSCANDO TAREFAS" : "CONFIGURE O NOTION"), C_GRY, C_B, 1, TC_DATUM);
    return;
  }
  const Task& tk = tasks[idx];
  String k = String(idx + 1) + "/" + taskCount;
  txt(14, 147, k, C_GRY);
  int x0 = 14 + (k.length() + 1) * 6;
  const char* tag = tk.urgent ? "URG" : "FAZER";
  int tagW = strlen(tag) * 6;
  if (tk.urgent) { tft.fillRect(226 - tagW - 2, 145, tagW + 4, 11, C_ACC); txt(226, 147, tag, C_B, C_ACC, 1, TR_DATUM); }
  else txt(226, 147, tag, C_LAV, C_B, 1, TR_DATUM);
  int maxc = (226 - tagW - 8 - x0) / 6;
  String n = tk.name;
  if ((int)n.length() <= maxc) { txt(x0, 147, n, C_W); return; }
  int cut = n.lastIndexOf(' ', maxc);
  if (cut <= 0) cut = maxc;
  String l1 = n.substring(0, cut), l2 = n.substring(cut); l2.trim();
  if ((int)l2.length() > maxc) l2 = l2.substring(0, maxc - 2) + "..";
  txt(x0, 142, l1, C_W);
  txt(x0, 152, l2, C_W);
}

static void drawProg(float f) {
  tft.fillRect(8, 168, 224, 2, C_TRK);
  if (f > 0) tft.fillRect(8, 168, (int)(224 * f), 2, C_ACC);
}

static void drawTicks(const struct tm& t) {
  tft.fillRect(0, 176, 240, 40, C_B);
  for (int i = 0; i <= 24; i++) {
    int x = 8 + i * 223 / 24;
    bool big = i % 6 == 0;
    tft.drawFastVLine(x, big ? 191 : 195, big ? 9 : 5, big ? C_W : C_GRY);
    if (big) { char b[4]; snprintf(b, 4, "%02d", i); txt(x, 204, b, C_GRY, C_B, 1, TC_DATUM); }
  }
  if (timeValid()) {
    int x = 8 + (int)((t.tm_hour + t.tm_min / 60.0f) * 223 / 24);
    tft.fillRect(x, 184, 2, 16, C_ACC);
  }
}

static void drawFooter(const char* id) {
  tft.fillRect(0, 224, 240, 16, C_B);
  tft.drawFastHLine(0, 223, 240, C_SEP);
  String name = id ? asciiUpper(String(id)) : String("SEM TIME");
  txt(6, 229, name, C_W);
  txt(6 + (name.length() + 2) * 6, 229, cfg.city, C_GRY);
  String ip = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  txt(234, 229, ip, C_LAV, C_B, 1, TR_DATUM);
}

// ---------- API ----------
void uiSetBacklight() {
  int v = map(cfg.bright, 0, 100, 0, 1023);
  analogWriteRange(1023);
  analogWrite(BL_PIN, cfg.blInvert ? 1023 - v : v);
}

void uiInit() {
  Serial.println(F("[ui] init tela"));
  pinMode(BL_PIN, OUTPUT);
  tft.init();
  tft.setRotation(0);
  tft.setSwapBytes(true);
  tft.setTextFont(1);
  tft.fillScreen(TFT_BLACK);
  setColors();
  uiSetBacklight();
  uiReady = true;
  Serial.println(F("[ui] tela ok"));
}

void uiMessage(const String& l1, const String& l2, const String& l3) {
  Serial.printf("[ui] %s | %s | %s\n", l1.c_str(), l2.c_str(), l3.c_str());
  if (!uiReady) return;
  uiPauseGif();
  setColors();
  tft.fillScreen(C_B);
  txt(120, 90, l1, C_ACC, C_B, 2, TC_DATUM);
  txt(120, 120, l2, C_W, C_B, 1, TC_DATUM);
  txt(120, 134, l3, C_LAV, C_B, 1, TC_DATUM);
}

static int taskIndexFor(const struct tm& t) {
  if (!taskCount) return 0;
  return ((t.tm_hour * 60 + t.tm_min) / 5) % taskCount;
}

void uiDrawAll() {
  setColors();
  tft.fillScreen(C_B);
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  int ti = taskIndexFor(t);
  const char* id = currentMonId(t.tm_hour);
  drawHeader(t); drawTabs(ti); drawTime(t); drawLv(id); drawTaskBox(ti); drawTicks(t); drawFooter(id);
  drawProg(((t.tm_min % 5) * 60 + t.tm_sec) / 300.0f);
  openGif(id);
  lastMin = t.tm_min; lastHour = t.tm_hour; lastDay = t.tm_mday; lastTask = ti; lastMon = id ? id : "";
  toastUntil = 0;
}

// Redesenha só o que depende de dados (sem apagar a tela).
void uiRefreshData() {
  setColors();
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  int ti = taskIndexFor(t);
  const char* id = currentMonId(t.tm_hour);
  drawHeader(t); drawTabs(ti); drawLv(id); drawFooter(id);
  if (!toastUntil) drawTaskBox(ti);
  lastTask = ti;
  if (!gif || lastMon != (id ? id : "")) { openGif(id); lastMon = id ? id : ""; }
}

void uiToast(const String& msg) {
  tft.fillRect(8, 136, 224, 30, C_ACC);
  txt(120, 147, msg, C_B, C_ACC, 1, TC_DATUM);
  toastUntil = millis() + 4000;
}

void uiLoop() {
  uint32_t ms = millis();
  // quadro do GIF
  if (gif && (int32_t)(ms - nextFrameAt) >= 0) {
    int delayMs = 0;
    if (!gif->playFrame(false, &delayMs)) gif->reset();
    if (delayMs < 20) delayMs = 20;
    nextFrameAt = ms + delayMs;
  }
  static uint32_t lastCheck = 0;
  if (ms - lastCheck < 500) return;
  lastCheck = ms;

  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  if (t.tm_min != lastMin) {
    drawTime(t);
    drawTicks(t);
    if (t.tm_mday != lastDay) { drawHeader(t); lastDay = t.tm_mday; }
    lastMin = t.tm_min;
  }
  const char* id = currentMonId(t.tm_hour);
  if (lastMon != (id ? id : "")) {
    lastMon = id ? id : "";
    drawLv(id); drawFooter(id); openGif(id);
  }
  int ti = taskIndexFor(t);
  if (toastUntil && (int32_t)(ms - toastUntil) >= 0) { toastUntil = 0; drawTaskBox(ti); drawLv(id); }
  if (ti != lastTask) {
    lastTask = ti;
    drawTabs(ti);
    if (!toastUntil) drawTaskBox(ti);
  }
  static uint32_t lastProg = 0;
  if (ms - lastProg > 3000) { lastProg = ms; drawProg(((t.tm_min % 5) * 60 + t.tm_sec) / 300.0f); }
}
