// web.cpp: painel do relógio (rotas, senha, endereço, envio de GIF e de firmware).
// O servidor é o simulado (test/mock/ESP8266WebServer.h): cada teste manda pedidos com web_request().
// A atualização pelo Wi-Fi (handleOtaChunk/handleOtaDone) é testada sem mudar essas funções.
// O último caso é o de sucesso da atualização: ele congela a migalha da RTC (diagFreeze), então
// tem de ficar por último neste programa.
#include "../common/harness.h"
#include "../../src/app.h"
#include "../../src/panel_gz.h"

using Args = std::map<std::string, std::string>;
using Hdr = std::map<std::string, std::string>;
using Chunks = std::vector<WebReq::Chunk>;

static const char* kHost = "192.168.1.50";
// Cada teste começa bem depois do anterior no relógio: a janela de senhas erradas não vaza entre eles.
static uint32_t gClock = 0;

static Hdr hdrs(bool csrf = true) {
  Hdr h;
  if (csrf) h["X-Relogio"] = "1";
  if (cfg.adminPass.length()) h["Authorization"] = std::string("admin:") + cfg.adminPass.c_str();
  return h;
}

static void arrange(bool ap = false) {
  cfg = Config();
  monCount = speciesCount = teamCount = taskCount = 0;
  tasksOk = false;
  trainer = Trainer();
  focus = Focus();
  enc = Encounter();
  wx = Weather();
  apMode = ap;
  notionErr[0] = 0;
  starterNew = false;
  gClock += 1000000;
  g_millis = gClock;
  webInit();
}

static void get(const std::string& uri, const std::string& host = kHost, const Hdr& h = hdrs()) {
  web_request(HTTP_GET, uri, {}, h, {}, host);
}
static void post(const std::string& uri, const Args& a = {}) { web_request(HTTP_POST, uri, a, hdrs(), {}, kHost); }

static bool bodyHas(const std::string& s) { return g_resp.body.find(s) != std::string::npos; }
static bool sentHeader(const char* name, const char* value) {
  for (auto& h : g_resp.headers)
    if (h.first == name && h.second == value) return true;
  return false;
}

static std::string gifBytes(size_t n = 40) {
  std::string s = "GIF89a";
  s.resize(n, 'x');
  return s;
}
static void spc(const char* id, const char* type = "NOR") { upsertSpecies(id, type); }
static Mon* mon(const char* sp) { return addMon(sp); }
// Envio de GIF em três pedaços: início, conteúdo e fim.
static Chunks gifUpload(const std::string& data) { return {{0, ""}, {1, data}, {2, ""}}; }
static void envia(const std::string& id, const std::string& tipo, const Chunks& c, bool csrf = true) {
  web_request(HTTP_POST, "/api/upload", {{"id", id}, {"type", tipo}}, hdrs(csrf), c, kHost);
}
// Deixa o GIF da espécie aberto na tela (a espécie é a do time).
static void abreGifDaTela(const char* sp) {
  spc(sp, "NOR");
  Mon* m = mon(sp);
  team[0] = m->uid;
  teamCount = 1;
  fs_put(std::string("/m/") + sp + ".gif", gifBytes());
  uiInit();
  uiDrawAll();  // a tela desenha a home e abre o GIF
}

// ---------- endereço e senha ----------

