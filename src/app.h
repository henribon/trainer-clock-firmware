#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

#define FW_VERSION "1.9.1"
#define MAX_TASKS 24
#define MAX_TEAM 6
#define MAX_SPECIES 30  // GIFs diferentes guardados no relógio
#define MAX_MONS 30     // Pokémon no PC (2 caixas de 15)
#define BOX_SIZE 15
#define MAX_BOXES 2
#define WX_MATCH_MIN 30  // minutos de clima do tipo, na mesma hora, para ganhar o XP
#define GYM_COUNT 8
#define GYM_MINUTES 50   // batalha de ginásio = foco de 50 min
#define BALLS_START 5
#define BALL_HOURS 3       // +1 Pokébola a cada 3 h (pelo horário: conta mesmo com o relógio desligado)
#define BALL_CATCHUP 8     // no máximo 8 de uma vez (relógio sem hora ou desligado por muito tempo)
#define BALL_POKE 0        // tipos de bola: Pokébola,
#define BALL_GREAT 1       //   Great Ball (+15% de chance),
#define BALL_ULTRA 2       //   Ultra Ball (+30%)
#define BALL_MASTER 3      //   e Master Ball (sempre captura)
#define BALL_KINDS 4
#define EX_ULTRA_DAYS 7    // dias seguidos de exercício: a cada 7, uma Ultra Ball;
#define EX_MASTER_DAYS 14  //   a cada 14, uma Master Ball (no lugar da Ultra). Única fonte de Master Ball
#define STEPS_PER_XP 500   // +1 XP para o time todo a cada 500 passos no dia
#define STEPS_CAP 20000    // passos acima disso não dão XP (máx. 40 XP por dia)
#define STEPS_GOAL 10000   // meta do dia: +1 Pokébola e +1 Ultra Ball, +10 XP para Planta e Fantasma e chance de encontro
#define DEX_SEEN 1
#define DEX_CAUGHT 2
#define ENC_RANDOM 0     // origem do encontro: surpresa
#define ENC_TASK 1       //   tarefa concluída
#define ENC_FOCUS 2      //   adversário vencido no foco
#define ENC_STEPS 3      //   meta de passos do dia
#define TIER_COMMON 0    // raridade do selvagem: primeira forma
#define TIER_EVOLVED 1   //   já evoluído
#define TIER_LEGEND 2    //   lendário ou mítico
#define BL_PIN 5
#define GIF_WHY_MEM 1    // GIF não abriu: falta memória contínua
#define GIF_WHY_FILE 2   //   arquivo faltando ou estragado
#define GIF_WHY_FRAME 3  //   abriu, mas os quadros deram erro
#define GIF_RESTART_MIN 5         // vigia do GIF: minutos sem GIF (por memória) para reiniciar
#define GIF_RESTART_UPTIME_MIN 15 //   e ligado há pelo menos isso (evita reiniciar em sequência)
#define DIAG_GIF_RESTART 9        // etapa da migalha: reinício feito pelo vigia do GIF

struct Config {
  String ssid, pass, token, dsId, actDs, city;
  String adminPass;        // senha do painel (usuário "admin"); vazia = painel aberto
  float lat = -23.55f, lon = -46.63f;
  uint8_t bright = 80;     // 0..100
  bool blInvert = true;    // luz de fundo ligada em nível baixo
  bool purple = false;     // cor de destaque roxa em vez de verde
  bool pageFixed = false;  // telas: false = revezar com troca suave; true = fixa em Hora e data
  uint32_t taskCut = 0;    // só tarefas editadas depois disso dão XP (epoch); 0 = ainda não definido
};

