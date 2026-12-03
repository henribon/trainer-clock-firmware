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

// Aviso para mostrar no fim da rodada de rede (o último vence), com o GIF já de volta.
static char pendingToast[48] = "";
static void setToast(const String& s) { strlcpy(pendingToast, s.c_str(), sizeof(pendingToast)); }

static void doFetchTasks() {
  diagStage(1);
  int done = 0;
  bool ok = fetchTasks(&done);
  if (ok && done > 0) {
    int ups = awardTeam(10 * done);
    onTasksDone(done);  // +1 Pokébola por tarefa e chance de encontro
    setToast(ups ? String("LEVEL UP! +") + (10 * done) + " XP TODOS" : String("TAREFA FEITA! +") + (10 * done) + " XP +" + done + " PB");
  }
  diagIdle();
}

// Atividades novas no Notion (botão, atalho do iPhone ou Apple Watch) viram XP.
static void doFetchActivities() {
  diagStage(2);
  int total = 0, ups = 0, counted = 0, exBall = -1;
  String last;
  {
    // só existe durante a busca
    std::unique_ptr<Activity[]> actsP(new (std::nothrow) Activity[5]);
    if (!actsP) { diagIdle(); return; }
    Activity* acts = actsP.get();
    int n = fetchActivities(acts, 5);
    for (int i = 0; i < n; i++) {
      if (!strcmp(acts[i].tipo, "Passos")) {
        // calcula numa cópia e só aplica se o Notion confirmou a marcação (senão contaria de novo)
        StepsState tmp = stepsSt;
        bool goal = false;
        int sxp = stepsXp(acts[i], tmp, &goal);
        if (!markActivity(acts[i].id, sxp)) continue;
        stepsSt = tmp;
        stepsSave();
        int sups = awardSteps(sxp, goal);
        int exBall = goal ? onStepsGoal() : -1;
        if (exBall >= 0) setToast(exerciseMsg(exBall));
        else if (goal) setToast(String("META 10 MIL PASSOS! +1 PB"));
        else if (sxp) setToast(sups ? String("LEVEL UP! PASSOS ") + acts[i].steps : String("+") + sxp + " XP PASSOS " + acts[i].steps);
        yield();
        continue;
      }
      int xp = activityXp(acts[i].minutes);
      if (!markActivity(acts[i].id, xp)) continue;  // só dá XP se conseguiu marcar, para não contar duas vezes
      ups += awardActivity(acts[i].tipo, acts[i].minutes, &xp);
      total += xp; counted++;
      last = acts[i].tipo;
      if (isExercise(acts[i].tipo)) { int b = onExerciseDay(); if (b >= 0) exBall = b; }
      yield();
    }
  }
  if (exBall >= 0) setToast(exerciseMsg(exBall));  // a bola da sequência vale mais que o aviso de XP
  else if (counted) {
    String what = counted == 1 ? asciiUpper(last) : String(counted) + " ATIVIDADES";
    setToast(ups ? String("LEVEL UP! ") + what : String("+") + total + " XP " + what);
  }
  diagIdle();
}

// Uma rodada de rede só: o GIF (24 KB) fica fechado do começo ao fim, em vez de abrir e fechar
// entre uma busca e outra, o que fragmentava a memória. Os avisos aparecem no fim.
static void netCycle(bool tasks, bool weather) {
  pendingToast[0] = 0;
  uiHoldGif(true);
  if (tasks) { doFetchTasks(); doFetchActivities(); }
  if (weather) { diagStage(3); fetchWeather(); diagIdle(); }
  purgeTimeWait();
  uiRefreshData();     // desenha os dados novos com o GIF ainda fechado
  uiHoldGif(false);    // e só então reabre o GIF, no maior bloco livre
  if (pendingToast[0]) uiToast(pendingToast);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf_P(PSTR("\n\n[relogio] v%s boot, motivo: %s\n"), FW_VERSION, ESP.getResetReason().c_str());
  Serial.printf_P(PSTR("[relogio] flash real %u, configurada %u, heap %u\n"), ESP.getFlashChipRealSize(), ESP.getFlashChipSize(), ESP.getFreeHeap());
  storeInit();
  diagBoot();  // guarda o motivo do reinício anterior
  Serial.println(F("[relogio] arquivos ok"));
  loadConfig();
  loadMons();
  questInit();
  stepsInit();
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
    netCycle(true, false);
    lastTasks = millis();
    Serial.printf_P(PSTR("[relogio] pronto, heap %u\n"), ESP.getFreeHeap());
  }
}

void loop() {
  static uint32_t lastDiag = 0;
  if (millis() - lastDiag > 1000) { lastDiag = millis(); diagStage(0); }  // atualiza a migalha (heap mínimo)
  webLoop();
  if (apMode) { delay(2); return; }
  uiLoop();
  questTick();
  uint32_t ms = millis();
  // Tarefas a cada 5 min (enquanto a primeira busca não deu certo, a cada 1 min) e clima a cada
  // 15 min (sem clima, a cada 1 min). Buscas esperam a troca suave de página terminar (senão a
  // tela ficaria escura durante a busca) e vão juntas numa rodada só, com o GIF fechado uma vez.
  if (!uiBusy()) {
    bool dueTasks = forceFetch || ms - lastTasks > (tasksOk ? 5UL * 60 : 60UL) * 1000;
    bool dueWx = ms - lastWx > (wx.ok ? 15UL * 60 : 60UL) * 1000;
    if (dueTasks || dueWx) {
      if (dueTasks) { forceFetch = false; lastTasks = ms; }
      if (dueWx) lastWx = ms;
      netCycle(dueTasks, dueWx);
    }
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
