// game.cpp: XP e nível, clima que combina com o tipo, XP de clima por hora, passos e atividades.
#include "../common/harness.h"
#include "../../src/app.h"

// Mundo de teste: espécies e Pokémon limpos a cada caso.
static void clearWorld() {
  speciesCount = 0;
  monCount = 0;
  teamCount = 0;
}

static Mon* addMonLv(const char* sp, uint16_t lv) {
  if (!findSpecies(sp)) upsertSpecies(sp, "NOR");
  Mon* m = addMon(sp);
  if (m) m->lv = lv;
  return m;
}

static Mon* addTeam(const char* sp, const char* type, uint16_t lv) {
  if (!findSpecies(sp)) upsertSpecies(sp, type);
  Mon* m = addMon(sp);
  if (m) {
    m->lv = lv;
    team[teamCount++] = m->uid;
  }
  return m;
}

static void setWx(bool ok, int code, float temp, bool isDay) {
  wx.ok = ok;
  wx.code = code;
  wx.temp = temp;
  wx.isDay = isDay;
  wx.at = g_millis;
}

UT_CASE(xp_necessario_cresce_com_o_nivel) {
  TEST_ASSERT_EQUAL_UINT32(20, needXp(1));
  TEST_ASSERT_EQUAL_UINT32(200, needXp(10));
}

UT_CASE(award_mon_sem_pokemon_nao_faz_nada) {
  TEST_ASSERT_FALSE(awardMon(nullptr, 50));
}

UT_CASE(award_mon_sobe_de_nivel_e_sobra_xp) {
  Mon m;
  memset(&m, 0, sizeof(m));
  m.lv = 1;
  m.xp = 10;
  TEST_ASSERT_FALSE(awardMon(&m, 5));  // 15 < 20: sem nível
  TEST_ASSERT_EQUAL(1, m.lv);
  TEST_ASSERT_EQUAL(15, m.xp);
  // 15 + 30 = 45: nível 1 (pede 20) vira 2 e sobram 25; nível 2 pede 40, então para aí
  TEST_ASSERT_TRUE(awardMon(&m, 30));
  TEST_ASSERT_EQUAL(2, m.lv);
  TEST_ASSERT_EQUAL(25, m.xp);
  TEST_ASSERT_EQUAL(35, m.total);
}

UT_CASE(award_mon_subiu_varios_niveis_de_uma_vez) {
  Mon m;
  memset(&m, 0, sizeof(m));
  m.lv = 1;
  // nível 1 pede 20, nível 2 pede 40, nível 3 pede 60: 120 de XP passa de 1 para 4 (sobra 0)
  TEST_ASSERT_TRUE(awardMon(&m, 120));
  TEST_ASSERT_EQUAL(4, m.lv);
  TEST_ASSERT_EQUAL(120, m.total);
  TEST_ASSERT_EQUAL(0, m.xp);
}

UT_CASE(award_mon_no_nivel_maximo_nao_sobe_mais) {
  Mon m;
  memset(&m, 0, sizeof(m));
  m.lv = 0xFFFF;
  TEST_ASSERT_FALSE(awardMon(&m, 100000));
  TEST_ASSERT_EQUAL(0xFFFF, m.lv);
}

UT_CASE(award_team_conta_quem_subiu_e_ignora_uid_inexistente) {
  clearWorld();
  Mon* a = addTeam("PIKA", "ELE", 1);
  addTeam("PSY", "PSI", 1);
  team[teamCount++] = 4000;  // uid que não existe no PC: pula
  int ups = awardTeam(20);   // 20 XP sobe os dois de nível 1
  TEST_ASSERT_EQUAL(2, ups);
  TEST_ASSERT_EQUAL(2, a->lv);
  // ninguém sobe com 1 XP
  TEST_ASSERT_EQUAL(0, awardTeam(1));
}

