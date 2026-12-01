// Relógio Pokémon: hora, clima, tarefas do Notion e um time de Pokémon que ganha XP.
#include "app.h"
#include <ESP8266WiFi.h>
#include <time.h>
#include <memory>

bool apMode = false;

static uint32_t lastTasks = 0, lastWx = 0;
static bool forceFetch = false;
void requestFetch() { forceFetch = true; }

static void startWifi() {
  WiFi.persistent(false);
  if (cfg.ssid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.hostname("relogio-pokemon");
    WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());
    Serial.printf_P(PSTR("[wifi] conectando em %s\n"), cfg.ssid.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) { delay(200); yield(); }
    if (WiFi.status() == WL_CONNECTED) return;
  }
  apMode = true;
  WiFi.mode(WIFI_AP);
  // Com senha do painel definida, a rede de configuração também fica protegida por ela
  if (cfg.adminPass.length() >= 8) WiFi.softAP("Relogio-Pokemon", cfg.adminPass.c_str());
  else WiFi.softAP("Relogio-Pokemon");
}

static void doFetchTasks() {
  uiPauseGif();  // libera memória para a conexão segura
  int done = 0;
  bool ok = fetchTasks(&done);
  uiRefreshData();
  if (ok && done > 0) {
    int ups = awardTeam(10 * done);
    onTasksDone(done);  // +1 Pokébola por tarefa e chance de encontro
    uiRefreshData();
    uiToast(ups ? String("LEVEL UP! +") + (10 * done) + " XP TODOS" : String("TAREFA FEITA! +") + (10 * done) + " XP +" + done + " PB");
  }
}

// Atividades novas no Notion (botão, atalho do iPhone ou Apple Watch) viram XP.
static void doFetchActivities() {
  uiPauseGif();
  int total = 0, ups = 0, counted = 0;
  String last;
  {
    // só existe durante a busca; é liberado antes de reabrir o GIF (que precisa de um bloco contínuo)
    std::unique_ptr<Activity[]> actsP(new (std::nothrow) Activity[5]);
    if (!actsP) { uiRefreshData(); return; }
    Activity* acts = actsP.get();
    int n = fetchActivities(acts, 5);
    for (int i = 0; i < n; i++) {
      int xp = activityXp(acts[i].minutes);
      if (!markActivity(acts[i].id, xp)) continue;  // só dá XP se conseguiu marcar, para não contar duas vezes
      ups += awardActivity(acts[i].tipo, acts[i].minutes, &xp);
      total += xp; counted++;
      last = acts[i].tipo;
      yield();
    }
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
  Serial.printf_P(PSTR("\n\n[relogio] v%s boot, motivo: %s\n"), FW_VERSION, ESP.getResetReason().c_str());
  Serial.printf_P(PSTR("[relogio] flash real %u, configurada %u, heap %u\n"), ESP.getFlashChipRealSize(), ESP.getFlashChipSize(), ESP.getFreeHeap());
  storeInit();
  Serial.println(F("[relogio] arquivos ok"));
  loadConfig();
  loadMons();
  questInit();
  Serial.printf_P(PSTR("[relogio] %d pokemon, time %d, pokebolas %u\n"), monCount, teamCount, trainer.balls);
  // Wi-Fi e painel antes da tela: se a tela travar, o painel continua acessível
  startWifi();
  Serial.printf_P(PSTR("[relogio] wifi: %s ip %s\n"), apMode ? "AP" : "STA", (apMode ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str());
  webInit();
  Serial.println(F("[relogio] painel ok"));
  uiInit();
  if (starterNew) uiStarter(&mons[0]);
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
    Serial.printf_P(PSTR("[relogio] pronto, heap %u\n"), ESP.getFreeHeap());
  }
}

void loop() {
  webLoop();
  if (apMode) { delay(2); return; }
  uiLoop();
  questTick();
  uint32_t ms = millis();
  // a cada 5 min; enquanto a primeira busca não deu certo, a cada 1 min
  // buscas esperam a troca suave de página terminar (senão a tela ficaria escura durante a busca)
  if (!uiBusy() && (forceFetch || ms - lastTasks > (tasksOk ? 5UL * 60 : 60UL) * 1000)) {
    forceFetch = false;
    lastTasks = ms;
    doFetchTasks();
    doFetchActivities();
  }
  // a cada 15 min; sem clima, a cada 1 min. O GIF fecha durante a busca para sobrar memória.
  if (!uiBusy() && ms - lastWx > (wx.ok ? 15UL * 60 : 60UL) * 1000) {
    lastWx = ms;
    uiPauseGif();
    fetchWeather();
    uiRefreshData();
  }
  // XP de clima: conta os minutos em que o clima combina com quem está na tela
  Mon* wxMon; bool wxUp;
  if (int xp = weatherTick(&wxMon, &wxUp)) {
    uiRefreshData();
    String nm = monName(wxMon);
    uiToast(wxUp ? nm + " SUBIU DE NIVEL!" : nm + " +" + xp + " XP DE CLIMA");
  }
  if (WiFi.status() != WL_CONNECTED) {
    static uint32_t lastRetry = 0;
    if (ms - lastRetry > 30000) { lastRetry = ms; WiFi.reconnect(); }
  }
}
