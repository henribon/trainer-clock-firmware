// Telas do relógio (240x240):
//  - Home: três páginas que se revezam (HORA, CLIMA, TAREFAS). O GIF do Pokémon, o tipo/LV e o
//    rodapé ficam fixos em todas. Com um Pokémon selvagem por perto, ele aparece no lugar do
//    Pokémon do time e a faixa de baixo vira o aviso de captura.
//  - Batalha: durante o foco. Adversário no alto (imagem parada), seu Pokémon embaixo (animado),
//    tempo restante grande e a vida do adversário caindo com o tempo.
//  - Cartão de treinador: 15 s a cada hora, no minuto 30 (insígnias e números da jornada).
// A memória só aguenta um GIF animado por vez.
#include "app.h"
#include <LittleFS.h>
#include <AnimatedGIF.h>
#include <ESP8266WiFi.h>
#include <time.h>
#include <new>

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

static void bar(int x, int y, int w, int h, float frac) {
  tft.fillRect(x, y, w, h, C_TRK);
  if (frac > 1) frac = 1;
  if (frac > 0) tft.fillRect(x, y, max(1, (int)(w * frac)), h, C_ACC);
}

// ---------- GIF ----------
static AnimatedGIF* gif = nullptr;
static File gfile;
static int gifX = 166, gifY = 54;
static uint32_t nextFrameAt = 0;
// Tamanho fixo de propósito: um String criado logo depois de fechar o GIF caía no buraco de
// ~24 KB que ele deixa, e o GIF não cabia mais de volta (sumia até reiniciar).
static char gifKey[24] = "";   // espécie@posição do GIF animado aberto
static char homeKey[16] = "";  // o que a home quer mostrar (evita reabrir um GIF que falhou)
static uint16_t gifFails = 0;
static bool gifHold = false;        // rede em andamento: nada abre o GIF (só anota; abre ao soltar)
static bool stillSkipped = false;   // a imagem parada do adversário ficou para depois
static uint32_t gifFailHeap = 0, gifFailBlock = 0;  // memória na última falha ao abrir o GIF
static uint32_t gifLastOk = 0;      // millis() da última vez em que havia GIF
static bool gifStuckLogged = false;
bool uiGifOk() { return gif != nullptr; }
uint16_t uiGifFails() { return gifFails; }
void uiGifDiag(uint32_t* failHeap, uint32_t* failBlock, uint32_t* downSec) {
  *failHeap = gifFailHeap; *failBlock = gifFailBlock;
  *downSec = gif ? 0 : (millis() - gifLastOk) / 1000;
}
static void gifFailed() {
  gifFails++;
  gifFailHeap = ESP.getFreeHeap();
  gifFailBlock = ESP.getMaxFreeBlockSize();
}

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
  gifKey[0] = 0;
}

static AnimatedGIF* gifOpenAt(const char* sp, int bx, int by) {
  if (gifHold) return nullptr;  // rede em andamento: abre quando soltar (a imagem antiga fica parada)
  tft.fillRect(bx, by, 64, 64, C_B);
  if (!sp || !sp[0]) return nullptr;
  diagStage(7);
  // sem memória contínua suficiente: fica sem GIF em vez de reiniciar o relógio
  if (ESP.getMaxFreeBlockSize() < sizeof(AnimatedGIF) + 64) { gifFailed(); diagIdle(); return nullptr; }
  AnimatedGIF* g = new (std::nothrow) AnimatedGIF();
  if (!g) { gifFailed(); diagIdle(); return nullptr; }
  g->begin(GIF_PALETTE_RGB565_LE);
  char p[40];
  snprintf_P(p, sizeof(p), PSTR("/m/%s.gif"), sp);
  if (!g->open(p, gOpen, gClose, gRead, gSeek, gDraw)) { delete g; gifFailed(); diagIdle(); return nullptr; }
  int cw = min(64, g->getCanvasWidth()), ch = min(64, g->getCanvasHeight());
  gifX = bx + (64 - cw) / 2;
  gifY = by + (64 - ch);
  diagIdle();
  return g;
}

