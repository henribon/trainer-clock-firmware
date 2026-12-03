// main.cpp: setup/loop, Wi-Fi (STA ou AP), rodada de rede (tarefas, atividades, passos, clima)
// e os avisos. As funções estáticas só são alcançadas por setup(), loop() e requestFetch().
// A "internet" é o g_net: o Notion e o clima respondem por roteamento (como em test_net).
#include "../common/harness.h"
#include "../../src/app.h"

// Definidos em src/main.cpp (não estão em app.h).
void setup();
void loop();
void requestFetch();

static NetResp resp(int code, const std::string& body = "") {
  NetResp r;
  r.code = code;
  r.body = body;
  return r;
}

static const std::string VAZIO = "{\"results\":[],\"has_more\":false}";
static std::string gActs = VAZIO, gTarefas = VAZIO, gConcl = VAZIO;
static bool gActsFail = false, gTasksFail = false, gPatchOk = true;

static NetResp fakeNet(const std::string& m, const std::string& u, const std::string& b) {
  if (m == "PATCH") return resp(gPatchOk ? 200 : 500, "{}");
  if (u.find("wttr.in") != std::string::npos || u.find("open-meteo") != std::string::npos) return resp(500);
  if (b.find("Contado") != std::string::npos) return gActsFail ? resp(500) : resp(200, gActs);
  if (gTasksFail) return resp(500);
  if (b.find("last_edited_time") != std::string::npos) return resp(200, gConcl);
  if (b.find("Urgente") != std::string::npos) return resp(200, VAZIO);  // as urgentes: nenhuma
  return resp(200, gTarefas);
}

static std::string task(const std::string& id, const std::string& name, const std::string& etapa = "") {
  std::string t = "{\"id\":\"" + id + "\",\"properties\":{\"Nome\":{\"title\":[{\"plain_text\":\"" + name + "\"}]}";
  if (!etapa.empty()) t += ",\"Etapa\":{\"status\":{\"name\":\"" + etapa + "\"}}";
  return t + "}}";
}

static std::string pagina(const std::vector<std::string>& itens) {
  std::string j = "{\"results\":[";
  for (size_t i = 0; i < itens.size(); i++) j += (i ? "," : "") + itens[i];
  return j + "],\"has_more\":false}";
}

static std::string doneIds(int n) {
  std::string j = "{\"results\":[";
  for (int i = 0; i < n; i++) j += (i ? ",{\"id\":\"d" : "{\"id\":\"d") + std::to_string(i) + "\"}";
  return j + "],\"has_more\":false}";
}

// Uma atividade do Notion: tipo, minutos, passos e data (aaaa-mm-dd).
static std::string act(const char* id, const char* tipo, int minutes, uint32_t steps, const char* date) {
  return std::string("{\"id\":\"") + id + "\",\"properties\":{\"Tipo\":{\"select\":{\"name\":\"" + tipo +
         "\"}},\"Minutos\":{\"number\":" + std::to_string(minutes) + "},\"Passos\":{\"number\":" +
         std::to_string(steps) + "},\"Data\":{\"date\":{\"start\":\"" + date + "\"}}}}";
}

// Relógio com hora sincronizada em Brasília (-03). Cada teste começa num instante novo.
static time_t brt(int ano, int mes, int dia, int h, int mi) {
  struct tm t;
  memset(&t, 0, sizeof(t));
  t.tm_year = ano - 1900;
  t.tm_mon = mes - 1;
  t.tm_mday = dia;
  t.tm_hour = h;
  t.tm_min = mi;
  return mktime(&t);
}

// Estado comum: o millis sobe a cada teste (os "último" estáticos de main.cpp nunca ficam no futuro).
static void setUpMain() {
  static uint32_t base = 5000000;
  base += 10000000;
  g_millis = base;
  g_net = fakeNet;
  gActs = gTarefas = gConcl = VAZIO;
  gActsFail = gTasksFail = false;
  gPatchOk = true;
  g_fail_nothrow_alloc = false;
  g_wifi_status = WL_CONNECTED;
  apMode = false;
  cfg.token = "secret_token_0123456789";
  cfg.dsId = "tasks-ds-0123456789";
  cfg.actDs = "acts-ds-0123456789";
  cfg.taskCut = 1000;  // as conclusões antigas já foram contadas
  cfg.ssid = "";
  cfg.adminPass = "";
  wx = Weather();
  taskCount = 0;
  tasksOk = false;
  teamCount = 0;
  g_epoch = kDefaultEpoch;  // 2026-06-15 12:00 em Brasília
  stepsSt = StepsState();
  // Sem troca de página no meio do teste: o laço da home teria uma troca em andamento e a rodada
  // de rede (que espera a troca) não rodaria. Fixa em Hora e espera qualquer troca que já estivesse.
  cfg.pageFixed = true;
  for (int k = 0; k < 10; k++) { g_millis += 500; uiLoop(); }
}

