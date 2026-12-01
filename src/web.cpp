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

#include "panel_gz.h"

void requestFetch();

static ESP8266WebServer server(80);
static DNSServer dns;
static File upFile;
static size_t upSize = 0;
static bool upOk = false;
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
  if (h == "relogio-pokemon" || h == "relogio-pokemon.local" || h == "relogio-pokemon.lan" ||
      h == "relogio-pokemon.home" || h == "relogio-pokemon.home.arpa") return true;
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
  if (server.hasHeader("Authorization") && server.header("Authorization").length()) fails++;
  return false;
}

static bool guardGet() {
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

// O PC pode ter 60 Pokémon: a lista vai em pedaços, sem montar tudo na memória.
static void handleState() {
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
  FSInfo fi; LittleFS.info(fi);
  d["fsUsed"] = fi.usedBytes; d["fsTotal"] = fi.totalBytes;
  JsonObject w = d["wx"].to<JsonObject>();
  w["ok"] = wx.ok; w["temp"] = wx.temp; w["code"] = wx.code; w["rain"] = wx.rain0; w["tmax1"] = wx.tMax1; w["rain1"] = wx.rain1;
  d["tasksOk"] = tasksOk;
  JsonArray ta = d["tasks"].to<JsonArray>();
  for (int i = 0; i < taskCount; i++) { JsonObject o = ta.add<JsonObject>(); o["name"] = tasks[i].name; o["urgent"] = tasks[i].urgent; }
  JsonArray tm = d["team"].to<JsonArray>();
  for (int i = 0; i < teamCount; i++) tm.add(team[i]);
  d["boxSize"] = BOX_SIZE; d["boxes"] = MAX_BOXES; d["maxMons"] = MAX_MONS; d["maxSpecies"] = MAX_SPECIES;
  JsonArray sa = d["species"].to<JsonArray>();
  for (int i = 0; i < speciesCount; i++) {
    JsonObject o = sa.add<JsonObject>();
    o["id"] = species[i].id; o["type"] = species[i].type; o["use"] = speciesUse(species[i].id); o["d"] = species[i].dex;
  }
  JsonObject tr = d["trainer"].to<JsonObject>();
  tr["balls"] = trainer.balls; tr["badges"] = trainer.badges; tr["focusDone"] = trainer.focusDone;
  tr["focusMin"] = trainer.focusMin; tr["focusFail"] = trainer.focusFail; tr["tasksDone"] = trainer.tasksDone;
  tr["caught"] = trainer.caught; tr["streak"] = streakNow(); tr["bestStreak"] = trainer.bestStreak;
  tr["maxLv"] = teamMaxLv();
  JsonObject fo = d["focus"].to<JsonObject>();
  fo["active"] = focus.active;
  if (focus.active) {
    fo["start"] = focus.start; fo["minutes"] = focus.minutes; fo["remaining"] = focusRemaining();
    fo["uid"] = focus.uid; fo["foe"] = focus.foe; fo["foeLv"] = focus.foeLv; fo["gym"] = focus.gym; fo["xp"] = focusRewardXp();
  }
  JsonObject en = d["enc"].to<JsonObject>();
  en["active"] = enc.active;
  if (enc.active) {
    en["sp"] = enc.sp; en["lv"] = enc.lv; en["until"] = enc.until; en["src"] = enc.src; en["chance"] = catchChance();
    Species* es = findSpecies(enc.sp); en["type"] = es ? es->type : "NOR";
  }
  JsonArray gy = d["gyms"].to<JsonArray>();
  for (int g = 0; g < GYM_COUNT; g++) {
    JsonObject o = gy.add<JsonObject>();
    String why;
    o["type"] = GYM_TYPES[g]; o["minLv"] = gymMinLv(g); o["minFocus"] = gymMinFocus(g);
    o["won"] = gymWon(g); o["open"] = gymOpen(g, &why); o["why"] = why;
  }
  d["gymMinutes"] = GYM_MINUTES;
  String head;
  serializeJson(d, head);
  head.remove(head.length() - 1);  // tira o "}" final para emendar a lista do PC
  server.sendHeader("Cache-Control", "no-store");
  server.chunkedResponseModeStart(200, "application/json");
  server.sendContent(head);
  server.sendContent(",\"mons\":[");
  char buf[200];
  for (int i = 0; i < monCount; i++) {
    const Mon& m = mons[i];
    snprintf(buf, sizeof(buf),
             "%s{\"u\":%u,\"sp\":\"%s\",\"nick\":\"%s\",\"type\":\"%s\",\"box\":%u,\"lv\":%u,\"xp\":%u,\"need\":%u,\"total\":%u,\"caught\":%u}",
             i ? "," : "", m.uid, m.sp, m.nick, monType(&m), m.box, m.lv, m.xp, needXp(m.lv), m.total, m.caught);
    server.sendContent(buf);
  }
  server.sendContent("]}");
  server.chunkedResponseFinalize();
}

static void handleConfig() {
  bool reconnect = false;
  if (server.hasArg("ssid") && server.arg("ssid") != cfg.ssid) { cfg.ssid = server.arg("ssid"); reconnect = true; }
  if (server.hasArg("pass") && server.arg("pass").length()) { cfg.pass = server.arg("pass"); reconnect = true; }
  if (server.hasArg("token") && server.arg("token").length()) { cfg.token = server.arg("token"); cfg.token.trim(); requestFetch(); }
  if (server.hasArg("admin") && server.arg("admin").length()) {
    String a = server.arg("admin");
    if (a.length() < 8 || a.length() > 63) return sendErr(F("A senha do painel precisa ter de 8 a 63 caracteres"));
    cfg.adminPass = a;
  }
  if (server.hasArg("ds") && server.arg("ds").length() > 10 && server.arg("ds") != cfg.dsId) {
    cfg.dsId = server.arg("ds");
    forgetTaskState();  // base nova: começa do zero, sem dar XP pelas tarefas da base antiga
    requestFetch();
  }
  if (server.hasArg("act") && server.arg("act").length() > 10) { cfg.actDs = server.arg("act"); requestFetch(); }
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
  uiRefreshData();
  uiToast(ups ? String("LEVEL UP! ") + asciiUpper(tipo) : String("+") + xp + " XP " + asciiUpper(tipo));
  JsonDocument d; d["ok"] = true; d["xp"] = xp; d["ups"] = ups; d["logged"] = logged;
  sendJson(d);
}

// ---------- foco e encontros ----------
// min = duração (5..120); gym = índice do ginásio para desafiar (opcional; usa GYM_MINUTES).
static void handleFocusStart() {
  String err;
  int gym = server.hasArg("gym") && server.arg("gym").length() ? server.arg("gym").toInt() : -1;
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
  String name = asciiUpper(String(enc.sp));
  int r = encounterCatch(err, &uid);
  if (r == -2) return sendErr(err);
  JsonDocument d; d["ok"] = true; d["result"] = r; d["uid"] = uid; d["name"] = name; d["balls"] = trainer.balls;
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
  server.on("/api/encounter/run", HTTP_POST, []() { if (guardPost()) { encounterRun(); sendOk(); } });
  server.on("/api/settype", HTTP_POST, []() { if (guardPost()) handleSetType(); });
  server.on("/api/activity", HTTP_POST, []() { if (guardPost()) handleActivity(); });
  server.on("/api/refresh", HTTP_POST, []() { if (guardPost()) { requestFetch(); sendOk(); } });
  server.on("/api/restart", HTTP_POST, []() { if (guardPost()) { sendOk(); delay(300); ESP.restart(); } });
  server.on("/api/ota", HTTP_POST, handleOtaDone, handleOtaChunk);
  server.serveStatic("/m", LittleFS, "/m", "max-age=60");
  server.onNotFound([]() {
    if (apMode) { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302); return; }
    server.send(404, "text/plain", "nao encontrado");
  });
  server.begin();
  if (apMode) dns.start(53, "*", WiFi.softAPIP());
}

void webLoop() {
  if (apMode) dns.processNextRequest();
  server.handleClient();
}
