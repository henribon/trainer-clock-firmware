// Painel web do relógio: time, PC, espécies, configuração e atualização de firmware.
// Acesso: senha do painel (usuário admin), endereço conferido contra DNS rebinding e
// cabeçalho X-Relogio nas ações, que outro site não consegue mandar (CSRF).
#include "app.h"
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Updater.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>

#include "panel_gz.h"

void requestFetch();

static ESP8266WebServer server(80);
static DNSServer dns;
static File upFile;
static size_t upSize = 0;
static bool upOk = false;
static bool upStarted = false;  // o pedido trouxe um arquivo
static bool otaAuth = false;
static String otaErr;

static bool validId(const String& id) {
  if (id.length() < 1 || id.length() > 15) return false;
  for (char c : id) if (!(isLowerCase(c) || isDigit(c) || c == '-')) return false;
  return true;
}
static bool validType(const String& t) {
  const char* ok[] = {"NOR", "FOG", "AGU", "PLA", "ELE", "FAN", "PSI", "GEL"};
  for (auto s : ok) if (t == s) return true;
  return false;
}

// Apelido: letras sem acento, números, espaço e hífen; vira maiúsculas. Vazio = nome da espécie.
static bool cleanNick(const String& in, String& out) {
  out = asciiUpper(in);
  out.trim();
  if (out.length() > 11) return false;
  for (char c : out) if (!(isUpperCase(c) || isDigit(c) || c == ' ' || c == '-')) return false;
  return true;
}

static Mon* argMon() { return findMon((uint16_t)server.arg("uid").toInt()); }

static void sendJson(JsonDocument& d, int code = 200) {
  String out;
  serializeJson(d, out);
  server.send(code, "application/json", out);
}
static void sendErr(const String& msg, int code = 400) {
  JsonDocument d; d["ok"] = false; d["error"] = msg; sendJson(d, code);
}
static void sendErr(const __FlashStringHelper* msg, int code = 400) { sendErr(String(msg), code); }
static void sendOk() { JsonDocument d; d["ok"] = true; sendJson(d); }

// ---------- acesso ----------
static uint32_t failWindow = 0;
static uint8_t fails = 0;

// Só aceita o IP do relógio ou o nome dele: um domínio de fora apontando para cá é recusado.
static bool hostOk() {
  String h = server.hostHeader();
  int c = h.indexOf(':');
  if (c >= 0) h = h.substring(0, c);
  h.toLowerCase();
  if (!strcmp(h.c_str(), "relogio-pokemon") || !strcmp(h.c_str(), "relogio-pokemon.local") ||
      !strcmp(h.c_str(), "relogio-pokemon.lan") || !strcmp(h.c_str(), "relogio-pokemon.home") ||
      !strcmp(h.c_str(), "relogio-pokemon.home.arpa")) return true;
  if (!h.length()) return false;
  for (char ch : h) if (!isDigit(ch) && ch != '.') return false;
  return true;
}

// Senha do painel. Sem senha definida, fica aberto (o painel avisa para criar uma).
// Mais de 10 senhas erradas em 1 minuto bloqueiam até o minuto acabar.
static bool authed() {
  if (!cfg.adminPass.length()) return true;
  uint32_t now = millis();
  if (now - failWindow > 60000) { failWindow = now; fails = 0; }
  if (fails >= 10) return false;
  if (server.authenticate("admin", cfg.adminPass.c_str())) return true;
  String auth = server.header("Authorization");  // vazio se o pedido não trouxe senha
  if (auth.length()) fails++;
  return false;
}

static bool guardGet() {
  diagStage(6);
  if (!hostOk()) {
    if (apMode) { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302); }
    else server.send(403, "text/plain", "endereco nao permitido");
    return false;
  }
  if (authed()) return true;
  if (fails >= 10) server.send(429, "text/plain", "muitas tentativas, espere 1 minuto");
  else server.requestAuthentication(BASIC_AUTH, "Relogio Pokemon");
  return false;
}

static bool hasCsrfHeader() { return server.header("X-Relogio") == "1"; }

static bool guardPost() {
  if (!guardGet()) return false;
  if (!hasCsrfHeader()) { sendErr(F("Pedido recusado"), 403); return false; }
  return true;
}