struct Task { uint32_t h; char name[44]; bool urgent; };
// Espécie: o GIF (/m/<id>.gif) e o tipo. Vários Pokémon podem ser da mesma espécie.
struct Species { char id[16]; char type[4]; uint8_t dex; };  // dex: DEX_SEEN | DEX_CAUGHT
// Um Pokémon do PC. O nível e o XP ficam com ele, dentro ou fora do time.
struct Mon {
  uint16_t uid;       // identificador fixo (nunca reaproveitado)
  char sp[16];        // espécie
  char nick[12];      // apelido em maiúsculas; vazio = nome da espécie
  uint8_t box;        // caixa do PC (0..MAX_BOXES-1)
  uint16_t lv;
  uint32_t xp;        // XP dentro do nível atual
  uint32_t total;     // XP ganho desde a captura
  uint32_t caught;    // data da captura (epoch); 0 = desconhecida
};
struct Activity { char id[40]; char tipo[24]; int minutes; uint32_t steps; char date[11]; };  // steps/date: só para Tipo = Passos
// Passos de hoje: o atalho manda o total do dia; o relógio paga só a diferença desde a última vez.
struct StepsState { char day[11]; uint32_t paid; uint32_t last; bool goal; };  // day = aaaa-mm-dd; paid = passos já pagos (até o teto)
struct Weather {
  bool ok = false; float temp = 0; int code = -1; bool isDay = true;
  float tMax0 = 0, tMin0 = 0; int rain0 = 0; float tMax1 = 0; int rain1 = 0;
  uint32_t at = 0;  // millis() da última leitura boa
};

// Clima da hora atual para o Pokémon na tela.
struct HourTrack {
  uint32_t hourKey = 0;  // epoch / 3600
  uint16_t mon = 0;      // uid do Pokémon na tela
  uint8_t match = 0;     // minutos em que o clima combinou
  bool paid = false;
};

extern Config cfg;
extern Task tasks[MAX_TASKS];
extern int taskCount;
extern bool tasksOk;
extern Species species[MAX_SPECIES];
extern int speciesCount;
extern Mon mons[MAX_MONS];
extern int monCount;
extern uint16_t team[MAX_TEAM];  // uids, na ordem de revezamento
extern int teamCount;
extern Weather wx;
extern TFT_eSPI tft;
extern bool apMode;
extern char notionErr[48];
extern bool starterNew;     // o Pokémon inicial acabou de ser sorteado (instalação nova)

// Treinador: Pokébolas, insígnias e estatísticas.
// Campos novos sempre no fim (o arquivo antigo é convertido em questInit).
struct Trainer {
  uint32_t balls = BALLS_START;         // Pokébolas comuns
  uint32_t focusDone = 0, focusMin = 0, focusFail = 0;
  uint32_t tasksDone = 0, caught = 0;
  uint16_t streak = 0, bestStreak = 0;  // dias seguidos com foco vencido
  uint32_t lastFocusDay = 0;
  uint8_t badges = 0;                   // bit g = insígnia do ginásio g
  uint32_t great = 0, ultra = 0, master = 0;  // bolas melhores
  uint32_t ballClock = 0;               // epoch da última Pokébola por tempo; 0 = começa a contar agora
  uint16_t exStreak = 0, bestExStreak = 0;  // dias seguidos com exercício (atividade ou meta de passos)
  uint32_t lastExDay = 0;
};
// Sessão de foco = batalha. O adversário perde vida conforme o tempo passa.
// O adversário vem da PokeAPI como os selvagens: o relógio sorteia raridade, brilho, clima e
// semente; o painel sorteia a espécie e manda o GIF. Até lá, foe fica vazio ("???" na tela).
struct Focus {
  bool active = false;
  uint32_t start = 0;
  uint16_t minutes = 0;
  uint16_t uid = 0;       // quem batalha
  char foe[16] = "";      // espécie do adversário; vazio = ainda não revelado
  uint16_t foeLv = 1;
  int8_t gym = -1;        // -1 = foco comum; 0..7 = ginásio
  uint8_t tier = TIER_COMMON;
  bool shiny = false;
  uint8_t wx = 0;         // tipos que combinam (bits na ordem de GYM_TYPES)
  bool force = false;     // ginásio: só os tipos de wx (no foco comum, 60% das vezes)
  uint32_t seed = 0;
  char type[4] = "NOR";
};
// Pokémon selvagem esperando captura. O relógio sorteia a raridade, o brilho e o clima do momento;
// a espécie vem da PokeAPI pelo painel (o relógio não tem memória para baixar sozinho). Até o painel
// revelar, sp fica vazio. O GIF do selvagem fica em /m/<sp>.gif e só vira espécie se for capturado.
struct Encounter {
  bool active = false;
  char sp[16] = "";       // vazio = ainda não revelado
  uint16_t lv = 1;
  uint32_t until = 0;     // epoch em que ele vai embora; 0 = fica até capturar ou deixar ir
  uint8_t src = ENC_RANDOM;
  uint8_t tier = TIER_COMMON;
  bool shiny = false;
  uint8_t wx = 0;         // bit i = o clima combinava com GYM_TYPES[i] na hora do encontro
  uint32_t seed = 0;      // o painel sorteia a espécie com esta semente (recarregar não muda)
  char type[4] = "NOR";
  bool queued = false;    // meta de passos batida com outro encontro ativo: vem quando ele acabar
};
extern Trainer trainer;
extern Focus focus;
extern Encounter enc;
extern const char* GYM_TYPES[GYM_COUNT];  // último erro do Notion (vazio se a última chamada deu certo)

