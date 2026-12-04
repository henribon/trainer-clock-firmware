// Guarda configuração, Pokémon e time no LittleFS.
#include "app.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>

Config cfg;
Species species[MAX_SPECIES];
int speciesCount = 0;
Mon mons[MAX_MONS];
int monCount = 0;
uint16_t team[MAX_TEAM];
int teamCount = 0;
static uint16_t nextUid = 1;
bool starterNew = false;

static const char* CFG_FILE = "/cfg.json";
static const char* MONS_FILE = "/mons.json";
static const char* SPECIES_FILE = "/species.json";
static const char* TEAM_FILE = "/team.txt";
static const char* HOUR_FILE = "/hour.bin";

String monPath(const char* speciesId) { return String("/m/") + speciesId + ".gif"; }

void storeInit() {
  if (!LittleFS.begin()) {
    Serial.println(F("[fs] formatando"));
    LittleFS.format();
    if (!LittleFS.begin()) Serial.println(F("[fs] falhou"));
  }
  LittleFS.remove("/prev.bin");  // formato antigo de tarefas (até a v1.2)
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
  if (d["admin"].is<const char*>()) cfg.adminPass = d["admin"].as<const char*>();
  // ponteiro local: com d["ds"] dentro do strlen, o gcov marca ramos falsos no mesmo teste
  const char* ds = d["ds"].as<const char*>();
  if (ds && strlen(ds) > 10) cfg.dsId = ds;
  const char* act = d["act"].as<const char*>();
  if (act && strlen(act) > 10) cfg.actDs = act;
  if (d["city"].is<const char*>()) cfg.city = d["city"].as<const char*>();
  cfg.lat = d["lat"] | cfg.lat;
  cfg.lon = d["lon"] | cfg.lon;
  cfg.bright = d["bright"] | cfg.bright;
  cfg.blInvert = d["blinv"] | cfg.blInvert;
  cfg.purple = d["purple"] | cfg.purple;
  cfg.pageFixed = d["fixpage"] | cfg.pageFixed;
  cfg.taskCut = d["tcut"] | (uint32_t)0;
}

bool saveConfig() {
  JsonDocument d;
  d["ssid"] = cfg.ssid; d["pass"] = cfg.pass; d["token"] = cfg.token; d["admin"] = cfg.adminPass; d["ds"] = cfg.dsId; d["act"] = cfg.actDs;
  d["city"] = cfg.city; d["lat"] = cfg.lat; d["lon"] = cfg.lon; d["bright"] = cfg.bright;
  d["blinv"] = cfg.blInvert; d["purple"] = cfg.purple; d["fixpage"] = cfg.pageFixed; d["tcut"] = cfg.taskCut;
  File f = LittleFS.open(CFG_FILE, "w");
  if (!f) return false;
  serializeJson(d, f);
  f.close();
  return true;
}

// ---------- espécies ----------
Species* findSpecies(const char* id) {
  for (int i = 0; i < speciesCount; i++) if (!strcmp(species[i].id, id)) return &species[i];
  return nullptr;
}

bool upsertSpecies(const char* id, const char* type) {
  Species* sp = findSpecies(id);
  if (!sp) {
    if (speciesCount >= MAX_SPECIES) return false;
    sp = &species[speciesCount++];
    strlcpy(sp->id, id, sizeof(sp->id));
    sp->dex = 0;
  }
  strlcpy(sp->type, type, sizeof(sp->type));
  return saveSpecies();
}

int speciesUse(const char* id) {
  int n = 0;
  for (int i = 0; i < monCount; i++) if (!strcmp(mons[i].sp, id)) n++;
  return n;
}

bool removeSpecies(const char* id) {
  int k = -1;
  for (int i = 0; i < speciesCount; i++) if (!strcmp(species[i].id, id)) k = i;
  if (k < 0 || speciesUse(id)) return false;
  LittleFS.remove(monPath(id));
  for (int i = k; i < speciesCount - 1; i++) species[i] = species[i + 1];
  speciesCount--;
  return saveSpecies();
}

bool saveSpecies() {
  File f = LittleFS.open(SPECIES_FILE, "w");
  if (!f) return false;
  f.print('[');
  for (int i = 0; i < speciesCount; i++)
    f.printf_P(PSTR("%s{\"id\":\"%s\",\"type\":\"%s\",\"d\":%u}"), i ? "," : "", species[i].id, species[i].type, species[i].dex);
  f.print(']');
  f.close();
  return true;
}

// ---------- Pokémon do PC ----------
Mon* findMon(uint16_t uid) {
  for (int i = 0; i < monCount; i++) if (mons[i].uid == uid) return &mons[i];
  return nullptr;
}

int boxCount(uint8_t box) {
  int n = 0;
  for (int i = 0; i < monCount; i++) if (mons[i].box == box) n++;
  return n;
}

const char* monType(const Mon* m) {
  Species* sp = m ? findSpecies(m->sp) : nullptr;
  return sp ? sp->type : "NOR";
}