// Para o começo de um envio de arquivo, antes de gravar qualquer coisa.
static bool uploadAllowed() { return hostOk() && authed() && hasCsrfHeader(); }

// Pouca memória livre: recusar o pedido é melhor que deixar uma conexão a mais reiniciar o relógio
// (no núcleo do ESP8266, falhar a alocação de uma conexão TCP aceita chama abort()).
static bool lowMem() { return ESP.getFreeHeap() < 7000 || ESP.getMaxFreeBlockSize() < 4000; }

static void sendBusy() {
  server.sendHeader("Retry-After", "5");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(503, PSTR("application/json"), PSTR("{\"ok\":false,\"busy\":true,\"error\":\"Relógio ocupado, tentando de novo\"}"));
}

// Manda o conteúdo de um objeto JSON sem as chaves de fora, para emendar vários numa resposta só.
static void sendBody(JsonDocument& d) {
  String s;
  serializeJson(d, s);  // sempre tem chaves: "{...}"
  s.remove(s.length() - 1);
  s.remove(0, 1);
  server.sendContent(s);
}

// Texto simples dentro de aspas: troca o que quebraria o JSON por espaço.
// dst e src têm o mesmo tamanho (notionErr, 48 bytes, sempre terminado em \0): cabe sem limite extra.
static void plain(char* dst, const char* src) {
  size_t i = 0;
  for (; src[i]; i++) { char c = src[i]; dst[i] = (c == '"' || c == '\\' || (uint8_t)c < 32) ? ' ' : c; }
  dst[i] = 0;
}

