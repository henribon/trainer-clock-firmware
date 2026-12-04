// Jornada do treinador: foco (batalha), encontros com Pokémon selvagens, Pokébolas e ginásios.
//
// Foco: o Pokémon na tela batalha contra um adversário; a vida dele cai conforme o tempo passa.
//   Terminar dá XP (1 por minuto + bônus) e Pokébolas, e o adversário vira um encontro.
// Pokébolas: comum, Great (+15%), Ultra (+30%) e Master (sempre captura). Chegam com o tempo
//   (uma a cada BALL_HOURS horas), tarefas, focos, meta de passos e ginásios. A Master Ball é rara:
//   só vem de EX_MASTER_DAYS dias seguidos de exercício.
//   Desistir faz o Pokémon desmaiar: sem XP, mas a sequência de dias continua.
// Encontros: surgem ao vencer um foco, ao concluir tarefas, na meta de passos e de surpresa na
//   virada da hora. O relógio sorteia a raridade (comum, evoluído, lendário), o brilho (shiny) e
//   guarda o clima do momento; o painel sorteia a espécie na PokeAPI com esses dados.
// Ginásios: 8, um por tipo, em ordem. Cada um pede nível no time e focos concluídos;
//   a batalha é um foco de GYM_MINUTES minutos e vale a insígnia.
#include "app.h"
#include <time.h>
#include <LittleFS.h>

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

// Formato 1 do treinador (até a v1.8.0): só Pokébolas comuns. Convertido ao carregar.
struct TrainerV1 {
  uint32_t balls;
  uint32_t focusDone, focusMin, focusFail;
  uint32_t tasksDone, caught;
  uint16_t streak, bestStreak;
  uint32_t lastFocusDay;
  uint8_t badges;
};

void saveTrainer() { saveBlob(TRAINER_FILE, 2, &trainer, sizeof(trainer)); }
static void saveFocus() { saveBlob(FOCUS_FILE, 2, &focus, sizeof(focus)); }
static void saveEnc() { saveBlob(ENC_FILE, 2, &enc, sizeof(enc)); }

static void loadTrainer() {
  if (loadBlob(TRAINER_FILE, 2, &trainer, sizeof(trainer))) return;
  trainer = Trainer();
  TrainerV1 o;
  if (!loadBlob(TRAINER_FILE, 1, &o, sizeof(o))) return;
  trainer.balls = o.balls;
  trainer.focusDone = o.focusDone; trainer.focusMin = o.focusMin; trainer.focusFail = o.focusFail;
  trainer.tasksDone = o.tasksDone; trainer.caught = o.caught;
  trainer.streak = o.streak; trainer.bestStreak = o.bestStreak;
  trainer.lastFocusDay = o.lastFocusDay;
  trainer.badges = o.badges;
  saveTrainer();
}