// GIF animado (só um por vez)
static void openGifAt(const char* sp, int bx, int by) {
  uiPauseGif();
  gif = gifOpenAt(sp, bx, by);
  if (gif) snprintf(gifKey, sizeof(gifKey), "%s@%d,%d", sp, bx, by);
  nextFrameAt = 0;
}

// Primeiro quadro, parado (abre, desenha e fecha)
static void drawStill(const char* sp, int bx, int by) {
  if (gifHold) { stillSkipped = true; return; }
  uiPauseGif();
  AnimatedGIF* g = gifOpenAt(sp, bx, by);
  if (!g) return;
  g->playFrame(false, nullptr);
  g->close();
  delete g;
}

// ---------- estado das telas ----------
enum { M_HOME, M_BATTLE, M_CARD };
static int mode = -1;
static uint32_t cardUntil = 0;
static int lastMin = -1, lastHour = -1, lastDay = -1, lastTask = -1, lastSec = -1;
static uint32_t toastUntil = 0;

static bool timeValid() { return time(nullptr) > 1700000000; }
static struct tm nowTm() { time_t n = time(nullptr); struct tm t; localtime_r(&n, &t); return t; }
static int wantMode() {
  if (focus.active) return M_BATTLE;
  if (cardUntil && (int32_t)(millis() - cardUntil) < 0) return M_CARD;
  return M_HOME;
}
static int toastY() { return mode == M_BATTLE ? 196 : 192; }

static void drawHeaderBase(const String& left, uint16_t color) {
  tft.fillRect(0, 0, 240, 16, C_B);
  tft.fillRect(6, 5, 7, 7, C_W);
  txt(18, 5, left, color);
  String right = apMode ? "AP" : (WiFi.status() == WL_CONNECTED ? "WIFI" : "OFF");
  txt(212, 5, right, apMode ? C_ACC : C_GRY, C_B, 1, TR_DATUM);
  tft.drawRect(216, 4, 15, 8, C_ACC2);
  int bars = WiFi.status() == WL_CONNECTED ? 3 : 0;
  for (int i = 0; i < bars; i++) tft.fillRect(218 + i * 4, 6, 3, 4, C_ACC2);
  tft.drawFastHLine(0, 16, 240, C_SEP);
}

static void drawFooter(const Mon* m) {
  tft.fillRect(0, 224, 240, 16, C_B);
  tft.drawFastHLine(0, 223, 240, C_SEP);
  String name = m ? monName(m) : String("SEM TIME");
  txt(6, 229, name, C_W);
  txt(6 + (name.length() + 2) * 6, 229, cfg.city, C_GRY);
  String ip = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  txt(234, 229, ip, C_LAV, C_B, 1, TR_DATUM);
}

// =================== HOME (páginas) ===================
// O GIF (166,54), o tipo/LV e o rodapé ficam fixos; só o conteúdo muda. Embaixo, a faixa mostra
// as páginas e o tempo de cada uma (ou o aviso de Pokémon selvagem).
enum { P_HORA, P_CLIMA, P_TAREFAS, P_COUNT };
static const char* PAGE_NAME[P_COUNT] = {"HORA", "CLIMA", "TAREFAS"};
static const uint16_t PAGE_SECS[P_COUNT] = {30, 15, 15};  // devagar, para não distrair
static int page = P_HORA;
static uint32_t pageSince = 0;

static void drawHeader(const struct tm& t) {
  if (!timeValid()) drawHeaderBase("SINCRONIZANDO", C_GRY);
  else if (enc.active) drawHeaderBase(String("! ENCONTRO  PB ") + trainer.balls, C_ACC);
  else if (teamCount) drawHeaderBase(String("TIME ") + (t.tm_hour % teamCount + 1) + "/" + teamCount + "  PC " + monCount, C_W);
  else drawHeaderBase(String("PC ") + monCount, C_W);
}

// Texto pequeno em que "`" vira o símbolo de grau.
static void txtDeg(int x, int y, const String& s, uint16_t fg) {
  txt(x, y, s, fg);
  for (int i = 0; i < (int)s.length(); i++)
    if (s[i] == '`') { tft.fillRect(x + i * 6, y, 6, 8, C_B); tft.drawCircle(x + 2 + i * 6, y + 1, 1, fg); }
}

