// net.cpp: Notion (tarefas, atividades, conclusões) e clima (Open-Meteo e wttr.in).
// A "internet" é o g_net: cada teste diz o que o Notion e os sites respondem.
// Compilado também com -DNOTION_VERIFY_CERT=1 (ambiente native-tls), para o ramo de certificado.
#include "../common/harness.h"
#include "../../src/app.h"

// Espelho do estado de pendências gravado em /tasks.bin pela versão antiga (mesmo layout de net.cpp).
struct LegacyCopy {
  uint32_t since;
  uint16_t nOpen, nDone;
  uint32_t open[120];
  uint32_t done[64];
};

// Mesmo hash do firmware (FNV-1a de 32 bits) para os ids das tarefas.
static uint32_t fnv(const char* s) {
  uint32_t h = 2166136261u;
  while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
  return h;
}

static NetResp resp(int code, const std::string& body = "") {
  NetResp r;
  r.code = code;
  r.body = body;
  return r;
}

// Respostas roteiradas pelos testes.
static std::string gOpen, gPageB, gPageC, gDone, gUrg;
static bool gDoneFail = false;
static int gPatchFail = -1;   // número do PATCH que falha (0-based); -1 = nenhum
static int gPatchCount = 0;
static std::string gLastBody;
static bool gWttrDown = false, gOpenMeteoDown = false;

static NetResp notionFake(const std::string& m, const std::string& u, const std::string& b) {
  gLastBody = b;
  if (m == "PATCH") return resp(gPatchCount++ == gPatchFail ? 500 : 200, "{}");
  if (u.find("wttr.in") != std::string::npos) return gWttrDown ? resp(500) : resp(200, gOpen);
  if (u.find("open-meteo") != std::string::npos) return gOpenMeteoDown ? resp(500) : resp(200, gOpen);
  if (b.find("last_edited_time") != std::string::npos) return gDoneFail ? resp(500) : resp(200, gDone);
  if (b.find("Urgente") != std::string::npos) return resp(200, gUrg);
  if (b.find("\"start_cursor\":\"c1\"") != std::string::npos) return resp(200, gPageB);
  if (b.find("\"start_cursor\":\"c2\"") != std::string::npos) return resp(200, gPageC);
  return resp(200, gOpen);
}

static void installNotion() {
  g_net = notionFake;
  gPatchFail = -1;
  gPatchCount = 0;
  gDoneFail = false;
  gWttrDown = gOpenMeteoDown = false;
  gOpen = gPageB = gPageC = gDone = gUrg = "{\"results\":[],\"has_more\":false}";
}

// Uma tarefa: id, título, Etapa (vazio = sem Etapa).
static std::string task(const std::string& id, const std::string& name, const std::string& etapa = "") {
  std::string t = "{\"id\":\"" + id + "\",\"properties\":{\"Nome\":{\"title\":[{\"plain_text\":\"" + name + "\"}]}";
  if (!etapa.empty()) t += ",\"Etapa\":{\"status\":{\"name\":\"" + etapa + "\"}}";
  return t + "}}";
}

static std::string page(const std::vector<std::string>& items, bool more, const std::string& cursor = "") {
  std::string j = "{\"results\":[";
  for (size_t i = 0; i < items.size(); i++) j += (i ? "," : "") + items[i];
  j += "],\"has_more\":";
  j += more ? "true" : "false";
  if (more) j += ",\"next_cursor\":\"" + cursor + "\"";
  return j + "}";
}

static std::string doneIds(int n, const char* prefix = "d") {
  std::string j = "{\"results\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    j += "{\"id\":\"" + std::string(prefix) + std::to_string(i) + "\"}";
  }
  return j + "],\"has_more\":false}";
}

