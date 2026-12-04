// quest.cpp: foco (batalha), encontros, Pokébolas, ginásios e a jornada do treinador.
// Os sorteios usam a fila de ESP.random() (g_random_queue); o relógio começa em kDefaultEpoch (12:00 de Brasília).
#include "../common/harness.h"
#include "../../src/app.h"
#include <LittleFS.h>

static const time_t kHour = 3600;

// Mesmo cálculo do firmware (dia no fuso de -03), para montar as datas dos casos.
static uint32_t dayOfT(time_t t) { return (uint32_t)((t - 3 * 3600) / 86400); }

// Mundo limpo para cada caso: sem espécies, PC, time, foco ou encontro.
static void resetQuest() {
  speciesCount = 0;
  monCount = 0;
  teamCount = 0;
  trainer = Trainer();
  focus = Focus();
  enc = Encounter();
  wx = Weather();
  starterNew = false;
  g_epoch = kDefaultEpoch;
  g_millis = 0;
}

// Adiciona um Pokémon ao time com o nível dado.
static Mon* addTeamMon(const char* sp, uint16_t lv) {
  if (!findSpecies(sp)) upsertSpecies(sp, "NOR");
  Mon* m = addMon(sp);
  if (m) {
    m->lv = lv;
    team[teamCount++] = m->uid;
  }
  return m;
}

// Pokémon fora do time (só para o PC).
static Mon* addPcMon(const char* sp, uint16_t lv) {
  if (!findSpecies(sp)) upsertSpecies(sp, "NOR");
  Mon* m = addMon(sp);
  if (m) m->lv = lv;
  return m;
}

// Sequência de sorteios: cada valor vai para o próximo ESP.random().
static void rolls(std::initializer_list<uint32_t> v) { g_random_queue.assign(v.begin(), v.end()); }

// GIF de uma espécie (ou de um selvagem da PokeAPI) gravado no relógio.
static void putGif(const char* sp) {
  File f = LittleFS.open(monPath(sp), "w");
  f.write((const uint8_t*)"GIF89a", 6);
  f.close();
}
static bool hasGif(const char* sp) { return LittleFS.exists(monPath(sp)); }

// ---------- inicialização ----------

UT_CASE(questinit_sem_arquivos_usa_os_padroes) {
  resetQuest();
  questInit();
  TEST_ASSERT_EQUAL(0, trainer.tasksDone);
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(questinit_recarrega_o_que_foi_salvo) {
  resetQuest();
  addTeamMon("BULBA", 4);
  trainer.tasksDone = 9;
  trainer.badges = 3;
  saveTrainer();
  Mon* m = findMon(team[0]);
  focus.active = true;
  focus.uid = m->uid;
  strcpy(focus.foe, "CHAR");
  focus.minutes = 25;
  focus.tier = TIER_LEGEND;
  saveBlob("/focus.bin", 2, &focus, sizeof(focus));
  enc.active = true;
  strcpy(enc.sp, "BULBA");
  enc.lv = 3;
  enc.shiny = true;
  saveBlob("/enc.bin", 2, &enc, sizeof(enc));
  putGif("BULBA");
  trainer = Trainer();
  focus = Focus();
  enc = Encounter();
  questInit();
  TEST_ASSERT_EQUAL(9, trainer.tasksDone);
  TEST_ASSERT_EQUAL(3, trainer.badges);
  TEST_ASSERT_TRUE(focus.active);
  TEST_ASSERT_EQUAL_STRING("CHAR", focus.foe);
  TEST_ASSERT_EQUAL(25, focus.minutes);
  TEST_ASSERT_EQUAL(TIER_LEGEND, focus.tier);
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL(3, enc.lv);
  TEST_ASSERT_TRUE(enc.shiny);
}

UT_CASE(questinit_desliga_foco_e_encontro_de_quem_nao_existe) {
  resetQuest();
  // foco de um Pokémon que não está mais no PC; encontro revelado cujo GIF sumiu
  focus.active = true;
  focus.uid = 500;
  saveBlob("/focus.bin", 2, &focus, sizeof(focus));
  enc.active = true;
  strcpy(enc.sp, "NAO");
  saveBlob("/enc.bin", 2, &enc, sizeof(enc));
  focus = Focus();
  enc = Encounter();
  questInit();
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(questinit_descarta_foco_e_encontro_do_formato_antigo) {
  resetQuest();
  Mon* m = addTeamMon("BULBA", 2);
  focus.active = true;
  focus.uid = m->uid;
  saveBlob("/focus.bin", 1, &focus, sizeof(focus));
  enc.active = true;
  saveBlob("/enc.bin", 1, &enc, sizeof(enc));
  focus = Focus();
  enc = Encounter();
  questInit();
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(questinit_mantem_foco_e_encontro_validos) {
  resetQuest();
  Mon* m = addTeamMon("BULBA", 2);
  focus.active = true;
  focus.uid = m->uid;
  saveBlob("/focus.bin", 2, &focus, sizeof(focus));
  enc.active = true;
  strcpy(enc.sp, "zubat");  // selvagem da PokeAPI: tem GIF, mas não é espécie
  saveBlob("/enc.bin", 2, &enc, sizeof(enc));
  putGif("zubat");
  focus = Focus();
  enc = Encounter();
  questInit();
  TEST_ASSERT_TRUE(focus.active);
  TEST_ASSERT_TRUE(enc.active);
  // encontro ainda não revelado (sem espécie): continua esperando o painel
  enc = Encounter();
  enc.active = true;
  saveBlob("/enc.bin", 2, &enc, sizeof(enc));
  enc = Encounter();
  questInit();
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL_STRING("", enc.sp);
}

// ---------- nível do time ----------

UT_CASE(nivel_maximo_do_time_ignora_uid_sumido) {
  resetQuest();
  TEST_ASSERT_EQUAL(1, teamMaxLv());  // time vazio
  addTeamMon("BULBA", 9);
  addTeamMon("CHAR", 5);  // o nível menor depois do maior não muda o máximo
  team[teamCount++] = 777;  // não existe mais
  TEST_ASSERT_EQUAL(9, teamMaxLv());
}

UT_CASE(nivel_do_selvagem_segue_a_media_do_time) {
  resetQuest();
  upsertSpecies("BULBA", "NOR");
  addTeamMon("BULBA", 4);
  addTeamMon("BULBA", 5);
  team[teamCount++] = 777;  // sem Pokémon: não entra na média
  // média (4+5 +1)/2 = 5; sorteios: nível (2 → 5 + 2 - 2 = 5), raridade 99 (comum), brilho, semente
  rolls({2, 99, 1, 7});
  String err;
  TEST_ASSERT_TRUE(focusStart(30, -1, err));
  TEST_ASSERT_EQUAL(5, focus.foeLv);
  TEST_ASSERT_EQUAL(TIER_COMMON, focus.tier);
  TEST_ASSERT_EQUAL(7u, focus.seed);
  TEST_ASSERT_EQUAL_STRING("", focus.foe);  // o painel revela quem é
  focusStop();
  resetQuest();
  // time com 1,2,2 → média (5+1)/3 = 2; sorteio 0 → 2 - 2 = 0 → 1 (mínimo)
  addTeamMon("BULBA", 1);
  addTeamMon("BULBA", 2);
  addTeamMon("BULBA", 2);
  rolls({0, 99, 1, 7});
  TEST_ASSERT_TRUE(focusStart(30, -1, err));
  TEST_ASSERT_EQUAL(1, focus.foeLv);
}

UT_CASE(sequencia_de_dias_vale_ate_o_dia_seguinte) {
  resetQuest();
  TEST_ASSERT_EQUAL(0, streakNow());  // sem sequência
  trainer.streak = 4;
  trainer.lastFocusDay = dayOfT(kDefaultEpoch);
  TEST_ASSERT_EQUAL(4, streakNow());  // venceu hoje
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 1;
  TEST_ASSERT_EQUAL(4, streakNow());  // venceu ontem
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 2;
  TEST_ASSERT_EQUAL(0, streakNow());  // passou um dia inteiro
  g_epoch = 0;                        // sem hora: mostra o valor guardado
  TEST_ASSERT_EQUAL(4, streakNow());
}

// ---------- sorteio do selvagem (a espécie vem da PokeAPI pelo painel) ----------

UT_CASE(raridade_do_selvagem_lendario_evoluido_e_comum) {
  resetQuest();
  addTeamMon("AAA", 5);
  // 12:00, sem tempestade: lendário só com sorteio 0 (1%); evoluído de 1 a 20; o resto comum
  rolls({0, 2, 0, 1, 5});  // chance da tarefa, nível (5), raridade 0, brilho, semente
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_LEGEND, enc.tier);
  TEST_ASSERT_EQUAL(15, enc.lv);  // lendário: +10 níveis
  enc = Encounter();
  rolls({0, 2, 1, 1, 5});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_EVOLVED, enc.tier);
  TEST_ASSERT_EQUAL(8, enc.lv);  // evoluído: +3
  enc = Encounter();
  rolls({0, 2, 20, 1, 5});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_EVOLVED, enc.tier);
  enc = Encounter();
  rolls({0, 2, 21, 0, 5});  // comum e brilhante (0 em 100)
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_COMMON, enc.tier);
  TEST_ASSERT_EQUAL(5, enc.lv);
  TEST_ASSERT_TRUE(enc.shiny);
}