// A resposta sai em pedaços pequenos (cada um montado e liberado), porque o relógio tem pouca
// memória livre enquanto o GIF está aberto. O PC pode ter 30 Pokémon: a lista vai item a item.
static void handleState() {
  diagStage(4);
  if (lowMem()) uiFreeGifForWeb();  // o GIF ocupa ~24 KB: com ele fechado, a resposta cabe
  if (lowMem()) return sendBusy();
  server.sendHeader("Cache-Control", "no-store");
  server.chunkedResponseModeStart(200, "application/json");
  server.sendContent_P(PSTR("{"));
  {
    JsonDocument d;
    d["fw"] = FW_VERSION;
    d["ap"] = apMode;
    d["ip"] = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    d["time"] = (uint32_t)time(nullptr);
    d["ssid"] = cfg.ssid;
    d["tokenSet"] = cfg.token.length() > 10;
    d["adminSet"] = cfg.adminPass.length() > 0;
    d["notionErr"] = notionErr;
    d["ds"] = cfg.dsId;
    d["act"] = cfg.actDs;
    d["city"] = cfg.city; d["lat"] = cfg.lat; d["lon"] = cfg.lon;
    d["bright"] = cfg.bright; d["blinv"] = cfg.blInvert; d["purple"] = cfg.purple; d["fixpage"] = cfg.pageFixed;
    d["heap"] = ESP.getFreeHeap();
    d["maxBlock"] = ESP.getMaxFreeBlockSize();
    d["reset"] = ESP.getResetReason();
    d["uptime"] = millis() / 1000;
    d["gif"] = uiGifOk();
    d["gifFails"] = uiGifFails();
    { uint32_t fh, fb, down; uiGifDiag(&fh, &fb, &down); d["gifDown"] = down; d["gifWhy"] = uiGifWhy(); d["gifNeed"] = uiGifNeed(); }
    FSInfo fi; LittleFS.info(fi);
    d["fsUsed"] = fi.usedBytes; d["fsTotal"] = fi.totalBytes;
    JsonObject w = d["wx"].to<JsonObject>();
    w["ok"] = wx.ok; w["temp"] = wx.temp; w["code"] = wx.code; w["rain"] = wx.rain0; w["tmax1"] = wx.tMax1; w["rain1"] = wx.rain1;
    d["tasksOk"] = tasksOk;
    d["boxSize"] = BOX_SIZE; d["boxes"] = MAX_BOXES; d["maxMons"] = MAX_MONS; d["maxSpecies"] = MAX_SPECIES;
    d["gymMinutes"] = GYM_MINUTES;
    JsonObject st = d["steps"].to<JsonObject>();
    st["day"] = stepsSt.day; st["total"] = stepsToday(); st["goal"] = STEPS_GOAL;
    sendBody(d);
  }
  {
    JsonDocument d;
    JsonObject tr = d["trainer"].to<JsonObject>();
    tr["balls"] = trainer.balls; tr["badges"] = trainer.badges; tr["focusDone"] = trainer.focusDone;
    tr["focusMin"] = trainer.focusMin; tr["focusFail"] = trainer.focusFail; tr["tasksDone"] = trainer.tasksDone;
    tr["caught"] = trainer.caught; tr["streak"] = streakNow(); tr["bestStreak"] = trainer.bestStreak;
    tr["maxLv"] = teamMaxLv();
    tr["great"] = trainer.great; tr["ultra"] = trainer.ultra; tr["master"] = trainer.master;
    tr["nextBall"] = nextBallIn(); tr["ballHours"] = BALL_HOURS;
    tr["exStreak"] = exStreakNow(); tr["bestExStreak"] = trainer.bestExStreak;
    JsonObject fo = d["focus"].to<JsonObject>();
    fo["active"] = focus.active;
    if (focus.active) {
      fo["start"] = focus.start; fo["minutes"] = focus.minutes; fo["remaining"] = focusRemaining();
      fo["uid"] = focus.uid; fo["foe"] = focus.foe; fo["foeLv"] = focus.foeLv; fo["gym"] = focus.gym; fo["xp"] = focusRewardXp();
      fo["tier"] = focus.tier; fo["shiny"] = focus.shiny; fo["wx"] = focus.wx; fo["force"] = focus.force; fo["seed"] = focus.seed; fo["type"] = focus.type;
    }
    JsonObject en = d["enc"].to<JsonObject>();
    en["active"] = enc.active;
    if (enc.active) {
      en["sp"] = enc.sp; en["lv"] = enc.lv; en["until"] = enc.until; en["src"] = enc.src; en["chance"] = catchChance();
      JsonArray ch = en["chances"].to<JsonArray>();
      for (uint8_t b = 0; b < BALL_KINDS; b++) ch.add(catchChance(b));
      en["type"] = enc.type; en["tier"] = enc.tier; en["shiny"] = enc.shiny; en["wx"] = enc.wx; en["seed"] = enc.seed;
    }
    server.sendContent_P(PSTR(","));
    sendBody(d);
  }
  {
    JsonDocument d;
    JsonArray gy = d["gyms"].to<JsonArray>();
    for (int g = 0; g < GYM_COUNT; g++) {
      JsonObject o = gy.add<JsonObject>();
      String why;
      o["type"] = GYM_TYPES[g]; o["minLv"] = gymMinLv(g); o["minFocus"] = gymMinFocus(g);
      o["won"] = gymWon(g); o["open"] = gymOpen(g, &why); o["why"] = why;
    }
    server.sendContent_P(PSTR(","));
    sendBody(d);
  }
  char buf[200];
  server.sendContent_P(PSTR(",\"tasks\":["));
  static_assert(2 * sizeof(Task::name) + 40 < sizeof(buf), "buffer pequeno para o nome da tarefa escapado");
  for (int i = 0; i < taskCount; i++) {
    size_t o = snprintf_P(buf, sizeof(buf), PSTR("%s{\"name\":\""), i ? "," : "");
    for (const char* p = tasks[i].name; *p; p++) {
      char c = *p;
      if (c == '"' || c == '\\') buf[o++] = '\\';
      else if ((uint8_t)c < 32) c = ' ';
      buf[o++] = c;
    }
    snprintf_P(buf + o, sizeof(buf) - o, PSTR("\",\"urgent\":%s}"), tasks[i].urgent ? "true" : "false");
    server.sendContent(buf);
  }
  server.sendContent_P(PSTR("],\"team\":["));
  for (int i = 0; i < teamCount; i++) { snprintf_P(buf, sizeof(buf), PSTR("%s%u"), i ? "," : "", team[i]); server.sendContent(buf); }
  server.sendContent_P(PSTR("],\"species\":["));
  for (int i = 0; i < speciesCount; i++) {
    snprintf_P(buf, sizeof(buf), PSTR("%s{\"id\":\"%s\",\"type\":\"%s\",\"use\":%d,\"d\":%u}"),
             i ? "," : "", species[i].id, species[i].type, speciesUse(species[i].id), species[i].dex);
    server.sendContent(buf);
  }
  server.sendContent_P(PSTR("],\"mons\":["));
  for (int i = 0; i < monCount; i++) {
    const Mon& m = mons[i];
    snprintf_P(buf, sizeof(buf),
             PSTR("%s{\"u\":%u,\"sp\":\"%s\",\"nick\":\"%s\",\"type\":\"%s\",\"box\":%u,\"lv\":%u,\"xp\":%u,\"need\":%u,\"total\":%u,\"caught\":%u}"),
             i ? "," : "", m.uid, m.sp, m.nick, monType(&m), m.box, m.lv, m.xp, needXp(m.lv), m.total, m.caught);
    server.sendContent(buf);
  }
  server.sendContent_P(PSTR("]}"));
  server.chunkedResponseFinalize();
}

