// Busca as tarefas no Notion e o clima no Open-Meteo.
#include "app.h"
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <ArduinoJson.h>
#include <time.h>
#include <memory>
// Validar o certificado do Notion precisa de ~5 KB a mais de RAM durante a conexão, o que não
// cabe no ESP8266 junto com o GIF (a v1.5.0 entrou em loop de reinício). Fica desligado; para
// tentar de novo, compile com -DNOTION_VERIFY_CERT=1.
#ifndef NOTION_VERIFY_CERT
#define NOTION_VERIFY_CERT 0
#endif
#if NOTION_VERIFY_CERT
#include "certs.h"
#endif

Task tasks[MAX_TASKS];
int taskCount = 0;
bool tasksOk = false;
Weather wx;
char notionErr[48] = "";

static uint32_t fnv1a(const char* s) {
  uint32_t h = 2166136261u;
  while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
  return h;
}

static bool timeValid() { return time(nullptr) > 1700000000; }

// Uma chamada à API do Notion. Se `out` vier, lê a resposta (com filtro opcional).
// O certificado do servidor é conferido contra as raízes de certs.h; sem hora certa não dá
// para validar, então nem tenta (o token nunca sai por uma conexão não verificada).
static int notionCall(const char* method, const String& path, const String& body,
                      JsonDocument* out = nullptr, JsonDocument* filter = nullptr) {
  if (cfg.token.length() < 10) return -1;
  if (WiFi.status() != WL_CONNECTED) { snprintf_P(notionErr, sizeof(notionErr), PSTR("Wi-Fi desconectado")); return -1; }
  if (!timeValid()) { snprintf_P(notionErr, sizeof(notionErr), PSTR("Hora ainda não sincronizada")); return -1; }
  // A conexão segura precisa de um bloco de ~17 KB e ~28 KB no total. Sem isso, a biblioteca
  // reiniciaria o relógio ao falhar a alocação: melhor pular esta busca e tentar depois.
  if (ESP.getMaxFreeBlockSize() < 17500 || ESP.getFreeHeap() < 28000) {
    snprintf_P(notionErr, sizeof(notionErr), PSTR("Pouca memória (%u/%u), tento depois"), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
    Serial.printf_P(PSTR("[notion] %s\n"), notionErr);
    return -1;
  }
#if NOTION_VERIFY_CERT
  BearSSL::X509List cas;  // declarado antes do client: precisa viver mais que ele
  for (const CaCert& c : CA_CERTS) cas.append(c.der, c.len);
  BearSSL::WiFiClientSecure client;
  client.setTrustAnchors(&cas);
#else
  BearSSL::WiFiClientSecure client;
  client.setInsecure();
#endif
  if (client.probeMaxFragmentLength("api.notion.com", 443, 1024)) client.setBufferSizes(1024, 512);
  else client.setBufferSizes(16384, 512);  // os pedidos são pequenos: 512 bytes de envio bastam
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
    if (err) { Serial.printf_P(PSTR("[notion] JSON: %s\n"), err.c_str()); code = -2; }
  }
  http.end();
  if (code == 200) notionErr[0] = 0;
  else if (code == -2) strlcpy(notionErr, "Resposta do Notion incompleta", sizeof(notionErr));
  else if (code == 401) strlcpy(notionErr, "Token do Notion recusado (401)", sizeof(notionErr));
  else if (code > 0) snprintf(notionErr, sizeof(notionErr), "Notion respondeu %d", code);
  else {
    int se = client.getLastSSLError();
    if (se) snprintf(notionErr, sizeof(notionErr), "Certificado/TLS recusado (erro %d)", se);
    else snprintf(notionErr, sizeof(notionErr), "Sem conexão com o Notion (%d)", code);
  }
  if (code != 200) Serial.printf_P(PSTR("[notion] %s %s -> %d (%s)\n"), method, path.c_str(), code, notionErr);
  return code;
}

// ---------- tarefas ----------
// Conclusão = tarefa marcada como Finalizado, editada desde a última busca, que estava aberta
// na busca anterior e ainda não deu XP. Tarefa apagada, movida ou de outra base não conta.
// O estado (abertas e já premiadas) só fica na memória durante a busca, com o GIF fechado.
void forgetTaskState() { resetTaskState(); }

static bool inList(const uint32_t* a, int n, uint32_t h) {
  for (int i = 0; i < n; i++) if (a[i] == h) return true;
  return false;
}

static void pushDone(TaskState& ts, uint32_t h) {
  if (ts.nDone == MAX_DONE) { memmove(ts.done, ts.done + 1, (MAX_DONE - 1) * 4); ts.nDone--; }
  ts.done[ts.nDone++] = h;
}

static String isoTime(time_t t) {
  struct tm g; gmtime_r(&t, &g);
  char b[24]; strftime(b, sizeof(b), "%Y-%m-%dT%H:%M:%SZ", &g);
  return b;
}