static void drawLv(const Mon* m) {
  tft.fillRect(160, 119, 80, 14, C_B);
  if (enc.active) {
    Species* s = findSpecies(enc.sp);
    txt(166, 121, s ? s->type : "", C_LAV);
    txt(232, 121, String("LV ") + enc.lv, C_ACC, C_B, 1, TR_DATUM);
    return;
  }
  if (!m) return;
  txt(166, 121, monType(m), C_LAV);
  txt(232, 121, String("LV ") + m->lv, C_W, C_B, 1, TR_DATUM);
  bar(166, 130, 64, 2, (float)m->xp / needXp(m->lv));
}

static int taskIndexFor(const struct tm& t) {
  if (!taskCount) return 0;
  return ((t.tm_hour * 60 + t.tm_min) / 5) % taskCount;
}

// Apaga só a área de conteúdo (não toca no GIF, no tipo/LV, na faixa e no rodapé).
static void clearContent() {
  tft.fillRect(0, 17, 162, 117, C_B);   // esquerda, até y 133
  tft.fillRect(162, 17, 78, 37, C_B);   // acima do GIF
  tft.fillRect(0, 134, 240, 56, C_B);   // largura toda, y 134..189
}

// ---- página HORA ----
static void pageHoraTime(const struct tm& t) {
  char buf[8];
  if (timeValid()) snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
  else strcpy(buf, "--:--");
  txt(10, 30, buf, C_W, C_B, 5);
}

static void pageHora(const struct tm& t) {
  pageHoraTime(t);
  if (!timeValid()) return;
  txt(12, 80, DOWL[t.tm_wday], C_LAV);
  char d[4]; snprintf(d, sizeof(d), "%02d ", t.tm_mday);
  txt(10, 96, d, C_W, C_B, 3);
  txt(10 + 3 * 18, 96, MON[t.tm_mon], C_ACC, C_B, 3);
  txt(12, 124, String(t.tm_year + 1900), C_GRY);
  // a semana, com hoje em destaque
  static const char WD[] = "DSTQQSS";
  time_t now = time(nullptr);
  for (int i = 0; i < 7; i++) {
    time_t di = now + (i - t.tm_wday) * 86400L;
    struct tm dt; localtime_r(&di, &dt);
    int x = 10 + i * 32, y = 144;
    bool today = i == t.tm_wday;
    if (today) tft.fillRect(x, y, 28, 32, C_ACC); else tft.drawRect(x, y, 28, 32, C_SEP);
    char c[2] = {WD[i], 0};
    txt(x + 14, y + 5, c, today ? C_B : C_GRY, today ? C_ACC : C_B, 1, TC_DATUM);
    txt(x + 14, y + 18, String(dt.tm_mday), today ? C_B : C_W, today ? C_ACC : C_B, 1, TC_DATUM);
  }
}

// ---- página CLIMA ----
static const char* wxLabel(int c) {
  if (c < 0) return "--";
  if (c <= 1) return "CEU LIMPO";
  if (c == 2) return "PARCIAL";  // até 12 letras: em tamanho 2 não pode passar do GIF
  if (c == 3) return "NUBLADO";
  if (c == 45 || c == 48) return "NEVOA";
  if (c >= 95) return "TEMPESTADE";
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "NEVE";
  return "CHUVA";
}