UT_CASE(time_do_nivel_do_time_e_pokemon_da_hora) {
  clearWorld();
  TEST_ASSERT_NULL(currentMon(3));  // time vazio
  Mon* a = addTeam("AAA", "NOR", 5);
  Mon* b = addTeam("BBB", "NOR", 9);
  TEST_ASSERT_EQUAL_PTR(a, currentMon(0));
  TEST_ASSERT_EQUAL_PTR(b, currentMon(1));
  TEST_ASSERT_EQUAL_PTR(a, currentMon(2));
  TEST_ASSERT_EQUAL_PTR(b, currentMon(3));
}

UT_CASE(tipo_combina_com_o_clima_fogo_eletrico_fantasma) {
  setWx(true, 0, 30, true);
  TEST_ASSERT_TRUE(weatherMatches("FOG", 12));   // 28 °C ou mais
  setWx(true, 0, 27, true);
  TEST_ASSERT_FALSE(weatherMatches("FOG", 12));
  setWx(true, 95, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("ELE", 12));   // tempestade
  setWx(true, 94, 20, true);
  TEST_ASSERT_FALSE(weatherMatches("ELE", 12));
  setWx(true, 0, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("FAN", 20));   // noite: 18h às 6h
  TEST_ASSERT_TRUE(weatherMatches("FAN", 3));
  TEST_ASSERT_FALSE(weatherMatches("FAN", 12));
}

UT_CASE(tipo_combina_com_o_clima_psiquico_normal_agua_planta_gelo) {
  setWx(true, 0, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("PSI", 12));   // céu limpo (0 ou 1)
  setWx(true, 1, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("PSI", 12));
  setWx(true, 2, 20, true);
  TEST_ASSERT_FALSE(weatherMatches("PSI", 12));
  setWx(true, 3, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("NOR", 12));   // nublado
  setWx(true, 45, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("NOR", 12));   // névoa
  setWx(true, 48, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("NOR", 12));
  setWx(true, 0, 20, true);
  TEST_ASSERT_FALSE(weatherMatches("NOR", 12));
  // chuva: códigos 51..67 e 80..82
  setWx(true, 61, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("AGU", 12));
  setWx(true, 50, 20, true);
  TEST_ASSERT_FALSE(weatherMatches("AGU", 12));
  setWx(true, 70, 20, true);
  TEST_ASSERT_FALSE(weatherMatches("AGU", 12));
  setWx(true, 80, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("AGU", 12));
  setWx(true, 83, 20, true);
  TEST_ASSERT_FALSE(weatherMatches("AGU", 12));
  // planta: chuva, ou sol de dia (0 ou 1 com dia)
  setWx(true, 61, 20, false);
  TEST_ASSERT_TRUE(weatherMatches("PLA", 12));
  setWx(true, 0, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("PLA", 12));
  setWx(true, 0, 20, false);
  TEST_ASSERT_FALSE(weatherMatches("PLA", 12));  // sol de noite não conta
  setWx(true, 2, 20, true);
  TEST_ASSERT_FALSE(weatherMatches("PLA", 12));
  setWx(true, 2, 20, true);
  TEST_ASSERT_TRUE(weatherMatches("NOR", 12));   // parcialmente nublado (código 2)
  // gelo: 15 °C ou menos
  setWx(true, 0, 15, true);
  TEST_ASSERT_TRUE(weatherMatches("GEL", 12));
  setWx(true, 0, 16, true);
  TEST_ASSERT_FALSE(weatherMatches("GEL", 12));
  // tipo desconhecido nunca combina; sem clima nenhum também não
  setWx(true, 0, 30, true);
  TEST_ASSERT_FALSE(weatherMatches("XXX", 12));
  setWx(false, 0, 30, true);
  TEST_ASSERT_FALSE(weatherMatches("FOG", 12));
}