// Diagnóstico leve (sem JsonDocument): estado da memória, do GIF e os últimos reinícios.
static void handleDiag() {
  diagStage(6);
  server.sendHeader("Cache-Control", "no-store");
  server.chunkedResponseModeStart(200, "application/json");
  uint32_t fh, fb, down;
  uiGifDiag(&fh, &fb, &down);
  char err[48];
  plain(err, notionErr);
  char buf[420];
  snprintf_P(buf, sizeof(buf),
           PSTR("{\"fw\":\"%s\",\"up\":%u,\"heap\":%u,\"block\":%u,\"frag\":%u,\"gif\":%s,\"gifFails\":%u,"
           "\"gifFailHeap\":%u,\"gifFailBlock\":%u,\"gifDown\":%u,\"gifWhy\":%u,\"gifNeed\":%u,\"notionErr\":\"%s\",\"boots\":["),
           FW_VERSION, (unsigned)(millis() / 1000), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(), ESP.getHeapFragmentation(),
           uiGifOk() ? "true" : "false", uiGifFails(), (unsigned)fh, (unsigned)fb, (unsigned)down, uiGifWhy(), (unsigned)uiGifNeed(), err);
  server.sendContent(buf);
  BootLog log;
  diagLoadBoots(log);
  for (int i = log.n - 1; i >= 0; i--) {  // do mais novo para o mais antigo
    const BootRec& r = log.r[i];
    snprintf_P(buf, sizeof(buf), PSTR("%s{\"r\":%u,\"x\":%u,\"epc\":%u,\"st\":%u,\"v\":%u,\"h\":%u,\"b\":%u,\"up\":%u}"),
             i == log.n - 1 ? "" : ",", r.reason, r.exccause, (unsigned)r.epc1, r.stage, r.valid, r.heapMin, r.blockMin, (unsigned)r.upSec);
    server.sendContent(buf);
  }
  server.sendContent_P(PSTR("]}"));
  server.chunkedResponseFinalize();
}

// GIFs das espécies: cache longo no navegador (o painel só pede de novo quando o GIF muda) e
// recusa com 503 quando a memória está curta, em vez de arriscar uma conexão a mais.
static bool handleGifRequest() {
  if (server.method() != HTTP_GET) return false;
  const String& u = server.uri();
  const char* p = u.c_str();
  size_t n = u.length();
  if (n < 7 || strncmp(p, "/m/", 3) || strcmp(p + n - 4, ".gif")) return false;  // "/m/" ... ".gif"
  diagStage(5);
  if (lowMem()) uiFreeGifForWeb();
  if (lowMem()) { sendBusy(); return true; }
  String id = u.substring(3, u.length() - 4);
  if (!validId(id)) { server.send(404, "text/plain", "nao encontrado"); return true; }
  File f = LittleFS.open(String("/m/") + id + ".gif", "r");
  if (!f) { server.send(404, "text/plain", "nao encontrado"); return true; }
  server.sendHeader("Cache-Control", "max-age=604800");
  server.streamFile(f, "image/gif");
  f.close();
  return true;
}