static void pageClima(const struct tm& t) {
  txt(10, 22, cfg.city, C_LAV);
  if (!wx.ok) {
    txt(10, 36, "--", C_W, C_B, 5);
    txt(12, 84, "SEM DADOS DO CLIMA", C_GRY);
    txt(12, 96, "TENTANDO DE NOVO...", C_GRY);
    return;
  }
  String tv = String((int)roundf(wx.temp));
  txt(10, 36, tv, C_W, C_B, 5);
  int x = 10 + tv.length() * 30;
  tft.drawCircle(x + 5, 40, 4, C_W);
  tft.drawCircle(x + 5, 40, 3, C_W);
  txt(x + 13, 36, "C", C_W, C_B, 5);
  txt(12, 82, wxLabel(wx.code), C_ACC, C_B, 2);
  txtDeg(12, 104, String("MIN ") + (int)roundf(wx.tMin0) + "`C  MAX " + (int)roundf(wx.tMax0) + "`C", C_LAV);
  txt(12, 116, String("CHUVA HOJE ") + wx.rain0 + "%", C_W);
  bar(12, 127, 146, 3, wx.rain0 / 100.0f);
  tft.drawFastHLine(8, 138, 224, C_SEP);
  txtDeg(10, 146, String("AMANHA  ") + (int)roundf(wx.tMax1) + "`C  CHUVA " + wx.rain1 + "%", C_W);
  bar(10, 157, 220, 2, wx.rain1 / 100.0f);
  // tipos que ganham XP de clima agora (gamificação)
  String good;
  static const char* TY[] = {"NOR", "FOG", "AGU", "PLA", "ELE", "FAN", "PSI", "GEL"};
  for (const char* ty : TY) if (weatherMatches(ty, t.tm_hour)) { if (good.length()) good += " "; good += ty; }
  txt(10, 168, "BOM PARA:", C_LAV);
  txt(10 + 10 * 6, 168, good.length() ? good : String("NENHUM TIPO AGORA"), good.length() ? C_ACC : C_GRY);
}

// ---- página TAREFAS ----
// Quebra `s` em linhas de até `maxc` letras, cortando nos espaços. Devolve quantas linhas.
static int wrapLines(const String& s, int maxc, String* out, int maxLines) {
  int n = 0, pos = 0, len = s.length();
  while (pos < len && n < maxLines) {
    while (pos < len && s[pos] == ' ') pos++;
    if (pos >= len) break;
    int end = pos + maxc;
    if (end >= len) { out[n++] = s.substring(pos); break; }
    int cut = s.lastIndexOf(' ', end);
    if (cut <= pos) cut = end;
    out[n++] = s.substring(pos, cut);
    pos = cut;
  }
  if (n == maxLines && pos < len && n) { String& l = out[n - 1]; if ((int)l.length() > maxc - 2) l = l.substring(0, maxc - 2); l += ".."; }
  return n;
}

static void pageTarefas(const struct tm& t) {
  if (!taskCount) {
    txt(10, 22, "TAREFAS", C_LAV);
    txt(10, 50, tasksOk ? "NENHUMA" : "--", C_W, C_B, 2);
    txt(10, 72, tasksOk ? "TUDO FEITO!" : (cfg.token.length() ? "BUSCANDO TAREFAS" : "CONFIGURE O NOTION"), C_GRY);
    return;
  }
  int ti = taskIndexFor(t);
  const Task& tk = tasks[ti];
  txt(10, 22, String("TAREFA ") + (ti + 1) + "/" + taskCount, C_LAV);
  if (tk.urgent) { tft.fillRect(10, 34, 50, 11, C_ACC); txt(13, 36, "URGENTE", C_B, C_ACC); }
  else txt(10, 36, "A FAZER", C_GRY);
  String lines[4];
  int n = wrapLines(String(tk.name), 12, lines, 4);
  for (int i = 0; i < n; i++) txt(10, 52 + i * 18, lines[i], C_W, C_B, 2);
  // a tarefa da vez muda a cada 5 minutos
  bar(10, 127, 148, 2, ((t.tm_min % 5) * 60 + t.tm_sec) / 300.0f);
  tft.drawFastHLine(8, 138, 224, C_SEP);
  txt(10, 144, "A SEGUIR", C_LAV);
  for (int k = 1; k <= 3 && k < taskCount; k++) {
    const Task& nx = tasks[(ti + k) % taskCount];
    String nm = nx.name;
    if (nm.length() > 34) nm = nm.substring(0, 32) + "..";
    txt(10, 145 + k * 11, nx.urgent ? "!" : "-", nx.urgent ? C_ACC : C_GRY);
    txt(20, 145 + k * 11, nm, C_W);
  }
}

static void drawPage(const struct tm& t) {
  if (page == P_HORA) pageHora(t);
  else if (page == P_CLIMA) pageClima(t);
  else pageTarefas(t);
}