UT_CASE(nome_do_tipo_em_portugues) {
  TEST_ASSERT_EQUAL_STRING("FOGO", typeLabel("FOG"));
  TEST_ASSERT_EQUAL_STRING("ELETRICO", typeLabel("ELE"));
  TEST_ASSERT_EQUAL_STRING("FANTASMA", typeLabel("FAN"));
  TEST_ASSERT_EQUAL_STRING("PSIQUICO", typeLabel("PSI"));
  TEST_ASSERT_EQUAL_STRING("AGUA", typeLabel("AGU"));
  TEST_ASSERT_EQUAL_STRING("PLANTA", typeLabel("PLA"));
  TEST_ASSERT_EQUAL_STRING("GELO", typeLabel("GEL"));
  TEST_ASSERT_EQUAL_STRING("NORMAL", typeLabel("NOR"));
  TEST_ASSERT_EQUAL_STRING("NORMAL", typeLabel("???"));
}

// ---------- XP de clima (uma vez por hora, 30 min de combinação) ----------
// Cada caso usa uma hora própria (base alinhada a 3600 s), para o estado do módulo começar limpo.
static const time_t kHourA = kDefaultEpoch - (kDefaultEpoch % 3600);

UT_CASE(xp_de_clima_sem_relogio_ou_mesmo_minuto_nao_faz_nada) {
  clearWorld();
  Mon* mon = nullptr;
  bool up = true;
  g_epoch = 0;  // hora não sincronizada
  TEST_ASSERT_EQUAL(0, weatherTick(&mon, &up));
  TEST_ASSERT_NULL(mon);
  TEST_ASSERT_FALSE(up);
  g_epoch = kHourA + 3600 * 40;
  (void)weatherTick(&mon, &up);
  TEST_ASSERT_EQUAL(0, weatherTick(&mon, &up));  // mesmo minuto: nada
}

UT_CASE(xp_de_clima_sem_time_so_grava_a_hora) {
  clearWorld();
  Mon* mon = nullptr;
  bool up = false;
  g_epoch = kHourA + 3600 * 41 + 60;
  TEST_ASSERT_EQUAL(0, weatherTick(&mon, &up));
  TEST_ASSERT_NULL(mon);
  TEST_ASSERT_TRUE(fs_has("/hour.bin"));  // a hora mudou: grava mesmo sem Pokémon
}

UT_CASE(xp_de_clima_paga_5_xp_depois_de_30_minutos_combinando) {
  clearWorld();
  Mon* fire = addTeam("CHAR", "FOG", 1);
  setWx(true, 0, 31, true);   // 31 °C: fogo combina
  Mon* mon = nullptr;
  bool up = false;
  int paidAt = -1;
  for (int i = 0; i < 30; i++) {
    g_epoch = kHourA + 3600 * 42 + 60 * i;
    int xp = weatherTick(&mon, &up);
    if (xp) {
      TEST_ASSERT_EQUAL(5, xp);
      paidAt = i;
    }
  }
  TEST_ASSERT_EQUAL(29, paidAt);  // o 30º minuto de combinação paga
  TEST_ASSERT_EQUAL_PTR(fire, mon);
  TEST_ASSERT_FALSE(up);
  TEST_ASSERT_EQUAL(5, fire->total);
  // na mesma hora não paga de novo
  g_epoch = kHourA + 3600 * 42 + 60 * 31;
  TEST_ASSERT_EQUAL(0, weatherTick(&mon, &up));
}

UT_CASE(xp_de_clima_pode_subir_de_nivel) {
  clearWorld();
  Mon* fire = addTeam("CHAR", "FOG", 1);
  fire->xp = 18;  // +5 = 23 >= 20: sobe para o nível 2
  setWx(true, 0, 31, true);
  Mon* mon = nullptr;
  bool up = false;
  int xp = 0;
  for (int i = 0; i < 40 && !xp; i++) {
    g_epoch = kHourA + 3600 * 43 + 60 * i;
    xp = weatherTick(&mon, &up);
  }
  TEST_ASSERT_EQUAL(5, xp);
  TEST_ASSERT_TRUE(up);
  TEST_ASSERT_EQUAL(2, fire->lv);
}