static void setUpNotion() {
  installNotion();
  cfg.token = "secret_token_0123456789";
  cfg.dsId = "tasks-ds-0123456789";
  cfg.actDs = "acts-ds-0123456789";
  notionErr[0] = 0;
  wx = Weather();
  taskCount = 0;
  tasksOk = false;
  for (int i = 0; i < MAX_TASKS; i++) tasks[i] = Task();
}

// ---------- guardas e erros do Notion ----------

UT_CASE(notion_nao_chama_sem_token_wifi_hora_ou_memoria) {
  setUpNotion();
  cfg.token = "curto";
  TEST_ASSERT_FALSE(markActivity("id", 5));  // token curto: nem tenta
  TEST_ASSERT_EQUAL(0, (int)g_net_log.size());

  cfg.token = "secret_token_0123456789";
  g_wifi_status = WL_DISCONNECTED;
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_EQUAL_STRING("Wi-Fi desconectado", notionErr);
  g_wifi_status = WL_CONNECTED;

  g_epoch = 0;
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_EQUAL_STRING("Hora ainda não sincronizada", notionErr);
  g_epoch = kDefaultEpoch;

  g_max_block = 1000;
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_NOT_NULL(strstr(notionErr, "Pouca memória (33000/1000)"));
  g_max_block = 20000;

  g_free_heap = 20000;
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_NOT_NULL(strstr(notionErr, "Pouca memória (20000/20000)"));
  g_free_heap = 33000;
  TEST_ASSERT_EQUAL(0, (int)g_net_log.size());
}

UT_CASE(notion_mensagens_de_erro_por_codigo) {
  setUpNotion();
  g_net = [](const std::string&, const std::string&, const std::string&) { return resp(200, "{}"); };
  TEST_ASSERT_TRUE(markActivity("id", 5));
  TEST_ASSERT_EQUAL_STRING("", notionErr);

  g_net = [](const std::string&, const std::string&, const std::string&) { return resp(401); };
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_EQUAL_STRING("Token do Notion recusado (401)", notionErr);

  g_net = [](const std::string&, const std::string&, const std::string&) { return resp(400); };
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_EQUAL_STRING("Notion respondeu 400", notionErr);

  g_net = [](const std::string&, const std::string&, const std::string&) { return resp(-1); };
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_EQUAL_STRING("Sem conexão com o Notion (-1)", notionErr);

  g_net = [](const std::string&, const std::string&, const std::string&) {
    NetResp r = resp(-1);
    r.ssl_error = 7;
    return r;
  };
  TEST_ASSERT_FALSE(markActivity("id", 5));
  TEST_ASSERT_EQUAL_STRING("Certificado/TLS recusado (erro 7)", notionErr);
}

UT_CASE(notion_falha_ao_abrir_a_conexao) {
  setUpNotion();
  g_http_begin_ok = false;
  TEST_ASSERT_FALSE(markActivity("id", 5));
  g_http_begin_ok = true;
}

UT_CASE(notion_resposta_quebrada_vira_incompleta) {
  setUpNotion();
  g_net = [](const std::string&, const std::string&, const std::string&) { return resp(200, "{"); };  // JSON que não fecha
  Activity a[1];
  TEST_ASSERT_EQUAL(-1, fetchActivities(a, 1));
  TEST_ASSERT_EQUAL_STRING("Resposta do Notion incompleta", notionErr);
}

UT_CASE(notion_conexao_segura_configurada) {
  setUpNotion();
  // a conexão usa buffers de 16 KB; o certificado é conferido só com NOTION_VERIFY_CERT (native-tls)
  TEST_ASSERT_TRUE(markActivity("id", 5));
  TEST_ASSERT_EQUAL(1, g_buffer_calls);
#if NOTION_VERIFY_CERT
  TEST_ASSERT_EQUAL(1, g_trust_anchor_calls);
  TEST_ASSERT_EQUAL(0, g_insecure_calls);
#else
  TEST_ASSERT_EQUAL(1, g_insecure_calls);
  TEST_ASSERT_EQUAL(0, g_trust_anchor_calls);
#endif
}