// ---- faixa de baixo: páginas ou aviso de Pokémon selvagem ----
static void drawBand() {
  tft.fillRect(0, 190, 240, 33, C_B);
  if (enc.active) {
    tft.drawRect(8, 192, 224, 28, C_ACC);
    txt(14, 197, asciiUpper(String(enc.sp)) + " SELVAGEM APARECEU!", C_W);
    uint32_t n = time(nullptr);
    uint32_t left = enc.until > n ? (enc.until - n + 59) / 60 : 0;
    txt(14, 208, String("CAPTURE NO PAINEL  ") + catchChance() + "%  " + left + " MIN", C_GRY);
    return;
  }
  for (int i = 0; i < P_COUNT; i++) {
    int x = 8 + i * 76;
    if (i == page) { tft.fillRect(x, 194, 72, 13, C_ACC); txt(x + 36, 197, PAGE_NAME[i], C_B, C_ACC, 1, TC_DATUM); }
    else { tft.drawRect(x, 194, 72, 13, C_SEP); txt(x + 36, 197, PAGE_NAME[i], C_GRY, C_B, 1, TC_DATUM); }
  }
}

static const char* homeSpecies(const Mon* m) { return enc.active ? enc.sp : (m ? m->sp : nullptr); }

static void syncHomeGif(const Mon* m) {
  const char* sp = homeSpecies(m);
  const char* k = sp ? sp : "";
  if (strcmp(k, homeKey) || (!gif && sp)) { strlcpy(homeKey, k, sizeof(homeKey)); openGifAt(sp, 166, 54); }
}

static void drawHomeAll() {
  struct tm t = nowTm();
  Mon* m = currentMon(t.tm_hour);
  if (!pageSince) pageSince = millis();
  drawHeader(t); drawPage(t); drawLv(m); drawBand(); drawFooter(m);
  const char* sp = homeSpecies(m);
  strlcpy(homeKey, sp ? sp : "", sizeof(homeKey));
  openGifAt(sp, 166, 54);
  lastMin = t.tm_min; lastHour = t.tm_hour; lastDay = t.tm_mday; lastTask = taskIndexFor(t);
}

// =================== BATALHA ===================
static void drawBattleTick() {
  uint32_t rem = focusRemaining();
  uint32_t total = focus.minutes * 60UL;
  // tempo restante: tamanho 5 até 99:59, tamanho 4 acima
  char buf[16];
  snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)(rem / 60), (unsigned)(rem % 60));
  static uint8_t lastSize = 0;
  uint8_t size = rem >= 6000 ? 4 : 5;
  if (size != lastSize) { tft.fillRect(8, 58, 156, 42, C_B); lastSize = size; }
  txt(8, 60, buf, C_W, C_B, size);
  // vida do adversário = tempo que falta
  bar(8, 46, 148, 4, total ? (float)rem / total : 0);
  // progresso do foco
  bar(8, 188, 224, 3, total ? 1.0f - (float)rem / total : 1);
}

static void drawBattleHint() {
  tft.fillRect(8, 196, 224, 24, C_B);
  txt(120, 205, "DESISTIR NO PAINEL = DESMAIO", C_GRY, C_B, 1, TC_DATUM);
}

static void drawBattleOwn(const Mon* m) {
  tft.fillRect(80, 120, 160, 50, C_B);
  if (!m) return;
  txt(84, 124, monName(m), C_W);
  txt(84, 136, String(monType(m)) + "  LV " + m->lv, C_LAV);
  bar(84, 148, 140, 2, (float)m->xp / needXp(m->lv));
  txt(84, 158, String("VITORIA: +") + focusRewardXp() + " XP", C_GRY);
}

static void drawBattleAll() {
  Mon* m = findMon(focus.uid);
  String title = focus.gym >= 0 ? String("GINASIO ") + typeLabel(GYM_TYPES[focus.gym]) : String("FOCO");
  drawHeaderBase(title, C_ACC);
  txt(212 - 30, 5, String(focus.minutes) + " MIN", C_LAV, C_B, 1, TR_DATUM);
  String foe = asciiUpper(String(focus.foe));
  txt(8, 24, focus.gym >= 0 ? String("LIDER: ") + foe : foe + " SELVAGEM", C_W);
  txt(8, 34, String("LV ") + focus.foeLv, C_LAV);
  drawStill(focus.foe, 166, 22);
  drawBattleOwn(m);
  drawBattleHint();
  drawFooter(m);
  drawBattleTick();
  openGifAt(m ? m->sp : nullptr, 8, 116);
}