UT_CASE(tempestade_noite_e_passos_aumentam_o_lendario) {
  resetQuest();
  addTeamMon("AAA", 5);
  wx.ok = true;
  wx.code = 95;  // tempestade: +2
  rolls({0, 2, 2, 1, 5});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_LEGEND, enc.tier);  // 2 < 3
  enc = Encounter();
  rolls({0, 2, 3, 1, 5});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_EVOLVED, enc.tier);
  enc = Encounter();
  wx = Weather();
  g_epoch = kDefaultEpoch + 9 * kHour;  // 21:00: +1 à noite
  rolls({0, 2, 1, 1, 5});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_LEGEND, enc.tier);
  enc = Encounter();
  g_epoch = kDefaultEpoch - 8 * kHour;  // 4:00 também é noite
  rolls({0, 2, 1, 1, 5});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(TIER_LEGEND, enc.tier);
  enc = Encounter();
  g_epoch = kDefaultEpoch;
  // meta de passos: o dobro (2%) e brilho 1 em 50
  rolls({2, 1, 49, 5});
  onStepsGoal();
  TEST_ASSERT_EQUAL(TIER_LEGEND, enc.tier);
  TEST_ASSERT_FALSE(enc.shiny);  // 49 % 50 ≠ 0
  TEST_ASSERT_EQUAL(ENC_STEPS, enc.src);
  TEST_ASSERT_EQUAL(0u, enc.until);  // fica até você decidir
}

UT_CASE(clima_do_encontro_marca_os_tipos_que_combinam) {
  resetQuest();
  addTeamMon("AAA", 5);
  wx.ok = true;
  wx.temp = 30;  // calor: Fogo
  wx.code = 61;  // chuva: Água e Planta
  wx.isDay = true;
  rolls({0, 2, 99, 1, 5});
  onTasksDone(1);
  uint8_t want = 0;
  for (int i = 0; i < GYM_COUNT; i++)
    if (!strcmp(GYM_TYPES[i], "FOG") || !strcmp(GYM_TYPES[i], "AGU") || !strcmp(GYM_TYPES[i], "PLA")) want |= 1 << i;
  TEST_ASSERT_EQUAL(want, enc.wx);
}

UT_CASE(adversario_do_foco_e_revelado_pelo_painel) {
  resetQuest();
  addTeamMon("BBB", 6);
  TEST_ASSERT_FALSE(focusReveal("zubat", "FAN"));  // sem foco
  String err;
  rolls({2, 99, 1, 7});
  TEST_ASSERT_TRUE(focusStart(30, -1, err));
  TEST_ASSERT_EQUAL_STRING("", focus.foe);
  TEST_ASSERT_TRUE(focusReveal("zubat", "FAN"));
  TEST_ASSERT_EQUAL_STRING("zubat", focus.foe);
  TEST_ASSERT_EQUAL_STRING("FAN", focus.type);
  TEST_ASSERT_FALSE(focusReveal("onix", "NOR"));  // já revelado: não troca
  TEST_ASSERT_EQUAL_STRING("zubat", focus.foe);
}

UT_CASE(encontro_sem_time_usa_nivel_base) {
  resetQuest();
  // sem time, a média é 1: 1 + (0 - 2) → 1 (mínimo)
  rolls({0, 0, 99, 1, 5});
  onTasksDone(1);
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL(1, enc.lv);
}

// ---------- encontros ----------

UT_CASE(encontro_surge_com_sorteio_e_marca_a_especie_como_vista) {
  resetQuest();
  upsertSpecies("BBB", "NOR");
  addTeamMon("AAA", 5);
  TEST_ASSERT_FALSE(encounterReveal("BBB", "NOR"));  // sem encontro
  // onTasksDone(1): 30% de chance (0 entra); nível 5 + 1 - 2; comum; sem brilho; semente 1234
  rolls({0, 1, 99, 1, 1234});
  onTasksDone(1);
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL(ENC_TASK, enc.src);
  TEST_ASSERT_EQUAL_STRING("", enc.sp);  // ainda não revelado
  TEST_ASSERT_EQUAL(kDefaultEpoch + 1800, enc.until);
  TEST_ASSERT_EQUAL(4, enc.lv);
  TEST_ASSERT_EQUAL(1234u, enc.seed);
  TEST_ASSERT_EQUAL(0, findSpecies("BBB")->dex & DEX_SEEN);
  TEST_ASSERT_TRUE(encounterReveal("BBB", "NOR"));
  TEST_ASSERT_EQUAL_STRING("BBB", enc.sp);
  TEST_ASSERT_EQUAL(DEX_SEEN, findSpecies("BBB")->dex & DEX_SEEN);
  TEST_ASSERT_FALSE(encounterReveal("CCC", "FOG"));  // já revelado
  // espécie já vista e espécie que não está no relógio: nada a marcar
  enc.sp[0] = 0;
  TEST_ASSERT_TRUE(encounterReveal("BBB", "NOR"));
  enc.sp[0] = 0;
  TEST_ASSERT_TRUE(encounterReveal("zubat", "FAN"));
  TEST_ASSERT_EQUAL_STRING("FAN", enc.type);
}

UT_CASE(encontro_nao_surge_sem_sorteio_ou_com_regra_de_bloqueio) {
  resetQuest();
  addTeamMon("AAA", 5);
  // rolagem alta: não surge
  rolls({99});
  onTasksDone(1);
  TEST_ASSERT_FALSE(enc.active);
  // já tem encontro: nem rola
  enc.active = true;
  strcpy(enc.sp, "AAA");
  rolls({0, 0, 0});
  onTasksDone(1);
  TEST_ASSERT_EQUAL_STRING("AAA", enc.sp);
  enc.active = false;
  // foco em andamento: nada de encontro
  focus.active = true;
  onTasksDone(1);
  TEST_ASSERT_FALSE(enc.active);
  focus.active = false;
}