static void handleConfig() {
  bool reconnect = false;
  if (server.hasArg("ssid")) {
    String ssid = server.arg("ssid");
    if (ssid != cfg.ssid) { cfg.ssid = ssid; reconnect = true; }
  }
  String pass = server.arg("pass");  // vazio = não mexe na senha
  if (pass.length()) { cfg.pass = pass; reconnect = true; }
  String token = server.arg("token");
  if (token.length()) { cfg.token = token; cfg.token.trim(); requestFetch(); }
  String admin = server.arg("admin");
  if (admin.length()) {
    if (admin.length() < 8 || admin.length() > 63) return sendErr(F("A senha do painel precisa ter de 8 a 63 caracteres"));
    cfg.adminPass = admin;
  }
  String ds = server.arg("ds");
  if (ds.length() > 10 && ds != cfg.dsId) {
    cfg.dsId = ds;
    // base nova: só tarefas editadas daqui em diante dão XP (as da base antiga não contam)
    cfg.taskCut = time(nullptr) > 1700000000 ? (uint32_t)time(nullptr) : 0;
    LittleFS.remove("/tasks.bin");
    requestFetch();
  }
  String act = server.arg("act");
  if (act.length() > 10) { cfg.actDs = act; requestFetch(); }
  if (server.hasArg("city")) cfg.city = asciiUpper(server.arg("city")).substring(0, 14);
  if (server.hasArg("lat")) cfg.lat = server.arg("lat").toFloat();
  if (server.hasArg("lon")) cfg.lon = server.arg("lon").toFloat();
  if (server.hasArg("bright")) cfg.bright = constrain(server.arg("bright").toInt(), 5, 100);
  if (server.hasArg("blinv")) cfg.blInvert = server.arg("blinv") == "1";
  if (server.hasArg("purple")) cfg.purple = server.arg("purple") == "1";
  if (server.hasArg("fixpage")) cfg.pageFixed = server.arg("fixpage") == "1";
  if (!saveConfig()) return sendErr(F("Não consegui salvar"), 500);
  uiSetBacklight();
  if (reconnect) {
    sendOk();
    delay(500);
    ESP.restart();
    return;
  }
  uiRefreshData();
  sendOk();
}

// ids = uids separados por vírgula, na ordem do revezamento.
static void handleTeam() {
  String ids = server.arg("ids");
  uint16_t next[MAX_TEAM];
  int n = 0, start = 0;
  while (start < (int)ids.length()) {
    int c = ids.indexOf(',', start); if (c < 0) c = ids.length();
    String tok = ids.substring(start, c); tok.trim();
    start = c + 1;
    if (!tok.length()) continue;
    uint16_t uid = tok.toInt();
    if (!findMon(uid)) return sendErr(F("Pokémon não encontrado no PC"));
    for (int i = 0; i < n; i++) if (next[i] == uid) return sendErr(F("O mesmo Pokémon aparece duas vezes"));
    if (n >= MAX_TEAM) return sendErr(F("O time tem no máximo 6 Pokémon"));
    next[n++] = uid;
  }
  if (!n) return sendErr(F("O time precisa de pelo menos um Pokémon"));
  memcpy(team, next, n * sizeof(uint16_t));
  teamCount = n;
  saveTeam();
  uiRefreshData();
  uiReloadGif();
  sendOk();
}

static void handleUploadChunk() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    upSize = 0;
    upStarted = true;
    upOk = uploadAllowed();
    if (!upOk) return;
    uiPauseGif();
    upFile = LittleFS.open("/m/_up.gif", "w");
    if (!upFile) upOk = false;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (upOk) {
      upSize += up.currentSize;
      if (upSize > 160000 || upFile.write(up.buf, up.currentSize) != up.currentSize) upOk = false;
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (upFile) upFile.close();
    if (up.status == UPLOAD_FILE_ABORTED) upOk = false;
  }
}

