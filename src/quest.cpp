// Jornada do treinador: foco (batalha), encontros com Pokémon selvagens, Pokébolas e ginásios.
//
// Foco: o Pokémon na tela batalha contra um adversário; a vida dele cai conforme o tempo passa.
//   Terminar dá XP (1 por minuto + bônus) e uma Pokébola, e o adversário vira um encontro.
//   Desistir faz o Pokémon desmaiar: sem XP e a sequência de dias volta a zero.
// Encontros: surgem ao vencer um foco, ao concluir tarefas e de surpresa na virada da hora.
//   A espécie é sorteada, com mais chance para as que combinam com o clima.
// Ginásios: 8, um por tipo, em ordem. Cada um pede nível no time e focos concluídos;
//   a batalha é um foco de GYM_MINUTES minutos e vale a insígnia.
#include "app.h"
#include <time.h>

Trainer trainer;
Focus focus;
Encounter enc;
const char* GYM_TYPES[GYM_COUNT] = {"NOR", "PLA", "AGU", "FOG", "ELE", "PSI", "GEL", "FAN"};

static const char* TRAINER_FILE = "/trainer.bin";
static const char* FOCUS_FILE = "/focus.bin";
static const char* ENC_FILE = "/enc.bin";

static uint32_t nowEpoch() { return (uint32_t)time(nullptr); }
static bool timeOk() { return nowEpoch() > 1700000000; }
static uint32_t rnd(uint32_t n) { return ESP.random() % n; }  // n > 0 em todos os usos
static uint32_t dayOf(uint32_t t) { return (t - 3 * 3600) / 86400; }  // dia no fuso de -03

void saveTrainer() { saveBlob(TRAINER_FILE, 1, &trainer, sizeof(trainer)); }
static void saveFocus() { saveBlob(FOCUS_FILE, 1, &focus, sizeof(focus)); }
static void saveEnc() { saveBlob(ENC_FILE, 1, &enc, sizeof(enc)); }

void questInit() {
  if (!loadBlob(TRAINER_FILE, 1, &trainer, sizeof(trainer))) trainer = Trainer();
  if (!loadBlob(FOCUS_FILE, 1, &focus, sizeof(focus))) focus = Focus();
  if (!loadBlob(ENC_FILE, 1, &enc, sizeof(enc))) enc = Encounter();
  focus.foe[sizeof(focus.foe) - 1] = 0;
  enc.sp[sizeof(enc.sp) - 1] = 0;
  if (focus.active && !findMon(focus.uid)) focus.active = false;
  if (enc.active && !findSpecies(enc.sp)) enc.active = false;
}

uint16_t teamMaxLv() {
  uint16_t mx = 1;
  for (int i = 0; i < teamCount; i++) { Mon* m = findMon(team[i]); if (m && m->lv > mx) mx = m->lv; }
  return mx;
}

static uint16_t teamAvgLv() {
  uint32_t sum = 0; int n = 0;
  for (int i = 0; i < teamCount; i++) { Mon* m = findMon(team[i]); if (m) { sum += m->lv; n++; } }
  return n ? (sum + n / 2) / n : 1;
}

// Sequência que ainda vale hoje (zera se passou um dia inteiro sem foco vencido).
uint16_t streakNow() {
  if (!trainer.streak || !timeOk()) return trainer.streak;
  return trainer.lastFocusDay + 1 >= dayOf(nowEpoch()) ? trainer.streak : 0;
}

// Sorteia uma espécie. Com `type`, só desse tipo (se não houver nenhuma, qualquer uma).
// Espécies que combinam com o clima de agora têm o triplo de chance.
static const char* pickSpecies(const char* type) {
  time_t n = time(nullptr);
  struct tm t; localtime_r(&n, &t);
  uint32_t total = 0;
  uint8_t w[MAX_SPECIES];
  for (int i = 0; i < speciesCount; i++) {
    w[i] = (type && strcmp(species[i].type, type)) ? 0 : (weatherMatches(species[i].type, t.tm_hour) ? 3 : 1);
    total += w[i];
  }
  if (!total) return type ? pickSpecies(nullptr) : nullptr;
  // r < total: o laço sempre para dentro da lista
  uint32_t r = rnd(total);
  int i = 0;
  while (r >= w[i]) r -= w[i++];
  return species[i].id;
}

static uint16_t wildLevel() {
  int lv = (int)teamAvgLv() + (int)rnd(5) - 2;
  return lv < 1 ? 1 : lv;
}

