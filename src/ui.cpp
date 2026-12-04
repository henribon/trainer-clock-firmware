// Telas do relógio (240x240):
//  - Home: três páginas que se revezam (HORA, CLIMA, TAREFAS), sem cabeçalho nem rodapé.
//    O Pokémon em 2x e o nome/nível/XP dele ficam fixos em todas. Com um Pokémon selvagem por
//    perto, ele aparece no lugar do Pokémon do time, com o aviso de captura na coluna da esquerda.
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
#include <Updater.h>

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
static uint8_t gifScale = 1;  // 2 = cada pixel do GIF vira 2x2 (Pokémon grande da home)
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
static uint8_t gifFailWhy = 0;      // última falha: GIF_WHY_*
static uint8_t frameErrs = 0;       // quadros seguidos com erro de leitura
bool uiGifOk() { return gif != nullptr; }
uint16_t uiGifFails() { return gifFails; }
uint8_t uiGifWhy() { return gifFailWhy; }
uint32_t uiGifNeed() { return sizeof(AnimatedGIF) + 64; }
void uiGifDiag(uint32_t* failHeap, uint32_t* failBlock, uint32_t* downSec) {
  *failHeap = gifFailHeap; *failBlock = gifFailBlock;
  *downSec = gif ? 0 : (millis() - gifLastOk) / 1000;
}
static void gifFailed(uint8_t why) {
  gifFailWhy = why;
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
// A biblioteca só chama close() depois de um open() que deu certo, então gfile está sempre aberto.
static void gClose(void*) { gfile.close(); }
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
// Um trecho de `n` pixels da linha de origem, já na escala (em 2x: cada pixel duas vezes,
// e a linha desenhada duas vezes).
static void gPush(int sx, int sy, const uint16_t* src, int n) {
  static uint16_t line[128];
  int k = gifScale;
  if (k == 1) { tft.pushImage(gifX + sx, gifY + sy, n, 1, (uint16_t*)src); return; }
  for (int i = 0; i < n; i++) line[2 * i] = line[2 * i + 1] = src[i];
  int x = gifX + sx * 2, y = gifY + sy * 2;
  tft.pushImage(x, y, n * 2, 1, line);
  tft.pushImage(x, y + 1, n * 2, 1, line);
}

static void gDraw(GIFDRAW* d) {
  static uint16_t line[64];
  int w = d->iWidth;
  if (d->iX + w > 64) w = 64 - d->iX;
  if (w <= 0) return;
  int sy = d->iY + d->y;  // linha na origem (o GIF tem até 64x64)
  if (sy >= 64) return;
  uint8_t* s = d->pPixels;
  uint16_t* pal = d->pPalette;
  if (!d->ucHasTransparency) {
    for (int x = 0; x < w; x++) line[x] = pal[s[x]];
    gPush(d->iX, sy, line, w);
    return;
  }
  // desenha só os trechos que não são transparentes
  int x = 0;
  while (x < w) {
    while (x < w && s[x] == d->ucTransparent) x++;
    int start = x, n = 0;
    while (x < w && s[x] != d->ucTransparent) line[n++] = pal[s[x++]];
    if (n) gPush(d->iX + start, sy, line, n);
  }
}

static uint32_t gifRetry = 0;       // millis() da última tentativa de reabrir o GIF

// O painel pediu dados e falta memória: fecha o GIF e só tenta reabrir daqui a ~10 s, quando as
// respostas já saíram (reabrir no meio delas deixaria conexões no buraco que o GIF precisa).
void uiFreeGifForWeb() {
  if (!gif) return;
  uiPauseGif();
  gifRetry = millis();
}

void uiPauseGif() {
  if (gif) { gif->close(); delete gif; gif = nullptr; }
  gifKey[0] = 0;
  frameErrs = 0;
}

// O painel pediu para recarregar: tenta de novo daqui a ~1 s (depois que a resposta sair).
void uiGifRetrySoon() {
  if (gif) uiPauseGif();
  gifRetry = millis() - 9000;
}

static AnimatedGIF* gifOpenAt(const char* sp, int bx, int by, uint8_t scale = 1) {
  if (gifHold) return nullptr;  // rede em andamento: abre quando soltar (a imagem antiga fica parada)
  gifScale = scale;
  tft.fillRect(bx, by, 64 * scale, 64 * scale, C_B);
  if (!sp || !sp[0]) return nullptr;
  diagStage(7);
  // sem memória contínua suficiente: fica sem GIF em vez de reiniciar o relógio
  if (ESP.getMaxFreeBlockSize() < sizeof(AnimatedGIF) + 64) { gifFailed(GIF_WHY_MEM); diagIdle(); return nullptr; }
  AnimatedGIF* g = new (std::nothrow) AnimatedGIF();
  if (!g) { gifFailed(GIF_WHY_MEM); diagIdle(); return nullptr; }
  g->begin(GIF_PALETTE_RGB565_LE);
  char p[40];
  snprintf_P(p, sizeof(p), PSTR("/m/%s.gif"), sp);
  if (!g->open(p, gOpen, gClose, gRead, gSeek, gDraw)) { delete g; gifFailed(GIF_WHY_FILE); diagIdle(); return nullptr; }
  int cw = min(64, g->getCanvasWidth()), ch = min(64, g->getCanvasHeight());
  gifX = bx + (64 - cw) * scale / 2;
  gifY = by + (64 - ch) * scale;
  diagIdle();
  return g;
}

// GIF animado (só um por vez)
static void openGifAt(const char* sp, int bx, int by, uint8_t scale = 1) {
  uiPauseGif();
  gif = gifOpenAt(sp, bx, by, scale);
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

// =================== HOME (páginas, layout "opção B revisada") ===================
// Pokémon em 2x (128x128) sempre em (108,92), no mesmo lugar nas três páginas: reabrir o GIF
// fragmenta a memória. Coluna da esquerda: conteúdo da página em cima e nome/nível/XP embaixo.
// Sem cabeçalho, rodapé nem faixa; só três pontinhos indicando a página.
// Referência: design/telas-simples.html e design/PLANO-telas-simples.md.
// Nada pode ser desenhado em x >= 108 com y >= 92 (é a caixa do Pokémon).
enum { P_HORA, P_CLIMA, P_TAREFAS, P_COUNT };
static const uint16_t PAGE_SECS[P_COUNT] = {30, 15, 15};  // devagar, para não distrair
static int page = P_HORA;
static uint32_t pageSince = 0;
static const int GIF_X = 108, GIF_Y = 92;

// Texto pequeno em que "`" vira o símbolo de grau.
static void txtDeg(int x, int y, const String& s, uint16_t fg) {
  txt(x, y, s, fg);
  for (int i = 0; i < (int)s.length(); i++)
    if (s[i] == '`') { tft.fillRect(x + i * 6, y, 6, 8, C_B); tft.drawCircle(x + 2 + i * 6, y + 1, 1, fg); }
}

static int taskIndexFor(const struct tm& t) {
  if (!taskCount) return 0;
  return ((t.tm_hour * 60 + t.tm_min) / 5) % taskCount;
}

// Quebra `s` em linhas de até `maxc` letras, cortando nos espaços. Devolve quantas linhas.
static int wrapLines(const String& s, int maxc, String* out, int maxLines) {
  int n = 0, pos = 0, len = s.length();
  while (pos < len && n < maxLines) {
    while (pos < len && s[pos] == ' ') pos++;
    if (pos >= len) break;
    int end = pos + maxc;
    if (end >= len) { out[n++] = s.substring(pos); pos = len; break; }
    int cut = s.lastIndexOf(' ', end);
    if (cut <= pos) cut = end;
    out[n++] = s.substring(pos, cut);
    pos = cut;
  }
  while (pos < len && s[pos] == ' ') pos++;
  if (n == maxLines && pos < len) {  // corta a última linha (substring não passa do fim do texto)
    String& l = out[n - 1];
    l = l.substring(0, min((int)l.length(), maxc - 2));
    l += "..";
  }
  return n;
}

// Etiqueta: cheia (feriado, URGENTE) ou só contorno (data comemorativa). Até 15 letras por linha.
static void drawTag(int x, int y, const char* s, bool filled) {
  String lines[2];
  int n = wrapLines(String(s), 15, lines, 2), w = 0;
  for (int i = 0; i < n; i++) w = max(w, (int)lines[i].length());
  w = w * 6 + 8;
  int h = n * 10 + 4;
  if (filled) tft.fillRect(x, y, w, h, C_ACC); else tft.drawRect(x, y, w, h, C_ACC);
  for (int i = 0; i < n; i++) txt(x + 4, y + 3 + i * 10, lines[i], filled ? C_B : C_ACC, filled ? C_ACC : C_B);
}

// Nome, nível e XP do Pokémon da tela (ou do selvagem), na coluna da esquerda embaixo.
static void drawLevel(const Mon* m) {
  tft.fillRect(0, 168, GIF_X, 46, C_B);
  if (enc.active) {
    txt(10, 172, enc.sp[0] ? spName(enc.sp) : String("???"), C_ACC);
    txt(10, 184, String("LV ") + enc.lv, C_W, C_B, 2);
    txt(10, 204, enc.tier == TIER_LEGEND ? "LENDARIO!" : "SELVAGEM!", C_ACC);
    return;
  }
  if (!m) return;
  txt(10, 172, monName(m), C_LAV);
  txt(10, 184, String("LV ") + m->lv, C_W, C_B, 2);
  bar(10, 204, 92, 3, (float)m->xp / needXp(m->lv));
}

// Três pontinhos da página atual (somem com a tela fixa e durante um aviso).
static void drawDots() {
  tft.fillRect(0, 222, GIF_X, 18, C_B);
  if (cfg.pageFixed || toastUntil) return;
  for (int i = 0; i < P_COUNT; i++) tft.fillRect(10 + i * 8, 228, 4, 4, i == page ? C_LAV : C_SEP);
}

// ---- página HORA ----
static void pageHoraTime(const struct tm& t) {
  char buf[8];
  if (timeValid()) snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
  else strcpy(buf, "--:--");
  txt(10, 18, buf, C_W, C_B, 6);  // texto com fundo: troca o minuto sem piscar
}

static void pageHora(const struct tm& t) {
  pageHoraTime(t);
  if (!timeValid()) return;
  txt(10, 78, DOWL[t.tm_wday], C_LAV);
  char d[4]; snprintf(d, sizeof(d), "%02d ", t.tm_mday);
  txt(10, 92, d, C_W, C_B, 2);
  txt(10 + 3 * 12, 92, MON[t.tm_mon], C_ACC, C_B, 2);
  txt(10, 112, String(t.tm_year + 1900), C_GRY);
  if (enc.active) return;  // o aviso de captura usa o lugar da etiqueta
  bool hol = false;
  const char* sd = specialDay(t, &hol);
  if (sd) drawTag(10, 128, sd, hol);
}

// ---- página CLIMA ----
static const char* wxLabel(int c) {
  if (c < 0) return "--";
  if (c <= 1) return "CEU LIMPO";
  if (c == 2) return "PARCIAL";
  if (c == 3) return "NUBLADO";
  if (c == 45 || c == 48) return "NEVOA";
  if (c >= 95) return "TEMPESTADE";
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "NEVE";
  return "CHUVA";
}

static void pageClima(const struct tm&) {
  if (!wx.ok) {
    txt(10, 18, "--", C_W, C_B, 6);
    txt(10, 78, "SEM DADOS DO CLIMA", C_GRY);
    return;
  }
  String tv = String((int)roundf(wx.temp));
  int n = tv.length();
  txt(10, 18, tv, C_W, C_B, 6);
  int cx = 10 + n * 36 + 6;
  tft.drawCircle(cx, 25, 5, C_W);
  tft.drawCircle(cx, 25, 4, C_W);
  txt(10 + n * 36 + 14, 18, "C", C_W, C_B, 6);
  const char* lab = wxLabel(wx.code);
  txt(10, 78, lab, C_ACC, C_B, strlen(lab) * 12 <= 96 ? 2 : 1);  // tamanho 2 só se não invadir o Pokémon
  txt(10, 100, String("MIN ") + (int)roundf(wx.tMin0) + " MAX " + (int)roundf(wx.tMax0), C_LAV);
  txt(10, 112, String("CHUVA HOJE ") + wx.rain0 + "%", C_W);
  txtDeg(10, 124, String("AMANHA ") + (int)roundf(wx.tMax1) + "`C", C_GRY);
}

// ---- página TAREFAS ----
static void pageTarefas(const struct tm& t) {
  if (!taskCount) {
    txt(10, 32, "NENHUMA TAREFA", C_W, C_B, 2);
    txt(10, 54, tasksOk ? "TUDO FEITO!" : (cfg.token.length() ? "BUSCANDO TAREFAS" : "CONFIGURE O NOTION"), C_GRY);
    return;
  }
  int ti = taskIndexFor(t);
  const Task& tk = tasks[ti];
  txt(10, 18, String("TAREFA ") + (ti + 1) + " DE " + taskCount, C_LAV);
  String lines[3];
  int n = wrapLines(String(tk.name), 18, lines, 3);
  for (int i = 0; i < n; i++) txt(10, 32 + i * 18, lines[i], C_W, C_B, 2);  // termina em y 84, acima do Pokémon
  if (tk.urgent) drawTag(10, 96, "URGENTE", true);
}

static void drawPage(const struct tm& t) {
  if (page == P_HORA) pageHora(t);
  else if (page == P_CLIMA) pageClima(t);
  else pageTarefas(t);
  if (enc.active) {  // Pokémon selvagem por perto: aviso na coluna da esquerda, em todas as páginas
    txt(10, 140, enc.sp[0] ? "CAPTURE NO" : "VEJA QUEM E", C_ACC);
    txt(10, 150, "PAINEL", C_ACC);
  }
}

// Apaga e redesenha tudo menos a caixa do Pokémon e o aviso (toast) que estiver na tela.
static void clearContent() {
  tft.fillRect(0, 0, 240, GIF_Y, C_B);        // faixa de cima, largura toda (y 0..91)
  tft.fillRect(0, GIF_Y, GIF_X, 128, C_B);    // coluna da esquerda (y 92..219)
}

// Selvagem ainda não revelado (sem GIF): o seu Pokémon continua na tela.
static const char* homeSpecies(const Mon* m) { return enc.active && enc.sp[0] ? enc.sp : (m ? m->sp : nullptr); }

static void drawHomeContent(const struct tm& t) {
  clearContent();
  drawPage(t);
  drawLevel(currentMon(t.tm_hour));
  drawDots();
}

static void syncHomeGif(const Mon* m) {
  const char* sp = homeSpecies(m);
  const char* k = sp ? sp : "";
  if (strcmp(k, homeKey) || (!gif && sp)) { strlcpy(homeKey, k, sizeof(homeKey)); openGifAt(sp, GIF_X, GIF_Y, 2); }
}

static void drawHomeAll() {
  struct tm t = nowTm();
  Mon* m = currentMon(t.tm_hour);
  if (!pageSince) pageSince = millis();
  drawHomeContent(t);
  const char* sp = homeSpecies(m);
  strlcpy(homeKey, sp ? sp : "", sizeof(homeKey));
  openGifAt(sp, GIF_X, GIF_Y, 2);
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
  String foe = focus.foe[0] ? spName(focus.foe) : String("???");
  txt(8, 24, focus.gym >= 0 ? String("LIDER: ") + foe : foe + (focus.tier == TIER_LEGEND ? " LENDARIO" : " SELVAGEM"), C_W);
  txt(8, 34, String("LV ") + focus.foeLv, C_LAV);
  drawStill(focus.foe, 166, 22);
  if (!focus.foe[0]) txt(198, 54, "?", C_LAV, C_B, 4, MC_DATUM);  // o painel ainda não revelou quem é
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
  cardLine(y, "POKEBOLAS", String(trainer.balls) + F("  G") + trainer.great + F(" U") + trainer.ultra + F(" M") + trainer.master); y += 16;
  cardLine(y, "FOCOS", String(trainer.focusDone) + "  (" + trainer.focusMin + " MIN)"); y += 16;
  cardLine(y, "SEQUENCIA", String(streakNow()) + " DIAS  (MELHOR " + trainer.bestStreak + ")"); y += 16;
  cardLine(y, "TAREFAS FEITAS", String(trainer.tasksDone)); y += 16;
  cardLine(y, "CAPTURAS", String(trainer.caught)); y += 16;
  cardLine(y, "NO PC", String(monCount) + " POKEMON"); y += 16;
  cardLine(y, "PASSOS HOJE", String(stepsToday())); y += 16;
  cardLine(y, "EXERCICIO", String(exStreakNow()) + F(" DIAS SEGUIDOS"));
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

// Só é chamada com a troca parada (uiLoop sai antes se houver uma em andamento).
static void startSwap(int next) {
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
    drawHomeContent(t);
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
  drawHomeContent(t);
  lastTask = taskIndexFor(t);
  syncHomeGif(currentMon(t.tm_hour));
}

void uiToast(const String& msg) {
  if (!uiReady) return;
  if (mode == M_CARD) { cardUntil = 0; uiDrawAll(); }
  if (mode == M_BATTLE) {
    tft.fillRect(8, 196, 224, 24, C_ACC);
    txt(120, 205, msg, C_B, C_ACC, 1, TC_DATUM);
  } else {  // home: faixa embaixo, abaixo do Pokémon
    tft.fillRect(0, 222, 240, 18, C_ACC);
    txt(120, 227, msg, C_B, C_ACC, 1, TC_DATUM);
  }
  toastUntil = millis() + 4000;
}

// Reinícios seguidos feitos pelo vigia do GIF (do mais novo para trás). Com 2, ele para de tentar:
// reiniciar não resolveu, e reiniciar de novo só atrapalharia.
static int gifBootStreak() {
  BootLog log;
  diagLoadBoots(log);
  int n = 0;
  for (int i = log.n - 1; i >= 0 && log.r[i].valid && log.r[i].stage == DIAG_GIF_RESTART; i--) n++;
  return n;
}

// Vigia do GIF: sem GIF na tela há GIF_RESTART_MIN minutos por falta de memória contínua (o heap
// ficou picado e as tentativas a cada 10 s não resolvem), reinicia o relógio. Tudo fica salvo
// (time, foco, encontro, passos); só a hora volta em alguns segundos. Nunca durante a rede, uma
// atualização pelo Wi-Fi ou com o arquivo faltando (aí reiniciar não ajuda).
static void gifWatchdog(uint32_t ms, const struct tm& t) {
  static bool gaveUp = false;
  if (gif || gifHold || gaveUp) return;
  if (gifFailWhy != GIF_WHY_MEM && gifFailWhy != GIF_WHY_FRAME) return;
  if (ms < GIF_RESTART_UPTIME_MIN * 60000UL || ms - gifLastOk < GIF_RESTART_MIN * 60000UL) return;
  bool want = false;  // no cartão de treinador não há GIF
  if (mode == M_BATTLE) want = findMon(focus.uid) != nullptr;
  else if (mode == M_HOME) want = homeSpecies(currentMon(t.tm_hour)) != nullptr;
  if (!want || Update.isRunning()) return;
  if (gifBootStreak() >= 2) { gaveUp = true; Serial.println(F("[ui] vigia do GIF: 2 reinicios nao resolveram, parei")); return; }
  Serial.printf_P(PSTR("[ui] vigia do GIF: reiniciando (heap %u bloco %u)\n"), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
  diagStage(DIAG_GIF_RESTART);
  uiMessage(F("RECARREGANDO"), F("O GIF travou. Reiniciando..."), F("nada se perde"));
  delay(1500);
  ESP.restart();
}

void uiLoop() {
  uint32_t ms = millis();
  // quadro do GIF (0 = último quadro, volta ao começo; negativo = erro de leitura)
  if (gif && (int32_t)(ms - nextFrameAt) >= 0) {
    int delayMs = 0;
    int rc = gif->playFrame(false, &delayMs);
    if (rc < 0 && ++frameErrs >= 3) {
      // o GIF parou de desenhar (a imagem ficaria congelada ou vazia): fecha e reabre já
      Serial.println(F("[ui] GIF com erro nos quadros, reabrindo"));
      gifFailed(GIF_WHY_FRAME);
      uiPauseGif();
      gifRetry = ms - 10001;
    } else if (rc <= 0) {
      gif->reset();
    } else {
      frameErrs = 0;
    }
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
  gifWatchdog(ms, t);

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
      if (t.tm_mday != lastDay) drawHomeContent(t);  // virou o dia: data e etiqueta mudam
      else pageHoraTime(t);
    }
    lastDay = t.tm_mday;
    lastHour = t.tm_hour;
    lastMin = t.tm_min;
  }
  Mon* m = currentMon(t.tm_hour);
  const char* sp = homeSpecies(m);
  if (strcmp(sp ? sp : "", homeKey)) {  // trocou o Pokémon da tela (virada da hora ou time novo)
    strlcpy(homeKey, sp ? sp : "", sizeof(homeKey));
    drawLevel(m);
    openGifAt(sp, GIF_X, GIF_Y, 2);
  } else if (retryGif && sp) openGifAt(sp, GIF_X, GIF_Y, 2);
  int ti = taskIndexFor(t);
  if (toastUntil && (int32_t)(ms - toastUntil) >= 0) { toastUntil = 0; tft.fillRect(0, 222, 240, 18, C_B); drawDots(); }
  if (ti != lastTask) {
    lastTask = ti;
    if (page == P_TAREFAS) startSwap(P_TAREFAS);  // a tarefa da vez mudou: troca suave também
  }
}
