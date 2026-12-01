// Relógio Pokémon: hora, clima, tarefas do Notion e um time de Pokémon que ganha XP.
#include "app.h"
#include <ESP8266WiFi.h>
#include <time.h>

bool apMode = false;
void uiRefreshData();

static uint32_t lastTasks = 0, lastWx = 0;
static int prevHour = -1;
static bool forceFetch = false;
void requestFetch() { forceFetch = true; }

static void startWifi() {
  WiFi.persistent(false);
  if (cfg.ssid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.hostname("relogio-pokemon");
    WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());
    Serial.printf("[wifi] conectando em %s\n", cfg.ssid.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) { delay(200); yield(); }
    if (WiFi.status() == WL_CONNECTED) return;
  }
  apMode = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Relogio-Pokemon");
}

static void doFetchTasks() {
  uiPauseGif();  // libera memória para a conexão segura
  int done = 0;
  bool ok = fetchTasks(&done);
  uiRefreshData();
  if (ok && done > 0) {
    int ups = awardTeam(10 * done);
    uiRefreshData();
    uiToast(ups ? String("LEVEL UP! +") + (10 * done) + " XP TODOS" : String("TAREFA FEITA! +") + (10 * done) + " XP TODOS");
  }
}

// Atividades novas no Notion (botão, atalho do iPhone ou Apple Watch) viram XP.
static void doFetchActivities() {
  static Activity acts[5];
  uiPauseGif();
  int n = fetchActivities(acts, 5);
  int total = 0, ups = 0, counted = 0;
  String last;
  for (int i = 0; i < n; i++) {
    int xp = activityXp(acts[i].minutes);
    if (!markActivity(acts[i].id, xp)) continue;  // só dá XP se conseguiu marcar, para não contar duas vezes
    ups += awardActivity(acts[i].tipo, acts[i].minutes, &xp);
    total += xp; counted++;
    last = acts[i].tipo;
    yield();
  }
  uiRefreshData();
  if (counted) {
    String what = counted == 1 ? asciiUpper(last) : String(counted) + " ATIVIDADES";
    uiToast(ups ? String("LEVEL UP! ") + what : String("+") + total + " XP " + what);
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("\n\n[relogio] v%s boot, motivo: %s\n", FW_VERSION, ESP.getResetReason().c_str());
  Serial.printf("[relogio] flash real %u, configurada %u, heap %u\n", ESP.getFlashChipRealSize(), ESP.getFlashChipSize(), ESP.getFreeHeap());
  storeInit();
  Serial.println(F("[relogio] arquivos ok"));
  loadConfig();
  installDefaultMons();
  loadMons();
  Serial.printf("[relogio] %d pokemon, time %d\n", monCount, teamCount);
  // Wi-Fi e painel antes da tela: se a tela travar, o painel continua acessível
  startWifi();
  Serial.printf("[relogio] wifi: %s ip %s\n", apMode ? "AP" : "STA", (apMode ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str());
  webInit();
  Serial.println(F("[relogio] painel ok"));
  uiInit();
  if (apMode) uiMessage("CONFIGURAR WI-FI", "CONECTE NA REDE RELOGIO-POKEMON", "E ABRA 192.168.4.1");
  else uiMessage("RELOGIO POKEMON", "v" FW_VERSION, "CONECTADO");
  configTime("<-03>3", "pool.ntp.org", "time.google.com");
  if (!apMode) {
    uint32_t t0 = millis();
    while (time(nullptr) < 1700000000 && millis() - t0 < 8000) { delay(100); webLoop(); }
    Serial.println(F("[relogio] hora ok"));
    fetchWeather();
    lastWx = millis();
    uiDrawAll();
    doFetchTasks();
    doFetchActivities();
    lastTasks = millis();
    Serial.printf("[relogio] pronto, heap %u\n", ESP.getFreeHeap());
  }
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  prevHour = t.tm_hour;
}

void loop() {
  webLoop();
  if (apMode) { delay(2); return; }
  uiLoop();
  uint32_t ms = millis();
  if (forceFetch || ms - lastTasks > 5UL * 60 * 1000) {
    forceFetch = false;
    lastTasks = ms;
    doFetchTasks();
    doFetchActivities();
  }
  if (ms - lastWx > 15UL * 60 * 1000) {
    lastWx = ms;
    if (fetchWeather()) uiRefreshData();
  }
  // XP de clima: na virada da hora, vale para quem estava na tela
  static uint32_t lastHourCheck = 0;
  if (ms - lastHourCheck > 1000) {
    lastHourCheck = ms;
    time_t now = time(nullptr);
    if (now > 1700000000) {
      struct tm t; localtime_r(&now, &t);
      if (prevHour >= 0 && t.tm_hour != prevHour) {
        const char* id = currentMonId(prevHour);
        Mon* m = id ? findMon(id) : nullptr;
        if (m && weatherMatches(m->type, prevHour)) {
          bool up = awardMon(m, 5);
          saveMons();
          uiRefreshData();
          uiToast(up ? asciiUpper(String(m->id)) + " SUBIU DE NIVEL!" : asciiUpper(String(m->id)) + " +5 XP DE CLIMA");
        }
      }
      prevHour = t.tm_hour;
    }
  }
  if (WiFi.status() != WL_CONNECTED) {
    static uint32_t lastRetry = 0;
    if (ms - lastRetry > 30000) { lastRetry = ms; WiFi.reconnect(); }
  }
}
