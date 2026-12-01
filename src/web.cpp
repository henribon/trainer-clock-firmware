// Painel web do relógio: time, Pokémon, configuração e atualização de firmware.
#include "app.h"
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

#include "panel_gz.h"

void uiRefreshData();
void requestFetch();

static ESP8266WebServer server(80);
static ESP8266HTTPUpdateServer updater;
static DNSServer dns;
static File upFile;
static size_t upSize = 0;
static bool upOk = false;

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

static void sendJson(JsonDocument& d, int code = 200) {
  String out;
  serializeJson(d, out);
  server.send(code, "application/json", out);
}
static void sendErr(const String& msg, int code = 400) {
  JsonDocument d; d["ok"] = false; d["error"] = msg; sendJson(d, code);
}
static void sendOk() { JsonDocument d; d["ok"] = true; sendJson(d); }

static void handleState() {
  JsonDocument d;
  d["fw"] = FW_VERSION;
  d["ap"] = apMode;
  d["ip"] = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  d["time"] = (uint32_t)time(nullptr);
  d["ssid"] = cfg.ssid;
  d["tokenSet"] = cfg.token.length() > 10;
  d["ds"] = cfg.dsId;
  d["act"] = cfg.actDs;
  d["city"] = cfg.city; d["lat"] = cfg.lat; d["lon"] = cfg.lon;
  d["bright"] = cfg.bright; d["blinv"] = cfg.blInvert; d["purple"] = cfg.purple;
  d["heap"] = ESP.getFreeHeap();
  FSInfo fi; LittleFS.info(fi);
  d["fsUsed"] = fi.usedBytes; d["fsTotal"] = fi.totalBytes;
  JsonObject w = d["wx"].to<JsonObject>();
  w["ok"] = wx.ok; w["temp"] = wx.temp; w["code"] = wx.code; w["rain"] = wx.rain0; w["tmax1"] = wx.tMax1; w["rain1"] = wx.rain1;
  d["tasksOk"] = tasksOk;
  JsonArray ta = d["tasks"].to<JsonArray>();
  for (int i = 0; i < taskCount; i++) { JsonObject o = ta.add<JsonObject>(); o["name"] = tasks[i].name; o["urgent"] = tasks[i].urgent; }
  JsonArray tm = d["team"].to<JsonArray>();
  for (int i = 0; i < teamCount; i++) tm.add(team[i]);
  JsonArray ms = d["mons"].to<JsonArray>();
  for (int i = 0; i < monCount; i++) {
    JsonObject o = ms.add<JsonObject>();
    o["id"] = mons[i].id; o["type"] = mons[i].type; o["lv"] = mons[i].lv; o["xp"] = mons[i].xp; o["need"] = needXp(mons[i].lv);
  }
  sendJson(d);
}