UT_CASE(web_endereco_estranho_recebe_403) {
  arrange();
  get("/", "exemplo.com");
  TEST_ASSERT_EQUAL(403, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("endereco nao permitido", g_resp.body.c_str());
}

UT_CASE(web_enderecos_do_relogio_sao_aceitos) {
  arrange();
  const char* hosts[] = {"relogio-pokemon", "RELOGIO-POKEMON.local:80", "relogio-pokemon.lan",
                         "relogio-pokemon.home", "relogio-pokemon.home.arpa", "192.168.1.50:8080"};
  for (const char* h : hosts) {
    get("/", h);
    TEST_ASSERT_EQUAL_MESSAGE(200, g_resp.code, h);
  }
}

UT_CASE(web_endereco_vazio_e_recusado) {
  arrange();
  get("/", "");
  TEST_ASSERT_EQUAL(403, g_resp.code);
}

UT_CASE(web_modo_ap_manda_endereco_estranho_para_o_ap) {
  arrange(true);
  get("/", "exemplo.com", {});
  TEST_ASSERT_EQUAL(302, g_resp.code);
  TEST_ASSERT_TRUE(sentHeader("Location", "http://192.168.4.1/"));
}

UT_CASE(web_sem_senha_deixa_entrar) {
  arrange();
  get("/", kHost, {});
  TEST_ASSERT_EQUAL(200, g_resp.code);
}

UT_CASE(web_com_senha_pede_login_e_aceita_a_certa) {
  arrange();
  cfg.adminPass = "senha-de-teste";
  get("/", kHost, {{"X-Relogio", "1"}});
  TEST_ASSERT_TRUE(g_resp.auth_requested);
  TEST_ASSERT_EQUAL(401, g_resp.code);
  get("/");
  TEST_ASSERT_EQUAL(200, g_resp.code);
}

UT_CASE(web_senha_errada_bloqueia_depois_de_10_e_libera_no_minuto_seguinte) {
  arrange();
  cfg.adminPass = "senha-de-teste";
  Hdr errada = {{"Authorization", "admin:errada"}};
  for (int i = 0; i < 9; i++) {
    get("/", kHost, errada);
    TEST_ASSERT_EQUAL_MESSAGE(401, g_resp.code, "antes da 10a senha errada");
  }
  get("/", kHost, errada);  // a 10a senha errada já bloqueia
  TEST_ASSERT_EQUAL(429, g_resp.code);
  get("/");  // nem a senha certa entra durante o bloqueio
  TEST_ASSERT_EQUAL(429, g_resp.code);
  g_millis += 61000;  // passou o minuto: a contagem recomeça
  get("/");
  TEST_ASSERT_EQUAL(200, g_resp.code);
}

UT_CASE(web_tentativa_sem_senha_no_pedido_nao_conta_para_bloqueio) {
  arrange();
  cfg.adminPass = "senha-de-teste";
  for (int i = 0; i < 12; i++) {
    get("/", kHost, {});
    TEST_ASSERT_EQUAL(401, g_resp.code);
  }
  for (int i = 0; i < 12; i++) {
    get("/", kHost, {{"Authorization", ""}});
    TEST_ASSERT_EQUAL(401, g_resp.code);
  }
}

UT_CASE(web_post_sem_cabecalho_csrf_e_recusado) {
  arrange();
  const char* rotas[] = {"/api/config",   "/api/team",         "/api/upload",       "/api/release",
                         "/api/nick",     "/api/box",          "/api/species/delete", "/api/reset",
                         "/api/focus/start", "/api/focus/stop", "/api/encounter/catch", "/api/encounter/run",
                         "/api/settype",  "/api/activity",     "/api/refresh",      "/api/restart",
                         "/api/ota",      "/api/encounter/reveal", "/api/gif/reload"};
  for (const char* r : rotas) {
    web_request(HTTP_POST, r, {}, hdrs(false), {}, kHost);
    TEST_ASSERT_EQUAL_MESSAGE(403, g_resp.code, r);
  }
  web_request(HTTP_POST, "/api/restart", {}, {{"X-Relogio", "2"}}, {}, kHost);
  TEST_ASSERT_EQUAL(403, g_resp.code);
  TEST_ASSERT_FALSE(g_restarted);
}

UT_CASE(web_leituras_de_estado_recusam_endereco_estranho) {
  arrange();
  get("/api/state", "exemplo.com");
  TEST_ASSERT_EQUAL(403, g_resp.code);
  get("/api/diag", "exemplo.com");
  TEST_ASSERT_EQUAL(403, g_resp.code);
  TEST_ASSERT_FALSE(bodyHas("\"fw\""));  // nada do estado vaza
}

UT_CASE(web_post_de_endereco_estranho_e_recusado) {
  arrange();
  web_request(HTTP_POST, "/api/config", {{"city", "x"}}, hdrs(), {}, "exemplo.com");
  TEST_ASSERT_EQUAL(403, g_resp.code);
  TEST_ASSERT_EQUAL(0, (int)cfg.city.length());
}

// ---------- páginas e rotas ----------

UT_CASE(web_pagina_inicial_vem_gzip) {
  arrange();
  get("/");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("text/html; charset=utf-8", g_resp.type.c_str());
  TEST_ASSERT_TRUE(sentHeader("Content-Encoding", "gzip"));
  TEST_ASSERT_EQUAL(PANEL_GZ_LEN, g_resp.body.size());
}

UT_CASE(web_rota_desconhecida_da_404) {
  arrange();
  get("/nao-existe");
  TEST_ASSERT_EQUAL(404, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("nao encontrado", g_resp.body.c_str());
}

UT_CASE(web_rota_desconhecida_no_ap_redireciona) {
  arrange(true);
  get("/nao-existe", "192.168.4.1");
  TEST_ASSERT_EQUAL(302, g_resp.code);
  TEST_ASSERT_TRUE(sentHeader("Location", "http://192.168.4.1/"));
}

UT_CASE(web_loop_atende_pedido_pendente_e_dns_so_no_ap) {
  arrange();
  g_req.pending = true;
  g_req.method = HTTP_GET;
  g_req.uri = "/api/diag";
  g_req.host = kHost;
  webLoop();
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL(0, g_dns_starts);
  TEST_ASSERT_EQUAL(0, g_dns_process);

  arrange(true);
  webLoop();
  TEST_ASSERT_EQUAL(1, g_dns_starts);
  TEST_ASSERT_EQUAL(1, g_dns_process);
}

// ---------- GIF das espécies ----------

UT_CASE(web_gif_da_especie_sai_com_cache) {
  arrange();
  std::string gif = gifBytes(60);
  fs_put("/m/pika.gif", gif);
  get("/m/pika.gif");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(g_resp.streamed);
  TEST_ASSERT_TRUE(g_resp.body == gif);
  TEST_ASSERT_TRUE(sentHeader("Cache-Control", "max-age=604800"));
}

UT_CASE(web_gif_com_nome_invalido_ou_inexistente_da_404) {
  arrange();
  const char* uris[] = {"/m/Pika.gif", "/m/.gif", "/m/pika!.gif", "/m/nao-existe.gif", "/m/pika.png", "/outra/pika.gif", "/m/", "/a.gif"};
  for (const char* u : uris) {
    get(u);
    TEST_ASSERT_EQUAL_MESSAGE(404, g_resp.code, u);
  }
}

UT_CASE(web_gif_por_post_nao_e_gif) {
  arrange();
  fs_put("/m/pika.gif", gifBytes());
  web_request(HTTP_POST, "/m/pika.gif", {}, hdrs(), {}, kHost);
  TEST_ASSERT_EQUAL(404, g_resp.code);
}

UT_CASE(web_gif_sem_memoria_responde_ocupado) {
  arrange();
  fs_put("/m/pika.gif", gifBytes());
  g_free_heap = 5000;
  get("/m/pika.gif");
  TEST_ASSERT_EQUAL(503, g_resp.code);
  TEST_ASSERT_TRUE(sentHeader("Retry-After", "5"));
}

UT_CASE(web_gif_com_pouca_memoria_fecha_o_gif_da_tela_e_serve) {
  arrange();
  abreGifDaTela("pika");
  TEST_ASSERT_TRUE(uiGifOk());
  g_gif.heap_on_close = 30000;  // fechar o GIF devolve memória
  g_free_heap = 5000;
  get("/m/pika.gif");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_FALSE(uiGifOk());
}

// ---------- estado (/api/state) ----------

UT_CASE(web_estado_resumo_do_relogio) {
  arrange();
  cfg.ssid = "Casa";
  cfg.token = "token_de_teste_longo";
  cfg.adminPass = "senha-de-teste";
  cfg.dsId = "ds-1";
  get("/api/state");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(g_resp.chunked);
  TEST_ASSERT_TRUE(bodyHas("\"fw\":\"" FW_VERSION "\""));
  TEST_ASSERT_TRUE(bodyHas("\"great\":0,\"ultra\":0,\"master\":0,\"nextBall\":"));
  TEST_ASSERT_TRUE(bodyHas("\"ap\":false"));
  TEST_ASSERT_TRUE(bodyHas("\"ip\":\"192.168.1.50\""));
  TEST_ASSERT_TRUE(bodyHas("\"tokenSet\":true"));
  TEST_ASSERT_TRUE(bodyHas("\"adminSet\":true"));
  TEST_ASSERT_TRUE(bodyHas("\"gif\":false"));
  TEST_ASSERT_TRUE(bodyHas("\"focus\":{\"active\":false}"));
  TEST_ASSERT_TRUE(bodyHas("\"enc\":{\"active\":false}"));
  TEST_ASSERT_TRUE(bodyHas("\"team\":[]"));
  TEST_ASSERT_EQUAL('}', g_resp.body.back());
}

UT_CASE(web_estado_no_ap_mostra_o_ip_do_ap) {
  arrange(true);
  get("/api/state", "192.168.4.1");
  TEST_ASSERT_TRUE(bodyHas("\"ap\":true"));
  TEST_ASSERT_TRUE(bodyHas("\"ip\":\"192.168.4.1\""));
}

UT_CASE(web_estado_com_foco_e_encontro_de_especie_conhecida) {
  arrange();
  spc("pika", "ELE");
  Mon* m = mon("pika");
  team[0] = m->uid;
  teamCount = 1;
  focus.active = true;
  focus.start = (uint32_t)g_epoch;
  focus.minutes = 25;
  focus.uid = m->uid;
  strlcpy(focus.foe, "pika", sizeof(focus.foe));
  focus.foeLv = 5;
  enc.active = true;
  focus.tier = TIER_LEGEND;
  focus.seed = 99;
  strlcpy(focus.type, "ELE", sizeof(focus.type));
  strlcpy(enc.sp, "pika", sizeof(enc.sp));
  strlcpy(enc.type, "ELE", sizeof(enc.type));
  enc.lv = 4;
  enc.until = (uint32_t)g_epoch + 600;
  enc.src = ENC_TASK;
  enc.shiny = true;
  enc.seed = 1234;
  get("/api/state");
  TEST_ASSERT_TRUE(bodyHas("\"focus\":{\"active\":true"));
  TEST_ASSERT_TRUE(bodyHas("\"foe\":\"pika\""));
  TEST_ASSERT_TRUE(bodyHas("\"tier\":2,\"shiny\":false,\"wx\":0,\"force\":false,\"seed\":99,\"type\":\"ELE\""));
  TEST_ASSERT_TRUE(bodyHas("\"enc\":{\"active\":true,\"sp\":\"pika\",\"lv\":4"));
  TEST_ASSERT_TRUE(bodyHas("\"chances\":[25,40,55,100]"));
  TEST_ASSERT_TRUE(bodyHas("\"type\":\"ELE\",\"tier\":0,\"shiny\":true,\"wx\":0,\"seed\":1234}"));
}

UT_CASE(web_estado_encontro_nao_revelado_manda_o_sorteio) {
  arrange();
  enc.active = true;
  enc.lv = 3;
  enc.tier = TIER_EVOLVED;
  enc.wx = 5;
  enc.seed = 42;
  get("/api/state");
  TEST_ASSERT_TRUE(bodyHas("\"sp\":\"\""));
  TEST_ASSERT_TRUE(bodyHas("\"type\":\"NOR\",\"tier\":1,\"shiny\":false,\"wx\":5,\"seed\":42}"));
}

// ---------- revelar o selvagem sorteado pelo painel (/api/encounter/reveal) ----------

static void revela(const Args& a, const Chunks& c = {}) {
  web_request(HTTP_POST, "/api/encounter/reveal", a, hdrs(), c, kHost);
}

UT_CASE(web_revela_selvagem_com_gif_novo) {
  arrange();
  enc.active = true;
  revela({{"id", "Zubat"}, {"type", "FAN"}}, gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("zubat", enc.sp);
  TEST_ASSERT_EQUAL_STRING("FAN", enc.type);
  TEST_ASSERT_TRUE(fs_has("/m/zubat.gif"));
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
  TEST_ASSERT_NULL(findSpecies("zubat"));  // só vira espécie se for capturado
  // de novo: já foi revelado
  revela({{"id", "onix"}, {"type", "NOR"}}, gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("já foi revelado"));
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
}

UT_CASE(web_revela_adversario_do_foco) {
  arrange();
  spc("pika", "ELE");
  Mon* m = mon("pika");
  team[0] = m->uid;
  teamCount = 1;
  focus.active = true;
  focus.start = (uint32_t)g_epoch;
  focus.minutes = 25;
  focus.uid = m->uid;
  revela({{"for", "focus"}, {"id", "onix"}, {"type", "NOR"}}, gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("onix", focus.foe);
  TEST_ASSERT_TRUE(fs_has("/m/onix.gif"));
  revela({{"for", "focus"}, {"id", "onix"}, {"type", "NOR"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);  // já revelado
  focus.active = false;
  focus.foe[0] = 0;
  revela({{"for", "focus"}, {"id", "onix"}, {"type", "NOR"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);  // sem foco
}

UT_CASE(web_revela_especie_que_ja_existe_sem_gif_ou_com_gif_repetido) {
  arrange();
  spc("pika", "ELE");
  fs_put("/m/pika.gif", gifBytes(50));
  enc.active = true;
  revela({{"id", "pika"}, {"type", "ELE"}});  // sem arquivo: usa o GIF que já está no relógio
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("pika", enc.sp);
  enc.sp[0] = 0;
  revela({{"id", "pika"}, {"type", "ELE"}}, gifUpload(gifBytes()));  // mandou o GIF à toa: descarta
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL(50u, fs_get("/m/pika.gif").size());
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
}

UT_CASE(web_revela_recusa_envio_invalido) {
  arrange();
  enc.active = true;
  revela({{"id", "zubat"}, {"type", "FAN"}});  // espécie nova sem GIF
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Envio inválido"));
  revela({{"id", "zu bat"}, {"type", "FAN"}}, gifUpload(gifBytes()));  // nome inválido
  TEST_ASSERT_EQUAL(400, g_resp.code);
  revela({{"id", "zubat"}, {"type", "XXX"}}, gifUpload(gifBytes()));  // tipo inválido
  TEST_ASSERT_EQUAL(400, g_resp.code);
  revela({{"id", "zubat"}, {"type", "FAN"}}, gifUpload("GIF"));  // arquivo pequeno demais
  TEST_ASSERT_EQUAL(400, g_resp.code);
  revela({{"id", "zubat"}, {"type", "FAN"}}, gifUpload(std::string(40, 'x')));  // não é GIF
  TEST_ASSERT_EQUAL(400, g_resp.code);
  revela({{"id", "zubat"}, {"type", "FAN"}}, {{0, ""}, {1, gifBytes()}, {3, ""}});  // envio interrompido
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("", enc.sp);
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
  TEST_ASSERT_FALSE(fs_has("/m/zubat.gif"));
  enc.active = false;  // sem encontro: nada a revelar
  revela({{"id", "zubat"}, {"type", "FAN"}}, gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("já foi revelado"));
}

UT_CASE(web_recarregar_gif_responde_ok) {
  arrange();
  post("/api/gif/reload");
  TEST_ASSERT_EQUAL(200, g_resp.code);
}

UT_CASE(web_estado_lista_tarefas_time_especies_pc_e_ginasios) {
  arrange();
  spc("pika", "ELE");
  spc("bulba", "PLA");
  Mon* a = mon("pika");
  Mon* b = mon("bulba");
  uint16_t ua = a->uid, ub = b->uid;
  team[0] = ua;
  team[1] = ub;
  teamCount = 2;
  taskCount = 2;
  strlcpy(tasks[0].name, "Ler \"livro\" \\ x\ty", sizeof(tasks[0].name));
  tasks[0].urgent = true;
  strlcpy(tasks[1].name, "Arrumar", sizeof(tasks[1].name));
  tasks[1].urgent = false;
  get("/api/state");
  TEST_ASSERT_TRUE(bodyHas("\"tasks\":[{\"name\":\"Ler \\\"livro\\\" \\\\ x y\",\"urgent\":true},{\"name\":\"Arrumar\",\"urgent\":false}]"));
  TEST_ASSERT_TRUE(bodyHas("\"team\":[" + std::to_string(ua) + "," + std::to_string(ub) + "]"));
  TEST_ASSERT_TRUE(bodyHas("{\"id\":\"pika\",\"type\":\"ELE\",\"use\":1,"));
  TEST_ASSERT_TRUE(bodyHas("{\"id\":\"bulba\",\"type\":\"PLA\",\"use\":1,"));
  TEST_ASSERT_TRUE(bodyHas("\"u\":" + std::to_string(ua) + ",\"sp\":\"pika\""));
  TEST_ASSERT_TRUE(bodyHas("\"gyms\":[{\"type\":"));
  TEST_ASSERT_TRUE(bodyHas("\"why\":\"Precisa de um Pok"));
}

UT_CASE(web_estado_com_pouca_memoria_responde_ocupado) {
  arrange();
  g_free_heap = 6000;  // memória livre abaixo de 7000
  get("/api/state");
  TEST_ASSERT_EQUAL(503, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"busy\":true"));

  g_free_heap = 33000;
  g_max_block = 3000;  // bloco contínuo abaixo de 4000
  get("/api/state");
  TEST_ASSERT_EQUAL(503, g_resp.code);

  g_max_block = 20000;
  get("/api/state");
  TEST_ASSERT_EQUAL(200, g_resp.code);
}

UT_CASE(web_estado_com_pouca_memoria_fecha_o_gif_e_responde) {
  arrange();
  abreGifDaTela("pika");
  g_gif.heap_on_close = 30000;
  g_free_heap = 5000;
  get("/api/state");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"gif\":false"));
}

UT_CASE(web_estado_no_modo_ap_fica_com_ip_do_ap) {
  arrange(true);
  get("/api/state", "192.168.4.1");
  TEST_ASSERT_EQUAL(200, g_resp.code);
}

// ---------- diagnóstico (/api/diag) ----------

UT_CASE(web_diagnostico_sem_reinicios_e_com_erro_limpo) {
  arrange();
  strlcpy(notionErr, "a\"b\\c\td", sizeof(notionErr));
  get("/api/diag");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(g_resp.chunked);
  TEST_ASSERT_TRUE(bodyHas("\"notionErr\":\"a b c d\",\"boots\":[]}"));
  TEST_ASSERT_TRUE(bodyHas("\"gif\":false"));
}

UT_CASE(web_diagnostico_lista_os_reinicios_do_mais_novo) {
  arrange();
  BootLog log;
  memset(&log, 0, sizeof(log));
  log.n = 2;
  log.r[0] = BootRec{1, 2, 3, 1, 0x40201000, 100, 200, 300};
  log.r[1] = BootRec{6, 0, 4, 0, 0x40203000, 50, 60, 70};
  saveBlob("/boots.bin", 1, &log, sizeof(log));
  get("/api/diag");
  size_t novo = g_resp.body.find("\"r\":6,\"x\":0");
  size_t velho = g_resp.body.find("\"r\":1,\"x\":2");
  TEST_ASSERT_TRUE(novo != std::string::npos);
  TEST_ASSERT_TRUE(velho != std::string::npos);
  TEST_ASSERT_TRUE(novo < velho);
  TEST_ASSERT_TRUE(bodyHas("\"st\":4"));
}

UT_CASE(web_diagnostico_com_gif_aberto_mostra_gif_true) {
  arrange();
  abreGifDaTela("pika");
  get("/api/diag");
  TEST_ASSERT_TRUE(bodyHas("\"gif\":true"));
}

// ---------- configuração (/api/config) ----------

UT_CASE(web_config_vazia_salva_e_responde_ok) {
  arrange();
  post("/api/config");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"ok\":true"));
  TEST_ASSERT_TRUE(fs_has("/cfg.json"));
  TEST_ASSERT_FALSE(g_restarted);
}

UT_CASE(web_config_falha_ao_salvar_responde_500) {
  arrange();
  g_fs_open_w_fail = true;
  post("/api/config", {{"city", "curitiba"}});
  TEST_ASSERT_EQUAL(500, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("salvar"));
}

UT_CASE(web_config_trocar_rede_ou_senha_wifi_reinicia) {
  arrange();
  cfg.ssid = "Casa";
  post("/api/config", {{"ssid", "Casa"}, {"pass", ""}});  // mesma rede e senha vazia: nada muda
  TEST_ASSERT_FALSE(g_restarted);
  post("/api/config", {{"ssid", "Casa Nova"}});
  TEST_ASSERT_TRUE(g_restarted);
  TEST_ASSERT_EQUAL_STRING("Casa Nova", cfg.ssid.c_str());
  TEST_ASSERT_TRUE(bodyHas("\"ok\":true"));

  g_restarted = false;
  post("/api/config", {{"pass", "12345678"}});
  TEST_ASSERT_TRUE(g_restarted);
  TEST_ASSERT_EQUAL_STRING("12345678", cfg.pass.c_str());
}

UT_CASE(web_config_senha_do_painel_tem_de_ter_8_a_63) {
  arrange();
  post("/api/config", {{"admin", "curta"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("8 a 63"));
  post("/api/config", {{"admin", std::string(64, 'x')}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/config", {{"admin", ""}});  // vazio: não mexe
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL(0, (int)cfg.adminPass.length());
  post("/api/config", {{"admin", "senha-nova-1"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("senha-nova-1", cfg.adminPass.c_str());
}

UT_CASE(web_config_token_base_de_tarefas_e_atividades) {
  arrange();
  post("/api/config", {{"token", "  secret_ntn_token_123  "}});
  TEST_ASSERT_EQUAL_STRING("secret_ntn_token_123", cfg.token.c_str());
  post("/api/config", {{"token", ""}});
  TEST_ASSERT_EQUAL_STRING("secret_ntn_token_123", cfg.token.c_str());

  fs_put("/tasks.bin", "antigo");
  post("/api/config", {{"ds", "0123456789abcdef"}});
  TEST_ASSERT_EQUAL_STRING("0123456789abcdef", cfg.dsId.c_str());
  TEST_ASSERT_EQUAL(kDefaultEpoch, cfg.taskCut);
  TEST_ASSERT_FALSE(fs_has("/tasks.bin"));

  cfg.taskCut = 5;
  post("/api/config", {{"ds", "0123456789abcdef"}});  // mesma base: nada muda
  TEST_ASSERT_EQUAL(5, cfg.taskCut);
  post("/api/config", {{"ds", "curto"}});  // id curto demais: ignorado
  TEST_ASSERT_EQUAL_STRING("0123456789abcdef", cfg.dsId.c_str());

  g_epoch = 0;  // hora não sincronizada: o corte fica em 0
  post("/api/config", {{"ds", "fedcba9876543210"}});
  TEST_ASSERT_EQUAL(0, cfg.taskCut);

  post("/api/config", {{"act", "abcdefghijk"}});
  TEST_ASSERT_EQUAL_STRING("abcdefghijk", cfg.actDs.c_str());
  post("/api/config", {{"act", "curto"}});
  TEST_ASSERT_EQUAL_STRING("abcdefghijk", cfg.actDs.c_str());
}

UT_CASE(web_config_clima_e_tela) {
  arrange();
  post("/api/config", {{"city", "curitiba"}, {"lat", "-22.5"}, {"lon", "-43.25"}, {"bright", "150"}, {"blinv", "0"},
                       {"purple", "1"}, {"fixpage", "1"}});
  TEST_ASSERT_EQUAL_STRING("CURITIBA", cfg.city.c_str());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -22.5f, cfg.lat);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -43.25f, cfg.lon);
  TEST_ASSERT_EQUAL(100, cfg.bright);
  TEST_ASSERT_FALSE(cfg.blInvert);
  TEST_ASSERT_TRUE(cfg.purple);
  TEST_ASSERT_TRUE(cfg.pageFixed);
  post("/api/config", {{"bright", "1"}, {"blinv", "1"}, {"purple", "0"}, {"fixpage", "0"}});
  TEST_ASSERT_EQUAL(5, cfg.bright);
  TEST_ASSERT_TRUE(cfg.blInvert);
  TEST_ASSERT_FALSE(cfg.purple);
  TEST_ASSERT_FALSE(cfg.pageFixed);
}

// ---------- time (/api/team) ----------

UT_CASE(web_time_valida_os_ids_e_grava_a_ordem) {
  arrange();
  spc("pika");
  for (int i = 0; i < 7; i++) mon("pika");
  uint16_t u[7];
  for (int i = 0; i < 7; i++) u[i] = mons[i].uid;
  std::string a = std::to_string(u[0]), b = std::to_string(u[1]);

  post("/api/team", {{"ids", ""}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("pelo menos um"));
  post("/api/team", {{"ids", "9999"}});
  TEST_ASSERT_TRUE(bodyHas("encontrado"));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/team", {{"ids", a + "," + a}});
  TEST_ASSERT_TRUE(bodyHas("duas vezes"));
  std::string muitos;
  for (int i = 0; i < 7; i++) muitos += (i ? "," : "") + std::to_string(u[i]);
  post("/api/team", {{"ids", muitos}});
  TEST_ASSERT_TRUE(bodyHas("no m"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/team", {{"ids", b + ",,  " + a + ","}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL(2, teamCount);
  TEST_ASSERT_EQUAL(u[1], team[0]);
  TEST_ASSERT_EQUAL(u[0], team[1]);
}

// ---------- envio de GIF (/api/upload) ----------

UT_CASE(web_envio_de_gif_novo_cria_pokemon_no_pc) {
  arrange();
  envia("pika-1", "ELE", gifUpload(gifBytes(100)));
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"isNew\":true"));
  TEST_ASSERT_TRUE(bodyHas("\"pcFull\":false"));
  TEST_ASSERT_EQUAL(1, monCount);
  TEST_ASSERT_TRUE(bodyHas("\"uid\":" + std::to_string(mons[0].uid)));
  TEST_ASSERT_TRUE(fs_has("/m/pika-1.gif"));
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
  TEST_ASSERT_EQUAL_STRING("ELE", findSpecies("pika-1")->type);
}

UT_CASE(web_envio_de_especie_existente_so_troca_o_gif_e_o_tipo) {
  arrange();
  spc("pika", "NOR");
  mon("pika");
  envia("pika", "ELE", gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"isNew\":false"));
  TEST_ASSERT_TRUE(bodyHas("\"uid\":0"));
  TEST_ASSERT_EQUAL(1, monCount);
  TEST_ASSERT_EQUAL_STRING("ELE", findSpecies("pika")->type);
}

UT_CASE(web_envio_com_pc_cheio_avisa_e_nao_cria_pokemon) {
  arrange();
  spc("bulba");
  for (int i = 0; i < MAX_MONS; i++) mon("bulba");
  envia("pika", "ELE", gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"pcFull\":true"));
  TEST_ASSERT_TRUE(bodyHas("\"uid\":0"));
  TEST_ASSERT_EQUAL(MAX_MONS, monCount);
  TEST_ASSERT_NOT_NULL(findSpecies("pika"));
}

UT_CASE(web_envio_de_especie_nova_com_limite_de_especies) {
  arrange();
  for (int i = 0; i < MAX_SPECIES; i++) spc(("sp" + std::to_string(i)).c_str());
  envia("pika", "ELE", gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Limite de esp"));
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
  TEST_ASSERT_EQUAL(0, monCount);
}

UT_CASE(web_envio_com_dados_invalidos_e_recusado) {
  arrange();
  envia("pika!", "ELE", gifUpload(gifBytes()));  // caractere inválido no nome
  TEST_ASSERT_EQUAL(400, g_resp.code);
  envia("pika", "XXX", gifUpload(gifBytes()));  // tipo que não existe
  TEST_ASSERT_EQUAL(400, g_resp.code);
  envia("abcdefghijklmnop", "ELE", gifUpload(gifBytes()));  // 16 letras
  TEST_ASSERT_EQUAL(400, g_resp.code);
  envia("", "ELE", gifUpload(gifBytes()));  // nome vazio
  TEST_ASSERT_EQUAL(400, g_resp.code);
  envia("pika", "ELE", gifUpload("PNG" + std::string(40, 'x')));  // não é GIF
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Envio inv"));
  envia("pika", "ELE", {{0, ""}, {1, "tiny"}, {2, ""}});  // pequeno demais
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_EQUAL(0, monCount);
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
}

UT_CASE(web_envio_grande_demais_e_recusado) {
  arrange();
  std::string big(170000, 'G');
  big.replace(0, 3, "GIF");
  envia("pika", "ELE", {{0, ""}, {1, big}, {2, ""}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("GIF grande demais"));
  TEST_ASSERT_FALSE(fs_has("/m/_up.gif"));
}

UT_CASE(web_envio_que_falha_no_meio_nao_grava) {
  arrange();
  envia("pika", "ELE", {{0, ""}, {1, gifBytes()}, {3, ""}});  // interrompido
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_FALSE(fs_has("/m/pika.gif"));

  g_fs_open_w_fail = true;  // arquivo não abre para gravar
  envia("pika", "ELE", gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  g_fs_open_w_fail = false;

  g_fs_write_fail = true;  // disco cheio na gravação
  envia("pika", "ELE", gifUpload(gifBytes()));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  g_fs_write_fail = false;

  // um pedaço com estado desconhecido é ignorado; o envio normal continua valendo
  envia("pika", "ELE", {{0, ""}, {7, "lixo"}, {1, gifBytes()}, {2, ""}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(fs_has("/m/pika.gif"));
}

UT_CASE(web_envio_sem_permissao_nao_grava) {
  arrange();
  envia("pika", "ELE", gifUpload(gifBytes()), false);  // sem cabeçalho X-Relogio
  TEST_ASSERT_EQUAL(403, g_resp.code);
  TEST_ASSERT_FALSE(fs_has("/m/pika.gif"));

  cfg.adminPass = "senha-de-teste";  // senha errada no envio
  web_request(HTTP_POST, "/api/upload", {{"id", "pika"}, {"type", "ELE"}},
              {{"X-Relogio", "1"}, {"Authorization", "admin:errada"}}, gifUpload(gifBytes()), kHost);
  TEST_ASSERT_EQUAL(401, g_resp.code);
  TEST_ASSERT_FALSE(fs_has("/m/pika.gif"));

  web_request(HTTP_POST, "/api/upload", {{"id", "pika"}, {"type", "ELE"}}, hdrs(), gifUpload(gifBytes()),
              "exemplo.com");  // endereço estranho
  TEST_ASSERT_EQUAL(403, g_resp.code);
  TEST_ASSERT_FALSE(fs_has("/m/pika.gif"));
}

UT_CASE(web_envio_sumido_do_disco_e_recusado) {
  arrange();
  envia("pika", "ELE", gifUpload(gifBytes()));  // ok: o arquivo vira /m/pika.gif
  TEST_ASSERT_EQUAL(200, g_resp.code);
  // o envio anterior deixou o início aceito; sem arquivo de envio no disco, a conclusão recusa
  web_request(HTTP_POST, "/api/upload", {{"id", "bulba"}, {"type", "NOR"}}, hdrs(), {}, kHost);
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Envio inv"));
}

// ---------- PC, time e nomes ----------

UT_CASE(web_solta_pokemon_do_pc) {
  arrange();
  spc("pika");
  Mon* a = mon("pika");
  Mon* b = mon("pika");
  mon("pika");
  uint16_t ua = a->uid, ub = b->uid;
  team[0] = ua;
  teamCount = 1;
  post("/api/release", {{"uid", std::to_string(ub)}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL(2, monCount);
  TEST_ASSERT_NULL(findMon(ub));
  TEST_ASSERT_NOT_NULL(findMon(ua));
}

UT_CASE(web_solta_o_unico_do_time_e_recria_o_time) {
  arrange();
  spc("pika");
  Mon* a = mon("pika");
  mon("pika");
  uint16_t ua = a->uid;
  uint16_t first = mons[1].uid;
  team[0] = ua;
  teamCount = 1;
  post("/api/release", {{"uid", std::to_string(ua)}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL(1, teamCount);
  TEST_ASSERT_EQUAL(mons[0].uid, team[0]);
  TEST_ASSERT_EQUAL(first, team[0]);
}

UT_CASE(web_solta_recusa_casos_invalidos) {
  arrange();
  spc("pika");
  Mon* a = mon("pika");
  Mon* b = mon("pika");
  uint16_t ua = a->uid, ub = b->uid;
  team[0] = ua;
  teamCount = 1;

  post("/api/release", {{"uid", "9999"}});
  TEST_ASSERT_TRUE(bodyHas("encontrado"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  focus.active = true;
  focus.uid = ua;
  post("/api/release", {{"uid", std::to_string(ua)}});
  TEST_ASSERT_TRUE(bodyHas("batalhando"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  focus.uid = ub;  // batalha de outro Pokémon: pode soltar este
  post("/api/release", {{"uid", std::to_string(ua)}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  focus.active = false;

  post("/api/release", {{"uid", std::to_string(ub)}});
  TEST_ASSERT_TRUE(bodyHas("pelo menos um"));
  TEST_ASSERT_EQUAL(400, g_resp.code);
}

UT_CASE(web_apelido_valido_e_recusado) {
  arrange();
  spc("pika");
  Mon* a = mon("pika");
  std::string u = std::to_string(a->uid);
  post("/api/nick", {{"uid", u}, {"nick", "pika boo-1"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("PIKA BOO-1", mons[0].nick);
  post("/api/nick", {{"uid", u}, {"nick", ""}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("", mons[0].nick);
  post("/api/nick", {{"uid", u}, {"nick", "um-dois-tres-4"}});  // 14 letras
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/nick", {{"uid", u}, {"nick", "a@b"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/nick", {{"uid", "9999"}, {"nick", "x"}});
  TEST_ASSERT_TRUE(bodyHas("encontrado"));
  TEST_ASSERT_EQUAL(400, g_resp.code);
}

UT_CASE(web_caixa_troca_e_recusa_caixa_cheia) {
  arrange();
  spc("pika");
  for (int i = 0; i < MAX_MONS; i++) mon("pika");  // 15 na caixa 0, 15 na caixa 1
  uint16_t u0 = mons[0].uid, u15 = mons[BOX_SIZE].uid;
  TEST_ASSERT_EQUAL(0, mons[0].box);
  TEST_ASSERT_EQUAL(1, mons[BOX_SIZE].box);

  post("/api/box", {{"uid", std::to_string(u0)}, {"box", "1"}});  // caixa 1 cheia
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("cheia"));
  post("/api/box", {{"uid", std::to_string(u15)}, {"box", "1"}});  // já está nela: pode
  TEST_ASSERT_EQUAL(200, g_resp.code);
  post("/api/box", {{"uid", std::to_string(u0)}, {"box", "5"}});
  TEST_ASSERT_TRUE(bodyHas("inv"));
  post("/api/box", {{"uid", std::to_string(u0)}, {"box", "-1"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/box", {{"uid", "9999"}, {"box", "0"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/box", {{"uid", std::to_string(u15)}, {"box", "0"}});  // caixa 0 cheia
  TEST_ASSERT_EQUAL(400, g_resp.code);

  // abre vaga na caixa 1 e muda um Pokémon da caixa 0 para lá
  uint16_t ultimo = mons[MAX_MONS - 1].uid;
  post("/api/release", {{"uid", std::to_string(ultimo)}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  post("/api/box", {{"uid", std::to_string(u0)}, {"box", "1"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL(1, findMon(u0)->box);
}

UT_CASE(web_especie_apaga_e_troca_tipo) {
  arrange();
  spc("pika", "NOR");
  spc("bulba", "PLA");
  mon("pika");
  post("/api/species/delete", {{"id", "nao-existe"}});
  TEST_ASSERT_TRUE(bodyHas("n"));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/species/delete", {{"id", "pika"}});
  TEST_ASSERT_TRUE(bodyHas("Ainda h"));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/species/delete", {{"id", "bulba"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_NULL(findSpecies("bulba"));

  post("/api/settype", {{"id", "pika"}, {"type", "FOG"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_EQUAL_STRING("FOG", findSpecies("pika")->type);
  post("/api/settype", {{"id", "nao-existe"}, {"type", "FOG"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/settype", {{"id", "pika"}, {"type", "XXX"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
}

// ---------- atividades, foco, encontros e jornada ----------

UT_CASE(web_atividade_da_xp_e_avisa_quando_sobe_de_nivel) {
  arrange();
  spc("pika", "ELE");
  Mon* m = mon("pika");
  team[0] = m->uid;
  teamCount = 1;
  post("/api/activity", {{"tipo", "Tartaruga"}, {"min", "30"}});
  TEST_ASSERT_TRUE(bodyHas("Atividade inv"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/activity", {{"tipo", "Caminhada"}, {"min", "30"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"ups\":0"));
  TEST_ASSERT_EQUAL(1, trainer.exStreak);  // primeiro dia de exercício: sem bola ainda
  TEST_ASSERT_TRUE(bodyHas("\"exBall\":-1"));

  trainer.exStreak = 13;  // ontem foi o 13º dia: hoje vem a Master Ball
  trainer.lastExDay = (uint32_t)((g_epoch - 3 * 3600) / 86400) - 1;
  post("/api/activity", {{"tipo", "Academia"}, {"min", "40"}});
  TEST_ASSERT_TRUE(bodyHas("\"exBall\":3"));
  TEST_ASSERT_EQUAL(1, trainer.master);
  post("/api/activity", {{"tipo", "Outro"}, {"min", "10"}});  // não é exercício
  TEST_ASSERT_TRUE(bodyHas("\"exBall\":-1"));

  mons[0].lv = 1;
  mons[0].xp = needXp(1) - 1;  // qualquer XP leva ao nível seguinte
  post("/api/activity", {{"tipo", "Corrida"}, {"min", "600"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_FALSE(bodyHas("\"ups\":0"));
}

UT_CASE(web_foco_inicia_para_e_recusa) {
  arrange();
  spc("pika", "NOR");
  Mon* m = mon("pika");
  team[0] = m->uid;
  teamCount = 1;

  post("/api/focus/start", {{"min", "3"}});
  TEST_ASSERT_TRUE(bodyHas("entre 5 e 120"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/focus/start", {{"min", "25"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"minutes\":25"));
  TEST_ASSERT_TRUE(focus.active);

  post("/api/focus/start", {{"min", "25"}});
  TEST_ASSERT_TRUE(bodyHas("Já existe"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/focus/stop");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_FALSE(focus.active);
  post("/api/focus/stop");
  TEST_ASSERT_TRUE(bodyHas("Nenhum foco"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/focus/start", {{"gym", "0"}});  // ginásio exige nível 5
  TEST_ASSERT_TRUE(bodyHas("nivel 5") || bodyHas("nível 5"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/focus/start", {{"gym", ""}});  // gym vazio = foco comum; sem min = 25 min
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"minutes\":25"));
}

UT_CASE(web_encontro_captura_e_foge) {
  arrange();
  spc("pika", "NOR");
  Mon* m = mon("pika");
  team[0] = m->uid;
  teamCount = 1;
  post("/api/encounter/catch");
  TEST_ASSERT_TRUE(bodyHas("Nenhum Pok"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  enc.active = true;
  strlcpy(enc.sp, "pika", sizeof(enc.sp));
  enc.lv = 2;
  enc.until = (uint32_t)g_epoch + 600;
  trainer.balls = 0;
  post("/api/encounter/catch");
  TEST_ASSERT_TRUE(bodyHas("Sem Pok"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  trainer.balls = 5;
  post("/api/encounter/catch");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"result\":"));
  TEST_ASSERT_TRUE(bodyHas("\"ball\":0,\"left\":4"));

  // escolhendo a bola: tipo inválido é recusado; Master Ball sempre captura
  enc.active = true;
  post("/api/encounter/catch", {{"ball", "7"}});
  TEST_ASSERT_TRUE(bodyHas("lido"));
  TEST_ASSERT_EQUAL(400, g_resp.code);
  post("/api/encounter/catch", {{"ball", "-1"}});
  TEST_ASSERT_EQUAL(400, g_resp.code);
  trainer.master = 1;
  post("/api/encounter/catch", {{"ball", "3"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"result\":1"));
  TEST_ASSERT_TRUE(bodyHas("\"ball\":3,\"left\":0"));

  enc.active = true;
  post("/api/encounter/run");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"ok\":true"));
}

UT_CASE(web_recomecar_a_jornada_valida_a_confirmacao_e_a_especie) {
  arrange();
  post("/api/reset");
  TEST_ASSERT_TRUE(bodyHas("Confirma"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/reset", {{"confirm", "RECOMECAR"}});  // sem espécies no relógio
  TEST_ASSERT_TRUE(bodyHas("Nenhuma esp"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  spc("pika");
  spc("bulba");
  post("/api/reset", {{"confirm", "RECOMECAR"}, {"sp", "nao-existe"}});
  TEST_ASSERT_TRUE(bodyHas("no rel"));
  TEST_ASSERT_EQUAL(400, g_resp.code);

  post("/api/reset", {{"confirm", "RECOMECAR"}, {"sp", "pika"}});
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"sp\":\"pika\""));
  TEST_ASSERT_EQUAL(1, monCount);
  TEST_ASSERT_EQUAL(mons[0].uid, team[0]);

  post("/api/reset", {{"confirm", "RECOMECAR"}});  // sorteia entre as espécies
  TEST_ASSERT_EQUAL(200, g_resp.code);
}

UT_CASE(web_atualiza_dados_e_reinicia) {
  arrange();
  post("/api/refresh");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_FALSE(g_restarted);
  post("/api/restart");
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(g_restarted);
}

// ---------- atualização pelo Wi-Fi (/api/ota) ----------
// handleOtaChunk e handleOtaDone não mudam: aqui só se testa o que chega a eles.

UT_CASE(web_ota_sem_permissao_nao_comeca_a_gravar) {
  arrange();
  web_request(HTTP_POST, "/api/ota", {}, hdrs(false), gifUpload("firmware-de-teste"), kHost);
  TEST_ASSERT_EQUAL(403, g_resp.code);
  TEST_ASSERT_EQUAL(0, g_update_begin_calls);
  TEST_ASSERT_EQUAL(0, g_update_write_calls);
  TEST_ASSERT_EQUAL(0, g_update_end_calls);

  web_request(HTTP_POST, "/api/ota", {}, hdrs(), {}, kHost);
  TEST_ASSERT_EQUAL(400, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Nenhum arquivo"));
}

UT_CASE(web_ota_falha_ao_iniciar_mostra_erro_500) {
  arrange();
  g_update_begin_ok = false;
  g_update_err = "Sem espaco";
  web_request(HTTP_POST, "/api/ota", {}, hdrs(), gifUpload("firmware"), kHost);
  TEST_ASSERT_EQUAL(500, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Falha na atualiza"));
  TEST_ASSERT_TRUE(bodyHas("Sem espaco"));
  TEST_ASSERT_EQUAL(0, g_update_write_calls);
  TEST_ASSERT_EQUAL(0, g_update_end_calls);
  TEST_ASSERT_FALSE(g_restarted);
}

UT_CASE(web_ota_falha_na_escrita_nao_fecha_a_gravacao) {
  arrange();
  g_update_write_ok = false;
  g_update_err = "Escrita";
  web_request(HTTP_POST, "/api/ota", {}, hdrs(), gifUpload("firmware"), kHost);
  TEST_ASSERT_EQUAL(500, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Escrita"));
  TEST_ASSERT_EQUAL(1, g_update_write_calls);
  TEST_ASSERT_EQUAL(0, g_update_end_calls);
}

UT_CASE(web_ota_falha_ao_fechar_mostra_erro_500) {
  arrange();
  g_update_end_ok = false;
  g_update_err = "Assinatura";
  web_request(HTTP_POST, "/api/ota", {}, hdrs(), gifUpload("firmware"), kHost);
  TEST_ASSERT_EQUAL(500, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Assinatura"));
  TEST_ASSERT_EQUAL(1, g_update_end_calls);
  TEST_ASSERT_FALSE(g_restarted);
}

UT_CASE(web_ota_interrompida_fecha_e_recusa) {
  arrange();
  web_request(HTTP_POST, "/api/ota", {}, hdrs(), {{0, ""}, {1, "firmware"}, {3, ""}}, kHost);
  TEST_ASSERT_EQUAL(500, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("Envio interrompido"));
  TEST_ASSERT_EQUAL(1, g_update_end_calls);
  TEST_ASSERT_FALSE(g_restarted);
}

UT_CASE(web_ota_pedaco_de_estado_desconhecido_e_ignorado) {
  arrange();
  web_request(HTTP_POST, "/api/ota", {}, hdrs(), {{0, ""}, {9, "x"}, {3, ""}}, kHost);
  TEST_ASSERT_EQUAL(500, g_resp.code);
  TEST_ASSERT_EQUAL(0, g_update_write_calls);
}

// Último caso do programa: a atualização dá certo e congela a migalha da RTC (diagFreeze).
UT_CASE(web_ota_sucesso_reinicia_e_congela_a_rtc) {
  arrange();
  web_request(HTTP_POST, "/api/ota", {}, hdrs(), gifUpload("firmware-de-teste"), kHost);
  TEST_ASSERT_EQUAL(200, g_resp.code);
  TEST_ASSERT_TRUE(bodyHas("\"ok\":true"));
  TEST_ASSERT_TRUE(g_restarted);
  TEST_ASSERT_EQUAL((uint32_t)((1000000u - 0x1000u) & 0xFFFFF000u), (uint32_t)g_update_begin_size);
  size_t antes = g_rtc_write_blocks.size();
  diagStage(3);  // congelada: não escreve mais na RTC até reiniciar
  TEST_ASSERT_EQUAL(antes, g_rtc_write_blocks.size());
}