UT_CASE(xp_de_clima_clima_velho_ou_tipo_errado_nao_conta) {
  clearWorld();
  addTeam("PIKA", "ELE", 1);
  setWx(true, 0, 31, true);  // elétrico com céu limpo: não combina
  Mon* mon = nullptr;
  bool up = false;
  for (int i = 0; i < 35; i++) {
    g_epoch = kHourA + 3600 * 44 + 60 * i;
    TEST_ASSERT_EQUAL(0, weatherTick(&mon, &up));
  }
  // clima sem dados também não conta (wx.ok falso)
  clearWorld();
  addTeam("CHAR", "FOG", 1);
  setWx(false, 0, 31, true);
  for (int i = 0; i < 35; i++) {
    g_epoch = kHourA + 3600 * 45 + 60 * i;
    TEST_ASSERT_EQUAL(0, weatherTick(&mon, &up));
  }
  // clima com mais de 45 min de idade não conta
  clearWorld();
  addTeam("CHAR", "FOG", 1);
  setWx(true, 0, 31, true);
  wx.at = 0;
  g_millis = 46UL * 60 * 1000;
  for (int i = 0; i < 35; i++) {
    g_epoch = kHourA + 3600 * 46 + 60 * i;
    TEST_ASSERT_EQUAL(0, weatherTick(&mon, &up));
  }
  g_millis = 0;
}

UT_CASE(xp_de_clima_troca_de_pokemon_recomeca_a_contagem) {
  clearWorld();
  Mon* a = addTeam("CHAR", "FOG", 1);   // combina com sol forte
  Mon* b = addTeam("SQUI", "AGU", 1);   // não combina (sem chuva)
  setWx(true, 0, 31, true);
  Mon* mon = nullptr;
  bool up = false;
  int paidAt = -1;
  // minutos 0..9: o de fogo está na tela (10 minutos combinando)
  team[0] = a->uid; teamCount = 1;
  for (int i = 0; i < 10; i++) { g_epoch = kHourA + 3600 * 47 + 60 * i; (void)weatherTick(&mon, &up); }
  // minutos 10..19: o aquático entra na tela e a contagem do de fogo some
  team[0] = b->uid;
  for (int i = 10; i < 20; i++) { g_epoch = kHourA + 3600 * 47 + 60 * i; (void)weatherTick(&mon, &up); }
  // minutos 20..49: o de fogo volta. Sem reinício, pagaria no minuto 39 (10 + 30); com reinício, no 49.
  team[0] = a->uid;
  for (int i = 20; i < 50; i++) {
    g_epoch = kHourA + 3600 * 47 + 60 * i;
    if (weatherTick(&mon, &up)) paidAt = i;
  }
  TEST_ASSERT_EQUAL(49, paidAt);
  TEST_ASSERT_EQUAL(5, a->total);
  TEST_ASSERT_EQUAL(0, b->total);
}

// ---------- passos ----------
UT_CASE(passos_do_dia_guardam_o_que_foi_pago) {
  clearWorld();
  stepsInit();  // sem arquivo: tudo zerado
  TEST_ASSERT_EQUAL(0, stepsSt.paid);
  g_epoch = kDefaultEpoch;  // 2026-06-15 12:00 BRT
  StepsState s;
  memset(&s, 0, sizeof(s));
  Activity a;
  memset(&a, 0, sizeof(a));
  a.steps = 1200;
  bool goal = true;
  int xp = stepsXp(a, s, &goal);
  TEST_ASSERT_EQUAL(2, xp);          // 1200 passos = 2 XP
  TEST_ASSERT_FALSE(goal);           // meta de 10 mil ainda não
  TEST_ASSERT_EQUAL(1200, s.paid);
  TEST_ASSERT_EQUAL_STRING("2026-06-15", s.day);
  // o total do dia chega de novo: paga só a diferença
  a.steps = 1700;
  xp = stepsXp(a, s, &goal);
  TEST_ASSERT_EQUAL(1, xp);
  TEST_ASSERT_EQUAL(1700, s.paid);
  // meta do dia: passa de 10 mil, marca a meta uma vez
  a.steps = 10000;
  xp = stepsXp(a, s, &goal);
  TEST_ASSERT_TRUE(goal);
  TEST_ASSERT_TRUE(s.goal);
  a.steps = 10500;
  xp = stepsXp(a, s, &goal);
  TEST_ASSERT_FALSE(goal);  // já foi marcada
  TEST_ASSERT_EQUAL(1, xp); // 10500 vs 10000 pagos: +1 XP (10500/500 - 10000/500)
}