UT_CASE(meta_de_passos_garante_encontro_e_espera_a_vez) {
  resetQuest();
  Mon* m = addTeamMon("AAA", 5);
  // com outro encontro: fica na fila
  enc.active = true;
  strcpy(enc.sp, "AAA");
  enc.until = (uint32_t)kDefaultEpoch + 60;
  onStepsGoal();
  TEST_ASSERT_TRUE(enc.queued);
  TEST_ASSERT_EQUAL_STRING("AAA", enc.sp);
  // um encontro comum que surge enquanto espera não tira a vez dos passos
  g_millis = 10000;
  g_epoch = kDefaultEpoch + 61;  // o primeiro foi embora
  rolls({2, 99, 1, 9});          // e o dos passos chega no mesmo tick
  questTick();
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL(ENC_STEPS, enc.src);
  TEST_ASSERT_FALSE(enc.queued);
  TEST_ASSERT_EQUAL(0u, enc.until);
  // passos de novo durante um foco: espera o foco acabar
  enc = Encounter();
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)g_epoch;
  focus.minutes = 30;
  onStepsGoal();
  TEST_ASSERT_TRUE(enc.queued);
  TEST_ASSERT_FALSE(enc.active);
  g_millis += 2000;
  questTick();  // foco ainda rodando: continua na fila
  TEST_ASSERT_FALSE(enc.active);
  focus.active = false;
  rolls({2, 99, 1, 9});
  g_millis += 2000;
  questTick();
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_FALSE(enc.queued);
  // na fila, um encontro de tarefa mantém a vez guardada
  enc = Encounter();
  enc.queued = true;
  rolls({0, 2, 99, 1, 9});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(ENC_TASK, enc.src);
  TEST_ASSERT_TRUE(enc.queued);
  // sem hora: só entra na fila
  enc = Encounter();
  g_epoch = 0;
  onStepsGoal();
  TEST_ASSERT_TRUE(enc.queued);
  TEST_ASSERT_FALSE(enc.active);
  g_epoch = kDefaultEpoch;
}

UT_CASE(encontro_da_vitoria_sem_especie_cadastrada_nao_marca_visto) {
  resetQuest();
  // o adversário veio da PokeAPI (não é espécie salva): o encontro existe, sem marcar a Pokédex
  Mon* m = addTeamMon("AAA", 5);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "NAO");
  strcpy(focus.type, "FAN");
  focus.foeLv = 4;
  focus.gym = -1;
  focus.tier = TIER_EVOLVED;
  focus.shiny = true;
  focus.seed = 77;
  putGif("NAO");
  focusStop();
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL_STRING("NAO", enc.sp);
  TEST_ASSERT_EQUAL_STRING("FAN", enc.type);
  TEST_ASSERT_EQUAL(TIER_EVOLVED, enc.tier);
  TEST_ASSERT_TRUE(enc.shiny);
  TEST_ASSERT_EQUAL(77u, enc.seed);
  TEST_ASSERT_EQUAL(kDefaultEpoch + 3600, enc.until);
  TEST_ASSERT_TRUE(hasGif("NAO"));  // o GIF fica para a captura
}

UT_CASE(vitoria_sem_revelar_guarda_o_sorteio_no_encontro) {
  resetQuest();
  Mon* m = addTeamMon("AAA", 5);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  focus.gym = -1;
  focus.seed = 55;
  enc.queued = true;  // a vez dos passos continua guardada
  focusStop();
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL_STRING("", enc.sp);
  TEST_ASSERT_EQUAL(55u, enc.seed);
  TEST_ASSERT_TRUE(enc.queued);
}

UT_CASE(encontro_so_surge_com_hora_sincronizada) {
  resetQuest();
  addTeamMon("AAA", 5);
  g_epoch = 0;
  rolls({0, 0, 2});
  onTasksDone(1);  // o sorteio daria encontro, mas sem hora não há
  TEST_ASSERT_FALSE(enc.active);
  g_epoch = kDefaultEpoch;
}

UT_CASE(chance_de_captura_segue_nivel_e_origem) {
  resetQuest();
  TEST_ASSERT_EQUAL(0, catchChance());  // sem encontro
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 10);
  enc.active = true;
  enc.lv = 10;
  enc.src = ENC_RANDOM;
  TEST_ASSERT_EQUAL(40, catchChance());
  enc.lv = 5;
  TEST_ASSERT_EQUAL(65, catchChance());  // 5 níveis acima do selvagem
  enc.src = ENC_FOCUS;
  TEST_ASSERT_EQUAL(85, catchChance());  // veio de um foco vencido: +20
  enc.lv = 60;
  enc.src = ENC_RANDOM;
  TEST_ASSERT_EQUAL(10, catchChance());  // mínimo
  enc.lv = 1;
  findMon(team[0])->lv = 60;
  TEST_ASSERT_EQUAL(95, catchChance());  // máximo
}

UT_CASE(captura_com_sucesso_coloca_no_pc) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 5);
  trainer.balls = 2;
  enc.active = true;
  strcpy(enc.sp, "AAA");
  enc.lv = 5;
  enc.src = ENC_TASK;
  rolls({0});  // 0 < chance: captura
  String err;
  uint16_t uid = 0;
  TEST_ASSERT_EQUAL(1, encounterCatch(err, &uid));
  TEST_ASSERT_EQUAL(1, trainer.caught);
  TEST_ASSERT_EQUAL(1, trainer.balls);
  TEST_ASSERT_FALSE(enc.active);
  TEST_ASSERT_EQUAL(2, monCount);
  TEST_ASSERT_NOT_NULL(findMon(uid));
  TEST_ASSERT_EQUAL(5, findMon(uid)->lv);
  // sem ponteiro de saída também funciona
  trainer.balls = 2;
  enc.active = true;
  enc.lv = 5;
  rolls({0});
  TEST_ASSERT_EQUAL(1, encounterCatch(err, nullptr));
}

UT_CASE(captura_escapa_ou_foge) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 5);
  trainer.balls = 5;
  enc.active = true;
  strcpy(enc.sp, "AAA");
  enc.lv = 5;
  enc.src = ENC_RANDOM;
  String err;
  // errou a bola e o selvagem ficou (sorteio 80 ≥ 50)
  rolls({99, 80});
  TEST_ASSERT_EQUAL(0, encounterCatch(err, nullptr));
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL(4, trainer.balls);
  // errou a bola e o selvagem fugiu (sorteio 10 < 50)
  rolls({99, 10});
  TEST_ASSERT_EQUAL(-1, encounterCatch(err, nullptr));
  TEST_ASSERT_FALSE(enc.active);
  TEST_ASSERT_EQUAL(3, trainer.balls);
}

UT_CASE(captura_recusada_sem_encontro_bolas_ou_pc_cheio) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 5);
  String err;
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr));  // sem encontro
  TEST_ASSERT_TRUE(err.length() > 0);
  enc.active = true;
  strcpy(enc.sp, "AAA");
  enc.lv = 5;
  trainer.balls = 0;
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr));  // sem Pokébola
  trainer.balls = 3;
  while (monCount < MAX_MONS) addPcMon("AAA", 1);
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr));  // PC cheio
  TEST_ASSERT_EQUAL(3, trainer.balls);
}

UT_CASE(captura_sem_espaco_para_a_especie_nao_gasta_a_bola) {
  resetQuest();
  addTeamMon("AAA", 5);
  while (speciesCount < MAX_SPECIES) upsertSpecies((String("S") + speciesCount).c_str(), "NOR");
  trainer.balls = 3;
  enc.active = true;
  strcpy(enc.sp, "NAO");  // espécie nova e nenhuma vaga de espécie
  enc.lv = 5;
  String err;
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr));
  TEST_ASSERT_TRUE(err.indexOf("Espécies cheias") >= 0);
  TEST_ASSERT_EQUAL(3, trainer.balls);
  strcpy(enc.sp, "S3");  // espécie que já existe: pode capturar
  rolls({0});
  TEST_ASSERT_EQUAL(1, encounterCatch(err, nullptr));
}

