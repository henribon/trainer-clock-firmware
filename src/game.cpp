// Regras de XP e nível.
#include "app.h"

// Sem nível máximo: o limite prático é o tamanho do campo (65535).
uint32_t needXp(uint16_t lv) { return 20UL * lv; }

bool awardMon(Mon* m, uint32_t xp) {
  if (!m) return false;
  bool up = false;
  m->total += xp;
  uint32_t total = m->xp + xp;
  while (m->lv < 0xFFFF && total >= needXp(m->lv)) { total -= needXp(m->lv); m->lv++; up = true; }
  m->xp = total;
  return up;
}

int awardTeam(int xp) {
  int ups = 0;
  for (int i = 0; i < teamCount; i++) if (awardMon(findMon(team[i]), xp)) ups++;
  saveMons();
  return ups;
}

Mon* currentMon(int hour) {
  if (teamCount == 0) return nullptr;
  return findMon(team[hour % teamCount]);
}

static bool isRain(int c) { return (c >= 51 && c <= 67) || (c >= 80 && c <= 82); }

// O clima combina com o tipo do Pokémon?
bool weatherMatches(const char* t, int hour) {
  if (!wx.ok) return false;
  int c = wx.code;
  if (!strcmp(t, "FOG")) return wx.temp >= 28;
  if (!strcmp(t, "ELE")) return c >= 95;
  if (!strcmp(t, "FAN")) return hour >= 18 || hour < 6;
  if (!strcmp(t, "PSI")) return c == 0 || c == 1;
  if (!strcmp(t, "NOR")) return c == 2 || c == 3 || c == 45 || c == 48;
  if (!strcmp(t, "AGU")) return isRain(c);
  if (!strcmp(t, "PLA")) return isRain(c) || (wx.isDay && c <= 1);
  if (!strcmp(t, "GEL")) return wx.temp <= 15;
  return false;
}

// ---------- XP de clima ----------
// A cada minuto, confere se o clima combina com o tipo do Pokémon que está na tela.
// Com WX_MATCH_MIN minutos dentro da mesma hora, ele ganha +5 XP na hora (uma vez).
// Se o Pokémon da tela mudar (troca de hora ou de time), a contagem recomeça para o novo.
// O estado fica salvo, então reiniciar o relógio no meio da hora não perde a contagem.
static HourTrack ht;
static bool htLoaded = false;

int weatherTick(Mon** monOut, bool* upOut) {
  *monOut = nullptr; *upOut = false;
  time_t now = time(nullptr);
  if (now < 1700000000) return 0;
  static uint32_t lastMinute = 0;
  uint32_t minute = now / 60;
  if (minute == lastMinute) return 0;
  lastMinute = minute;
  if (!htLoaded) { loadHourTrack(ht); htLoaded = true; }

  struct tm t; localtime_r(&now, &t);
  uint32_t key = now / 3600;
  Mon* m = currentMon(t.tm_hour);
  uint16_t uid = m ? m->uid : 0;
  bool changed = false;
  if (ht.hourKey != key || ht.mon != uid) {
    ht = HourTrack();
    ht.hourKey = key;
    ht.mon = uid;
    changed = true;
  }
  // clima velho (mais de 45 min sem atualizar) não conta
  bool fresh = wx.ok && millis() - wx.at < 45UL * 60 * 1000;
  int xp = 0;
  if (m && fresh && !ht.paid && weatherMatches(monType(m), t.tm_hour)) {
    ht.match++;
    if (ht.match >= WX_MATCH_MIN) {
      ht.paid = true;
      xp = 5;
      *upOut = awardMon(m, xp);
      saveMons();
      *monOut = m;
    }
    changed = changed || ht.paid || ht.match % 5 == 0;  // grava a cada 5 minutos para poupar a flash
  }
  if (changed) saveHourTrack(ht);
  return xp;
}

const char* typeLabel(const char* t) {
  if (!strcmp(t, "FOG")) return "FOGO";
  if (!strcmp(t, "ELE")) return "ELETRICO";
  if (!strcmp(t, "FAN")) return "FANTASMA";
  if (!strcmp(t, "PSI")) return "PSIQUICO";
  if (!strcmp(t, "AGU")) return "AGUA";
  if (!strcmp(t, "PLA")) return "PLANTA";
  if (!strcmp(t, "GEL")) return "GELO";
  return "NORMAL";
}