// ---------- encontros ----------
static bool encounterStart(const char* sp, uint16_t lv, uint8_t src, uint16_t minutes) {
  if (!timeOk()) return false;  // quem chama já tem a espécie (sorteada ou do foco)
  enc = Encounter();
  enc.active = true;
  strlcpy(enc.sp, sp, sizeof(enc.sp));
  enc.lv = lv;
  enc.src = src;
  enc.until = nowEpoch() + minutes * 60UL;
  Species* s = findSpecies(sp);
  if (s && !(s->dex & DEX_SEEN)) { s->dex |= DEX_SEEN; saveSpecies(); }
  saveEnc();
  Serial.printf_P(PSTR("[encontro] %s lv %u (origem %u)\n"), sp, lv, src);
  uiDrawAll();
  return true;
}

static void encounterMaybe(uint8_t src, int pct) {
  if (enc.active || focus.active || !speciesCount || !timeOk()) return;
  if ((int)rnd(100) < pct) encounterStart(pickSpecies(nullptr), wildLevel(), src, 30);
}

int catchChance() {
  if (!enc.active) return 0;
  int c = 40 + 5 * ((int)teamMaxLv() - (int)enc.lv) + (enc.src == ENC_FOCUS ? 20 : 0);
  return constrain(c, 10, 95);
}

int encounterCatch(String& err, uint16_t* uidOut) {
  if (!enc.active) { err = F("Nenhum Pokémon selvagem agora"); return -2; }
  if (!trainer.balls) { err = F("Sem Pokébolas. Conclua tarefas ou focos para ganhar mais"); return -2; }
  if (monCount >= MAX_MONS) { err = F("O PC está cheio. Solte alguém antes"); return -2; }
  String nm = asciiUpper(String(enc.sp));
  trainer.balls--;
  int r;
  if ((int)rnd(100) < catchChance()) {
    Mon* m = addMon(enc.sp);
    if (!m) { trainer.balls++; err = F("O PC está cheio. Solte alguém antes"); return -2; }
    m->lv = enc.lv;
    saveMons();
    trainer.caught++;
    if (uidOut) *uidOut = m->uid;
    enc.active = false;
    r = 1;
  } else if (rnd(100) < 50) {
    enc.active = false;
    r = -1;
  } else {
    r = 0;
  }
  saveTrainer();
  saveEnc();
  uiDrawAll();
  uiToast(r == 1 ? nm + " CAPTURADO!" : r == 0 ? nm + " ESCAPOU DA BOLA!" : nm + " FUGIU...");
  return r;
}

void encounterRun() {
  if (!enc.active) return;
  enc.active = false;
  saveEnc();
  uiDrawAll();
}

void onStepsGoal() {
  trainer.balls++;
  saveTrainer();
  encounterMaybe(ENC_STEPS, 50);
}

void onTasksDone(int n) {
  if (n <= 0) return;
  trainer.tasksDone += n;
  trainer.balls += n;
  saveTrainer();
  encounterMaybe(ENC_TASK, min(100, 30 * n));
}

// ---------- ginásios ----------
uint16_t gymMinLv(int g) { return 5 + 3 * g; }
uint16_t gymMinFocus(int g) { return 2 * (g + 1); }
bool gymWon(int g) { return g >= 0 && g < GYM_COUNT && (trainer.badges & (1 << g)); }

bool gymOpen(int g, String* why) {
  String w;
  if (g < 0 || g >= GYM_COUNT) w = F("Ginásio inválido");
  else if (gymWon(g)) w = F("Insígnia já conquistada");
  else if (g > 0 && !gymWon(g - 1)) w = F("Vença o ginásio anterior primeiro");
  else if (teamMaxLv() < gymMinLv(g)) w = String("Precisa de um Pokémon nível ") + gymMinLv(g) + " no time";
  else if (trainer.focusDone < gymMinFocus(g)) w = String("Precisa de ") + gymMinFocus(g) + " focos concluídos";
  if (why) *why = w;
  return !w.length();
}

// ---------- foco ----------
static uint32_t focusEnd() { return focus.start + focus.minutes * 60UL; }

uint32_t focusRemaining() {
  if (!focus.active) return 0;
  uint32_t n = nowEpoch();
  return n >= focusEnd() ? 0 : focusEnd() - n;
}

int focusRewardXp() { return focus.minutes + (focus.gym >= 0 ? 30 : 10); }