UT_CASE(captura_de_selvagem_nao_revelado_e_recusada) {
  resetQuest();
  addTeamMon("AAA", 5);
  trainer.balls = 3;
  enc.active = true;
  String err;
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr));
  TEST_ASSERT_TRUE(err.indexOf("revelar") >= 0);
  TEST_ASSERT_EQUAL(3, trainer.balls);
}

UT_CASE(encontro_termina_com_a_rodada_e_pelo_tempo) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  enc.active = true;
  strcpy(enc.sp, "AAA");
  encounterRun();
  TEST_ASSERT_FALSE(enc.active);
  encounterRun();  // sem encontro: nada a fazer
  TEST_ASSERT_FALSE(enc.active);
}

// ---------- Pokébolas e tarefas ----------

UT_CASE(tarefas_e_meta_de_passos_dao_bolas) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 5);
  onTasksDone(0);  // nada
  TEST_ASSERT_EQUAL(BALLS_START, trainer.balls);
  rolls({99});
  onTasksDone(1);
  TEST_ASSERT_EQUAL(BALLS_START + 1, trainer.balls);
  TEST_ASSERT_EQUAL(1, trainer.tasksDone);
  rolls({99});
  onTasksDone(5);
  TEST_ASSERT_EQUAL(BALLS_START + 6, trainer.balls);
  TEST_ASSERT_EQUAL(6, trainer.tasksDone);
  rolls({99});
  onStepsGoal();
  TEST_ASSERT_EQUAL(BALLS_START + 7, trainer.balls);
  TEST_ASSERT_EQUAL(1, trainer.ultra);  // a meta de passos também dá uma Ultra Ball
}

UT_CASE(chance_de_captura_com_bolas_melhores) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 10);
  TEST_ASSERT_EQUAL(0, catchChance(BALL_MASTER));  // sem encontro, nem a Master
  enc.active = true;
  enc.lv = 10;
  enc.src = ENC_RANDOM;
  TEST_ASSERT_EQUAL(40, catchChance(BALL_POKE));
  TEST_ASSERT_EQUAL(55, catchChance(BALL_GREAT));
  TEST_ASSERT_EQUAL(70, catchChance(BALL_ULTRA));
  TEST_ASSERT_EQUAL(100, catchChance(BALL_MASTER));
  enc.lv = 60;  // difícil: o bônus vale em cima do mínimo de 10
  TEST_ASSERT_EQUAL(10, catchChance(BALL_POKE));
  TEST_ASSERT_EQUAL(25, catchChance(BALL_GREAT));
  TEST_ASSERT_EQUAL(40, catchChance(BALL_ULTRA));
  enc.lv = 5;
  enc.src = ENC_FOCUS;  // 85: só a Master passa de 95
  TEST_ASSERT_EQUAL(95, catchChance(BALL_GREAT));
  TEST_ASSERT_EQUAL(95, catchChance(BALL_ULTRA));
  TEST_ASSERT_EQUAL(100, catchChance(BALL_MASTER));
}

UT_CASE(captura_gasta_o_tipo_de_bola_escolhido) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 5);
  trainer.balls = 4;
  trainer.great = 1;
  trainer.master = 1;
  enc.active = true;
  strcpy(enc.sp, "AAA");
  enc.lv = 60;  // Pokébola 10%, Great 25%
  enc.src = ENC_RANDOM;
  String err;
  rolls({20});  // 20 < 25: a Great Ball pega
  TEST_ASSERT_EQUAL(1, encounterCatch(err, nullptr, BALL_GREAT));
  TEST_ASSERT_EQUAL(0, trainer.great);
  TEST_ASSERT_EQUAL(4, trainer.balls);
  // sem Great nem Ultra: recusa sem gastar nada
  enc.active = true;
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr, BALL_GREAT));
  TEST_ASSERT_TRUE(err.indexOf("essa bola") >= 0);
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr, BALL_ULTRA));
  TEST_ASSERT_EQUAL(-2, encounterCatch(err, nullptr, BALL_KINDS));  // tipo que não existe
  TEST_ASSERT_TRUE(err.indexOf("inv") >= 0);
  TEST_ASSERT_NULL(ballSlot(BALL_KINDS));
  TEST_ASSERT_EQUAL(4, trainer.balls);
  TEST_ASSERT_TRUE(enc.active);
  // Master Ball: captura mesmo com o pior sorteio
  rolls({99});
  TEST_ASSERT_EQUAL(1, encounterCatch(err, nullptr, BALL_MASTER));
  TEST_ASSERT_EQUAL(0, trainer.master);
  TEST_ASSERT_EQUAL(2, trainer.caught);
}

UT_CASE(captura_de_especie_nova_cria_a_especie_e_guarda_o_gif) {
  resetQuest();
  addTeamMon("AAA", 5);
  trainer.ultra = 2;
  enc.active = true;
  strcpy(enc.sp, "zubat-sh");  // selvagem da PokeAPI, brilhante
  strcpy(enc.type, "FAN");
  enc.lv = 5;
  putGif("zubat-sh");
  rolls({0});
  String err;
  uint16_t uid = 0;
  TEST_ASSERT_EQUAL(1, encounterCatch(err, &uid, BALL_ULTRA));
  TEST_ASSERT_EQUAL(1, trainer.ultra);
  TEST_ASSERT_NOT_NULL(findSpecies("zubat-sh"));
  TEST_ASSERT_EQUAL_STRING("FAN", findSpecies("zubat-sh")->type);
  TEST_ASSERT_TRUE(hasGif("zubat-sh"));  // virou espécie: o GIF fica
  TEST_ASSERT_EQUAL_STRING("ZUBAT*", monName(findMon(uid)).c_str());
}

UT_CASE(selvagem_que_vai_embora_apaga_o_gif) {
  resetQuest();
  addTeamMon("AAA", 5);
  // fugiu da bola
  trainer.balls = 3;
  enc.active = true;
  strcpy(enc.sp, "zubat");
  enc.lv = 5;
  putGif("zubat");
  rolls({99, 10});
  String err;
  TEST_ASSERT_EQUAL(-1, encounterCatch(err, nullptr));
  TEST_ASSERT_FALSE(hasGif("zubat"));
  // deixou ir
  enc.active = true;
  putGif("zubat");
  encounterRun();
  TEST_ASSERT_FALSE(hasGif("zubat"));
  // acabou o tempo
  enc.active = true;
  enc.until = (uint32_t)kDefaultEpoch + 10;
  putGif("zubat");
  g_millis = 50000;
  g_epoch = kDefaultEpoch + 10;
  questTick();
  TEST_ASSERT_FALSE(enc.active);
  TEST_ASSERT_FALSE(hasGif("zubat"));
  // espécie salva no relógio: o GIF nunca é apagado
  g_epoch = kDefaultEpoch;
  enc.active = true;
  strcpy(enc.sp, "AAA");
  putGif("AAA");
  encounterRun();
  TEST_ASSERT_TRUE(hasGif("AAA"));
  // não revelado: não há GIF a apagar
  enc = Encounter();
  enc.active = true;
  encounterRun();
  TEST_ASSERT_FALSE(enc.active);
}

// Vence um foco comum de `minutes` minutos (já terminado).
static void winFocus(Mon* m, int minutes) {
  enc.active = false;
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3 * 3600;
  focus.minutes = minutes;
  strcpy(focus.foe, "AAA");
  focus.foeLv = 4;
  focus.gym = -1;
  focusStop();
}