// Um Pokémon do time, já no nível dado (xp = 0 ou perto de subir).
static Mon* timeCom(const char* sp, const char* tipo, bool perto) {
  upsertSpecies(sp, tipo);
  Mon* m = addMon(sp);
  team[0] = m->uid;
  teamCount = 1;
  m->xp = perto ? needXp(m->lv) - 1 : 0;
  return m;
}

// ---------- setup ----------

UT_CASE(main_setup_ap_sem_senha_do_painel) {
  setUpMain();
  cfg.ssid = "";
  saveConfig();  // o setup relê a configuração da flash
  g_wifi_status = WL_DISCONNECTED;
  int aps = g_softap_starts;
  setup();
  TEST_ASSERT_TRUE(apMode);
  TEST_ASSERT_EQUAL(aps + 1, g_softap_starts);
  TEST_ASSERT_EQUAL_STRING("", g_softap_pass.c_str());  // sem senha do painel: rede aberta
}

UT_CASE(main_setup_ap_com_senha_do_painel) {
  setUpMain();
  cfg.ssid = "";
  cfg.adminPass = "12345678";  // 8 letras: a rede de configuração também fica protegida
  saveConfig();
  g_wifi_status = WL_DISCONNECTED;
  setup();
  TEST_ASSERT_TRUE(apMode);
  TEST_ASSERT_EQUAL_STRING("12345678", g_softap_pass.c_str());
}

UT_CASE(main_setup_sta_conectado_com_hora) {
  setUpMain();
  cfg.ssid = "casa";
  cfg.pass = "senha";
  saveConfig();
  setup();
  TEST_ASSERT_FALSE(apMode);
  TEST_ASSERT_EQUAL_STRING("casa", g_wifi_ssid_begun.c_str());
  TEST_ASSERT_EQUAL_STRING("relogio-pokemon", g_wifi_hostname.c_str());
}

UT_CASE(main_setup_sta_sem_conexao_cai_para_ap_depois_de_25s) {
  setUpMain();
  cfg.ssid = "casa";
  saveConfig();
  g_wifi_status = WL_DISCONNECTED;  // o roteador não responde
  uint32_t antes = g_millis;
  int aps = g_softap_starts;
  setup();
  TEST_ASSERT_TRUE(apMode);
  TEST_ASSERT_EQUAL(aps + 1, g_softap_starts);
  TEST_ASSERT_TRUE(g_millis - antes >= 25000);  // esperou o tempo todo antes de virar AP
}

UT_CASE(main_setup_sta_sem_hora_espera_8s) {
  setUpMain();
  cfg.ssid = "casa";
  saveConfig();
  g_epoch = 0;  // hora não sincronizada: o setup espera o NTP até 8 s
  uint32_t antes = g_millis;
  setup();
  TEST_ASSERT_FALSE(apMode);
  TEST_ASSERT_TRUE(g_millis - antes >= 8000);
}

UT_CASE(main_setup_com_pokemon_inicial_novo) {
  setUpMain();
  cfg.ssid = "";
  saveConfig();
  g_wifi_status = WL_DISCONNECTED;
  upsertSpecies("pika", "ELE");
  addMon("pika");
  starterNew = true;  // instalação nova: apresenta o inicial
  setup();
  TEST_ASSERT_TRUE(apMode);
  starterNew = false;
}

// ---------- loop ----------

UT_CASE(main_loop_modo_ap_so_responde_o_painel) {
  setUpMain();
  apMode = true;
  uint32_t antes = g_millis;
  loop();
  loop();
  TEST_ASSERT_TRUE(g_millis - antes >= 4);  // dois delay(2): só o painel roda
  apMode = false;
}

UT_CASE(main_loop_pedido_do_painel_busca_as_tarefas_uma_vez) {
  setUpMain();
  requestFetch();
  gTarefas = pagina({task("t1", "Estudar")});
  loop();  // pedido do painel: busca agora
  TEST_ASSERT_EQUAL(1, taskCount);
  taskCount = 0;
  loop();  // o pedido foi consumido: esta rodada não busca tarefas de novo
  TEST_ASSERT_EQUAL(0, taskCount);
}

UT_CASE(main_loop_tarefas_que_falham_nao_pagam) {
  setUpMain();
  gTasksFail = true;
  int balls = trainer.balls;
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(balls, (int)trainer.balls);
}

UT_CASE(main_loop_clima_vencido_so_sem_busca_de_tarefas) {
  setUpMain();
  tasksOk = true;  // tarefas em dia: a cada 5 min
  wx.ok = false;   // sem clima: a cada 1 min
  requestFetch();
  loop();  // busca tudo e marca os dois relógios
  g_millis += 61000;
  loop();  // só o clima está vencido: a rodada não busca tarefas
  TEST_ASSERT_TRUE(tasksOk);
}