static bool queryTasks(const String& filterJson, const String& cursor, int pageSize, JsonDocument& doc, JsonDocument& filter) {
  String body = String(F("{\"filter\":")) + filterJson + F(",\"page_size\":") + pageSize;
  if (cursor.length()) body += String(F(",\"start_cursor\":\"")) + cursor + "\"";
  body += "}";
  return notionCall("POST", "data_sources/" + cfg.dsId + "/query", body, &doc, &filter) == 200;
}

// Lê has_more/next_cursor. Devolve true se esta era a última página.
static bool lastPage(JsonDocument& doc, String& cursor) {
  if (!(doc["has_more"] | false)) return true;
  cursor = doc["next_cursor"] | "";
  return false;
}

bool fetchTasks(int* completedOut) {
  *completedOut = 0;
  std::unique_ptr<TaskState> tsp(new (std::nothrow) TaskState);
  std::unique_ptr<uint32_t[]> openP(new (std::nothrow) uint32_t[MAX_OPEN]);
  if (!tsp || !openP) { Serial.println(F("[tarefas] sem memoria")); return false; }
  TaskState& ts = *tsp;
  uint32_t* openNow = openP.get();
  bool tsFresh = !loadTaskState(ts);
  time_t started = time(nullptr);

  // 1) Todas as tarefas abertas (até MAX_OPEN). As urgentes têm prioridade para ir à tela.
  JsonDocument filter;
  JsonObject r = filter["results"].add<JsonObject>();
  r["id"] = true;
  r["properties"]["Nome"]["title"][0]["plain_text"] = true;
  r["properties"]["Etapa"]["status"]["name"] = true;
  filter["has_more"] = true;
  filter["next_cursor"] = true;

  int n = 0, nOpen = 0, pages = 0;
  bool complete = false;
  String cursor;
  const String openFilter = F("{\"property\":\"Finalizado\",\"checkbox\":{\"equals\":false}}");
  while (nOpen < MAX_OPEN) {
    JsonDocument doc;
    if (!queryTasks(openFilter, cursor, 10, doc, filter)) break;  // páginas pequenas: menos memória por vez
    if (!pages) taskCount = 0;  // primeira página boa: a lista da tela é refeita aqui mesmo
    pages++;
    for (JsonObject res : doc["results"].as<JsonArray>()) {
      uint32_t h = fnv1a(res["id"] | "");
      if (nOpen < MAX_OPEN) openNow[nOpen++] = h;
      String name;
      for (JsonObject t : res["properties"]["Nome"]["title"].as<JsonArray>()) name += t["plain_text"].as<const char*>();
      name.trim();
      if (!name.length()) continue;
      const char* st = res["properties"]["Etapa"]["status"]["name"] | "";
      bool urgent = !strcmp(st, "Urgente");
      int slot = n < MAX_TASKS ? n++ : -1;
      if (slot < 0 && urgent)  // lista cheia: urgente toma o lugar da última não urgente
        for (int i = MAX_TASKS - 1; i >= 0; i--) if (!tasks[i].urgent) { slot = i; break; }
      if (slot < 0) continue;
      Task& t = tasks[slot];
      t.h = h;
      strlcpy(t.name, asciiUpper(name).c_str(), sizeof(t.name));
      t.urgent = urgent;
    }
    if (lastPage(doc, cursor)) { complete = true; break; }
    if (!cursor.length()) break;
    yield();
  }
  if (!pages) return false;

  // urgentes primeiro, mantendo a ordem do Notion (reordena na própria lista)
  int k = 0;
  for (int i = 0; i < n; i++) {
    if (!tasks[i].urgent) continue;
    if (i != k) { Task t = tasks[i]; memmove(&tasks[k + 1], &tasks[k], (i - k) * sizeof(Task)); tasks[k] = t; }
    k++;
  }
  taskCount = n;
  tasksOk = true;

  // 2) Conclusões desde a última busca (a primeira busca só registra o estado)
  if (!tsFresh && ts.since) {
    JsonDocument f2;
    f2["results"][0]["id"] = true;
    f2["has_more"] = true;
    f2["next_cursor"] = true;
    // 2 min de folga: o Notion arredonda a hora de edição para o minuto
    String doneFilter = String(F("{\"and\":[{\"property\":\"Finalizado\",\"checkbox\":{\"equals\":true}},"
                                 "{\"timestamp\":\"last_edited_time\",\"last_edited_time\":{\"on_or_after\":\""))
                        + isoTime(ts.since - 120) + "\"}}]}";
    bool doneOk = false;
    cursor = "";
    for (int page = 0; page < 4; page++) {
      JsonDocument doc;
      if (!queryTasks(doneFilter, cursor, 25, doc, f2)) break;
      for (JsonObject res : doc["results"].as<JsonArray>()) {
        uint32_t h = fnv1a(res["id"] | "");
        if (inList(ts.open, ts.nOpen, h) && !inList(ts.done, ts.nDone, h)) { (*completedOut)++; pushDone(ts, h); }
      }
      if (lastPage(doc, cursor)) { doneOk = true; break; }
      if (!cursor.length()) break;
      yield();
    }
    // se falhou no meio, a próxima busca repete a mesma janela (a lista done evita contar duas vezes)
    if (doneOk) ts.since = started;
  }

  // 3) Guarda as abertas de agora. Se a lista veio incompleta, mantém também as antigas.
  if (!complete)
    for (int i = 0; i < ts.nOpen && nOpen < MAX_OPEN; i++)
      if (!inList(openNow, nOpen, ts.open[i])) openNow[nOpen++] = ts.open[i];
  memcpy(ts.open, openNow, nOpen * 4);
  ts.nOpen = nOpen;
  if (tsFresh || !ts.since) ts.since = started;
  saveTaskState(ts);
  return true;
}