// ---------- atividades ----------

UT_CASE(atividades_leem_ate_o_maximo_e_os_campos) {
  setUpNotion();
  cfg.actDs = "curto";
  Activity out[3];
  TEST_ASSERT_EQUAL(0, fetchActivities(out, 3));  // sem base de atividades: nada
  cfg.actDs = "acts-ds-0123456789";
  gOpen =
      "{\"results\":["
      "{\"id\":\"a1\",\"properties\":{\"Tipo\":{\"select\":{\"name\":\"Caminhada\"}},\"Minutos\":{\"number\":30},"
      "\"Passos\":{\"number\":1200},\"Data\":{\"date\":{\"start\":\"2026-06-15\"}}}},"
      "{\"id\":\"a2\",\"properties\":{\"Passos\":{\"number\":-5}}},"
      "{\"id\":\"a3\",\"properties\":{}}"
      "],\"has_more\":false}";
  Activity many[3];
  int n = fetchActivities(many, 2);  // limite 2: a terceira fica de fora
  TEST_ASSERT_EQUAL(2, n);
  TEST_ASSERT_EQUAL_STRING("a1", many[0].id);
  TEST_ASSERT_EQUAL_STRING("Caminhada", many[0].tipo);
  TEST_ASSERT_EQUAL(30, many[0].minutes);
  TEST_ASSERT_EQUAL(1200u, many[0].steps);
  TEST_ASSERT_EQUAL_STRING("2026-06-15", many[0].date);
  TEST_ASSERT_EQUAL(0u, many[1].steps);            // passos negativos viram zero
  TEST_ASSERT_EQUAL_STRING("Outro", many[1].tipo);  // sem tipo
  TEST_ASSERT_EQUAL(0, many[1].minutes);
  TEST_ASSERT_EQUAL_STRING("", many[1].date);

  Activity all[3];
  TEST_ASSERT_EQUAL(3, fetchActivities(all, 3));
}

UT_CASE(atividade_marcada_e_criada_com_o_corpo_certo) {
  setUpNotion();
  TEST_ASSERT_TRUE(markActivity("pagina-1", 12));
  TEST_ASSERT_NOT_NULL(strstr(gLastBody.c_str(), "\"XP\":{\"number\":12}"));
  TEST_ASSERT_NOT_NULL(strstr(g_net_log.back().c_str(), "PATCH https://api.notion.com/v1/pages/pagina-1"));

  TEST_ASSERT_TRUE(createActivity("Caminhada", 30, 10));
  TEST_ASSERT_NOT_NULL(strstr(gLastBody.c_str(), "\"Minutos\":{\"number\":30}"));
  TEST_ASSERT_NOT_NULL(strstr(gLastBody.c_str(), "\"Origem\""));
  TEST_ASSERT_NOT_NULL(strstr(gLastBody.c_str(), "\"Contado\":{\"checkbox\":true}"));

  TEST_ASSERT_TRUE(createActivity("Passos", 0, 0));  // sem minutos: o campo não vai
  TEST_ASSERT_NULL(strstr(gLastBody.c_str(), "Minutos"));
}

UT_CASE(atividade_nao_criada_sem_base_ou_com_erro) {
  setUpNotion();
  cfg.actDs = "";
  TEST_ASSERT_FALSE(createActivity("Passos", 0, 0));
  cfg.actDs = "acts-ds-0123456789";
  g_net = [](const std::string&, const std::string&, const std::string&) { return resp(500); };
  TEST_ASSERT_FALSE(createActivity("Passos", 0, 0));
}

// ---------- tarefas ----------

UT_CASE(tarefas_sem_resposta_nao_mudam_a_lista) {
  setUpNotion();
  g_net = [](const std::string&, const std::string&, const std::string&) { return resp(500); };
  int done = 99;
  TEST_ASSERT_FALSE(fetchTasks(&done));
  TEST_ASSERT_EQUAL(0, done);
  TEST_ASSERT_FALSE(tasksOk);
}