UT_CASE(main_loop_com_troca_de_pagina_em_andamento_espera) {
  setUpMain();
  gTarefas = pagina({task("t1", "Estudar")});
  cfg.pageFixed = false;
  uiDrawAll();
  g_millis += 40000;  // a página de hora passou do tempo: a troca começa
  uiLoop();
  TEST_ASSERT_TRUE(uiBusy());
  requestFetch();
  loop();  // ocupado: a rodada de rede espera o fim da troca
  TEST_ASSERT_EQUAL(0, taskCount);
  for (int k = 0; k < 4 && uiBusy(); k++) { g_millis += 500; uiLoop(); }
  TEST_ASSERT_FALSE(uiBusy());
  loop();  // a troca acabou: o pedido pendente agora roda
  TEST_ASSERT_EQUAL(1, taskCount);
}

UT_CASE(main_loop_wifi_caido_reconecta_a_cada_30s) {
  setUpMain();
  g_wifi_status = WL_DISCONNECTED;
  int r = g_wifi_reconnects;
  loop();  // primeira vez: tenta reconectar
  TEST_ASSERT_EQUAL(r + 1, g_wifi_reconnects);
  loop();  // no mesmo instante: ainda não
  TEST_ASSERT_EQUAL(r + 1, g_wifi_reconnects);
  g_millis += 31000;
  loop();  // passou dos 30 s
  TEST_ASSERT_EQUAL(r + 2, g_wifi_reconnects);
  g_wifi_status = WL_CONNECTED;
}

// ---------- tarefas do Notion ----------

UT_CASE(main_tarefas_concluidas_com_subida_de_nivel) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", true);  // perto de subir: as 20 XP da tarefa fazem subir
  int lv = m->lv;
  int balls = trainer.balls;
  cfg.taskCut = 0;  // primeira vez: a partir de agora
  gTarefas = pagina({task("t1", "Feita", "Finalizado")});
  gConcl = doneIds(2);
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(balls + 2, (int)trainer.balls);  // +1 Pokébola por tarefa
  TEST_ASSERT_TRUE(m->lv > lv);
}

UT_CASE(main_tarefas_concluidas_sem_subida_de_nivel) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", false);
  int lv = m->lv;
  cfg.taskCut = 0;
  gTarefas = pagina({task("t1", "Feita", "Finalizado")});
  gConcl = doneIds(1);
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(lv, m->lv);
  TEST_ASSERT_TRUE(m->xp > 0);  // as 10 XP entraram mesmo sem subir
}

// ---------- atividades e passos ----------

UT_CASE(main_atividades_sem_memoria_para_a_lista) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", false);
  int xp = m->xp;
  gActs = pagina({act("a1", "Corrida", 30, 0, "2026-06-15")});
  g_fail_nothrow_alloc = true;  // sem memória para a lista: a busca nem começa
  requestFetch();
  loop();
  g_fail_nothrow_alloc = false;
  TEST_ASSERT_EQUAL(xp, m->xp);  // nada foi contado
}

UT_CASE(main_atividades_com_erro_na_busca) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", false);
  int xp = m->xp;
  gActsFail = true;  // o Notion responde erro: nada a contar
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(xp, m->xp);
}