// Envia o GIF de uma espécie. Espécie nova também ganha um Pokémon no PC;
// espécie que já existe só troca o GIF e o tipo (os Pokémon dela continuam iguais).
static void handleUploadDone() {
  upStarted = false;
  String id = server.arg("id"), type = server.arg("type");
  id.toLowerCase();
  bool good = upOk && upSize > 20 && validId(id) && validType(type);
  if (good) {
    File f = LittleFS.open("/m/_up.gif", "r");
    char sig[4] = {0};
    if (f) { f.readBytes(sig, 3); f.close(); }
    good = !strcmp(sig, "GIF");
  }
  if (!good) {
    LittleFS.remove("/m/_up.gif");
    uiReloadGif();
    return sendErr(upSize > 160000 ? "GIF grande demais (máximo 160 KB)" : "Envio inválido: confira nome, tipo e arquivo");
  }
  bool isNew = !findSpecies(id.c_str());
  if (isNew && speciesCount >= MAX_SPECIES) {
    LittleFS.remove("/m/_up.gif");
    uiReloadGif();
    return sendErr(String("Limite de espécies atingido (") + MAX_SPECIES + ")");
  }
  LittleFS.remove(monPath(id.c_str()));
  LittleFS.rename("/m/_up.gif", monPath(id.c_str()));
  upsertSpecies(id.c_str(), type.c_str());
  Mon* m = isNew ? addMon(id.c_str()) : nullptr;
  if (m) saveMons();
  uiRefreshData();
  uiReloadGif();
  JsonDocument d; d["ok"] = true; d["isNew"] = isNew; d["uid"] = m ? m->uid : 0; d["pcFull"] = isNew && !m;
  sendJson(d);
}

// O painel sorteou a espécie do selvagem na PokeAPI. Manda o GIF junto, a não ser que a espécie
// já esteja no relógio. O GIF fica em /m/<id>.gif e só vira espécie se ele for capturado.
static void handleReveal() {
  String id = server.arg("id"), type = server.arg("type");
  id.toLowerCase();
  bool sent = upStarted;
  bool forFocus = server.arg("for") == "focus";  // adversário do foco (senão, o selvagem)
  bool open = forFocus ? focus.active && !focus.foe[0] : enc.active && !enc.sp[0];
  bool good = validId(id) && validType(type) && open;
  if (good && sent) {
    good = upOk && upSize > 20;
    if (good) {
      File f = LittleFS.open("/m/_up.gif", "r");  // upOk: o arquivo foi gravado
      char sig[4] = {0};
      f.readBytes(sig, 3);
      f.close();
      good = !strcmp(sig, "GIF");
    }
  }
  if (good && !sent && !findSpecies(id.c_str())) good = false;  // sem GIF, só espécie que já existe
  upStarted = false;
  if (!good) {
    LittleFS.remove("/m/_up.gif");
    uiReloadGif();
    return sendErr(!open ? F("Esse Pokémon já foi revelado") : F("Envio inválido: confira nome, tipo e arquivo"));
  }
  if (sent) {
    if (findSpecies(id.c_str())) LittleFS.remove("/m/_up.gif");  // já tem o GIF dessa espécie
    else { LittleFS.remove(monPath(id.c_str())); LittleFS.rename("/m/_up.gif", monPath(id.c_str())); }
  }
  if (forFocus) focusReveal(id.c_str(), type.c_str());
  else encounterReveal(id.c_str(), type.c_str());
  sendOk();
}

// Solta um Pokémon do PC. O GIF da espécie continua no relógio.
static void handleRelease() {
  Mon* m = argMon();
  if (!m) return sendErr(F("Pokémon não encontrado"));
  if (monCount <= 1) return sendErr(F("Mantenha pelo menos um Pokémon"));
  if (focus.active && focus.uid == m->uid) return sendErr(F("Ele está batalhando agora. Termine ou desista do foco antes"));
  uiPauseGif();
  releaseMon(m->uid);
  if (!teamCount) { team[0] = mons[0].uid; teamCount = 1; saveTeam(); }
  uiRefreshData();
  uiReloadGif();
  sendOk();
}

static void handleNick() {
  Mon* m = argMon();
  String nick;
  if (!m) return sendErr(F("Pokémon não encontrado"));
  if (!cleanNick(server.arg("nick"), nick)) return sendErr(F("Apelido: até 11 letras sem acento, números, espaço ou hífen"));
  strlcpy(m->nick, nick.c_str(), sizeof(m->nick));
  saveMons();
  uiRefreshData();
  sendOk();
}