void questInit() {
  loadTrainer();
  if (!loadBlob(FOCUS_FILE, 2, &focus, sizeof(focus))) focus = Focus();
  if (!loadBlob(ENC_FILE, 2, &enc, sizeof(enc))) enc = Encounter();
  focus.foe[sizeof(focus.foe) - 1] = 0;
  focus.type[sizeof(focus.type) - 1] = 0;
  enc.sp[sizeof(enc.sp) - 1] = 0;
  enc.type[sizeof(enc.type) - 1] = 0;
  if (focus.active && !findMon(focus.uid)) focus.active = false;
  if (enc.active && enc.sp[0] && !LittleFS.exists(monPath(enc.sp))) enc.active = false;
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

static uint16_t wildLevel() {
  int lv = (int)teamAvgLv() + (int)rnd(5) - 2;
  return lv < 1 ? 1 : lv;
}

// ---------- encontros ----------
// GIF de um selvagem que não virou espécie: apaga quando ele vai embora.
static void encounterEnd() {
  bool wild = enc.sp[0] && !findSpecies(enc.sp);
  enc.active = false;
  if (wild) { uiPauseGif(); LittleFS.remove(monPath(enc.sp)); }
}

// GIF do adversário do foco que não é espécie salva nem virou encontro: apaga.
static void dropFoeGif() {
  if (!focus.foe[0] || findSpecies(focus.foe) || (enc.active && !strcmp(enc.sp, focus.foe))) return;
  uiPauseGif();
  LittleFS.remove(monPath(focus.foe));
}

// Sorteio de um selvagem (o painel escolhe a espécie na PokeAPI com estes dados):
//   Lendário: 1%, +2 com tempestade, +1 à noite (20h às 5h); o dobro na meta de passos.
//   Evoluído: 20%. Brilhante (shiny): 1 em 100, 1 em 50 na meta de passos.
//   wx: tipos que combinam com o clima e a hora agora. Devolve o bônus de nível da raridade.
static int rollWild(bool steps, uint8_t& tier, bool& shiny, uint8_t& wxm, uint32_t& seed) {
  time_t n = time(nullptr);
  struct tm t; localtime_r(&n, &t);
  int legend = 1 + (wx.ok && wx.code >= 95 ? 2 : 0) + (t.tm_hour >= 20 || t.tm_hour < 5 ? 1 : 0);
  if (steps) legend *= 2;
  int r = rnd(100);
  tier = r < legend ? TIER_LEGEND : r < legend + 20 ? TIER_EVOLVED : TIER_COMMON;
  shiny = rnd(steps ? 50 : 100) == 0;
  wxm = 0;
  for (int i = 0; i < GYM_COUNT; i++) if (weatherMatches(GYM_TYPES[i], t.tm_hour)) wxm |= 1 << i;
  seed = ESP.random();
  return tier == TIER_LEGEND ? 10 : tier == TIER_EVOLVED ? 3 : 0;
}

// Selvagem novo. minutes = 0: fica até capturar ou deixar ir.
// Quem chama já conferiu a hora.
static void encounterRoll(uint8_t src, uint16_t minutes) {
  bool steps = src == ENC_STEPS;
  bool q = enc.queued && !steps;  // a vez dos passos continua guardada
  enc = Encounter();
  enc.queued = q;
  enc.active = true;
  enc.src = src;
  enc.lv = wildLevel();  // sorteado antes da raridade: a ordem dos sorteios fica fixa
  enc.lv += rollWild(steps, enc.tier, enc.shiny, enc.wx, enc.seed);
  enc.until = minutes ? nowEpoch() + minutes * 60UL : 0;
  saveEnc();
  Serial.printf_P(PSTR("[encontro] raridade %u shiny %u lv %u (origem %u)\n"), enc.tier, enc.shiny, enc.lv, src);
  uiDrawAll();
}

// O adversário vencido no foco fica esperando captura por 60 min. Se o painel ainda não o
// revelou, o encontro leva a mesma semente: ao abrir o painel, sai o mesmo Pokémon.
static bool encounterFromFocus() {
  if (!timeOk()) return false;
  bool q = enc.queued;
  enc = Encounter();
  enc.queued = q;
  enc.active = true;
  enc.src = ENC_FOCUS;
  strlcpy(enc.sp, focus.foe, sizeof(enc.sp));
  strlcpy(enc.type, focus.type, sizeof(enc.type));
  enc.lv = focus.foeLv;
  enc.tier = focus.tier;
  enc.shiny = focus.shiny;
  enc.wx = focus.wx;
  enc.seed = focus.seed;
  enc.until = nowEpoch() + 60 * 60UL;
  Species* s = enc.sp[0] ? findSpecies(enc.sp) : nullptr;
  if (s && !(s->dex & DEX_SEEN)) { s->dex |= DEX_SEEN; saveSpecies(); }
  saveEnc();
  Serial.printf_P(PSTR("[encontro] adversario do foco %s lv %u\n"), enc.sp[0] ? enc.sp : "?", enc.lv);
  uiDrawAll();
  return true;
}

static void encounterMaybe(uint8_t src, int pct) {
  if (enc.active || focus.active || !timeOk()) return;
  if ((int)rnd(100) < pct) encounterRoll(src, 30);
}

bool focusReveal(const char* sp, const char* type) {
  if (!focus.active || focus.foe[0]) return false;
  strlcpy(focus.foe, sp, sizeof(focus.foe));
  strlcpy(focus.type, type, sizeof(focus.type));
  saveFocus();
  uiDrawAll();
  return true;
}

bool encounterReveal(const char* sp, const char* type) {
  if (!enc.active || enc.sp[0]) return false;
  strlcpy(enc.sp, sp, sizeof(enc.sp));
  strlcpy(enc.type, type, sizeof(enc.type));
  Species* s = findSpecies(sp);
  if (s && !(s->dex & DEX_SEEN)) { s->dex |= DEX_SEEN; saveSpecies(); }
  saveEnc();
  uiDrawAll();
  return true;
}

// ---------- Pokébolas ----------
uint32_t* ballSlot(uint8_t ball) {
  switch (ball) {
    case BALL_POKE: return &trainer.balls;
    case BALL_GREAT: return &trainer.great;
    case BALL_ULTRA: return &trainer.ultra;
    case BALL_MASTER: return &trainer.master;
    default: return nullptr;
  }
}

static String ballName(uint8_t ball) {
  return ball == BALL_GREAT ? String(F("GREAT BALL")) : String(F("POKEBOLA"));  // as que chegam por tempo
}

uint32_t nextBallIn() {
  const uint32_t step = BALL_HOURS * 3600UL;
  uint32_t n = nowEpoch();
  if (!timeOk() || !trainer.ballClock || n < trainer.ballClock) return step;
  uint32_t gone = n - trainer.ballClock;
  return gone >= step ? 0 : step - gone;
}

// Pokébola por tempo: uma a cada BALL_HOURS horas, contada pelo horário. 1 em 5 vem Great Ball.
static void ballClockTick(uint32_t n) {
  const uint32_t step = BALL_HOURS * 3600UL;
  if (!trainer.ballClock || n < trainer.ballClock) { trainer.ballClock = n; saveTrainer(); return; }
  uint32_t k = (n - trainer.ballClock) / step;
  if (!k) return;
  if (k > BALL_CATCHUP) { k = BALL_CATCHUP; trainer.ballClock = n; }
  else trainer.ballClock += k * step;
  uint8_t best = BALL_POKE;
  for (uint32_t i = 0; i < k; i++) {
    uint8_t b = rnd(100) < 20 ? BALL_GREAT : BALL_POKE;
    (*ballSlot(b))++;
    if (b > best) best = b;
  }
  saveTrainer();
  String msg = String('+') + k + ' ';
  msg += k == 1 ? ballName(best) : String(F("POKEBOLAS"));
  uiToast(msg + '!');
}

int catchChance(uint8_t ball) {
  if (!enc.active) return 0;
  if (ball == BALL_MASTER) return 100;
  int c = 40 + 5 * ((int)teamMaxLv() - (int)enc.lv) + (enc.src == ENC_FOCUS ? 20 : 0);
  c = enc.tier == TIER_LEGEND ? constrain(c - 30, 5, 60) : constrain(c, 10, 95);
  return min(95, c + (ball == BALL_GREAT ? 15 : ball == BALL_ULTRA ? 30 : 0));
}

int encounterCatch(String& err, uint16_t* uidOut, uint8_t ball) {
  uint32_t* have = ballSlot(ball);
  if (!have) { err = F("Tipo de Pokébola inválido"); return -2; }
  if (!enc.active) { err = F("Nenhum Pokémon selvagem agora"); return -2; }
  if (!enc.sp[0]) { err = F("Abra o painel para revelar o Pokémon primeiro"); return -2; }
  bool newSp = !findSpecies(enc.sp);
  if (newSp && speciesCount >= MAX_SPECIES) {
    err = String(F("Espécies cheias (")) + MAX_SPECIES + F("). Apague um GIF sem uso na seção Espécies");
    return -2;
  }
  if (!*have) {
    err = ball == BALL_POKE ? String(F("Sem Pokébolas. Elas chegam com o tempo, tarefas e focos"))
                            : String(F("Você não tem essa bola"));
    return -2;
  }
  if (monCount >= MAX_MONS) { err = F("O PC está cheio. Solte alguém antes"); return -2; }
  String nm = spName(enc.sp);
  (*have)--;
  int r;
  if ((int)rnd(100) < catchChance(ball)) {
    if (newSp) upsertSpecies(enc.sp, enc.type);
    Mon* m = addMon(enc.sp);  // espécie e vaga no PC conferidas acima: sempre dá certo
    m->lv = enc.lv;
    saveMons();
    trainer.caught++;
    if (uidOut) *uidOut = m->uid;
    encounterEnd();
    r = 1;
  } else if (rnd(100) < 50) {
    encounterEnd();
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
  encounterEnd();
  saveEnc();
  uiDrawAll();
}

// Sequência de exercício: um dia conta com uma atividade (menos "Outro") ou a meta de passos.
// A cada EX_ULTRA_DAYS dias seguidos, uma Ultra Ball; a cada EX_MASTER_DAYS, uma Master Ball.
uint16_t exStreakNow() {
  if (!trainer.exStreak || !timeOk()) return trainer.exStreak;
  return trainer.lastExDay + 1 >= dayOf(nowEpoch()) ? trainer.exStreak : 0;
}

int onExerciseDay() {
  if (!timeOk()) return -1;
  uint32_t d = dayOf(nowEpoch());
  if (trainer.exStreak && trainer.lastExDay == d) return -1;  // hoje já contou
  trainer.exStreak = (trainer.exStreak && trainer.lastExDay + 1 == d) ? trainer.exStreak + 1 : 1;
  trainer.lastExDay = d;
  if (trainer.exStreak > trainer.bestExStreak) trainer.bestExStreak = trainer.exStreak;
  int r = -1;
  if (trainer.exStreak % EX_MASTER_DAYS == 0) { trainer.master++; r = BALL_MASTER; }
  else if (trainer.exStreak % EX_ULTRA_DAYS == 0) { trainer.ultra++; r = BALL_ULTRA; }
  saveTrainer();
  return r;
}

String exerciseMsg(int ball) {
  if (ball < 0) return String();
  String m = ball == BALL_MASTER ? String(F("MASTER BALL! ")) : String(F("ULTRA BALL! "));
  return m + trainer.exStreak + F(" DIAS DE EXERCICIO");
}

// Meta de passos: +1 Pokébola, +1 Ultra Ball e um encontro garantido, que fica até você capturar
// ou deixar ir (se já houver um encontro ou um foco, ele espera a vez). Também é dia de exercício.
int onStepsGoal() {
  trainer.balls++;
  trainer.ultra++;
  saveTrainer();
  if (enc.active || focus.active || !timeOk()) { enc.queued = true; saveEnc(); }
  else encounterRoll(ENC_STEPS, 0);
  return onExerciseDay();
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
  if (gym >= 0) {  // líder do ginásio: um evoluído do tipo do ginásio
    focus.tier = TIER_EVOLVED;
    focus.wx = 1 << gym;
    focus.force = true;
    focus.seed = ESP.random();
    strlcpy(focus.type, GYM_TYPES[gym], sizeof(focus.type));
    focus.foeLv = gymMinLv(gym) + 2;
  } else {
    focus.foeLv = wildLevel();
    focus.foeLv += rollWild(false, focus.tier, focus.shiny, focus.wx, focus.seed);
  }
  saveFocus();
  Serial.printf_P(PSTR("[foco] %u min, %s (ginasio %d, raridade %u)\n"), minutes, m->sp, gym, focus.tier);
  uiDrawAll();
  return true;
}

static void focusWin();

void focusStop() {
  if (!focus.active) return;
  if (!focusRemaining()) { focusWin(); return; }  // o tempo já tinha acabado: é vitória, não desistência
  Mon* m = findMon(focus.uid);
  dropFoeGif();
  focus.active = false;
  trainer.focusFail++;  // desistir não zera a sequência: ela só cai se passar um dia sem foco vencido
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
  // bolas: 1 Pokébola (3 no ginásio); foco de 25+ min soma uma Great Ball, de 50+ min (e ginásio)
  // uma Ultra Ball; cada 7 dias seguidos de foco, mais uma Ultra Ball
  trainer.balls += isGym ? 3 : 1;
  if (isGym || focus.minutes >= 50) trainer.ultra++;
  else if (focus.minutes >= 25) trainer.great++;
  uint32_t d = dayOf(nowEpoch());
  if (trainer.lastFocusDay != d || !trainer.streak) {
    trainer.streak = (trainer.streak && trainer.lastFocusDay + 1 == d) ? trainer.streak + 1 : 1;
    trainer.lastFocusDay = d;
    if (trainer.streak % 7 == 0) trainer.ultra++;  // cada 7 dias seguidos de foco: Ultra Ball
  }
  if (trainer.streak > trainer.bestStreak) trainer.bestStreak = trainer.streak;
  if (isGym) trainer.badges |= 1 << g;
  focus.active = false;
  saveFocus();
  saveTrainer();
  // o adversário vencido fica esperando captura (em ginásio, não: é do líder)
  if (isGym || enc.active || !encounterFromFocus()) { dropFoeGif(); uiDrawAll(); }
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
  if (focus.active) dropFoeGif();
  focus = Focus();
  if (enc.active) encounterEnd();  // apaga o GIF do selvagem, se não virou espécie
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
  if (enc.active && enc.until && n >= enc.until) { encounterEnd(); saveEnc(); uiDrawAll(); }
  if (enc.queued && !enc.active && !focus.active) encounterRoll(ENC_STEPS, 0);  // limpa queued
  ballClockTick(n);
  // encontro surpresa na virada da hora, das 8h às 21h (cerca de 2 por dia)
  static int lastHour = -1;
  time_t tt = n;
  struct tm t; localtime_r(&tt, &t);
  if (lastHour >= 0 && t.tm_hour != lastHour && t.tm_hour >= 8 && t.tm_hour <= 21) encounterMaybe(ENC_RANDOM, 15);
  lastHour = t.tm_hour;
}