UT_CASE(foco_longo_da_bolas_melhores) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  winFocus(m, 15);  // curto: só a Pokébola
  TEST_ASSERT_EQUAL(BALLS_START + 1, trainer.balls);
  TEST_ASSERT_EQUAL(0, trainer.great);
  TEST_ASSERT_EQUAL(0, trainer.ultra);
  winFocus(m, 25);  // 25+: e uma Great Ball
  winFocus(m, 49);
  TEST_ASSERT_EQUAL(2, trainer.great);
  TEST_ASSERT_EQUAL(0, trainer.ultra);
  winFocus(m, 50);  // 50+: Ultra no lugar da Great
  winFocus(m, 90);
  TEST_ASSERT_EQUAL(2, trainer.great);
  TEST_ASSERT_EQUAL(2, trainer.ultra);
  TEST_ASSERT_EQUAL(BALLS_START + 5, trainer.balls);
  TEST_ASSERT_EQUAL(0, trainer.master);
}

UT_CASE(sequencia_de_7_dias_de_foco_da_ultra_ball) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  trainer.streak = 6;
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 1;
  winFocus(m, 15);
  TEST_ASSERT_EQUAL(7, trainer.streak);
  TEST_ASSERT_EQUAL(1, trainer.ultra);
  winFocus(m, 15);  // mesmo dia: a sequência não sobe e não vem outra
  TEST_ASSERT_EQUAL(1, trainer.ultra);
  trainer.streak = 7;  // dia 8: nada
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 1;
  winFocus(m, 15);
  TEST_ASSERT_EQUAL(1, trainer.ultra);
  trainer.streak = 13;  // dia 14: mais uma Ultra (foco nunca dá Master)
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 1;
  winFocus(m, 15);
  TEST_ASSERT_EQUAL(2, trainer.ultra);
  TEST_ASSERT_EQUAL(0, trainer.master);
}

// ---------- sequência de exercício (única fonte de Master Ball) ----------

UT_CASE(exercicio_conta_um_dia_por_vez) {
  resetQuest();
  const uint32_t d = dayOfT(kDefaultEpoch);
  g_epoch = 0;
  TEST_ASSERT_EQUAL(-1, onExerciseDay());  // sem hora: não conta
  TEST_ASSERT_EQUAL(0, trainer.exStreak);
  g_epoch = kDefaultEpoch;
  TEST_ASSERT_EQUAL(-1, onExerciseDay());  // primeiro dia
  TEST_ASSERT_EQUAL(1, trainer.exStreak);
  TEST_ASSERT_EQUAL(d, trainer.lastExDay);
  TEST_ASSERT_EQUAL(-1, onExerciseDay());  // mesmo dia: não soma
  TEST_ASSERT_EQUAL(1, trainer.exStreak);
  g_epoch = kDefaultEpoch + 86400;  // dia seguinte
  onExerciseDay();
  TEST_ASSERT_EQUAL(2, trainer.exStreak);
  TEST_ASSERT_EQUAL(2, trainer.bestExStreak);
  TEST_ASSERT_EQUAL(2, exStreakNow());
  g_epoch = kDefaultEpoch + 2 * 86400;  // ontem contou: ainda vale hoje
  TEST_ASSERT_EQUAL(2, exStreakNow());
  g_epoch = kDefaultEpoch + 3 * 86400;  // pulou um dia: zerada
  TEST_ASSERT_EQUAL(0, exStreakNow());
  onExerciseDay();  // recomeça do 1
  TEST_ASSERT_EQUAL(1, trainer.exStreak);
  TEST_ASSERT_EQUAL(2, trainer.bestExStreak);
  g_epoch = 0;  // sem hora: mostra o que está guardado
  TEST_ASSERT_EQUAL(1, exStreakNow());
  trainer.exStreak = 0;
  TEST_ASSERT_EQUAL(0, exStreakNow());
  g_epoch = kDefaultEpoch;
}

UT_CASE(exercicio_7_dias_ultra_e_14_dias_master) {
  resetQuest();
  const uint32_t d = dayOfT(kDefaultEpoch);
  trainer.exStreak = 6;
  trainer.lastExDay = d - 1;
  TEST_ASSERT_EQUAL(BALL_ULTRA, onExerciseDay());
  TEST_ASSERT_EQUAL(1, trainer.ultra);
  TEST_ASSERT_EQUAL(0, trainer.master);
  TEST_ASSERT_EQUAL_STRING("ULTRA BALL! 7 DIAS DE EXERCICIO", exerciseMsg(BALL_ULTRA).c_str());
  trainer.exStreak = 13;  // dia 14: Master no lugar da Ultra
  trainer.lastExDay = d - 1;
  TEST_ASSERT_EQUAL(BALL_MASTER, onExerciseDay());
  TEST_ASSERT_EQUAL(1, trainer.master);
  TEST_ASSERT_EQUAL(1, trainer.ultra);
  TEST_ASSERT_EQUAL_STRING("MASTER BALL! 14 DIAS DE EXERCICIO", exerciseMsg(BALL_MASTER).c_str());
  TEST_ASSERT_EQUAL(0, (int)exerciseMsg(-1).length());
  trainer.exStreak = 20;  // dia 21: Ultra de novo
  trainer.lastExDay = d - 1;
  TEST_ASSERT_EQUAL(BALL_ULTRA, onExerciseDay());
  trainer.exStreak = 27;  // dia 28: Master
  trainer.lastExDay = d - 1;
  TEST_ASSERT_EQUAL(BALL_MASTER, onExerciseDay());
  TEST_ASSERT_EQUAL(2, trainer.master);
}

UT_CASE(meta_de_passos_conta_como_dia_de_exercicio) {
  resetQuest();
  trainer.exStreak = 13;
  trainer.lastExDay = dayOfT(kDefaultEpoch) - 1;
  TEST_ASSERT_EQUAL(BALL_MASTER, onStepsGoal());
  TEST_ASSERT_EQUAL(1, trainer.master);
  TEST_ASSERT_EQUAL(1, trainer.ultra);  // a Ultra da meta de passos
  TEST_ASSERT_EQUAL(-1, onStepsGoal());  // mesmo dia: o dia já contou
}

UT_CASE(pokebola_por_tempo_a_cada_3_horas) {
  resetQuest();
  enc.active = true;  // um selvagem já esperando: a virada da hora não sorteia outro
  const uint32_t step = BALL_HOURS * 3600UL;
  const uint32_t t0 = (uint32_t)kDefaultEpoch;
  g_millis = 10000;
  TEST_ASSERT_EQUAL(step, nextBallIn());  // ainda não começou a contar
  questTick();  // primeira vez: começa a contar agora
  TEST_ASSERT_EQUAL(t0, trainer.ballClock);
  TEST_ASSERT_EQUAL(BALLS_START, trainer.balls);
  // quase 3 h: nada ainda
  g_millis += 2000;
  g_epoch = t0 + step - 60;
  questTick();
  TEST_ASSERT_EQUAL(BALLS_START, trainer.balls);
  TEST_ASSERT_EQUAL(60, nextBallIn());
  // 3 h: +1 Pokébola (sorteio 99: comum)
  g_millis += 2000;
  g_epoch = t0 + step;
  rolls({99});
  questTick();
  TEST_ASSERT_EQUAL(BALLS_START + 1, trainer.balls);
  TEST_ASSERT_EQUAL(t0 + step, trainer.ballClock);
  TEST_ASSERT_EQUAL(step, nextBallIn());
  // 6 h e 10 min: vem Great Ball (sorteio 0 < 20); os 10 min ficam para a próxima
  g_millis += 2000;
  g_epoch = t0 + 2 * step + 600;
  rolls({0});
  questTick();
  TEST_ASSERT_EQUAL(1, trainer.great);
  TEST_ASSERT_EQUAL(BALLS_START + 1, trainer.balls);
  TEST_ASSERT_EQUAL(t0 + 2 * step, trainer.ballClock);
  // relógio desligado por 6 h: chegam 2 de uma vez
  g_millis += 2000;
  g_epoch = t0 + 4 * step;
  rolls({99, 0});
  questTick();
  TEST_ASSERT_EQUAL(BALLS_START + 2, trainer.balls);
  TEST_ASSERT_EQUAL(2, trainer.great);
  // passou do tempo sem tick: a próxima já está pronta
  g_epoch = t0 + 5 * step + 1;
  TEST_ASSERT_EQUAL(0, nextBallIn());
  // dias desligado: no máximo BALL_CATCHUP, e volta a contar de agora
  g_millis += 2000;
  g_epoch = t0 + 10 * 86400;
  rolls({99, 99, 99, 99, 99, 99, 99, 99});
  questTick();
  TEST_ASSERT_EQUAL(BALLS_START + 2 + BALL_CATCHUP, trainer.balls);
  TEST_ASSERT_EQUAL(t0 + 10 * 86400, trainer.ballClock);
  // o relógio voltou no tempo: recomeça a contar
  TEST_ASSERT_EQUAL(BALLS_START + 2 + BALL_CATCHUP, trainer.balls);
  g_epoch = t0;
  TEST_ASSERT_EQUAL(step, nextBallIn());
  g_millis += 2000;
  questTick();
  TEST_ASSERT_EQUAL(t0, trainer.ballClock);
  // sem hora certa
  g_epoch = 0;
  TEST_ASSERT_EQUAL(step, nextBallIn());
  g_epoch = kDefaultEpoch;
}