static void handleBox() {
  Mon* m = argMon();
  int box = server.arg("box").toInt();
  if (!m || box < 0 || box >= MAX_BOXES) return sendErr(F("Dados inválidos"));
  if (m->box != box && boxCount(box) >= BOX_SIZE) return sendErr(F("Essa caixa está cheia"));
  m->box = box;
  saveMons();
  sendOk();
}

static void handleSpeciesDelete() {
  String id = server.arg("id");
  if (!findSpecies(id.c_str())) return sendErr(F("Espécie não encontrada"));
  if (speciesUse(id.c_str())) return sendErr(F("Ainda há Pokémon dessa espécie no PC"));
  removeSpecies(id.c_str());
  sendOk();
}

static void handleActivity() {
  String tipo = server.arg("tipo");
  int minutes = constrain(server.arg("min").toInt(), 0, 600);
  if (!validActivity(tipo.c_str())) return sendErr(F("Atividade inválida"));
  uiPauseGif();
  int xp = 0;
  int ups = awardActivity(tipo.c_str(), minutes, &xp);
  bool logged = createActivity(tipo.c_str(), minutes, xp);
  int exBall = isExercise(tipo.c_str()) ? onExerciseDay() : -1;
  uiRefreshData();
  if (exBall >= 0) uiToast(exerciseMsg(exBall));
  else uiToast(ups ? String("LEVEL UP! ") + asciiUpper(tipo) : String("+") + xp + " XP " + asciiUpper(tipo));
  JsonDocument d; d["ok"] = true; d["xp"] = xp; d["ups"] = ups; d["logged"] = logged; d["exBall"] = exBall;
  sendJson(d);
}

// ---------- foco e encontros ----------
// min = duração (5..120); gym = índice do ginásio para desafiar (opcional; usa GYM_MINUTES).
static void handleFocusStart() {
  String err;
  String gymArg = server.arg("gym");  // ausente ou vazio = foco comum
  int gym = gymArg.length() ? gymArg.toInt() : -1;
  int minutes = server.hasArg("min") ? server.arg("min").toInt() : 25;
  if (!focusStart(minutes, gym, err)) return sendErr(err);
  JsonDocument d; d["ok"] = true; d["minutes"] = focus.minutes; d["foe"] = focus.foe; d["xp"] = focusRewardXp();
  sendJson(d);
}

static void handleFocusStop() {
  if (!focus.active) return sendErr(F("Nenhum foco em andamento"));
  focusStop();
  sendOk();
}

static void handleCatch() {
  String err;
  uint16_t uid = 0;
  String name = spName(enc.sp);
  int ball = server.hasArg("ball") ? server.arg("ball").toInt() : BALL_POKE;
  if (ball < 0 || ball >= BALL_KINDS) return sendErr(F("Tipo de Pokébola inválido"));
  int r = encounterCatch(err, &uid, (uint8_t)ball);
  if (r == -2) return sendErr(err);
  JsonDocument d; d["ok"] = true; d["result"] = r; d["uid"] = uid; d["name"] = name; d["balls"] = trainer.balls;
  d["ball"] = ball; d["left"] = *ballSlot((uint8_t)ball);
  sendJson(d);
}

// Recomeçar a jornada. Pede confirm=RECOMECAR para não acontecer por engano.
// sp (opcional) = espécie do inicial; o painel sorteia entre todos os Pokémon, envia o GIF
// e passa o nome aqui. Sem sp, sorteia entre as espécies que já estão no relógio.
static void handleReset() {
  if (server.arg("confirm") != "RECOMECAR") return sendErr(F("Confirmação ausente"));
  String sp = server.arg("sp");
  if (sp.length() && !findSpecies(sp.c_str())) return sendErr(F("Essa espécie não está no relógio"));
  uiPauseGif();
  Mon* m = resetJourney(sp.length() ? sp.c_str() : nullptr);
  if (!m) return sendErr(F("Nenhuma espécie no relógio"));
  JsonDocument d; d["ok"] = true; d["uid"] = m->uid; d["sp"] = m->sp;
  sendJson(d);
}

// Tipo é da espécie: muda para todos os Pokémon dela.
static void handleSetType() {
  Species* sp = findSpecies(server.arg("id").c_str());
  String t = server.arg("type");
  if (!sp || !validType(t)) return sendErr(F("Dados inválidos"));
  upsertSpecies(sp->id, t.c_str());
  uiRefreshData();
  sendOk();
}