// store.cpp
void storeInit();
void loadConfig();
bool saveConfig();
void loadMons();        // espécies, PC e time (converte o formato antigo)
bool saveMons();
bool saveSpecies();
bool saveTeam();
Species* findSpecies(const char* id);
bool upsertSpecies(const char* id, const char* type);  // cria ou troca o tipo
int speciesUse(const char* id);                        // quantos Pokémon são dessa espécie
bool removeSpecies(const char* id);                    // só se nenhum Pokémon usa
Mon* findMon(uint16_t uid);
Mon* addMon(const char* sp);                           // novo Pokémon nível 1 no PC; nullptr se cheio
bool releaseMon(uint16_t uid);                         // solta (apaga) o Pokémon
int teamPos(uint16_t uid);                             // posição no time ou -1
int boxCount(uint8_t box);
const char* monType(const Mon* m);
String monName(const Mon* m);
String spName(const char* id);                         // nome na tela; "-sh" (brilhante) vira "*"
bool loadBlob(const char* path, uint32_t ver, void* data, size_t len);
void saveBlob(const char* path, uint32_t ver, const void* data, size_t len);
bool loadHourTrack(HourTrack& h);
void saveHourTrack(const HourTrack& h);
String monPath(const char* speciesId);

// net.cpp
bool fetchTasks(int* completedOut);
bool fetchWeather();
int fetchActivities(Activity* out, int max);   // -1 = erro
bool markActivity(const char* id, int xp);
bool createActivity(const char* tipo, int minutes, int xp);

// game.cpp
uint32_t needXp(uint16_t lv);
bool awardMon(Mon* m, uint32_t xp);
int awardTeam(int xp);  // devolve quantos subiram de nível
Mon* currentMon(int hour);
bool weatherMatches(const char* type, int hour);
const char* typeLabel(const char* type);
bool validActivity(const char* tipo);
bool isExercise(const char* tipo);         // atividade que conta na sequência de exercício (não "Outro")
int activityXp(int minutes);
int awardActivity(const char* tipo, int minutes, int* xpOut);  // devolve quantos subiram de nível
// Passos: stepsXp só calcula (sobre uma cópia do estado); depois de marcar no Notion, grava e dá o XP.
extern StepsState stepsSt;
void stepsInit();
void stepsSave();
int stepsXp(const Activity& a, StepsState& s, bool* goalOut);
int awardSteps(int xp, bool goal);  // XP para o time (+10 para Planta/Fantasma na meta); devolve quantos subiram de nível
uint32_t stepsToday();              // passos já registrados hoje
// Chamar sempre; conta um minuto por vez. Devolve o XP dado agora (0 se nada) e quem ganhou.
int weatherTick(Mon** monOut, bool* upOut);