UT_CASE(questinit_converte_treinador_do_formato_antigo) {
  resetQuest();
  struct {
    uint32_t balls, focusDone, focusMin, focusFail, tasksDone, caught;
    uint16_t streak, bestStreak;
    uint32_t lastFocusDay;
    uint8_t badges;
  } old = {12, 3, 75, 1, 9, 4, 2, 5, 20000, 7};
  saveBlob("/trainer.bin", 1, &old, sizeof(old));
  questInit();
  TEST_ASSERT_EQUAL(12, trainer.balls);
  TEST_ASSERT_EQUAL(3, trainer.focusDone);
  TEST_ASSERT_EQUAL(75, trainer.focusMin);
  TEST_ASSERT_EQUAL(1, trainer.focusFail);
  TEST_ASSERT_EQUAL(9, trainer.tasksDone);
  TEST_ASSERT_EQUAL(4, trainer.caught);
  TEST_ASSERT_EQUAL(2, trainer.streak);
  TEST_ASSERT_EQUAL(5, trainer.bestStreak);
  TEST_ASSERT_EQUAL(20000, trainer.lastFocusDay);
  TEST_ASSERT_EQUAL(7, trainer.badges);
  TEST_ASSERT_EQUAL(0, trainer.great);
  TEST_ASSERT_EQUAL(0, trainer.ballClock);
  Trainer again;  // já foi regravado no formato novo
  TEST_ASSERT_TRUE(loadBlob("/trainer.bin", 2, &again, sizeof(again)));
  TEST_ASSERT_EQUAL(12, again.balls);
}

// ---------- ginásios ----------

UT_CASE(valores_dos_ginasios_e_vitorias) {
  resetQuest();
  TEST_ASSERT_EQUAL(5, gymMinLv(0));
  TEST_ASSERT_EQUAL(26, gymMinLv(7));
  TEST_ASSERT_EQUAL(2, gymMinFocus(0));
  TEST_ASSERT_EQUAL(16, gymMinFocus(7));
  TEST_ASSERT_FALSE(gymWon(-1));
  TEST_ASSERT_FALSE(gymWon(GYM_COUNT));
  TEST_ASSERT_FALSE(gymWon(2));
  trainer.badges = 1 << 2;
  TEST_ASSERT_TRUE(gymWon(2));
}

UT_CASE(ginasio_so_abre_com_requisitos) {
  resetQuest();
  String why;
  TEST_ASSERT_FALSE(gymOpen(-1, &why));
  TEST_ASSERT_EQUAL_STRING("Ginásio inválido", why.c_str());
  TEST_ASSERT_FALSE(gymOpen(GYM_COUNT, nullptr));
  trainer.badges = 1;
  TEST_ASSERT_FALSE(gymOpen(0, &why));
  TEST_ASSERT_EQUAL_STRING("Insígnia já conquistada", why.c_str());
  TEST_ASSERT_FALSE(gymOpen(2, &why));
  TEST_ASSERT_EQUAL_STRING("Vença o ginásio anterior primeiro", why.c_str());
  trainer.badges = 1 | 2;
  addTeamMon("AAA", 4);
  TEST_ASSERT_FALSE(gymOpen(2, &why));  // ginásio 2 pede nível 11
  TEST_ASSERT_EQUAL_STRING("Precisa de um Pokémon nível 11 no time", why.c_str());
  findMon(team[0])->lv = 11;
  TEST_ASSERT_FALSE(gymOpen(2, &why));  // ginásio 2 pede 6 focos
  TEST_ASSERT_EQUAL_STRING("Precisa de 6 focos concluídos", why.c_str());
  trainer.focusDone = 6;
  TEST_ASSERT_TRUE(gymOpen(2, &why));
  TEST_ASSERT_EQUAL_STRING("", why.c_str());
  TEST_ASSERT_TRUE(gymOpen(2, nullptr));
}

// ---------- foco ----------

UT_CASE(tempo_restante_e_recompensa_do_foco) {
  resetQuest();
  TEST_ASSERT_EQUAL(0, focusRemaining());
  focus.active = true;
  focus.start = (uint32_t)kDefaultEpoch - 600;
  focus.minutes = 25;
  TEST_ASSERT_EQUAL(25 * 60 - 600, focusRemaining());
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  TEST_ASSERT_EQUAL(0, focusRemaining());  // já acabou
  TEST_ASSERT_EQUAL(35, focusRewardXp());   // 25 + 10
  focus.gym = 0;
  TEST_ASSERT_EQUAL(55, focusRewardXp());   // 25 + 30 de ginásio
}

UT_CASE(foco_comeca_com_regras_de_duracao_e_time) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  String err;
  rolls({0});
  TEST_ASSERT_FALSE(focusStart(30, -1, err));  // sem time
  TEST_ASSERT_EQUAL_STRING("Monte um time primeiro", err.c_str());
  addTeamMon("AAA", 5);
  TEST_ASSERT_FALSE(focusStart(4, -1, err));
  TEST_ASSERT_EQUAL_STRING("A duração precisa ficar entre 5 e 120 minutos", err.c_str());
  TEST_ASSERT_FALSE(focusStart(121, -1, err));
  g_epoch = 0;
  TEST_ASSERT_FALSE(focusStart(30, -1, err));
  TEST_ASSERT_EQUAL_STRING("Hora ainda não sincronizada", err.c_str());
  g_epoch = kDefaultEpoch;
  rolls({0});
  TEST_ASSERT_TRUE(focusStart(30, -1, err));
  TEST_ASSERT_TRUE(focus.active);
  TEST_ASSERT_EQUAL(30, focus.minutes);
  TEST_ASSERT_EQUAL(-1, focus.gym);
  TEST_ASSERT_EQUAL(findMon(team[0])->uid, focus.uid);
  TEST_ASSERT_FALSE(focusStart(30, -1, err));  // já tem um foco
  TEST_ASSERT_EQUAL_STRING("Já existe um foco em andamento", err.c_str());
}