UT_CASE(tarefas_lista_da_tela_com_urgentes_na_frente) {
  setUpNotion();
  // primeira página: 10 tarefas (uma com título em partes), a seguir mais 10 e 4 + 1 (a última
  // passa da lista cheia e é descartada). Depois, a busca das urgentes troca uma não urgente.
  std::vector<std::string> a, b, c;
  a.push_back("{\"id\":\"a0\",\"properties\":{\"Nome\":{\"title\":[{\"plain_text\":\"Ler \"},{\"plain_text\":\"livro\"}]},"
              "\"Etapa\":{\"status\":{\"name\":\"Hoje\"}}}}");
  for (int i = 1; i < 10; i++) a.push_back(task("a" + std::to_string(i), "Tarefa " + std::to_string(i)));
  gOpen = page(a, true, "c1");
  for (int i = 0; i < 10; i++) b.push_back(task("b" + std::to_string(i), "Outra " + std::to_string(i)));
  gPageB = page(b, true, "c2");
  for (int i = 0; i < 4; i++) c.push_back(task("c" + std::to_string(i), "Mais " + std::to_string(i)));
  c.push_back(task("a0", "Repetida"));          // mesmo id da primeira: ignorada
  c.push_back(task("sem-nome", "   "));         // título vazio: ignorado
  c.push_back(task("c9", "Fora da lista"));     // lista cheia e não urgente: descartada
  gPageC = page(c, true, "c3");
  gUrg = page({task("u1", "urgente um", "Urgente"), task("a0", "Ja tem", "Urgente"),
               task("u2", "   ", "Urgente")}, false);
  int done = -1;
  TEST_ASSERT_TRUE(fetchTasks(&done));
  TEST_ASSERT_TRUE(tasksOk);
  TEST_ASSERT_EQUAL(MAX_TASKS, taskCount);
  TEST_ASSERT_TRUE(tasks[0].urgent);
  TEST_ASSERT_EQUAL_STRING("URGENTE UM", tasks[0].name);
  TEST_ASSERT_EQUAL_STRING("LER LIVRO", tasks[1].name);
  TEST_ASSERT_EQUAL(0, done);  // nenhuma conclusão a pagar
}

UT_CASE(tarefas_so_urgentes_quando_a_lista_enche_sem_espaco_para_todas) {
  setUpNotion();
  std::vector<std::string> a;
  for (int i = 0; i < MAX_TASKS; i++) a.push_back(task("u" + std::to_string(i), "U" + std::to_string(i), "Urgente"));
  gOpen = page(a, true, "c1");
  gUrg = page({task("extra", "Sobra", "Urgente")}, false);  // todas já são urgentes: não cabe
  int done = 0;
  TEST_ASSERT_TRUE(fetchTasks(&done));
  TEST_ASSERT_EQUAL(MAX_TASKS, taskCount);
  TEST_ASSERT_EQUAL_STRING("U0", tasks[0].name);
}

UT_CASE(tarefas_sem_cursor_encerram_a_busca) {
  setUpNotion();
  // has_more sem next_cursor: a busca para e as urgentes são buscadas ainda assim
  gOpen = "{\"results\":[" + task("x1", "Uma") + "],\"has_more\":true}";
  gUrg = page({task("y1", "Urgente ja", "Urgente")}, false);
  int done = 0;
  TEST_ASSERT_TRUE(fetchTasks(&done));
  TEST_ASSERT_EQUAL(2, taskCount);
  TEST_ASSERT_TRUE(tasks[0].urgent);
}