UT_CASE(passos_com_data_antiga_ou_com_teto_e_queda) {
  g_epoch = kDefaultEpoch;  // hoje = 2026-06-15
  StepsState s;
  memset(&s, 0, sizeof(s));
  strcpy(s.day, "2026-06-15");
  s.paid = 9000;
  s.last = 9000;
  Activity a;
  memset(&a, 0, sizeof(a));
  bool goal = false;
  // linha de dia antigo chega atrasada: vale 0 e não muda o dia guardado
  strcpy(a.date, "2026-06-01");
  a.steps = 5000;
  TEST_ASSERT_EQUAL(0, stepsXp(a, s, &goal));
  TEST_ASSERT_EQUAL_STRING("2026-06-15", s.day);
  // total menor que o já pago (o Notion reduziu): nunca dá XP negativo
  strcpy(a.date, "2026-06-15");
  a.steps = 4000;
  TEST_ASSERT_EQUAL(0, stepsXp(a, s, &goal));
  TEST_ASSERT_EQUAL(9000, s.paid);
  // teto de 20 mil passos por dia: 50 mil conta como 20 mil ((20000-9000)/500 = 22 XP)
  a.steps = 50000;
  TEST_ASSERT_EQUAL(22, stepsXp(a, s, &goal));
  TEST_ASSERT_EQUAL(20000, s.paid);
  // linha sem data: vale "hoje" (o mesmo dia guardado); 600 passos não passam dos 20 mil pagos
  memset(&a, 0, sizeof(a));
  a.steps = 600;
  TEST_ASSERT_EQUAL(0, stepsXp(a, s, &goal));
  // o dia seguinte de verdade reinicia tudo
  memset(&a, 0, sizeof(a));
  strcpy(a.date, "2026-06-16");
  a.steps = 1000;
  TEST_ASSERT_EQUAL(2, stepsXp(a, s, &goal));
  TEST_ASSERT_EQUAL_STRING("2026-06-16", s.day);
}

UT_CASE(passos_salvam_e_carregam_do_arquivo) {
  StepsState s;
  memset(&s, 0, sizeof(s));
  strcpy(s.day, "2026-06-15");
  s.paid = 777;
  s.last = 800;
  s.goal = true;
  stepsSt = s;
  stepsSave();
  memset(&stepsSt, 0, sizeof(stepsSt));
  stepsInit();  // lê o arquivo gravado
  TEST_ASSERT_EQUAL_STRING("2026-06-15", stepsSt.day);
  TEST_ASSERT_EQUAL(777, stepsSt.paid);
  TEST_ASSERT_EQUAL(800, stepsToday());  // dia de hoje confere
  g_epoch = 0;
  TEST_ASSERT_EQUAL(0, stepsToday());    // sem relógio: zero
}

UT_CASE(passos_do_dia_anterior_nao_contam_hoje) {
  stepsSt = StepsState();
  strcpy(stepsSt.day, "2026-06-14");
  stepsSt.last = 5000;
  TEST_ASSERT_EQUAL(0, stepsToday());
}

UT_CASE(passos_inicial_com_nome_grande_e_arquivo_estragado) {
  fs_put("/steps.bin", "lixo");  // formato errado: zera
  stepsInit();
  TEST_ASSERT_EQUAL(0, stepsSt.paid);
  TEST_ASSERT_EQUAL(0, stepsSt.day[0]);
}