String spName(const char* id) {
  String s = asciiUpper(String(id));
  if (s.endsWith("-SH")) { s.remove(s.length() - 3); s += '*'; }
  return s;
}

String monName(const Mon* m) {
  if (!m) return "";
  return m->nick[0] ? String(m->nick) : spName(m->sp);
}

int teamPos(uint16_t uid) {
  for (int i = 0; i < teamCount; i++) if (team[i] == uid) return i;
  return -1;
}

Mon* addMon(const char* sp) {
  // Com MAX_MONS = BOX_SIZE * MAX_BOXES, sempre sobra caixa quando há vaga no PC.
  Species* s = findSpecies(sp);
  if (monCount >= MAX_MONS || !s) return nullptr;
  uint8_t box = boxCount(0) < BOX_SIZE ? 0 : 1;  // com vaga no PC, ou a caixa 0 ou a 1
  Mon& m = mons[monCount++];
  memset(&m, 0, sizeof(m));
  m.uid = nextUid++;
  strlcpy(m.sp, sp, sizeof(m.sp));
  m.box = box;
  m.lv = 1;
  time_t now = time(nullptr);
  m.caught = now > 1700000000 ? (uint32_t)now : 0;
  if ((s->dex & DEX_CAUGHT) == 0) { s->dex |= DEX_SEEN | DEX_CAUGHT; saveSpecies(); }
  return &m;
}

bool releaseMon(uint16_t uid) {
  int k = -1;
  for (int i = 0; i < monCount; i++) if (mons[i].uid == uid) k = i;
  if (k < 0) return false;
  for (int i = k; i < monCount - 1; i++) mons[i] = mons[i + 1];
  monCount--;
  int w = 0;
  for (int i = 0; i < teamCount; i++) if (team[i] != uid) team[w++] = team[i];
  teamCount = w;
  saveTeam();
  return saveMons();
}