static void handleConfig() {
  bool reconnect = false;
  if (server.hasArg("ssid") && server.arg("ssid") != cfg.ssid) { cfg.ssid = server.arg("ssid"); reconnect = true; }
  if (server.hasArg("pass") && server.arg("pass").length()) { cfg.pass = server.arg("pass"); reconnect = true; }
  if (server.hasArg("token") && server.arg("token").length()) { cfg.token = server.arg("token"); cfg.token.trim(); requestFetch(); }
  if (server.hasArg("ds") && server.arg("ds").length() > 10) { cfg.dsId = server.arg("ds"); requestFetch(); }
  if (server.hasArg("act") && server.arg("act").length() > 10) { cfg.actDs = server.arg("act"); requestFetch(); }
  if (server.hasArg("city")) cfg.city = asciiUpper(server.arg("city")).substring(0, 14);
  if (server.hasArg("lat")) cfg.lat = server.arg("lat").toFloat();
  if (server.hasArg("lon")) cfg.lon = server.arg("lon").toFloat();
  if (server.hasArg("bright")) cfg.bright = constrain(server.arg("bright").toInt(), 5, 100);
  if (server.hasArg("blinv")) cfg.blInvert = server.arg("blinv") == "1";
  if (server.hasArg("purple")) cfg.purple = server.arg("purple") == "1";
  if (!saveConfig()) return sendErr("Não consegui salvar", 500);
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

static void handleTeam() {
  String ids = server.arg("ids");
  char next[MAX_TEAM][16];
  int n = 0, start = 0;
  while (start < (int)ids.length() && n < MAX_TEAM) {
    int c = ids.indexOf(',', start); if (c < 0) c = ids.length();
    String id = ids.substring(start, c); id.trim();
    if (id.length()) {
      if (!findMon(id.c_str())) return sendErr("Pokémon não encontrado: " + id);
      strlcpy(next[n++], id.c_str(), 16);
    }
    start = c + 1;
  }
  if (!n) return sendErr("O time precisa de pelo menos um Pokémon");
  for (int i = 0; i < n; i++) strcpy(team[i], next[i]);
  teamCount = n;
  saveTeam();
  uiRefreshData();
  uiReloadGif();
  sendOk();
}

static void handleUploadChunk() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    uiPauseGif();
    upOk = true; upSize = 0;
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
  if (!findMon(id.c_str()) && monCount >= MAX_MONS) {
    LittleFS.remove("/m/_up.gif");
    uiReloadGif();
    return sendErr("A biblioteca está cheia (24 Pokémon)");
  }
  LittleFS.remove(monPath(id.c_str()));
  LittleFS.rename("/m/_up.gif", monPath(id.c_str()));
  addMon(id.c_str(), type.c_str());
  uiRefreshData();
  uiReloadGif();
  sendOk();
}

static void handleDelete() {
  String id = server.arg("id");
  if (!findMon(id.c_str())) return sendErr("Pokémon não encontrado");
  if (monCount <= 1) return sendErr("Mantenha pelo menos um Pokémon");
  uiPauseGif();
  removeMon(id.c_str());
  if (teamCount == 0) { strlcpy(team[0], mons[0].id, 16); teamCount = 1; saveTeam(); }
  uiRefreshData();
  uiReloadGif();
  sendOk();
}

static void handleActivity() {
  String tipo = server.arg("tipo");
  int minutes = constrain(server.arg("min").toInt(), 0, 600);
  if (!validActivity(tipo.c_str())) return sendErr("Atividade inválida");
  uiPauseGif();
  int xp = 0;
  int ups = awardActivity(tipo.c_str(), minutes, &xp);
  bool logged = createActivity(tipo.c_str(), minutes, xp);
  uiRefreshData();
  uiToast(ups ? String("LEVEL UP! ") + asciiUpper(tipo) : String("+") + xp + " XP " + asciiUpper(tipo));
  JsonDocument d; d["ok"] = true; d["xp"] = xp; d["ups"] = ups; d["logged"] = logged;
  sendJson(d);
}

static void handleSetType() {
  Mon* m = findMon(server.arg("id").c_str());
  String t = server.arg("type");
  if (!m || !validType(t)) return sendErr("Dados inválidos");
  strlcpy(m->type, t.c_str(), sizeof(m->type));
  saveMons();
  uiRefreshData();
  sendOk();
}

void webInit() {
  server.on("/", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-cache");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html; charset=utf-8", (PGM_P)PANEL_GZ, PANEL_GZ_LEN);
  });
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/config", HTTP_POST, handleConfig);
  server.on("/api/team", HTTP_POST, handleTeam);
  server.on("/api/upload", HTTP_POST, handleUploadDone, handleUploadChunk);
  server.on("/api/delete", HTTP_POST, handleDelete);
  server.on("/api/settype", HTTP_POST, handleSetType);
  server.on("/api/activity", HTTP_POST, handleActivity);
  server.on("/api/refresh", HTTP_POST, []() { requestFetch(); sendOk(); });
  server.on("/api/restart", HTTP_POST, []() { sendOk(); delay(300); ESP.restart(); });
  server.serveStatic("/m", LittleFS, "/m", "max-age=60");
  server.onNotFound([]() {
    if (apMode) { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302); return; }
    server.send(404, "text/plain", "nao encontrado");
  });
  updater.setup(&server, "/update");
  server.begin();
  if (apMode) dns.start(53, "*", WiFi.softAPIP());
}

void webLoop() {
  if (apMode) dns.processNextRequest();
  server.handleClient();
}