UT_CASE(passos_do_time_dao_bonus_so_na_meta_para_planta_e_fantasma) {
  clearWorld();
  addTeam("BULB", "PLA", 1);
  addTeam("GAST", "FAN", 1);
  addTeam("CHAR", "FOG", 1);
  team[teamCount++] = 4001;  // uid inexistente: pula
  // com meta: +10 extra para Planta e Fantasma; 20 XP sobe os dois de nível 1
  TEST_ASSERT_EQUAL(2, awardSteps(10, true));
  TEST_ASSERT_EQUAL(20, findMon(team[0])->total);
  TEST_ASSERT_EQUAL(20, findMon(team[1])->total);
  TEST_ASSERT_EQUAL(10, findMon(team[2])->total);
  // sem meta: todos só o normal; o de fogo passa de 10 para 20 e sobe de nível
  TEST_ASSERT_EQUAL(1, awardSteps(10, false));
  TEST_ASSERT_EQUAL(30, findMon(team[0])->total);
  TEST_ASSERT_EQUAL(30, findMon(team[1])->total);
  TEST_ASSERT_EQUAL(20, findMon(team[2])->total);
}

// ---------- atividades ----------
UT_CASE(atividades_validas_e_xp_pelo_tempo) {
  TEST_ASSERT_TRUE(validActivity("Academia"));
  TEST_ASSERT_TRUE(validActivity("Outro"));
  TEST_ASSERT_FALSE(validActivity("Xadrez"));
  TEST_ASSERT_TRUE(isExercise("Corrida"));
  TEST_ASSERT_FALSE(isExercise("Outro"));  // "Outro" não conta na sequência de exercício
  TEST_ASSERT_FALSE(isExercise("Xadrez"));
  // 2 min = 1 XP, entre 5 e 60; sem duração vale 30
  TEST_ASSERT_EQUAL(30, activityXp(0));
  TEST_ASSERT_EQUAL(30, activityXp(-3));
  TEST_ASSERT_EQUAL(5, activityXp(4));
  TEST_ASSERT_EQUAL(10, activityXp(20));
  TEST_ASSERT_EQUAL(60, activityXp(200));
  TEST_ASSERT_EQUAL(60, activityXp(120));
}

UT_CASE(atividade_da_bonus_ao_tipo_ligado) {
  clearWorld();
  Mon* plant = addTeam("BULB", "PLA", 1);
  Mon* fire = addTeam("CHAR", "FOG", 1);
  Mon* gh = addTeam("GAST", "FAN", 1);
  team[teamCount++] = 4002;  // inexistente: pula
  int xp = 0;
  // Caminhada liga Planta e Fantasma: 10 XP + 10 de bônus para eles; sobe os dois de nível
  TEST_ASSERT_EQUAL(2, awardActivity("Caminhada", 20, &xp));
  TEST_ASSERT_EQUAL(10, xp);
  TEST_ASSERT_EQUAL(20, plant->total);
  TEST_ASSERT_EQUAL(10, fire->total);
  TEST_ASSERT_EQUAL(20, gh->total);
  // "Exercício do dia" não liga tipo nenhum: todos ganham só os 10 XP
  awardActivity("Exercício do dia", 20, &xp);
  TEST_ASSERT_EQUAL(30, plant->total);
  TEST_ASSERT_EQUAL(20, fire->total);
  TEST_ASSERT_EQUAL(30, gh->total);
}

UT_CASE(atividade_de_tipo_sem_bonus_ou_desconhecido) {
  clearWorld();
  Mon* fire = addTeam("CHAR", "FOG", 1);
  int xp = 0;
  awardActivity("Corrida", 20, &xp);  // Corrida liga a FOG e ELE: bônus no fogo
  TEST_ASSERT_EQUAL(20, fire->total);
  // tipo que não está na lista: nenhum bônus (hasBonus devolve falso)
  awardActivity("Tipo novo", 20, &xp);
  TEST_ASSERT_EQUAL(30, fire->total);
}