UT_CASE(foco_de_ginasio_usa_a_batalha_do_lider) {
  resetQuest();
  addTeamMon("AAA", 5);
  String err;
  TEST_ASSERT_FALSE(focusStart(30, 0, err));  // ginásio 0: só 2 focos e nível 5
  TEST_ASSERT_EQUAL_STRING("Precisa de 2 focos concluídos", err.c_str());
  trainer.focusDone = 2;
  rolls({42});
  TEST_ASSERT_TRUE(focusStart(30, 0, err));
  TEST_ASSERT_EQUAL(GYM_MINUTES, focus.minutes);
  TEST_ASSERT_EQUAL(0, focus.gym);
  TEST_ASSERT_EQUAL(gymMinLv(0) + 2, focus.foeLv);
  // o líder é um evoluído do tipo do ginásio, sorteado pelo painel
  TEST_ASSERT_EQUAL(TIER_EVOLVED, focus.tier);
  TEST_ASSERT_TRUE(focus.force);
  TEST_ASSERT_EQUAL(1, focus.wx);
  TEST_ASSERT_EQUAL_STRING(GYM_TYPES[0], focus.type);
  TEST_ASSERT_EQUAL(42u, focus.seed);
  TEST_ASSERT_EQUAL_STRING("", focus.foe);
}

UT_CASE(desistir_desmaia_o_pokemon_e_mantem_a_sequencia) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  String err;
  rolls({2, 99, 1, 7});
  TEST_ASSERT_TRUE(focusStart(30, -1, err));
  trainer.streak = 3;
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 1;
  focusStop();  // desistiu logo no começo
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_EQUAL(1, trainer.focusFail);
  TEST_ASSERT_EQUAL(3, trainer.streak);  // a sequência continua
  TEST_ASSERT_EQUAL(3, streakNow());
  TEST_ASSERT_EQUAL(0u, m->xp);
  TEST_ASSERT_EQUAL(BALLS_START, trainer.balls);  // sem Pokébola
  focusStop();  // sem foco: nada
  TEST_ASSERT_EQUAL(1, trainer.focusFail);
  // vencer depois de desistir no mesmo dia continua a sequência
  rolls({2, 99, 1, 7});
  TEST_ASSERT_TRUE(focusStart(30, -1, err));
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focusStop();
  TEST_ASSERT_EQUAL(4, trainer.streak);
}

UT_CASE(desistir_apaga_o_gif_do_adversario_revelado) {
  resetQuest();
  Mon* m = addTeamMon("AAA", 5);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch;
  focus.minutes = 30;
  strcpy(focus.foe, "onix");
  putGif("onix");
  focusStop();
  TEST_ASSERT_FALSE(hasGif("onix"));
  // adversário que é espécie salva: o GIF fica
  focus.active = true;
  strcpy(focus.foe, "AAA");
  putGif("AAA");
  focusStop();
  TEST_ASSERT_TRUE(hasGif("AAA"));
  // adversário que é o selvagem esperando captura: o GIF fica
  enc.active = true;
  strcpy(enc.sp, "onix");
  focus.active = true;
  strcpy(focus.foe, "onix");
  putGif("onix");
  focusStop();
  TEST_ASSERT_TRUE(hasGif("onix"));
  // há outro selvagem esperando: o GIF do adversário sai
  strcpy(enc.sp, "zubat");
  focus.active = true;
  focusStop();
  TEST_ASSERT_FALSE(hasGif("onix"));
}

UT_CASE(vitoria_contra_especie_salva_marca_vista_uma_vez) {
  resetQuest();
  Mon* m = addTeamMon("AAA", 5);
  upsertSpecies("BBB", "FOG");
  for (int k = 0; k < 2; k++) {  // a segunda vez a espécie já está vista
    enc = Encounter();
    focus.active = true;
    focus.uid = m->uid;
    focus.start = (uint32_t)kDefaultEpoch - 3600;
    focus.minutes = 30;
    focus.gym = -1;
    strcpy(focus.foe, "BBB");
    focusStop();
    TEST_ASSERT_TRUE(enc.active);
    TEST_ASSERT_EQUAL(DEX_SEEN, findSpecies("BBB")->dex & DEX_SEEN);
  }
}

UT_CASE(lendario_e_mais_dificil_de_capturar) {
  resetQuest();
  addTeamMon("AAA", 10);
  enc.active = true;
  enc.lv = 10;
  enc.tier = TIER_LEGEND;
  TEST_ASSERT_EQUAL(10, catchChance(BALL_POKE));    // 40 - 30
  TEST_ASSERT_EQUAL(40, catchChance(BALL_ULTRA));
  TEST_ASSERT_EQUAL(100, catchChance(BALL_MASTER));
  enc.lv = 1;
  findMon(team[0])->lv = 60;
  TEST_ASSERT_EQUAL(60, catchChance(BALL_POKE));    // teto de 60 para lendários
  enc.lv = 60;
  findMon(team[0])->lv = 1;
  TEST_ASSERT_EQUAL(5, catchChance(BALL_POKE));     // piso de 5
}

UT_CASE(recomecar_jornada_apaga_gifs_de_selvagem_e_adversario) {
  resetQuest();
  Mon* m = addTeamMon("AAA", 5);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch;
  focus.minutes = 30;
  strcpy(focus.foe, "onix");
  putGif("onix");
  enc.active = true;
  strcpy(enc.sp, "zubat");
  putGif("zubat");
  TEST_ASSERT_NOT_NULL(resetJourney("AAA"));
  TEST_ASSERT_FALSE(hasGif("onix"));
  TEST_ASSERT_FALSE(hasGif("zubat"));
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(desistir_sem_pokemon_no_pc_usa_nome_generico) {
  resetQuest();
  focus.active = true;
  focus.uid = 555;
  focus.start = (uint32_t)kDefaultEpoch;
  focus.minutes = 30;
  focusStop();
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_EQUAL(1, trainer.focusFail);
}

UT_CASE(foco_vencido_ao_desistir_conta_como_vitoria) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focus.foeLv = 4;
  focus.gym = -1;
  focusStop();
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_EQUAL(0, trainer.focusFail);
  TEST_ASSERT_EQUAL(1, trainer.focusDone);
  TEST_ASSERT_TRUE(m->total >= 40u);  // 30 minutos + 10 de bônus
}

UT_CASE(vitoria_registra_sequencia_e_encontro_do_adversario) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  // primeira vitória: sequência 1, melhor 1, Pokébola +1, adversário vira encontro
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focus.foeLv = 4;
  focus.gym = -1;
  focusStop();
  TEST_ASSERT_EQUAL(1, trainer.streak);
  TEST_ASSERT_EQUAL(1, trainer.bestStreak);
  TEST_ASSERT_EQUAL(BALLS_START + 1, trainer.balls);
  TEST_ASSERT_EQUAL(1, trainer.great);  // foco de 30 min: mais uma Great Ball
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL(ENC_FOCUS, enc.src);
  TEST_ASSERT_EQUAL(4, enc.lv);
  // no mesmo dia, a sequência não sobe de novo
  enc.active = false;
  focus.active = true;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focusStop();
  TEST_ASSERT_EQUAL(1, trainer.streak);
  TEST_ASSERT_EQUAL(2, trainer.focusDone);
}

UT_CASE(vitoria_de_dia_seguinte_soma_a_sequencia) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  trainer.streak = 2;
  trainer.bestStreak = 5;
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 1;  // ontem
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focusStop();
  TEST_ASSERT_EQUAL(3, trainer.streak);
  TEST_ASSERT_EQUAL(5, trainer.bestStreak);
}

UT_CASE(vitoria_depois_de_um_dia_de_folga_recomeca_a_sequencia) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  trainer.streak = 7;
  trainer.bestStreak = 7;
  trainer.lastFocusDay = dayOfT(kDefaultEpoch) - 4;  // faz dias
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focusStop();
  TEST_ASSERT_EQUAL(1, trainer.streak);
  TEST_ASSERT_EQUAL(7, trainer.bestStreak);
}