UT_CASE(main_passos_com_meta_pagam_pb_e_avisam) {
  setUpMain();
  timeCom("pika", "ELE", false);
  int balls = trainer.balls;
  gActs = pagina({act("p1", "Passos", 0, 12000, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_TRUE(stepsSt.goal);     // a meta do dia foi batida
  TEST_ASSERT_EQUAL(balls + 1, (int)trainer.balls);  // +1 Pokébola pela meta
  TEST_ASSERT_EQUAL(1, (int)trainer.ultra);           // e uma Ultra Ball
}

UT_CASE(main_passos_sem_marcar_no_notion_nao_contam) {
  setUpMain();
  timeCom("pika", "ELE", false);
  uint32_t paid = stepsSt.paid;
  gActs = pagina({act("p1", "Passos", 0, 4000, "2026-06-15")});
  gPatchOk = false;  // o Notion recusa a marcação: os passos não são pagos
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(paid, stepsSt.paid);
}

UT_CASE(main_passos_com_xp_e_sem_xp_novo) {
  setUpMain();
  timeCom("pika", "ELE", false);
  // dia de hoje já com 4000 passos pagos e meta batida: 4000 de novo não rende XP
  strlcpy(stepsSt.day, "2026-06-15", sizeof(stepsSt.day));
  stepsSt.paid = 4000;
  stepsSt.last = 4000;
  stepsSt.goal = true;
  gActs = pagina({act("p1", "Passos", 0, 4000, "2026-06-15")});
  requestFetch();
  loop();  // sem XP novo: não avisa nada
  TEST_ASSERT_EQUAL(4000u, stepsSt.paid);
  // mais 2000 passos: XP novo sem meta (aviso "+XP PASSOS")
  gActs = pagina({act("p2", "Passos", 0, 6000, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(6000u, stepsSt.paid);
}

UT_CASE(main_passos_que_sobem_de_nivel) {
  setUpMain();
  timeCom("pika", "ELE", true);  // perto de subir: o XP dos passos faz subir
  strlcpy(stepsSt.day, "2026-06-15", sizeof(stepsSt.day));
  gActs = pagina({act("p1", "Passos", 0, 3000, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(3000u, stepsSt.paid);
}

UT_CASE(main_atividade_comum_com_subida_de_nivel) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", true);
  int lv = m->lv;
  gActs = pagina({act("a1", "Corrida", 30, 0, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_TRUE(m->lv > lv);  // 15 XP + 10 de bônus (Corrida é ELE): sobe
}

UT_CASE(main_atividades_varias_sem_subir) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", false);
  m->lv = 50;  // nível alto: 20 XP não fazem subir (ficam no XP do nível)
  int xp = m->xp;
  gActs = pagina({act("a1", "Academia", 20, 0, "2026-06-15"), act("a2", "Academia", 20, 0, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(50, m->lv);
  TEST_ASSERT_EQUAL(xp + 20, (int)m->xp);  // as duas contaram: 10 XP cada
}

UT_CASE(main_atividades_que_nao_marcam_nao_contam) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", false);
  int xp = m->xp;
  gActs = pagina({act("a1", "Corrida", 30, 0, "2026-06-15")});
  gPatchOk = false;  // o Notion recusa: não dá XP, para não contar de novo depois
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(xp, m->xp);
}

UT_CASE(main_atividade_de_exercicio_fecha_a_sequencia_com_master_ball) {
  setUpMain();
  timeCom("pika", "ELE", false);
  trainer = Trainer();
  trainer.exStreak = 13;  // ontem foi o 13º dia
  trainer.lastExDay = (uint32_t)((g_epoch - 3 * 3600) / 86400) - 1;
  gActs = pagina({act("a1", "Corrida", 30, 0, "2026-06-15"), act("a2", "Outro", 10, 0, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(14, trainer.exStreak);
  TEST_ASSERT_EQUAL(1, (int)trainer.master);
}

UT_CASE(main_atividade_outro_nao_conta_como_exercicio) {
  setUpMain();
  timeCom("pika", "ELE", false);
  trainer = Trainer();
  gActs = pagina({act("a1", "Outro", 30, 0, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(0, trainer.exStreak);
}

UT_CASE(main_meta_de_passos_fecha_a_sequencia_com_master_ball) {
  setUpMain();
  timeCom("pika", "ELE", false);
  trainer = Trainer();
  trainer.exStreak = 13;
  trainer.lastExDay = (uint32_t)((g_epoch - 3 * 3600) / 86400) - 1;
  gActs = pagina({act("p1", "Passos", 0, 12000, "2026-06-15")});
  requestFetch();
  loop();
  TEST_ASSERT_EQUAL(1, (int)trainer.master);
  TEST_ASSERT_EQUAL(1, (int)trainer.ultra);
}

// ---------- clima ----------

// Ao longo de uma hora cheia com o clima que combina, o Pokémon ganha +5 XP (uma vez na hora).
static void horaDeClima(int dia, bool perto) {
  setUpMain();
  Mon* m = timeCom("pika", "ELE", perto);
  cfg.dsId = "";  // sem Notion nesta rodada: só o clima
  cfg.actDs = "";
  cfg.token = "";
  wx.ok = true;
  wx.code = 95;  // tempestade: combina com ELE
  wx.temp = 22;
  wx.at = g_millis;
  g_epoch = brt(2030, 3, dia, 3, 0);
  int xpAntes = m->xp;
  int lvAntes = m->lv;
  for (int k = 0; k < WX_MATCH_MIN + 1; k++) {
    g_epoch += 60;
    g_millis += 60000;
    loop();
  }
  TEST_ASSERT_TRUE(m->xp != xpAntes || m->lv != lvAntes);
}

UT_CASE(main_clima_que_combina_da_xp_com_subida_de_nivel) {
  horaDeClima(10, true);
}

UT_CASE(main_clima_que_combina_da_xp_sem_subir) {
  horaDeClima(11, false);
}

// ---------- rede ----------

UT_CASE(main_rodada_so_do_clima_quando_tarefas_estao_em_dia) {
  setUpMain();
  tasksOk = true;
  wx.ok = false;  // clima vencido em 1 min
  requestFetch();
  loop();  // marca a busca de tarefas agora
  g_millis += 61000;
  loop();  // só o clima vence (tarefas: a cada 5 min)
  TEST_ASSERT_TRUE(tasksOk);
}