// Gravado à mão (sem JsonDocument) para não precisar de memória extra enquanto o GIF roda.
bool saveMons() {
  File f = LittleFS.open(MONS_FILE, "w");
  if (!f) return false;
  f.printf_P(PSTR("{\"v\":2,\"next\":%u,\"mons\":["), nextUid);
  for (int i = 0; i < monCount; i++) {
    const Mon& m = mons[i];
    f.printf_P(PSTR("%s{\"u\":%u,\"sp\":\"%s\",\"n\":\"%s\",\"b\":%u,\"lv\":%u,\"xp\":%u,\"t\":%u,\"c\":%u}"),
             i ? "," : "", m.uid, m.sp, m.nick, m.box, m.lv, m.xp, m.total, m.caught);
  }
  f.print("]}");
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

// XP somado de todos os níveis abaixo de lv (para o total dos Pokémon antigos).
static uint32_t xpBelow(uint16_t lv) {
  uint32_t t = 0;
  for (uint16_t l = 1; l < lv; l++) t += 20UL * l;
  return t;
}

// Carrega espécies, PC e time. Converte o formato da v1.3 (lista de {id,type,lv,xp},
// time com nomes) para o novo e grava. Sem dados nenhum, monta tudo com os GIFs de /m.
void loadMons() {
  speciesCount = 0; monCount = 0; teamCount = 0; nextUid = 1;
  bool dirty = false;

  File sf = LittleFS.open(SPECIES_FILE, "r");
  if (sf) {
    JsonDocument d;
    if (!deserializeJson(d, sf))
      for (JsonObject o : d.as<JsonArray>()) {
        if (speciesCount >= MAX_SPECIES) break;
        Species& sp = species[speciesCount];
        strlcpy(sp.id, o["id"] | "", sizeof(sp.id));
        strlcpy(sp.type, o["type"] | "NOR", sizeof(sp.type));
        sp.dex = o["d"] | 0;
        if (sp.id[0] && LittleFS.exists(monPath(sp.id)) && !findSpecies(sp.id)) speciesCount++;
      }
    sf.close();
  }

  File f = LittleFS.open(MONS_FILE, "r");
  if (f) {
    JsonDocument d;
    if (!deserializeJson(d, f)) {
      if (d.is<JsonArray>()) {
        // formato antigo: cada entrada é espécie e Pokémon ao mesmo tempo
        Serial.println(F("[pc] convertendo mons.json antigo"));
        for (JsonObject o : d.as<JsonArray>()) {
          const char* id = o["id"] | "";
          if (!id[0] || !LittleFS.exists(monPath(id))) continue;
          if (!findSpecies(id) && speciesCount < MAX_SPECIES) {
            Species& sp = species[speciesCount++];
            strlcpy(sp.id, id, sizeof(sp.id));
            strlcpy(sp.type, o["type"] | "NOR", sizeof(sp.type));
            sp.dex = 0;
          }
          if (monCount >= MAX_MONS) break;
          Mon& m = mons[monCount++];
          memset(&m, 0, sizeof(m));
          m.uid = nextUid++;
          strlcpy(m.sp, id, sizeof(m.sp));
          m.box = (monCount - 1) / BOX_SIZE;
          m.lv = o["lv"] | 1; if (m.lv < 1) m.lv = 1;
          m.xp = o["xp"] | (uint32_t)0;
          m.total = xpBelow(m.lv) + m.xp;
        }
        dirty = true;
      } else {
        nextUid = d["next"] | 1;
        for (JsonObject o : d["mons"].as<JsonArray>()) {
          if (monCount >= MAX_MONS) break;
          Mon& m = mons[monCount];
          memset(&m, 0, sizeof(m));
          m.uid = o["u"] | 0;
          strlcpy(m.sp, o["sp"] | "", sizeof(m.sp));
          strlcpy(m.nick, o["n"] | "", sizeof(m.nick));
          m.box = o["b"] | 0; if (m.box >= MAX_BOXES) m.box = 0;
          m.lv = o["lv"] | 1; if (m.lv < 1) m.lv = 1;
          m.xp = o["xp"] | (uint32_t)0;
          m.total = o["t"] | (uint32_t)0;
          m.caught = o["c"] | (uint32_t)0;
          if (m.uid && findSpecies(m.sp) && !findMon(m.uid)) {
            monCount++;
            if (m.uid >= nextUid) nextUid = m.uid + 1;
          } else dirty = true;
        }
      }
    }
    f.close();
  }

  // instalação nova: uma espécie (tipo Normal) e um Pokémon para cada GIF em /m
  if (!speciesCount) {
    Dir dir = LittleFS.openDir("/m");
    while (dir.next() && speciesCount < MAX_SPECIES) {
      String n = dir.fileName();
      bool arquivoGif = n.endsWith(".gif");  // locais, não expressões com String temporário
      bool oculto = n.startsWith("_");
      if (!arquivoGif || oculto) continue;
      n.remove(n.length() - 4);
      Species& sp = species[speciesCount++];
      strlcpy(sp.id, n.c_str(), sizeof(sp.id));
      strlcpy(sp.type, "NOR", sizeof(sp.type));
      sp.dex = 0;
    }
    dirty = true;
  }
  // instalação nova: o Pokémon inicial é sorteado entre as espécies; as outras ficam para os encontros
  if (!monCount && speciesCount) {
    Mon* m = addMon(species[ESP.random() % speciesCount].id);  // a espécie existe: sempre dá certo
    starterNew = true;
    Serial.printf_P(PSTR("[pc] inicial sorteado: %s\n"), m->sp);
    dirty = true;
  }
  // quem tem Pokémon no PC já foi capturado (vale também para dados antigos)
  for (int i = 0; i < monCount; i++) {
    Species* s = findSpecies(mons[i].sp);
    if (s && (s->dex & DEX_CAUGHT) == 0) { s->dex |= DEX_SEEN | DEX_CAUGHT; dirty = true; }
  }

  // time: uids; no formato antigo, nomes de espécie
  File t = LittleFS.open(TEAM_FILE, "r");
  if (t) {
    String s = t.readString(); t.close();
    int start = 0;
    while (start < (int)s.length() && teamCount < MAX_TEAM) {
      int c = s.indexOf(',', start); if (c < 0) c = s.length();
      String tok = s.substring(start, c); tok.trim();
      start = c + 1;
      if (!tok.length()) continue;
      uint16_t uid = 0;
      if (isDigit(tok[0])) uid = tok.toInt();
      else {
        dirty = true;
        for (int i = 0; i < monCount; i++) {
          bool igual = tok == mons[i].sp;
          if (igual && teamPos(mons[i].uid) < 0) { uid = mons[i].uid; break; }
        }
      }
      if (uid && findMon(uid) && teamPos(uid) < 0) team[teamCount++] = uid;
    }
  }
  if (!teamCount) {
    for (int i = 0; i < monCount && teamCount < MAX_TEAM; i++) team[teamCount++] = mons[i].uid;
    dirty = true;
  }
  if (dirty) { saveSpecies(); saveMons(); saveTeam(); }
}

// Arquivo binário com cabeçalho: versão e tamanho conferidos na leitura.
bool loadBlob(const char* path, uint32_t ver, void* data, size_t len) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  uint32_t hdr[2] = {0, 0};
  bool ok = f.read((uint8_t*)hdr, 8) == 8 && hdr[0] == ver && hdr[1] == len && f.read((uint8_t*)data, len) == (int)len;
  f.close();
  return ok;
}

void saveBlob(const char* path, uint32_t ver, const void* data, size_t len) {
  File f = LittleFS.open(path, "w");
  if (!f) return;
  uint32_t hdr[2] = {ver, (uint32_t)len};
  f.write((const uint8_t*)hdr, 8);
  f.write((const uint8_t*)data, len);
  f.close();
}

bool loadHourTrack(HourTrack& h) {
  if (loadBlob(HOUR_FILE, 2, &h, sizeof(h))) return true;
  h = HourTrack();
  return false;
}
void saveHourTrack(const HourTrack& h) { saveBlob(HOUR_FILE, 2, &h, sizeof(h)); }