UT_CASE(tarefas_urgentes_que_falham_nao_quebram_a_lista) {
  setUpNotion();
  gOpen = "{\"results\":[" + task("x1", "Uma") + "],\"has_more\":true}";
  // a consulta das urgentes responde erro (código 500 para qualquer POST de Urgente)
  g_net = [](const std::string& m, const std::string& u, const std::string& b) {
    if (b.find("Urgente") != std::string::npos) return resp(500);
    return notionFake(m, u, b);
  };
  int done = 0;
  TEST_ASSERT_TRUE(fetchTasks(&done));
  TEST_ASSERT_EQUAL(1, taskCount);
}

UT_CASE(tarefas_conclusoes_pagam_xp_e_marcam_no_notion) {
  setUpNotion();
  gOpen = page({task("t1", "Feita", "Finalizado")}, false);
  gDone = doneIds(2);
  cfg.taskCut = 0;  // primeira vez: a partir de agora
  int paid = -1;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_EQUAL(2, paid);
  TEST_ASSERT_TRUE(cfg.taskCut > 0);  // o corte foi gravado
  TEST_ASSERT_TRUE(fs_has("/cfg.json"));
  TEST_ASSERT_EQUAL(2, gPatchCount);
}

UT_CASE(tarefas_conclusoes_em_lotes_de_dez) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  cfg.taskCut = 1000;  // já definido: sem migração
  gDone = doneIds(11);  // a consulta devolve 11: só 10 entram
  int paid = 0;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_EQUAL(30, paid);  // três rodadas de 10 (a consulta repete a mesma lista)
  TEST_ASSERT_EQUAL(30, gPatchCount);
}

UT_CASE(tarefas_lote_de_dez_que_falha_no_meio_para) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  cfg.taskCut = 1000;
  gDone = doneIds(10);
  gPatchFail = 2;  // lote cheio: a terceira marcação falha e a rodada para
  int paid = 0;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_EQUAL(2, paid);
  TEST_ASSERT_EQUAL(3, gPatchCount);
}

UT_CASE(tarefas_conclusao_que_falha_no_meio_para_a_rodada) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  cfg.taskCut = 1000;
  gDone = doneIds(3);
  gPatchFail = 1;  // a segunda marcação falha: só a primeira dá XP
  int paid = 0;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_EQUAL(1, paid);
  TEST_ASSERT_EQUAL(2, gPatchCount);
}

UT_CASE(tarefas_consulta_de_conclusoes_que_falha_nao_paga) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  cfg.taskCut = 1000;
  gDoneFail = true;
  int paid = 7;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_EQUAL(0, paid);
  TEST_ASSERT_EQUAL(0, gPatchCount);
}

// Pendências da versão antiga: /tasks.bin, com as tarefas que já tinham dado XP.
UT_CASE(migracao_das_pendencias_antigas_nao_paga_de_novo) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  gDone = doneIds(2);  // d0 e d1
  LegacyCopy lg;
  memset(&lg, 0, sizeof(lg));
  lg.nDone = 1;
  lg.done[0] = fnv("d0");  // d0 já deu XP pelo método antigo: só é marcada
  saveBlob("/tasks.bin", 1, &lg, sizeof(lg));
  cfg.taskCut = 0;
  int paid = 0;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_EQUAL(1, paid);  // só d1 é nova
  TEST_ASSERT_EQUAL(2, gPatchCount);
  TEST_ASSERT_FALSE(fs_has("/tasks.bin"));  // migração concluída: arquivo apagado
  // o corte veio de sete dias atrás (quem tinha o estado antigo recupera a última semana)
  TEST_ASSERT_TRUE(cfg.taskCut < (uint32_t)kDefaultEpoch);
}

UT_CASE(migracao_com_pendencias_mas_sem_concluir_mantem_o_arquivo) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  gDone = doneIds(2);
  LegacyCopy lg;
  memset(&lg, 0, sizeof(lg));
  saveBlob("/tasks.bin", 1, &lg, sizeof(lg));
  cfg.taskCut = 1000;
  gPatchFail = 0;  // falha logo na primeira: a migração não termina
  int paid = 0;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_EQUAL(0, paid);
  TEST_ASSERT_TRUE(fs_has("/tasks.bin"));
}