UT_CASE(vitoria_com_sequencia_zerada_no_mesmo_dia_comeca_de_um) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  trainer.streak = 0;
  trainer.lastFocusDay = dayOfT(kDefaultEpoch);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focusStop();
  TEST_ASSERT_EQUAL(1, trainer.streak);
}

UT_CASE(vitoria_de_ginasio_da_insignia_e_nao_gera_encontro) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 1);  // 80 XP (50 + 30 de ginásio) sobem o nível: sem mensagem de subida
  trainer.focusDone = 2;
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = GYM_MINUTES;
  focus.gym = 0;
  strcpy(focus.foe, "AAA");
  focus.foeLv = 7;
  focusStop();
  TEST_ASSERT_TRUE(m->lv >= 2);
  TEST_ASSERT_EQUAL(1, trainer.badges & 1);
  TEST_ASSERT_EQUAL(BALLS_START + 3, trainer.balls);
  TEST_ASSERT_EQUAL(1, trainer.ultra);  // ginásio dá Ultra Ball; Master só pela sequência de exercício
  TEST_ASSERT_EQUAL(0, trainer.master);
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(vitoria_com_encontro_ja_ativo_nao_troca_o_selvagem) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  enc.active = true;
  strcpy(enc.sp, "BBB");
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focusStop();
  TEST_ASSERT_EQUAL_STRING("BBB", enc.sp);
}

UT_CASE(vitoria_sem_relogio_nao_cria_encontro) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  // hora zerada: o foco "já acabou" (início 0), mas sem relógio não há encontro
  focus.active = true;
  focus.uid = m->uid;
  focus.start = 0;
  focus.minutes = 0;
  g_epoch = 0;
  focusStop();
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_FALSE(enc.active);
  TEST_ASSERT_EQUAL(1, trainer.focusDone);
}

UT_CASE(vitoria_sem_pokemon_no_pc_nao_da_xp) {
  resetQuest();
  focus.active = true;
  focus.uid = 999;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focusStop();
  TEST_ASSERT_EQUAL(1, trainer.focusDone);
  TEST_ASSERT_EQUAL(30, trainer.focusMin);
}

UT_CASE(vitoria_que_sobe_de_nivel_mostra_o_nome) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 1);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;  // 40 XP: sobe do nível 1
  strcpy(focus.foe, "AAA");
  focusStop();
  TEST_ASSERT_TRUE(m->lv >= 2);
  TEST_ASSERT_EQUAL(1, trainer.focusDone);
}

// ---------- jornada ----------

UT_CASE(recomecar_jornada_apaga_o_pc_e_sorteia_o_inicial) {
  resetQuest();
  String err;
  TEST_ASSERT_NULL(resetJourney(nullptr));  // sem espécies
  upsertSpecies("AAA", "NOR");
  upsertSpecies("BBB", "FOG");
  addTeamMon("AAA", 9);
  addPcMon("BBB", 3);
  trainer.badges = 7;
  trainer.balls = 40;
  findSpecies("AAA")->dex = DEX_SEEN | DEX_CAUGHT;
  TEST_ASSERT_NULL(resetJourney("NAO"));  // espécie desconhecida
  rolls({1});  // sorteio 1 % 2 = 1 → BBB
  Mon* novo = resetJourney(nullptr);
  TEST_ASSERT_NOT_NULL(novo);
  TEST_ASSERT_EQUAL_STRING("BBB", novo->sp);
  TEST_ASSERT_EQUAL(1, monCount);
  TEST_ASSERT_EQUAL(1, teamCount);
  TEST_ASSERT_EQUAL(novo->uid, team[0]);
  TEST_ASSERT_EQUAL(0, trainer.badges);
  TEST_ASSERT_EQUAL(BALLS_START, trainer.balls);
  TEST_ASSERT_EQUAL(0, findSpecies("AAA")->dex);
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(recomecar_com_especie_escolhida) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* novo = resetJourney("AAA");
  TEST_ASSERT_NOT_NULL(novo);
  TEST_ASSERT_EQUAL_STRING("AAA", novo->sp);
  TEST_ASSERT_EQUAL(1, novo->lv);
}

// ---------- relógio ----------

UT_CASE(tick_respeita_intervalo_de_um_segundo_e_hora_sincronizada) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 5);
  g_millis = 5000;
  g_epoch = 0;  // sem hora: não faz nada
  questTick();
  g_epoch = kDefaultEpoch;
  g_millis = 5500;  // menos de 1 s desde a última vez: ignora
  questTick();
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(tick_termina_foco_e_encontro_vencidos) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  Mon* m = addTeamMon("AAA", 5);
  focus.active = true;
  focus.uid = m->uid;
  focus.start = (uint32_t)kDefaultEpoch - 3600;
  focus.minutes = 30;
  strcpy(focus.foe, "AAA");
  focus.foeLv = 4;
  g_millis = 100000;
  g_epoch = kDefaultEpoch;
  rolls({99, 99});  // a virada de hora não acha encontro
  questTick();
  TEST_ASSERT_FALSE(focus.active);
  TEST_ASSERT_EQUAL(1, trainer.focusDone);
  TEST_ASSERT_EQUAL(ENC_FOCUS, enc.src);  // o adversário virou encontro
  TEST_ASSERT_TRUE(enc.active);
  // o encontro do foco tem 60 minutos; passado esse tempo, ele some
  enc.until = kDefaultEpoch - 1;
  g_millis += 2000;
  questTick();
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(tick_sorteia_encontro_na_virada_da_hora_so_das_8_as_21) {
  resetQuest();
  upsertSpecies("AAA", "NOR");
  addTeamMon("AAA", 5);
  // primeira leitura: guarda a hora (12h) e não sorteia (99 não entra)
  g_millis = 10000;
  g_epoch = kDefaultEpoch;
  rolls({99});
  questTick();
  TEST_ASSERT_FALSE(enc.active);
  // 9h da manhã: virada dentro da janela → sorteia (0 < 15 → encontro)
  g_millis += 2000;
  g_epoch = kDefaultEpoch - 3 * kHour;
  rolls({0, 0, 0});
  questTick();
  TEST_ASSERT_TRUE(enc.active);
  TEST_ASSERT_EQUAL(ENC_RANDOM, enc.src);
  encounterRun();
  // 23h: fora da janela → não sorteia, mesmo com a sorte de 0
  g_millis += 2000;
  g_epoch = kDefaultEpoch + 11 * kHour;
  rolls({0, 0, 2});
  questTick();
  TEST_ASSERT_FALSE(enc.active);
  // mesma hora: não sorteia de novo
  g_millis += 2000;
  rolls({0, 0, 2});
  questTick();
  TEST_ASSERT_FALSE(enc.active);
  // 7h: virada fora da janela (antes das 8h)
  g_millis += 2000;
  g_epoch = kDefaultEpoch - 5 * kHour;
  rolls({99});
  questTick();
  TEST_ASSERT_FALSE(enc.active);
}

UT_CASE(tick_fica_em_silencio_sem_hora_ou_dentro_do_intervalo) {
  resetQuest();
  g_millis = 50000;
  g_epoch = 0;
  questTick();  // sem hora: nem guarda a hora
  g_epoch = kDefaultEpoch;
  g_millis = 60000;
  rolls({99});
  questTick();
  TEST_ASSERT_FALSE(focus.active);
  // foco ativo ainda no meio do tempo: não termina
  focus.active = true;
  focus.start = (uint32_t)kDefaultEpoch;
  focus.minutes = 30;
  g_millis = 62000;
  questTick();
  TEST_ASSERT_TRUE(focus.active);
}