// =================== CARTÃO DE TREINADOR ===================
static void cardLine(int y, const char* label, const String& val) {
  txt(10, y, label, C_LAV);
  txt(230, y, val, C_W, C_B, 1, TR_DATUM);
}

static void drawCardAll() {
  uiPauseGif();
  drawHeaderBase("CARTAO DE TREINADOR", C_ACC);
  int nb = 0;
  for (int g = 0; g < GYM_COUNT; g++) if (gymWon(g)) nb++;
  txt(10, 24, String("INSIGNIAS ") + nb + "/" + GYM_COUNT, C_LAV);
  for (int g = 0; g < GYM_COUNT; g++) {
    int x = 10 + g * 28, y = 36;
    if (gymWon(g)) { tft.fillRect(x, y, 26, 26, C_ACC); txt(x + 13, y + 10, GYM_TYPES[g], C_B, C_ACC, 1, TC_DATUM); }
    else { tft.drawRect(x, y, 26, 26, C_SEP); txt(x + 13, y + 10, GYM_TYPES[g], C_GRY, C_B, 1, TC_DATUM); }
  }
  int seen = 0, caught = 0;
  for (int i = 0; i < speciesCount; i++) { if (species[i].dex & DEX_SEEN) seen++; if (species[i].dex & DEX_CAUGHT) caught++; }
  int y = 76;
  cardLine(y, "POKEDEX", String(seen) + " VISTOS  " + caught + " CAPT."); y += 16;
  cardLine(y, "POKEBOLAS", String(trainer.balls)); y += 16;
  cardLine(y, "FOCOS", String(trainer.focusDone) + "  (" + trainer.focusMin + " MIN)"); y += 16;
  cardLine(y, "SEQUENCIA", String(streakNow()) + " DIAS  (MELHOR " + trainer.bestStreak + ")"); y += 16;
  cardLine(y, "TAREFAS FEITAS", String(trainer.tasksDone)); y += 16;
  cardLine(y, "CAPTURAS", String(trainer.caught)); y += 16;
  cardLine(y, "NO PC", String(monCount) + " POKEMON"); y += 16;
  cardLine(y, "PASSOS HOJE", String(stepsToday()));
  struct tm t = nowTm();
  drawFooter(currentMon(t.tm_hour));
}

// =================== API ===================
// level: 0..1 do brilho configurado (o fade usa valores intermediários)
static void setBacklightLevel(float level) {
  int v = (int)(map(cfg.bright, 0, 100, 0, 1023) * level);
  analogWriteRange(1023);
  analogWrite(BL_PIN, cfg.blInvert ? 1023 - v : v);
}

void uiSetBacklight() { setBacklightLevel(1); }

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
  Serial.printf_P(PSTR("[ui] %s | %s | %s\n"), l1.c_str(), l2.c_str(), l3.c_str());
  if (!uiReady) return;
  uiPauseGif();
  setColors();
  tft.fillScreen(C_B);
  txt(120, 90, l1, C_ACC, C_B, 2, TC_DATUM);
  txt(120, 120, l2, C_W, C_B, 1, TC_DATUM);
  txt(120, 134, l3, C_LAV, C_B, 1, TC_DATUM);
}

// Apresenta o Pokémon inicial (instalação nova).
// Fica 6 s na tela com o GIF animado (o painel continua respondendo).
void uiStarter(const Mon* m) {
  if (!uiReady || !m) return;
  uiPauseGif();
  setColors();
  tft.fillScreen(C_B);
  txt(120, 40, "SEU INICIAL E...", C_ACC, C_B, 2, TC_DATUM);
  txt(120, 170, monName(m), C_W, C_B, 2, TC_DATUM);
  txt(120, 192, typeLabel(monType(m)), C_LAV, C_B, 1, TC_DATUM);
  txt(120, 214, "BOA JORNADA, TREINADOR!", C_GRY, C_B, 1, TC_DATUM);
  openGifAt(m->sp, 88, 86);
  uint32_t t0 = millis();
  while (millis() - t0 < 6000) {
    if (gif && (int32_t)(millis() - nextFrameAt) >= 0) {
      int d = 0;
      if (!gif->playFrame(false, &d)) gif->reset();
      nextFrameAt = millis() + max(20, d);
    }
    webLoop();
    delay(5);
  }
  uiPauseGif();
}