bool focusStart(int minutes, int gym, String& err) {
  if (focus.active) { err = F("Já existe um foco em andamento"); return false; }
  if (!timeOk()) { err = F("Hora ainda não sincronizada"); return false; }
  if (gym >= 0) {
    if (!gymOpen(gym, &err)) return false;
    minutes = GYM_MINUTES;
  } else if (minutes < 5 || minutes > 120) {
    err = F("A duração precisa ficar entre 5 e 120 minutos");
    return false;
  }
  time_t n = time(nullptr);
  struct tm t; localtime_r(&n, &t);
  Mon* m = currentMon(t.tm_hour);
  if (!m) { err = F("Monte um time primeiro"); return false; }
  focus = Focus();
  focus.active = true;
  focus.start = (uint32_t)n;
  focus.minutes = minutes;
  focus.uid = m->uid;
  focus.gym = gym;
  const char* foe = pickSpecies(gym >= 0 ? GYM_TYPES[gym] : nullptr);
  strlcpy(focus.foe, foe ? foe : m->sp, sizeof(focus.foe));
  focus.foeLv = gym >= 0 ? gymMinLv(gym) + 2 : wildLevel();
  saveFocus();
  Serial.printf_P(PSTR("[foco] %u min, %s contra %s (ginasio %d)\n"), minutes, m->sp, focus.foe, gym);
  uiDrawAll();
  return true;
}

static void focusWin();

void focusStop() {
  if (!focus.active) return;
  if (!focusRemaining()) { focusWin(); return; }  // o tempo já tinha acabado: é vitória, não desistência
  Mon* m = findMon(focus.uid);
  focus.active = false;
  trainer.focusFail++;
  trainer.streak = 0;
  saveFocus();
  saveTrainer();
  uiDrawAll();
  uiToast((m ? monName(m) : String("SEU POKEMON")) + " DESMAIOU...");
}

static void focusWin() {
  Mon* m = findMon(focus.uid);
  int xp = focusRewardXp();
  bool up = m ? awardMon(m, xp) : false;
  saveMons();
  bool isGym = focus.gym >= 0;
  int g = focus.gym;
  trainer.focusDone++;
  trainer.focusMin += focus.minutes;
  trainer.balls += isGym ? 3 : 1;
  uint32_t d = dayOf(nowEpoch());
  if (trainer.lastFocusDay != d || !trainer.streak) {
    trainer.streak = (trainer.streak && trainer.lastFocusDay + 1 == d) ? trainer.streak + 1 : 1;
    trainer.lastFocusDay = d;
  }
  if (trainer.streak > trainer.bestStreak) trainer.bestStreak = trainer.streak;
  if (isGym) trainer.badges |= 1 << g;
  focus.active = false;
  saveFocus();
  saveTrainer();
  // o adversário vencido fica esperando captura (em ginásio, não: é do líder)
  if (isGym || enc.active || !encounterStart(focus.foe, focus.foeLv, ENC_FOCUS, 60)) uiDrawAll();
  String msg = isGym ? String("INSIGNIA ") + typeLabel(GYM_TYPES[g]) + "!" : String("VITORIA! +") + xp + " XP";
  if (up && !isGym) msg = String("VITORIA! ") + monName(m) + " SUBIU!";
  uiToast(msg);
}

// Recomeçar a jornada: apaga PC, time, Pokébolas, insígnias, Pokédex, foco e encontro.
// Mantém Wi-Fi, Notion e os GIFs (espécies). Sorteia um Pokémon inicial novo.
Mon* resetJourney(const char* sp) {
  if (!speciesCount) return nullptr;
  if (sp && !findSpecies(sp)) return nullptr;
  while (monCount) releaseMon(mons[0].uid);
  for (int i = 0; i < speciesCount; i++) species[i].dex = 0;
  trainer = Trainer();
  focus = Focus();
  enc = Encounter();
  Mon* m = addMon(sp ? sp : species[ESP.random() % speciesCount].id);  // espécie existe: sempre dá certo
  team[0] = m->uid;
  teamCount = 1;
  saveSpecies(); saveMons(); saveTeam();
  saveTrainer(); saveFocus(); saveEnc();
  Serial.printf_P(PSTR("[jornada] recomecou com %s\n"), m->sp);
  uiDrawAll();
  uiToast(String("SEU INICIAL: ") + monName(m) + "!");
  return m;
}

void questTick() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  if (!timeOk()) return;
  uint32_t n = nowEpoch();
  if (focus.active && n >= focusEnd()) focusWin();
  if (enc.active && n >= enc.until) { enc.active = false; saveEnc(); uiDrawAll(); }
  // encontro surpresa na virada da hora, das 8h às 21h (cerca de 2 por dia)
  static int lastHour = -1;
  time_t tt = n;
  struct tm t; localtime_r(&tt, &t);
  if (lastHour >= 0 && t.tm_hour != lastHour && t.tm_hour >= 8 && t.tm_hour <= 21) encounterMaybe(ENC_RANDOM, 15);
  lastHour = t.tm_hour;
}