// Código de condição do wttr.in (padrão WWO) -> código WMO do Open-Meteo, que é o que
// weatherMatches entende: 0 limpo, 2 parcial, 3 nublado, 45 névoa, 61 chuva, 71 neve, 95 raios.
static int wwoToWmo(int c) {
  switch (c) {
    case 113: return 0;
    case 116: return 2;
    case 119: case 122: return 3;
    case 143: case 248: case 260: return 45;
    case 200: case 386: case 389: case 392: case 395: return 95;
    case 179: case 182: case 185: case 227: case 230: case 317: case 320: case 323: case 326: case 329:
    case 332: case 335: case 338: case 350: case 362: case 365: case 368: case 371: case 374: case 377: return 71;
    default: return 61;  // 176, 263..314, 353..359: garoa e chuva
  }
}

// Reserva: wttr.in (gratuito, HTTP simples). Os números vêm como texto.
static bool fetchWeatherWttr() {
  WiFiClient client;
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(15000);
  char url[96];
  snprintf_P(url, sizeof(url), PSTR("http://wttr.in/%.3f,%.3f?format=j1"), cfg.lat, cfg.lon);
  if (!http.begin(client, url)) return false;
  http.setUserAgent(F("curl/8"));  // com cara de navegador, o wttr.in devolve HTML
  int code = http.GET();
  if (code != 200) { http.end(); Serial.printf_P(PSTR("[clima] wttr.in -> %d\n"), code); return false; }
  JsonDocument filter;
  filter["current_condition"][0]["temp_C"] = true;
  filter["current_condition"][0]["weatherCode"] = true;
  filter["weather"][0]["maxtempC"] = true;
  filter["weather"][0]["mintempC"] = true;
  filter["weather"][0]["hourly"][0]["chanceofrain"] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err || !doc["current_condition"][0]["temp_C"].is<const char*>()) return false;
  auto num = [](JsonVariant v) { return atoi(v | "0"); };
  auto maxRain = [&](JsonVariant day) { int m = 0; for (JsonVariant h : day["hourly"].as<JsonArray>()) m = max(m, num(h["chanceofrain"])); return m; };
  wx.temp = num(doc["current_condition"][0]["temp_C"]);
  wx.code = wwoToWmo(num(doc["current_condition"][0]["weatherCode"]));
  time_t n = time(nullptr); struct tm t; localtime_r(&n, &t);
  wx.isDay = t.tm_hour >= 6 && t.tm_hour < 18;
  wx.tMax0 = num(doc["weather"][0]["maxtempC"]);
  wx.tMin0 = num(doc["weather"][0]["mintempC"]);
  wx.rain0 = maxRain(doc["weather"][0]);
  wx.tMax1 = num(doc["weather"][1]["maxtempC"]);
  wx.rain1 = maxRain(doc["weather"][1]);
  wx.ok = true;
  wx.at = millis();
  Serial.println(F("[clima] usando wttr.in (Open-Meteo indisponível)"));
  return true;
}

static bool fetchWeatherOpenMeteo();

// Open-Meteo primeiro; se falhar (ele já ficou fora do ar), wttr.in.
bool fetchWeather() {
  if (WiFi.status() != WL_CONNECTED) return false;
  return fetchWeatherOpenMeteo() || fetchWeatherWttr();
}

static bool fetchWeatherOpenMeteo() {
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
  JsonDocument filter;
  filter["current"]["temperature_2m"] = true;
  filter["current"]["weather_code"] = true;
  filter["current"]["is_day"] = true;
  filter["daily"]["temperature_2m_max"] = true;
  filter["daily"]["temperature_2m_min"] = true;
  filter["daily"]["precipitation_probability_max"] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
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
  wx.at = millis();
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