// ---------- atualização de firmware (só o programa; aceita .bin e .bin.gz) ----------
static void handleOtaChunk() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    otaErr = "";
    otaAuth = uploadAllowed();
    if (!otaAuth) return;
    uiPauseGif();
    uint32_t space = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(space, U_FLASH)) otaErr = Update.getErrorString();
  } else if (!otaAuth || otaErr.length()) {
    return;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) otaErr = Update.getErrorString();
  } else if (up.status == UPLOAD_FILE_END) {
    if (!Update.end(true)) otaErr = Update.getErrorString();
    else diagFreeze();  // a ordem de instalar está na RTC: nada pode escrever por cima até reiniciar
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.end();
    otaErr = "Envio interrompido";
  }
  yield();
}

static void handleOtaDone() {
  bool ok = otaAuth;
  otaAuth = false;
  if (!guardPost()) return;
  if (!ok) return sendErr(F("Nenhum arquivo recebido"));
  if (otaErr.length()) { uiReloadGif(); return sendErr("Falha na atualização: " + otaErr, 500); }
  sendOk();
  delay(500);
  ESP.restart();
}

void webInit() {
  server.collectHeaders("X-Relogio");
  server.on("/", HTTP_GET, []() {
    if (!guardGet()) return;
    server.sendHeader("Cache-Control", "no-cache");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html; charset=utf-8", (PGM_P)PANEL_GZ, PANEL_GZ_LEN);
  });
  server.on("/api/state", HTTP_GET, []() { if (guardGet()) handleState(); });
  server.on("/api/diag", HTTP_GET, []() { if (guardGet()) handleDiag(); });
  server.on("/api/config", HTTP_POST, []() { if (guardPost()) handleConfig(); });
  server.on("/api/team", HTTP_POST, []() { if (guardPost()) handleTeam(); });
  server.on("/api/upload", HTTP_POST, []() { if (guardPost()) handleUploadDone(); }, handleUploadChunk);
  server.on("/api/release", HTTP_POST, []() { if (guardPost()) handleRelease(); });
  server.on("/api/nick", HTTP_POST, []() { if (guardPost()) handleNick(); });
  server.on("/api/box", HTTP_POST, []() { if (guardPost()) handleBox(); });
  server.on("/api/species/delete", HTTP_POST, []() { if (guardPost()) handleSpeciesDelete(); });
  server.on("/api/reset", HTTP_POST, []() { if (guardPost()) handleReset(); });
  server.on("/api/focus/start", HTTP_POST, []() { if (guardPost()) handleFocusStart(); });
  server.on("/api/focus/stop", HTTP_POST, []() { if (guardPost()) handleFocusStop(); });
  server.on("/api/encounter/catch", HTTP_POST, []() { if (guardPost()) handleCatch(); });
  server.on("/api/encounter/reveal", HTTP_POST, []() { if (guardPost()) handleReveal(); }, handleUploadChunk);
  server.on("/api/encounter/run", HTTP_POST, []() { if (guardPost()) { encounterRun(); sendOk(); } });
  server.on("/api/settype", HTTP_POST, []() { if (guardPost()) handleSetType(); });
  server.on("/api/activity", HTTP_POST, []() { if (guardPost()) handleActivity(); });
  server.on("/api/refresh", HTTP_POST, []() { if (guardPost()) { requestFetch(); sendOk(); } });
  server.on("/api/gif/reload", HTTP_POST, []() { if (guardPost()) { uiGifRetrySoon(); sendOk(); } });
  server.on("/api/restart", HTTP_POST, []() { if (guardPost()) { sendOk(); delay(300); ESP.restart(); } });
  server.on("/api/ota", HTTP_POST, handleOtaDone, handleOtaChunk);
  server.onNotFound([]() {
    if (handleGifRequest()) return;
    if (apMode) { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302); return; }
    server.send(404, "text/plain", "nao encontrado");
  });
  server.begin();
  if (apMode) dns.start(53, "*", WiFi.softAPIP());
}

void webLoop() {
  if (apMode) dns.processNextRequest();
  server.handleClient();
  diagIdle();
}