// ---- troca suave: a luz apaga devagar, a página muda no escuro e a luz volta ----
static const uint16_t FADE_MS = 400;
static int8_t fadeDir = 0;   // -1 apagando, +1 acendendo, 0 parado
static int fadeTo = 0;       // página que entra
static uint32_t fadeT0 = 0;

static void startSwap(int next) {
  if (fadeDir) return;
  fadeTo = next;
  fadeDir = -1;
  fadeT0 = millis();
}

bool uiBusy() { return fadeDir != 0; }

static void stopFade() { if (fadeDir) { fadeDir = 0; uiSetBacklight(); } }

static void fadeStep(uint32_t ms) {
  if (!fadeDir) return;
  float k = (ms - fadeT0) / (float)FADE_MS;
  if (k < 1) { float e = fadeDir < 0 ? 1 - k : k; setBacklightLevel(e * e); return; }
  if (fadeDir < 0) {
    setBacklightLevel(0);
    page = fadeTo;
    pageSince = ms;
    struct tm t = nowTm();
    clearContent();
    drawPage(t);
    if (!toastUntil) drawBand();
    fadeDir = 1;
    fadeT0 = millis();  // o desenho leva alguns ms
  } else {
    fadeDir = 0;
    uiSetBacklight();
  }
}

void uiDrawAll() {
  if (!uiReady) return;
  stopFade();
  setColors();
  tft.fillScreen(C_B);
  mode = wantMode();
  if (mode == M_BATTLE) drawBattleAll();
  else if (mode == M_CARD) drawCardAll();
  else drawHomeAll();
  toastUntil = 0;
}

// Reabre o GIF animado da tela atual (depois de algo que o fechou, como um envio de arquivo).
void uiReloadGif() {
  if (!uiReady) return;
  if (mode == M_BATTLE) { Mon* m = findMon(focus.uid); openGifAt(m ? m->sp : nullptr, 8, 116); return; }
  if (mode != M_HOME) return;
  struct tm t = nowTm();
  homeKey[0] = 0;
  syncHomeGif(currentMon(t.tm_hour));
}

// Durante a rede (que precisa de ~28 KB), nada abre o GIF de 24 KB. Ao soltar, abre o da tela atual.
void uiHoldGif(bool on) {
  if (on == gifHold) return;
  gifHold = on;
  if (on) { uiPauseGif(); return; }
  purgeTimeWait();
  if (mode == M_BATTLE && stillSkipped) { stillSkipped = false; drawStill(focus.foe, 166, 22); }
  stillSkipped = false;
  uiReloadGif();
}

// Redesenha só o que depende de dados (sem apagar a tela).
void uiRefreshData() {
  if (!uiReady) return;
  if (wantMode() != mode) { uiDrawAll(); return; }
  setColors();
  struct tm t = nowTm();
  if (mode == M_BATTLE) { drawBattleOwn(findMon(focus.uid)); return; }
  if (mode == M_CARD) return;
  Mon* m = currentMon(t.tm_hour);
  drawHeader(t); clearContent(); drawPage(t); drawLv(m); drawFooter(m);
  if (!toastUntil) drawBand();
  lastTask = taskIndexFor(t);
  syncHomeGif(m);
}