UT_CASE(migracao_sem_memoria_adia_a_conta) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  LegacyCopy lg;
  memset(&lg, 0, sizeof(lg));
  saveBlob("/tasks.bin", 1, &lg, sizeof(lg));
  g_fail_nothrow_alloc = true;  // sem memória para ler o estado antigo
  int paid = 5;
  TEST_ASSERT_TRUE(fetchTasks(&paid));  // a lista sai, mas nada é pago agora
  TEST_ASSERT_EQUAL(0, paid);
  g_fail_nothrow_alloc = false;
  TEST_ASSERT_TRUE(fs_has("/tasks.bin"));  // nada foi apagado: tenta de novo depois
}

UT_CASE(migracao_com_estado_estragado_e_descartado) {
  setUpNotion();
  gOpen = page({task("t1", "Feita")}, false);
  fs_put("/tasks.bin", "lixo que nao e blob");  // não lê: apaga e segue sem migrar
  cfg.taskCut = 1000;
  int paid = 0;
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_FALSE(fs_has("/tasks.bin"));
  TEST_ASSERT_EQUAL(0, paid);

  LegacyCopy lg;
  memset(&lg, 0, sizeof(lg));
  lg.nDone = 65;  // mais que o cabe: estragado
  saveBlob("/tasks.bin", 1, &lg, sizeof(lg));
  TEST_ASSERT_TRUE(fetchTasks(&paid));
  TEST_ASSERT_FALSE(fs_has("/tasks.bin"));
}

UT_CASE(tarefas_pagina_sem_resultados_nao_quebra) {
  setUpNotion();
  gOpen = "{}";  // sem results nem has_more
  int done = 0;
  TEST_ASSERT_TRUE(fetchTasks(&done));
  TEST_ASSERT_EQUAL(0, taskCount);
}

// ---------- clima ----------

static std::string wttrJson(const std::string& code, const std::string& temp = "21") {
  return "{\"current_condition\":[{\"temp_C\":\"" + temp + "\",\"weatherCode\":\"" + code + "\"}],"
         "\"weather\":[{\"maxtempC\":\"25\",\"mintempC\":\"15\",\"hourly\":[{\"chanceofrain\":\"10\"},{\"chanceofrain\":\"60\"}]},"
         "{\"maxtempC\":\"26\",\"mintempC\":\"14\",\"hourly\":[{\"chanceofrain\":\"30\"}]}]}";
}

UT_CASE(clima_open_meteo_le_o_dia_e_a_noite) {
  setUpNotion();
  gOpen = "{\"current\":{\"temperature_2m\":24.5,\"weather_code\":3,\"is_day\":0},"
          "\"daily\":{\"temperature_2m_max\":[30,31],\"temperature_2m_min\":[18,19],"
          "\"precipitation_probability_max\":[40,50]}}";
  TEST_ASSERT_TRUE(fetchWeather());
  TEST_ASSERT_TRUE(wx.ok);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 24.5f, wx.temp);
  TEST_ASSERT_EQUAL(3, wx.code);
  TEST_ASSERT_FALSE(wx.isDay);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 30.0f, wx.tMax0);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 18.0f, wx.tMin0);
  TEST_ASSERT_EQUAL(40, wx.rain0);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 31.0f, wx.tMax1);
  TEST_ASSERT_EQUAL(50, wx.rain1);
  TEST_ASSERT_EQUAL(millis(), wx.at);
  TEST_ASSERT_TRUE(g_net_log.size() >= 1);
}

UT_CASE(clima_open_meteo_campos_faltando_usam_padrao) {
  setUpNotion();
  gOpen = "{}";
  TEST_ASSERT_TRUE(fetchWeather());
  TEST_ASSERT_EQUAL(-1, wx.code);
  TEST_ASSERT_TRUE(wx.isDay);
  TEST_ASSERT_EQUAL(0, wx.rain0);
}