// quest.cpp: foco, encontros, ginásios
void questInit();
void questTick();                          // chamar sempre no loop
void saveTrainer();
bool focusStart(int minutes, int gym, String& err);
void focusStop();                          // desistir: o Pokémon desmaia
Mon* resetJourney(const char* sp);         // recomeça do zero; sp = inicial (nullptr = sorteia entre as espécies)
uint32_t focusRemaining();                 // segundos
int focusRewardXp();
void onTasksDone(int n);                   // Pokébolas e chance de encontro
int onStepsGoal();                         // meta de passos: +1 Pokébola, +1 Ultra Ball, chance de encontro e dia de exercício
int onExerciseDay();                       // conta o dia na sequência de exercício; devolve a bola ganha ou -1
String exerciseMsg(int ball);              // aviso da bola da sequência ("" se -1)
uint16_t exStreakNow();                    // sequência de exercício que ainda vale hoje
int catchChance(uint8_t ball = BALL_POKE);  // 0..100
int encounterCatch(String& err, uint16_t* uidOut, uint8_t ball = BALL_POKE);  // 1 capturou, 0 escapou, -1 fugiu, -2 erro
uint32_t* ballSlot(uint8_t ball);          // contador do tipo de bola; nullptr se o tipo não existe
uint32_t nextBallIn();                     // segundos até a próxima Pokébola por tempo
void encounterRun();
bool encounterReveal(const char* sp, const char* type);  // o painel informa a espécie sorteada
bool focusReveal(const char* sp, const char* type);      //   idem, para o adversário do foco
uint16_t gymMinLv(int g);
uint16_t gymMinFocus(int g);
bool gymWon(int g);
bool gymOpen(int g, String* why);
uint16_t streakNow();
uint16_t teamMaxLv();

// dates.cpp
// Data especial do dia (feriado ou comemorativa), ou nullptr. holiday = true se for feriado.
const char* specialDay(const struct tm& t, bool* holiday);

// ui.cpp
void uiInit();
void uiRefreshData();
void uiStarter(const Mon* m);   // apresenta o Pokémon inicial
bool uiGifOk();
bool uiBusy();                  // no meio de uma troca suave de página
uint16_t uiGifFails();
uint8_t uiGifWhy();          // última falha do GIF (GIF_WHY_*), 0 = nenhuma
uint32_t uiGifNeed();        // bloco contínuo que o GIF precisa para abrir
void uiGifRetrySoon();       // tenta abrir o GIF de novo em ~1 s
void uiSetBacklight();
void uiMessage(const String& l1, const String& l2, const String& l3);
void uiDrawAll();
void uiLoop();
void uiToast(const String& msg);
void uiReloadGif();
void uiPauseGif();
void uiFreeGifForWeb();        // painel sem memória para responder: fecha o GIF por ~10 s
void uiHoldGif(bool on);        // true: nada abre o GIF (rede em andamento); false: abre o GIF da tela atual
void uiGifDiag(uint32_t* failHeap, uint32_t* failBlock, uint32_t* downSec);  // memória na última falha e há quanto tempo sem GIF
String asciiUpper(const String& s);

// diag.cpp: migalha na RTC (sobrevive a reinício) e os últimos reinícios
// stage: 0 loop, 1 tarefas, 2 atividades, 3 clima, 4 web /api/state, 5 web /m/ (GIF),
//        6 web outro, 7 abrindo GIF, 8 TLS conectando
struct BootRec { uint8_t reason, exccause, stage, valid; uint32_t epc1; uint16_t heapMin, blockMin; uint32_t upSec; };
#define BOOT_LOG 8
struct BootLog { uint8_t n; uint8_t pad[3]; BootRec r[BOOT_LOG]; };  // r[0] = o mais antigo
void diagStage(uint8_t s);
uint8_t diagGetStage();
void diagIdle();               // volta ao estágio 0 (barato; chamar à vontade)
void diagFreeze();             // atualização gravada: para de escrever na RTC (não apaga a ordem do carregador)
void diagBoot();               // depois de storeInit(): guarda o motivo do reinício anterior
bool diagLoadBoots(BootLog& l);

// net.cpp
void purgeTimeWait();           // derruba conexões TCP em TIME_WAIT para liberar memória

// web.cpp
void webInit();
void webLoop();