// ---------- passos do dia ----------
StepsState stepsSt;
static const char* STEPS_FILE = "/steps.bin";

void stepsInit() { if (!loadBlob(STEPS_FILE, 1, &stepsSt, sizeof(stepsSt))) memset(&stepsSt, 0, sizeof(stepsSt)); stepsSt.day[sizeof(stepsSt.day) - 1] = 0; }
void stepsSave() { saveBlob(STEPS_FILE, 1, &stepsSt, sizeof(stepsSt)); }

static void todayIso(char* out, size_t n) {
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  strftime(out, n, "%Y-%m-%d", &t);
}

// Quanto XP a linha de passos vale agora. O Notion guarda o total do dia, então paga só o que passou
// desde a última vez (500 passos = 1 XP, até 20.000). Não grava nada: quem chama grava depois de o
// Notion confirmar a marcação. Linha de dia antigo que chega atrasada vale 0 (só é marcada).
int stepsXp(const Activity& a, StepsState& s, bool* goalOut) {
  *goalOut = false;
  char today[11];
  todayIso(today, sizeof(today));
  const char* d = a.date[0] ? a.date : today;       // sem data: hoje
  int cmp = strcmp(d, s.day);                       // datas ISO: comparar como texto basta
  if (cmp < 0) return 0;
  if (cmp > 0) { strlcpy(s.day, d, sizeof(s.day)); s.paid = 0; s.last = 0; s.goal = false; }
  uint32_t n = a.steps < STEPS_CAP ? a.steps : STEPS_CAP;
  int xp = (int)(n / STEPS_PER_XP) - (int)(s.paid / STEPS_PER_XP);
  if (xp < 0) xp = 0;
  if (n > s.paid) s.paid = n;
  if (a.steps > s.last) s.last = a.steps;
  if (a.steps >= STEPS_GOAL && !s.goal) { s.goal = true; *goalOut = true; }
  return xp;
}

int awardSteps(int xp, bool goal) {
  int ups = 0;
  for (int i = 0; i < teamCount; i++) {
    Mon* m = findMon(team[i]);
    if (!m) continue;
    const char* ty = monType(m);
    bool bonus = goal && (!strcmp(ty, "PLA") || !strcmp(ty, "FAN"));
    if (awardMon(m, xp + (bonus ? 10 : 0))) ups++;
  }
  saveMons();
  return ups;
}

uint32_t stepsToday() {
  if (time(nullptr) < 1700000000) return 0;
  char today[11];
  todayIso(today, sizeof(today));
  return strcmp(stepsSt.day, today) == 0 ? stepsSt.last : 0;
}

// ---------- atividades (treinos e esportes) ----------
static const char* ACT_TYPES[][2] = {
  {"Academia", "NOR FOG"}, {"Corrida", "FOG ELE"}, {"Esporte", "ELE PSI"}, {"Natação", "AGU GEL"},
  {"Caminhada", "PLA FAN"}, {"Exercício do dia", ""}, {"Outro", ""},
};

bool validActivity(const char* tipo) {
  for (auto& a : ACT_TYPES) if (!strcmp(a[0], tipo)) return true;
  return false;
}

bool isExercise(const char* tipo) { return validActivity(tipo) && strcmp(tipo, "Outro"); }

// +1 XP a cada 2 minutos, entre 5 e 60. Sem duração: 30.
int activityXp(int minutes) {
  if (minutes <= 0) return 30;
  int x = minutes / 2;
  return x < 5 ? 5 : (x > 60 ? 60 : x);
}

static bool hasBonus(const char* tipo, const char* monType) {
  for (auto& a : ACT_TYPES) if (!strcmp(a[0], tipo)) return strstr(a[1], monType) != nullptr;
  return false;
}

// Todo o time ganha o XP; quem é do tipo ligado à atividade ganha +10.
int awardActivity(const char* tipo, int minutes, int* xpOut) {
  int xp = activityXp(minutes);
  *xpOut = xp;
  int ups = 0;
  for (int i = 0; i < teamCount; i++) {
    Mon* m = findMon(team[i]);
    if (!m) continue;
    if (awardMon(m, xp + (hasBonus(tipo, monType(m)) ? 10 : 0))) ups++;
  }
  saveMons();
  return ups;
}