UT_CASE(clima_sem_wifi_nao_busca) {
  setUpNotion();
  g_wifi_status = WL_DISCONNECTED;
  TEST_ASSERT_FALSE(fetchWeather());
  TEST_ASSERT_EQUAL(0, (int)g_net_log.size());
  g_wifi_status = WL_CONNECTED;
}

UT_CASE(clima_cai_para_wttr_quando_open_meteo_falha) {
  setUpNotion();
  gOpenMeteoDown = true;
  gOpen = wttrJson("116", "19");
  TEST_ASSERT_TRUE(fetchWeather());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 19.0f, wx.temp);
  TEST_ASSERT_EQUAL(2, wx.code);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, wx.tMax0);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 15.0f, wx.tMin0);
  TEST_ASSERT_EQUAL(60, wx.rain0);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 26.0f, wx.tMax1);
  TEST_ASSERT_EQUAL(30, wx.rain1);
  TEST_ASSERT_TRUE(wx.isDay);  // meio-dia
}

UT_CASE(clima_wttr_de_noite_e_codigos) {
  setUpNotion();
  gOpenMeteoDown = true;
  g_epoch = kDefaultEpoch + 8 * 3600;  // 20h
  gOpen = wttrJson("113");
  TEST_ASSERT_TRUE(fetchWeather());
  TEST_ASSERT_FALSE(wx.isDay);
  g_epoch = kDefaultEpoch - 9 * 3600;  // 3h da manhã: também é noite
  const char* codes[] = {"113", "116", "119", "122", "143", "248", "260", "200", "386", "389",
                         "392", "395", "179", "227", "377", "176", "263"};
  int want[] = {0, 2, 3, 3, 45, 45, 45, 95, 95, 95, 95, 95, 71, 71, 71, 61, 61};
  for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
    gOpen = wttrJson(codes[i]);
    TEST_ASSERT_TRUE(fetchWeather());
    TEST_ASSERT_EQUAL(want[i], wx.code);
  }
  TEST_ASSERT_FALSE(wx.isDay);
  g_epoch = kDefaultEpoch;
}

UT_CASE(clima_falhas_nao_mudam_o_estado) {
  setUpNotion();
  // open-meteo sem conexão e wttr fora
  gOpenMeteoDown = gWttrDown = true;
  TEST_ASSERT_FALSE(fetchWeather());
  // open-meteo com resposta quebrada e wttr sem os campos
  gOpenMeteoDown = gWttrDown = false;
  gOpen = "{";
  TEST_ASSERT_FALSE(fetchWeather());
  // temperatura do wttr como número (não texto): recusa
  gOpenMeteoDown = true;
  gOpen = "{\"current_condition\":[{\"temp_C\":21,\"weatherCode\":\"113\"}],\"weather\":[]}";
  TEST_ASSERT_FALSE(fetchWeather());
  // open-meteo aponta erro de HTTP e o wttr devolve JSON estragado
  gOpenMeteoDown = true;
  gWttrDown = false;
  gOpen = "{";
  TEST_ASSERT_FALSE(fetchWeather());
  // conexão recusada nos dois
  g_http_begin_ok = false;
  gOpen = wttrJson("113");
  TEST_ASSERT_FALSE(fetchWeather());
  g_http_begin_ok = true;
  TEST_ASSERT_FALSE(wx.ok);
}

// ---------- memória do TCP ----------

UT_CASE(purga_derruba_as_conexoes_em_time_wait) {
  tcp_tw_pcbs = new tcp_pcb{nullptr};
  tcp_tw_pcbs->next = new tcp_pcb{nullptr};
  purgeTimeWait();
  TEST_ASSERT_NULL(tcp_tw_pcbs);
  TEST_ASSERT_EQUAL(2, g_tw_aborts);
  purgeTimeWait();  // nada a derrubar
  TEST_ASSERT_EQUAL(2, g_tw_aborts);
}
