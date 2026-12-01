// Busca as tarefas no Notion e o clima no Open-Meteo.
#include "app.h"
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <ArduinoJson.h>
#include <time.h>

Task tasks[MAX_TASKS];
int taskCount = 0;
bool tasksOk = false;
Weather wx;

static uint32_t fnv1a(const char* s) {
  uint32_t h = 2166136261u;
  while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
  return h;
}

// Uma chamada à API do Notion. Se `out` vier, lê a resposta (com filtro opcional).
static int notionCall(const char* method, const String& path, const String& body,
                      JsonDocument* out = nullptr, JsonDocument* filter = nullptr) {
  if (WiFi.status() != WL_CONNECTED || cfg.token.length() < 10) return -1;
  BearSSL::WiFiClientSecure client;
  client.setInsecure();
  if (client.probeMaxFragmentLength("api.notion.com", 443, 1024)) client.setBufferSizes(1024, 1024);
  else client.setBufferSizes(16384, 1024);
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(15000);
  if (!http.begin(client, "https://api.notion.com/v1/" + path)) return -1;
  http.addHeader("Authorization", "Bearer " + cfg.token);
  http.addHeader("Notion-Version", "2025-09-03");
  http.addHeader("Content-Type", "application/json");
  int code = http.sendRequest(method, body);
  if (code == 200 && out) {
    DeserializationError err = filter
      ? deserializeJson(*out, http.getStream(), DeserializationOption::Filter(*filter))
      : deserializeJson(*out, http.getStream());
    if (err) { Serial.printf("[notion] JSON: %s\n", err.c_str()); code = -2; }
  }
  http.end();
  if (code != 200) Serial.printf("[notion] %s %s -> %d\n", method, path.c_str(), code);
  return code;
}

bool fetchTasks(int* completedOut) {
  *completedOut = 0;
  JsonDocument filter;
  JsonObject r = filter["results"].add<JsonObject>();
  r["id"] = true;
  r["properties"]["Nome"]["title"][0]["plain_text"] = true;
  r["properties"]["Etapa"]["status"]["name"] = true;
  JsonDocument doc;
  int code = notionCall("POST", "data_sources/" + cfg.dsId + "/query",
                        F("{\"filter\":{\"property\":\"Finalizado\",\"checkbox\":{\"equals\":false}},\"page_size\":24}"),
                        &doc, &filter);
  if (code != 200) return false;

  static Task fresh[MAX_TASKS];
  int n = 0;
  for (JsonObject res : doc["results"].as<JsonArray>()) {
    if (n >= MAX_TASKS) break;
    String name;
    for (JsonObject t : res["properties"]["Nome"]["title"].as<JsonArray>()) name += t["plain_text"].as<const char*>();
    name.trim();
    if (!name.length()) continue;
    Task& t = fresh[n++];
    t.h = fnv1a(res["id"] | "");
    strlcpy(t.name, asciiUpper(name).c_str(), sizeof(t.name));
    const char* st = res["properties"]["Etapa"]["status"]["name"] | "";
    t.urgent = !strcmp(st, "Urgente");
  }

  // urgentes primeiro, mantendo a ordem do Notion
  taskCount = 0;
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < n; i++) if (fresh[i].urgent == (pass == 0)) tasks[taskCount++] = fresh[i];

  // tarefas que sumiram da lista = concluídas
  static uint32_t prev[MAX_TASKS];
  int pn = loadPrevIds(prev, MAX_TASKS);
  if (pn > 0) {
    for (int i = 0; i < pn; i++) {
      bool still = false;
      for (int j = 0; j < taskCount; j++) if (tasks[j].h == prev[i]) still = true;
      if (!still) (*completedOut)++;
    }
  }
  static uint32_t now[MAX_TASKS];
  for (int i = 0; i < taskCount; i++) now[i] = tasks[i].h;
  savePrevIds(now, taskCount);
  tasksOk = true;
  return true;
}

bool fetchWeather() {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClient client;
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(10000);
  char url[320];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max"
           "&timezone=auto&forecast_days=2",
           cfg.lat, cfg.lon);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) { http.end(); return false; }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) return false;
  wx.temp = doc["current"]["temperature_2m"] | 0.0f;
  wx.code = doc["current"]["weather_code"] | -1;
  wx.isDay = (doc["current"]["is_day"] | 1) == 1;
  wx.tMax0 = doc["daily"]["temperature_2m_max"][0] | 0.0f;
  wx.tMin0 = doc["daily"]["temperature_2m_min"][0] | 0.0f;
  wx.rain0 = doc["daily"]["precipitation_probability_max"][0] | 0;
  wx.tMax1 = doc["daily"]["temperature_2m_max"][1] | 0.0f;
  wx.rain1 = doc["daily"]["precipitation_probability_max"][1] | 0;
  wx.ok = true;
  return true;
}

// ---------- atividades ----------
int fetchActivities(Activity* out, int max) {
  if (cfg.actDs.length() < 10) return 0;
  JsonDocument filter;
  JsonObject r = filter["results"].add<JsonObject>();
  r["id"] = true;
  r["properties"]["Tipo"]["select"]["name"] = true;
  r["properties"]["Minutos"]["number"] = true;
  JsonDocument doc;
  String body = String(F("{\"filter\":{\"property\":\"Contado\",\"checkbox\":{\"equals\":false}},\"page_size\":")) + max + "}";
  if (notionCall("POST", "data_sources/" + cfg.actDs + "/query", body, &doc, &filter) != 200) return -1;
  int n = 0;
  for (JsonObject res : doc["results"].as<JsonArray>()) {
    if (n >= max) break;
    Activity& a = out[n++];
    strlcpy(a.id, res["id"] | "", sizeof(a.id));
    strlcpy(a.tipo, res["properties"]["Tipo"]["select"]["name"] | "Outro", sizeof(a.tipo));
    a.minutes = (int)(res["properties"]["Minutos"]["number"] | 0.0f);
  }
  return n;
}

bool markActivity(const char* id, int xp) {
  String body = String(F("{\"properties\":{\"Contado\":{\"checkbox\":true},\"XP\":{\"number\":")) + xp + "}}}";
  return notionCall("PATCH", String("pages/") + id, body) == 200;
}

bool createActivity(const char* tipo, int minutes, int xp) {
  if (cfg.actDs.length() < 10) return false;
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  char date[12];
  strftime(date, sizeof(date), "%Y-%m-%d", &t);
  JsonDocument d;
  d["parent"]["type"] = "data_source_id";
  d["parent"]["data_source_id"] = cfg.actDs;
  JsonObject p = d["properties"].to<JsonObject>();
  p["Atividade"]["title"][0]["text"]["content"] = tipo;
  p["Tipo"]["select"]["name"] = tipo;
  if (minutes > 0) p["Minutos"]["number"] = minutes;
  p["Data"]["date"]["start"] = date;
  p["Origem"]["select"]["name"] = "Relógio";
  p["Contado"]["checkbox"] = true;
  p["XP"]["number"] = xp;
  String body;
  serializeJson(d, body);
  return notionCall("POST", "pages", body) == 200;
}