void uiToast(const String& msg) {
  if (!uiReady) return;
  if (mode == M_CARD) { cardUntil = 0; uiDrawAll(); }
  int y = toastY();
  tft.fillRect(8, y, 224, mode == M_BATTLE ? 24 : 28, C_ACC);
  txt(120, y + (mode == M_BATTLE ? 9 : 10), msg, C_B, C_ACC, 1, TC_DATUM);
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
  fadeStep(ms);
  if (fadeDir) return;  // durante a troca suave, nada mais muda na tela
  static uint32_t lastCheck = 0;
  if (ms - lastCheck < 250) return;
  lastCheck = ms;

  struct tm t = nowTm();
  // cartão de treinador: 15 s no minuto 30 de cada hora
  static int cardHour = -1;
  if (mode == M_HOME && !enc.active && timeValid() && t.tm_min == 30 && cardHour != t.tm_hour) {
    cardHour = t.tm_hour;
    cardUntil = ms + 15000;
  }
  if (cardUntil && (int32_t)(ms - cardUntil) >= 0) cardUntil = 0;
  if (wantMode() != mode) { uiDrawAll(); return; }

  // GIF que não abriu por falta de memória: tenta de novo a cada 10 s
  static uint32_t gifRetry = 0;
  bool retryGif = !gif && !gifHold && ms - gifRetry > 10000;
  if (retryGif) {
    gifRetry = ms;
    purgeTimeWait();  // conexões em TIME_WAIT caem no buraco que o GIF precisa
  }
  if (gif) { gifLastOk = ms; gifStuckLogged = false; }
  else if (!gifStuckLogged && ms - gifLastOk > 180000 && (mode == M_HOME || mode == M_BATTLE)) {
    gifStuckLogged = true;  // 3 minutos sem GIF: o tamanho do buraco aparece em /api/diag
    gifFailHeap = ESP.getFreeHeap();
    gifFailBlock = ESP.getMaxFreeBlockSize();
    Serial.printf_P(PSTR("[ui] sem GIF ha 3 min, heap %u bloco %u\n"), gifFailHeap, gifFailBlock);
  }

  if (mode == M_BATTLE) {
    if (retryGif) { Mon* fm = findMon(focus.uid); if (fm) openGifAt(fm->sp, 8, 116); }
    if (t.tm_sec != lastSec) { lastSec = t.tm_sec; drawBattleTick(); }
    if (toastUntil && (int32_t)(ms - toastUntil) >= 0) { toastUntil = 0; drawBattleHint(); }
    return;
  }
  if (mode == M_CARD) return;

  // troca de página (com "Fixa em Hora e data" no painel, fica sempre na primeira)
  if (cfg.pageFixed) {
    if (page != P_HORA) startSwap(P_HORA);
  } else if (ms - pageSince >= PAGE_SECS[page] * 1000UL) {
    startSwap((page + 1) % P_COUNT);
    return;
  }
  if (t.tm_min != lastMin) {
    if (page == P_HORA) {
      if (t.tm_mday != lastDay) { clearContent(); drawPage(t); }  // virou o dia: a semana muda
      else pageHoraTime(t);
    }
    lastDay = t.tm_mday;
    if (t.tm_hour != lastHour) { drawHeader(t); lastHour = t.tm_hour; }  // posição no time
    if (enc.active && !toastUntil) drawBand();                           // minutos restantes
    lastMin = t.tm_min;
  }
  Mon* m = currentMon(t.tm_hour);
  const char* sp = homeSpecies(m);
  if (strcmp(sp ? sp : "", homeKey)) {
    strlcpy(homeKey, sp ? sp : "", sizeof(homeKey));
    drawHeader(t); drawLv(m); drawFooter(m); openGifAt(sp, 166, 54);
  } else if (retryGif && sp) openGifAt(sp, 166, 54);
  int ti = taskIndexFor(t);
  if (toastUntil && (int32_t)(ms - toastUntil) >= 0) { toastUntil = 0; drawBand(); drawLv(m); }
  if (ti != lastTask) {
    lastTask = ti;
    if (page == P_TAREFAS) startSwap(P_TAREFAS);  // a tarefa da vez mudou: troca suave também
  }
  static uint32_t lastProg = 0;
  if (ms - lastProg > 15000) {  // a barra da tarefa da vez anda pouco, para não chamar atenção
    lastProg = ms;
    if (page == P_TAREFAS && taskCount) bar(10, 127, 148, 2, ((t.tm_min % 5) * 60 + t.tm_sec) / 300.0f);
  }
}
