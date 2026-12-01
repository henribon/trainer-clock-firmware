// Guarda configuração, Pokémon, time e tarefas vistas no LittleFS.
#include "app.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

Config cfg;
Mon mons[MAX_MONS];
int monCount = 0;
char team[MAX_TEAM][16];
int teamCount = 0;

static const char* CFG_FILE = "/cfg.json";
static const char* MONS_FILE = "/mons.json";
static const char* TEAM_FILE = "/team.txt";
static const char* PREV_FILE = "/prev.bin";

String monPath(const char* id) { return String("/m/") + id + ".gif"; }

void storeInit() {
  if (!LittleFS.begin()) {
    Serial.println(F("[fs] formatando"));
    LittleFS.format();
    if (!LittleFS.begin()) Serial.println(F("[fs] falhou"));
  }
}

void loadConfig() {
  cfg.dsId = "06036fbb-62c6-463b-8692-7fc7ed2b527c";
  cfg.actDs = "429e6c68-1b68-8102-9d94-000b06977241";
  cfg.city = "SAO PAULO";
#ifdef DEFAULT_WIFI_SSID
  cfg.ssid = DEFAULT_WIFI_SSID;
#endif
#ifdef DEFAULT_WIFI_PASS
  cfg.pass = DEFAULT_WIFI_PASS;
#endif
  File f = LittleFS.open(CFG_FILE, "r");
  if (!f) return;
  JsonDocument d;
  if (deserializeJson(d, f)) { f.close(); return; }
  f.close();
  if (d["ssid"].is<const char*>()) cfg.ssid = d["ssid"].as<const char*>();
  if (d["pass"].is<const char*>()) cfg.pass = d["pass"].as<const char*>();
  if (d["token"].is<const char*>()) cfg.token = d["token"].as<const char*>();
  if (d["ds"].is<const char*>() && strlen(d["ds"]) > 10) cfg.dsId = d["ds"].as<const char*>();
  if (d["act"].is<const char*>() && strlen(d["act"]) > 10) cfg.actDs = d["act"].as<const char*>();
  if (d["city"].is<const char*>()) cfg.city = d["city"].as<const char*>();
  cfg.lat = d["lat"] | cfg.lat;
  cfg.lon = d["lon"] | cfg.lon;
  cfg.bright = d["bright"] | cfg.bright;
  cfg.blInvert = d["blinv"] | cfg.blInvert;
  cfg.purple = d["purple"] | cfg.purple;
}

bool saveConfig() {
  JsonDocument d;
  d["ssid"] = cfg.ssid; d["pass"] = cfg.pass; d["token"] = cfg.token; d["ds"] = cfg.dsId; d["act"] = cfg.actDs;
  d["city"] = cfg.city; d["lat"] = cfg.lat; d["lon"] = cfg.lon; d["bright"] = cfg.bright;
  d["blinv"] = cfg.blInvert; d["purple"] = cfg.purple;
  File f = LittleFS.open(CFG_FILE, "w");
  if (!f) return false;
  serializeJson(d, f);
  f.close();
  return true;
}

Mon* findMon(const char* id) {
  for (int i = 0; i < monCount; i++) if (!strcmp(mons[i].id, id)) return &mons[i];
  return nullptr;
}

bool addMon(const char* id, const char* type) {
  Mon* m = findMon(id);
  if (!m) {
    if (monCount >= MAX_MONS) return false;
    m = &mons[monCount++];
    strlcpy(m->id, id, sizeof(m->id));
    m->lv = 1; m->xp = 0;
  }
  strlcpy(m->type, type, sizeof(m->type));
  return saveMons();
}

bool removeMon(const char* id) {
  int k = -1;
  for (int i = 0; i < monCount; i++) if (!strcmp(mons[i].id, id)) k = i;
  if (k < 0) return false;
  LittleFS.remove(monPath(id));
  for (int i = k; i < monCount - 1; i++) mons[i] = mons[i + 1];
  monCount--;
  // tira do time também
  int w = 0;
  for (int i = 0; i < teamCount; i++) if (strcmp(team[i], id)) { if (w != i) strcpy(team[w], team[i]); w++; }
  teamCount = w;
  saveTeam();
  return saveMons();
}

bool saveMons() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < monCount; i++) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = mons[i].id; o["type"] = mons[i].type; o["lv"] = mons[i].lv; o["xp"] = mons[i].xp;
  }
  File f = LittleFS.open(MONS_FILE, "w");
  if (!f) return false;
  serializeJson(d, f);
  f.close();
  return true;
}

bool saveTeam() {
  File f = LittleFS.open(TEAM_FILE, "w");
  if (!f) return false;
  for (int i = 0; i < teamCount; i++) { if (i) f.print(','); f.print(team[i]); }
  f.close();
  return true;
}

void loadMons() {
  monCount = 0; teamCount = 0;
  File f = LittleFS.open(MONS_FILE, "r");
  if (f) {
    JsonDocument d;
    if (!deserializeJson(d, f)) {
      for (JsonObject o : d.as<JsonArray>()) {
        if (monCount >= MAX_MONS) break;
        Mon& m = mons[monCount];
        strlcpy(m.id, o["id"] | "", sizeof(m.id));
        strlcpy(m.type, o["type"] | "NOR", sizeof(m.type));
        m.lv = o["lv"] | 1; m.xp = o["xp"] | 0;
        if (m.id[0] && LittleFS.exists(monPath(m.id))) monCount++;
      }
    }
    f.close();
  }
  File t = LittleFS.open(TEAM_FILE, "r");
  if (t) {
    String s = t.readString(); t.close();
    int start = 0;
    while (start < (int)s.length() && teamCount < MAX_TEAM) {
      int c = s.indexOf(',', start); if (c < 0) c = s.length();
      String id = s.substring(start, c); id.trim();
      if (id.length() && findMon(id.c_str())) strlcpy(team[teamCount++], id.c_str(), 16);
      start = c + 1;
    }
  }
  if (teamCount == 0) for (int i = 0; i < monCount && i < MAX_TEAM; i++) strlcpy(team[teamCount++], mons[i].id, 16);
}

// Sem lista salva: monta a biblioteca com os GIFs que estiverem em /m.
void installDefaultMons() {
  if (LittleFS.exists(MONS_FILE)) return;
  Dir dir = LittleFS.openDir("/m");
  while (dir.next() && monCount < MAX_MONS) {
    String n = dir.fileName();
    if (!n.endsWith(".gif") || n.startsWith("_")) continue;
    n.remove(n.length() - 4);
    Mon& m = mons[monCount++];
    strlcpy(m.id, n.c_str(), sizeof(m.id));
    strlcpy(m.type, "NOR", sizeof(m.type));
    m.lv = 1; m.xp = 0;
    if (teamCount < MAX_TEAM) strlcpy(team[teamCount++], m.id, 16);
  }
  if (monCount) { saveMons(); saveTeam(); }
}

int loadPrevIds(uint32_t* out, int max) {
  File f = LittleFS.open(PREV_FILE, "r");
  if (!f) return -1;  // nunca buscou antes
  int n = 0;
  while (n < max && f.read((uint8_t*)&out[n], 4) == 4) n++;
  f.close();
  return n;
}

void savePrevIds(const uint32_t* ids, int n) {
  File f = LittleFS.open(PREV_FILE, "w");
  if (!f) return;
  f.write((const uint8_t*)ids, n * 4);
  f.close();
}
