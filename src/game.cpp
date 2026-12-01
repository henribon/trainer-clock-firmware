// Regras de XP e nível.
#include "app.h"

int needXp(int lv) { return 20 * lv; }

bool awardMon(Mon* m, int xp) {
  if (!m) return false;
  bool up = false;
  uint32_t total = m->xp + xp;
  while (total >= (uint32_t)needXp(m->lv) && m->lv < 100) { total -= needXp(m->lv); m->lv++; up = true; }
  m->xp = total;
  return up;
}

int awardTeam(int xp) {
  int ups = 0;
  for (int i = 0; i < teamCount; i++) if (awardMon(findMon(team[i]), xp)) ups++;
  saveMons();
  return ups;
}

const char* currentMonId(int hour) {
  if (teamCount == 0) return nullptr;
  return team[hour % teamCount];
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

// ---------- atividades (treinos e esportes) ----------
static const char* ACT_TYPES[][2] = {
  {"Academia", "NOR FOG"}, {"Corrida", "FOG ELE"}, {"Esporte", "ELE PSI"}, {"Natação", "AGU GEL"},
  {"Caminhada", "PLA FAN"}, {"Exercício do dia", ""}, {"Outro", ""},
};

bool validActivity(const char* tipo) {
  for (auto& a : ACT_TYPES) if (!strcmp(a[0], tipo)) return true;
  return false;
}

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
    if (awardMon(m, xp + (hasBonus(tipo, m->type) ? 10 : 0))) ups++;
  }
  saveMons();
  return ups;
}
