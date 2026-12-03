// store.cpp: configuração, espécies, Pokémon do PC, time e blocos binários no LittleFS.
#include "../common/harness.h"
#include "../../src/app.h"

// Mundo limpo: o FS já foi zerado pelo setUp; aqui zeramos o que fica em RAM.
static void resetStore() {
  cfg = Config();
  speciesCount = 0;
  monCount = 0;
  teamCount = 0;
  starterNew = false;
  loadMons();  // sem arquivos nem GIFs: só zera o contador de uids
}

static void putGif(const char* id) { fs_put(std::string("/m/") + id + ".gif", "GIF"); }

// ---------- inicialização e configuração ----------

UT_CASE(storeinit_apaga_formato_antigo_e_abre) {
  fs_put("/prev.bin", "velho");
  storeInit();
  TEST_ASSERT_FALSE(fs_has("/prev.bin"));
  TEST_ASSERT_EQUAL(0, g_fs_format_calls);
}

UT_CASE(storeinit_formata_quando_o_fs_nao_abre) {
  fs_put("/cfg.json", "{}");
  g_fs_begin_results = {false, true};  // falha, depois do formato dá certo
  storeInit();
  TEST_ASSERT_EQUAL(1, g_fs_format_calls);
  TEST_ASSERT_FALSE(fs_has("/cfg.json"));
}

UT_CASE(storeinit_continua_mesmo_se_o_formato_nao_resolver) {
  g_fs_begin_results = {false, false};
  storeInit();
  TEST_ASSERT_EQUAL(1, g_fs_format_calls);
}

UT_CASE(loadconfig_sem_arquivo_usa_os_padroes) {
  resetStore();
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("06036fbb-62c6-463b-8692-7fc7ed2b527c", cfg.dsId.c_str());
  TEST_ASSERT_EQUAL_STRING("429e6c68-1b68-8102-9d94-000b06977241", cfg.actDs.c_str());
  TEST_ASSERT_EQUAL_STRING("SAO PAULO", cfg.city.c_str());
  TEST_ASSERT_EQUAL(80, cfg.bright);
  TEST_ASSERT_TRUE(cfg.blInvert);
  TEST_ASSERT_FALSE(cfg.purple);
  TEST_ASSERT_EQUAL(0, cfg.taskCut);
}

UT_CASE(loadconfig_arquivo_corrompido_mantem_os_padroes) {
  resetStore();
  fs_put("/cfg.json", "{ruim");
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("SAO PAULO", cfg.city.c_str());
  TEST_ASSERT_EQUAL_STRING("", cfg.ssid.c_str());
}

UT_CASE(loadconfig_le_todos_os_campos) {
  resetStore();
  fs_put("/cfg.json",
         "{\"ssid\":\"Casa\",\"pass\":\"123\",\"token\":\"tok\",\"admin\":\"adm\","
         "\"ds\":\"aaaaaaaaaaaaaaaa\",\"act\":\"bbbbbbbbbbbbbbbbbbbb\",\"city\":\"RECIFE\","
         "\"lat\":-8.05,\"lon\":-34.9,\"bright\":40,\"blinv\":false,\"purple\":true,"
         "\"fixpage\":true,\"tcut\":1700000000}");
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("Casa", cfg.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("123", cfg.pass.c_str());
  TEST_ASSERT_EQUAL_STRING("tok", cfg.token.c_str());
  TEST_ASSERT_EQUAL_STRING("adm", cfg.adminPass.c_str());
  TEST_ASSERT_EQUAL_STRING("aaaaaaaaaaaaaaaa", cfg.dsId.c_str());
  TEST_ASSERT_EQUAL_STRING("bbbbbbbbbbbbbbbbbbbb", cfg.actDs.c_str());
  TEST_ASSERT_EQUAL_STRING("RECIFE", cfg.city.c_str());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -8.05f, cfg.lat);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -34.9f, cfg.lon);
  TEST_ASSERT_EQUAL(40, cfg.bright);
  TEST_ASSERT_FALSE(cfg.blInvert);
  TEST_ASSERT_TRUE(cfg.purple);
  TEST_ASSERT_TRUE(cfg.pageFixed);
  TEST_ASSERT_EQUAL(1700000000u, cfg.taskCut);
}

UT_CASE(loadconfig_sem_ds_nem_act_mantem_os_padroes) {
  resetStore();
  fs_put("/cfg.json", "{\"city\":\"RECIFE\"}");  // nenhuma das chaves de planilha
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("06036fbb-62c6-463b-8692-7fc7ed2b527c", cfg.dsId.c_str());
  TEST_ASSERT_EQUAL_STRING("429e6c68-1b68-8102-9d94-000b06977241", cfg.actDs.c_str());
  TEST_ASSERT_EQUAL_STRING("RECIFE", cfg.city.c_str());
}

UT_CASE(loadconfig_ignora_tipo_errado_e_id_curto) {
  resetStore();
  fs_put("/cfg.json", "{\"ssid\":5,\"pass\":[1],\"ds\":\"curto\",\"act\":\"\",\"city\":false,"
                      "\"lat\":\"x\",\"bright\":\"y\"}");
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("", cfg.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("", cfg.pass.c_str());
  TEST_ASSERT_EQUAL_STRING("06036fbb-62c6-463b-8692-7fc7ed2b527c", cfg.dsId.c_str());
  TEST_ASSERT_EQUAL_STRING("429e6c68-1b68-8102-9d94-000b06977241", cfg.actDs.c_str());
  TEST_ASSERT_EQUAL_STRING("SAO PAULO", cfg.city.c_str());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -23.55f, cfg.lat);
  TEST_ASSERT_EQUAL(80, cfg.bright);
}

UT_CASE(saveconfig_grava_e_le_de_volta) {
  resetStore();
  cfg.ssid = "Rede";
  cfg.token = "tk";
  cfg.city = "CURITIBA";
  cfg.bright = 55;
  cfg.taskCut = 99;
  TEST_ASSERT_TRUE(saveConfig());
  TEST_ASSERT_TRUE(fs_has("/cfg.json"));
  cfg = Config();
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("Rede", cfg.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("tk", cfg.token.c_str());
  TEST_ASSERT_EQUAL_STRING("CURITIBA", cfg.city.c_str());
  TEST_ASSERT_EQUAL(55, cfg.bright);
  TEST_ASSERT_EQUAL(99u, cfg.taskCut);
}

UT_CASE(saveconfig_falha_quando_nao_consegue_gravar) {
  resetStore();
  g_fs_open_w_fail = true;
  TEST_ASSERT_FALSE(saveConfig());
}

// ---------- espécies ----------

UT_CASE(upsert_cria_depois_troca_o_tipo) {
  resetStore();
  TEST_ASSERT_TRUE(upsertSpecies("BULBA", "PLA"));
  TEST_ASSERT_EQUAL(1, speciesCount);
  Species* sp = findSpecies("BULBA");
  TEST_ASSERT_NOT_NULL(sp);
  TEST_ASSERT_EQUAL_STRING("PLA", sp->type);
  TEST_ASSERT_EQUAL(0, sp->dex);
  TEST_ASSERT_TRUE(upsertSpecies("BULBA", "FOG"));
  TEST_ASSERT_EQUAL(1, speciesCount);
  TEST_ASSERT_EQUAL_STRING("FOG", findSpecies("BULBA")->type);
  TEST_ASSERT_NULL(findSpecies("NAO"));
}

UT_CASE(upsert_recusa_quando_a_lista_esta_cheia) {
  resetStore();
  for (int i = 0; i < MAX_SPECIES; i++) {
    char id[8];
    snprintf(id, sizeof(id), "S%02d", i);
    TEST_ASSERT_TRUE(upsertSpecies(id, "NOR"));
  }
  TEST_ASSERT_FALSE(upsertSpecies("EXTRA", "NOR"));
  TEST_ASSERT_EQUAL(MAX_SPECIES, speciesCount);
  // troca de tipo de uma espécie que já existe continua possível com a lista cheia
  TEST_ASSERT_TRUE(upsertSpecies("S00", "FOG"));
}

UT_CASE(upsert_falha_quando_nao_consegue_gravar) {
  resetStore();
  g_fs_open_w_fail = true;
  TEST_ASSERT_FALSE(upsertSpecies("BULBA", "PLA"));
  TEST_ASSERT_EQUAL(1, speciesCount);  // a espécie fica na memória, mesmo sem gravar
}

UT_CASE(species_uso_conta_os_pokemon_da_especie) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  upsertSpecies("CHAR", "FOG");
  TEST_ASSERT_NOT_NULL(addMon("BULBA"));
  TEST_ASSERT_NOT_NULL(addMon("BULBA"));
  TEST_ASSERT_EQUAL(2, speciesUse("BULBA"));
  TEST_ASSERT_EQUAL(0, speciesUse("CHAR"));
}

UT_CASE(remove_especie_so_quando_ninguem_usa) {
  resetStore();
  upsertSpecies("AAA", "NOR");
  upsertSpecies("BBB", "FOG");
  upsertSpecies("CCC", "PLA");
  putGif("BBB");
  addMon("BBB");
  TEST_ASSERT_FALSE(removeSpecies("NAO"));  // não existe
  TEST_ASSERT_FALSE(removeSpecies("BBB"));  // há um Pokémon dessa espécie
  // remover a do meio: as de trás sobem uma posição
  Mon* keep = nullptr;
  for (int i = 0; i < monCount; i++) if (!strcmp(mons[i].sp, "BBB")) keep = &mons[i];
  TEST_ASSERT_NOT_NULL(keep);
  TEST_ASSERT_TRUE(releaseMon(keep->uid));
  putGif("BBB");
  TEST_ASSERT_TRUE(removeSpecies("BBB"));
  TEST_ASSERT_EQUAL(2, speciesCount);
  TEST_ASSERT_EQUAL_STRING("CCC", species[1].id);
  TEST_ASSERT_FALSE(fs_has("/m/BBB.gif"));
}

UT_CASE(remove_especie_falha_sem_conseguir_gravar) {
  resetStore();
  upsertSpecies("AAA", "NOR");
  g_fs_open_w_fail = true;
  TEST_ASSERT_FALSE(removeSpecies("AAA"));
}

UT_CASE(save_species_grava_a_lista_e_falha_sem_arquivo) {
  resetStore();
  upsertSpecies("AAA", "NOR");
  upsertSpecies("BBB", "FOG");
  TEST_ASSERT_TRUE(saveSpecies());
  std::string txt = fs_get("/species.json");
  TEST_ASSERT_NOT_EQUAL(std::string::npos, txt.find("\"id\":\"BBB\",\"type\":\"FOG\""));
  g_fs_open_w_fail = true;
  TEST_ASSERT_FALSE(saveSpecies());
}

// ---------- Pokémon do PC ----------

UT_CASE(busca_de_pokemon_caixa_e_tipo) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  Mon* a = addMon("BULBA");
  Mon* b = addMon("BULBA");
  TEST_ASSERT_NOT_NULL(a);
  TEST_ASSERT_NOT_NULL(b);
  TEST_ASSERT_NULL(findMon(999));
  TEST_ASSERT_EQUAL_PTR(a, findMon(a->uid));
  TEST_ASSERT_EQUAL(2, boxCount(0));
  TEST_ASSERT_EQUAL(0, boxCount(1));
  TEST_ASSERT_EQUAL_STRING("PLA", monType(a));
  TEST_ASSERT_EQUAL_STRING("NOR", monType(nullptr));
  Mon fantasma;
  memset(&fantasma, 0, sizeof(fantasma));
  strcpy(fantasma.sp, "NAO");
  TEST_ASSERT_EQUAL_STRING("NOR", monType(&fantasma));
}

UT_CASE(nome_do_pokemon_usa_apelido_ou_especie) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  Mon* m = addMon("BULBA");
  TEST_ASSERT_EQUAL_STRING("BULBA", monName(m).c_str());
  strcpy(m->nick, "ZE");
  TEST_ASSERT_EQUAL_STRING("ZE", monName(m).c_str());
  TEST_ASSERT_EQUAL_STRING("", monName(nullptr).c_str());
}

UT_CASE(posicao_no_time) {
  resetStore();
  teamCount = 2;
  team[0] = 5;
  team[1] = 9;
  TEST_ASSERT_EQUAL(0, teamPos(5));
  TEST_ASSERT_EQUAL(1, teamPos(9));
  TEST_ASSERT_EQUAL(-1, teamPos(7));
}

UT_CASE(add_mon_recusa_especie_desconhecida) {
  resetStore();
  TEST_ASSERT_NULL(addMon("NAO"));
  TEST_ASSERT_EQUAL(0, monCount);
}

UT_CASE(add_mon_enche_a_primeira_caixa_e_depois_a_segunda) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  for (int i = 0; i < BOX_SIZE; i++) TEST_ASSERT_NOT_NULL(addMon("BULBA"));
  TEST_ASSERT_EQUAL(BOX_SIZE, boxCount(0));
  Mon* m = addMon("BULBA");
  TEST_ASSERT_NOT_NULL(m);
  TEST_ASSERT_EQUAL(1, m->box);
  TEST_ASSERT_EQUAL(1, m->lv);
  TEST_ASSERT_EQUAL(0, m->total);
}

UT_CASE(add_mon_recusa_quando_o_pc_esta_cheio) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  for (int i = 0; i < MAX_MONS; i++) TEST_ASSERT_NOT_NULL(addMon("BULBA"));
  TEST_ASSERT_NULL(addMon("BULBA"));
  TEST_ASSERT_EQUAL(MAX_MONS, monCount);
}

UT_CASE(add_mon_guarda_data_da_captura_so_com_relogio_certo) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  Mon* m = addMon("BULBA");
  TEST_ASSERT_EQUAL(static_cast<uint32_t>(kDefaultEpoch), m->caught);
  g_epoch = 0;  // hora não sincronizada
  Mon* n = addMon("BULBA");
  TEST_ASSERT_EQUAL(0, n->caught);
}

UT_CASE(add_mon_marca_a_especie_so_na_primeira_captura) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  TEST_ASSERT_EQUAL(0, findSpecies("BULBA")->dex);
  addMon("BULBA");
  TEST_ASSERT_EQUAL(DEX_SEEN | DEX_CAUGHT, findSpecies("BULBA")->dex);
  TEST_ASSERT_TRUE(fs_has("/species.json"));
  fs_put("/species.json", "");  // se já estiver marcada, não grava de novo
  addMon("BULBA");
  TEST_ASSERT_EQUAL_STRING("", fs_get("/species.json").c_str());
}

UT_CASE(release_mon_recusa_uid_inexistente) {
  resetStore();
  TEST_ASSERT_FALSE(releaseMon(77));
}

UT_CASE(release_mon_tira_do_time_e_do_pc) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  Mon* a = addMon("BULBA");  // uid 1
  Mon* b = addMon("BULBA");  // uid 2
  Mon* c = addMon("BULBA");  // uid 3
  teamCount = 3;
  team[0] = a->uid;
  team[1] = b->uid;
  team[2] = c->uid;
  TEST_ASSERT_TRUE(releaseMon(b->uid));
  TEST_ASSERT_EQUAL(2, monCount);
  TEST_ASSERT_NULL(findMon(2));
  TEST_ASSERT_EQUAL(2, teamCount);
  TEST_ASSERT_EQUAL(1, team[0]);
  TEST_ASSERT_EQUAL(3, team[1]);
}

UT_CASE(release_mon_falha_sem_conseguir_gravar) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  Mon* a = addMon("BULBA");
  g_fs_open_w_fail = true;
  TEST_ASSERT_FALSE(releaseMon(a->uid));
  TEST_ASSERT_EQUAL(0, monCount);
}

UT_CASE(save_mons_e_save_team_gravam_e_falham) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  addMon("BULBA");
  TEST_ASSERT_TRUE(saveMons());
  std::string mons_txt = fs_get("/mons.json");
  TEST_ASSERT_NOT_EQUAL(std::string::npos, mons_txt.find("\"v\":2"));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, mons_txt.find("\"sp\":\"BULBA\""));
  teamCount = 2;
  team[0] = 4;
  team[1] = 7;
  TEST_ASSERT_TRUE(saveTeam());
  TEST_ASSERT_EQUAL_STRING("4,7", fs_get("/team.txt").c_str());
  g_fs_open_w_fail = true;
  TEST_ASSERT_FALSE(saveMons());
  TEST_ASSERT_FALSE(saveTeam());
}

// ---------- carregamento ----------

UT_CASE(load_instalacao_nova_pelos_gifs_com_starter_sorteado) {
  resetStore();
  putGif("BULBA");
  putGif("CHAR");
  putGif("ZORRO");
  fs_put("/m/README.txt", "nao e gif");
  fs_put("/m/_rascunho.gif", "GIF");  // começa com _: ignorado
  g_random_queue = {1};              // 1 % 3 = 1 → a segunda espécie na ordem da pasta
  loadMons();
  TEST_ASSERT_EQUAL(3, speciesCount);
  TEST_ASSERT_EQUAL_STRING("BULBA", species[0].id);
  TEST_ASSERT_EQUAL_STRING("CHAR", species[1].id);
  TEST_ASSERT_EQUAL_STRING("NOR", species[0].type);
  TEST_ASSERT_TRUE(starterNew);
  TEST_ASSERT_EQUAL(1, monCount);
  TEST_ASSERT_EQUAL_STRING("CHAR", mons[0].sp);
  TEST_ASSERT_EQUAL(1, teamCount);
  TEST_ASSERT_EQUAL(mons[0].uid, team[0]);
  TEST_ASSERT_TRUE(fs_has("/mons.json"));
  TEST_ASSERT_TRUE(fs_has("/team.txt"));
  TEST_ASSERT_TRUE(fs_has("/species.json"));
}

UT_CASE(load_instalacao_nova_sem_nenhum_gif) {
  resetStore();
  loadMons();
  TEST_ASSERT_EQUAL(0, speciesCount);
  TEST_ASSERT_EQUAL(0, monCount);
  TEST_ASSERT_EQUAL(0, teamCount);
  TEST_ASSERT_FALSE(starterNew);
}

UT_CASE(load_limita_as_especies_da_pasta) {
  resetStore();
  for (int i = 0; i < MAX_SPECIES + 2; i++) {
    char id[8];
    snprintf(id, sizeof(id), "G%02d", i);
    putGif(id);
  }
  loadMons();
  TEST_ASSERT_EQUAL(MAX_SPECIES, speciesCount);
}

UT_CASE(load_formato_novo_aplica_as_regras_de_cada_pokemon) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  upsertSpecies("CHAR", "FOG");
  fs_put("/species.json",
         "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3},{\"id\":\"CHAR\",\"type\":\"FOG\",\"d\":0}]");
  putGif("BULBA");
  putGif("CHAR");
  fs_put("/mons.json",
         "{\"v\":2,\"next\":2,\"mons\":["
         "{\"u\":3,\"sp\":\"BULBA\",\"n\":\"ZE\",\"b\":1,\"lv\":5,\"xp\":7,\"t\":100,\"c\":1700000001},"
         "{\"u\":0,\"sp\":\"BULBA\"},"                         // uid zero: descartado
         "{\"u\":4,\"sp\":\"NAO\"},"                           // espécie que não existe
         "{\"u\":3,\"sp\":\"CHAR\"},"                          // uid repetido
         "{\"u\":7,\"sp\":\"CHAR\",\"b\":9,\"lv\":0}]}");       // caixa fora da faixa e nível 0
  loadMons();
  TEST_ASSERT_EQUAL(2, monCount);
  TEST_ASSERT_EQUAL(3, mons[0].uid);
  TEST_ASSERT_EQUAL_STRING("ZE", mons[0].nick);
  TEST_ASSERT_EQUAL(1, mons[0].box);
  TEST_ASSERT_EQUAL(5, mons[0].lv);
  TEST_ASSERT_EQUAL(7u, mons[0].xp);
  TEST_ASSERT_EQUAL(100u, mons[0].total);
  TEST_ASSERT_EQUAL(1700000001u, mons[0].caught);
  TEST_ASSERT_EQUAL(7, mons[1].uid);
  TEST_ASSERT_EQUAL(0, mons[1].box);
  TEST_ASSERT_EQUAL(1, mons[1].lv);
  TEST_ASSERT_EQUAL(8, addMon("CHAR")->uid);  // next = 2, mas o uid 7 já existe: o próximo é 8
  TEST_ASSERT_EQUAL(DEX_SEEN | DEX_CAUGHT, findSpecies("BULBA")->dex);
}

UT_CASE(load_formato_novo_guarda_o_proximo_uid_do_arquivo) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3}]");
  fs_put("/mons.json", "{\"v\":2,\"next\":40,\"mons\":[{\"u\":2,\"sp\":\"BULBA\"}]}");
  loadMons();
  TEST_ASSERT_EQUAL(40, addMon("BULBA")->uid);
}

UT_CASE(load_formato_novo_respeita_o_limite_de_pokemon) {
  resetStore();
  upsertSpecies("BULBA", "PLA");
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3}]");
  std::string j = "{\"v\":2,\"next\":100,\"mons\":[";
  for (int i = 0; i < MAX_MONS + 1; i++) {
    if (i) j += ",";
    j += "{\"u\":" + std::to_string(i + 1) + ",\"sp\":\"BULBA\"}";
  }
  j += "]}";
  fs_put("/mons.json", j);
  loadMons();
  TEST_ASSERT_EQUAL(MAX_MONS, monCount);
}

UT_CASE(load_formato_antigo_em_lista_converte_com_xp_total) {
  resetStore();
  putGif("BULBA");
  putGif("CHAR");
  fs_put("/mons.json",
         "[{\"id\":\"BULBA\",\"type\":\"FOG\",\"lv\":3,\"xp\":4},"
         "{\"id\":\"NAO\"},"                       // sem GIF: ignorado
         "{\"lv\":2},"                             // sem id: ignorado
         "{\"id\":\"CHAR\",\"lv\":0},"             // nível 0 vira 1
         "{\"id\":\"BULBA\"}]");                   // espécie já existe: não repete
  loadMons();
  TEST_ASSERT_EQUAL(2, speciesCount);
  TEST_ASSERT_EQUAL_STRING("FOG", findSpecies("BULBA")->type);
  TEST_ASSERT_EQUAL_STRING("NOR", findSpecies("CHAR")->type);
  TEST_ASSERT_EQUAL(3, monCount);
  TEST_ASSERT_EQUAL(3, mons[0].lv);
  TEST_ASSERT_EQUAL(64u, mons[0].total);  // 20 (nível 1) + 40 (nível 2) + 4 do XP atual
  TEST_ASSERT_EQUAL(1, mons[1].lv);
  TEST_ASSERT_EQUAL(1, mons[2].lv);
  TEST_ASSERT_TRUE(fs_has("/team.txt"));
}

UT_CASE(load_formato_antigo_no_limite_de_especies_e_de_pokemon) {
  resetStore();
  std::string list = "[";
  for (int i = 0; i < MAX_MONS + 1; i++) {
    char id[8];
    snprintf(id, sizeof(id), "Z%02d", i);
    putGif(id);
    if (i) list += ",";
    list += std::string("{\"id\":\"") + id + "\",\"type\":\"FOG\"}";
  }
  list += "]";
  fs_put("/mons.json", list);
  loadMons();
  TEST_ASSERT_EQUAL(MAX_SPECIES, speciesCount);  // a 31ª espécie não entra na lista
  TEST_ASSERT_EQUAL(MAX_MONS, monCount);         // e o 31º Pokémon não entra no PC
}

UT_CASE(load_arquivos_de_formato_invalido_nao_quebram) {
  resetStore();
  fs_put("/mons.json", "5");          // nem lista nem objeto
  fs_put("/species.json", "{");        // JSON quebrado
  loadMons();
  TEST_ASSERT_EQUAL(0, speciesCount);
  TEST_ASSERT_EQUAL(0, monCount);

  resetStore();
  fs_put("/mons.json", "{");           // JSON quebrado
  loadMons();
  TEST_ASSERT_EQUAL(0, monCount);
}

UT_CASE(load_entradas_ruins_de_especie_sao_descartadas) {
  resetStore();
  putGif("BULBA");
  putGif("CHAR");
  fs_put("/species.json",
         "[{\"type\":\"FOG\"},"                      // sem id
         "{\"id\":\"NAO\",\"type\":\"FOG\"},"        // sem GIF
         "{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":1},"
         "{\"id\":\"BULBA\",\"type\":\"FOG\"},"      // repetida
         "{\"id\":\"CHAR\"}]");                      // sem tipo: NOR
  loadMons();
  TEST_ASSERT_EQUAL(2, speciesCount);
  TEST_ASSERT_EQUAL_STRING("PLA", findSpecies("BULBA")->type);
  TEST_ASSERT_EQUAL_STRING("NOR", findSpecies("CHAR")->type);
}

UT_CASE(load_marca_como_capturada_a_especie_que_ja_esta_no_pc) {
  resetStore();
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":0}]");
  fs_put("/mons.json", "{\"v\":2,\"next\":2,\"mons\":[{\"u\":1,\"sp\":\"BULBA\"}]}");
  loadMons();
  TEST_ASSERT_EQUAL(DEX_SEEN | DEX_CAUGHT, findSpecies("BULBA")->dex);
}

UT_CASE(load_time_por_uid_e_por_nome_sem_repetir) {
  resetStore();
  putGif("BULBA");
  putGif("CHAR");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3},{\"id\":\"CHAR\",\"type\":\"FOG\",\"d\":3}]");
  fs_put("/mons.json",
         "{\"v\":2,\"next\":10,\"mons\":[{\"u\":1,\"sp\":\"BULBA\"},{\"u\":2,\"sp\":\"CHAR\"},{\"u\":3,\"sp\":\"BULBA\"}]}");
  fs_put("/team.txt", "2, 1, 99, xyz, BULBA, 2,, 1");
  loadMons();
  TEST_ASSERT_EQUAL(3, teamCount);
  TEST_ASSERT_EQUAL(2, team[0]);
  TEST_ASSERT_EQUAL(1, team[1]);
  TEST_ASSERT_EQUAL(3, team[2]);  // "BULBA" sem o uid 1 (já no time): vai para o outro BULBA
  TEST_ASSERT_EQUAL_STRING("2,1,3", fs_get("/team.txt").c_str());  // o time arrumado é gravado
}

UT_CASE(load_time_nome_de_quem_ja_esta_no_time_nao_repete) {
  resetStore();
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3}]");
  fs_put("/mons.json", "{\"v\":2,\"next\":3,\"mons\":[{\"u\":1,\"sp\":\"BULBA\"}]}");
  fs_put("/team.txt", "1, BULBA");  // o único BULBA já está no time: o nome não adiciona outro
  loadMons();
  TEST_ASSERT_EQUAL(1, teamCount);
  TEST_ASSERT_EQUAL(1, team[0]);
}

UT_CASE(load_time_vazio_preenche_com_os_primeiros_do_pc) {
  resetStore();
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3}]");
  std::string j = "{\"v\":2,\"next\":20,\"mons\":[";
  for (int i = 0; i < 7; i++) {
    if (i) j += ",";
    j += "{\"u\":" + std::to_string(i + 1) + ",\"sp\":\"BULBA\"}";
  }
  j += "]}";
  fs_put("/mons.json", j);
  fs_put("/team.txt", "");
  loadMons();
  TEST_ASSERT_EQUAL(MAX_TEAM, teamCount);  // o time cabe 6
  TEST_ASSERT_EQUAL(1, team[0]);
  TEST_ASSERT_EQUAL(6, team[5]);
}

UT_CASE(load_sem_arquivo_de_time_monta_o_time_pelo_pc) {
  resetStore();
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3}]");
  fs_put("/mons.json", "{\"v\":2,\"next\":3,\"mons\":[{\"u\":1,\"sp\":\"BULBA\"},{\"u\":2,\"sp\":\"BULBA\"}]}");
  loadMons();  // não há team.txt
  TEST_ASSERT_EQUAL(2, teamCount);
  TEST_ASSERT_TRUE(fs_has("/team.txt"));
}

// ---------- blocos binários ----------

struct Demo { uint32_t a; uint16_t b; };

UT_CASE(bloco_binario_ida_e_volta_com_checagens) {
  Demo d = {7, 9};
  saveBlob("/demo.bin", 2, &d, sizeof(d));
  TEST_ASSERT_TRUE(fs_has("/demo.bin"));
  Demo r = {0, 0};
  TEST_ASSERT_TRUE(loadBlob("/demo.bin", 2, &r, sizeof(r)));
  TEST_ASSERT_EQUAL(7u, r.a);
  TEST_ASSERT_EQUAL(9, r.b);
  // versão diferente
  TEST_ASSERT_FALSE(loadBlob("/demo.bin", 3, &r, sizeof(r)));
  // tamanho diferente
  TEST_ASSERT_FALSE(loadBlob("/demo.bin", 2, &r, sizeof(r) + 1));
  // arquivo que acabou antes dos dados (cabeçalho bom, sem o conteúdo)
  uint32_t hh[2] = {2, sizeof(Demo)};
  fs_put("/curto.bin", std::string((const char*)hh, 8));
  TEST_ASSERT_FALSE(loadBlob("/curto.bin", 2, &r, sizeof(r)));
  // arquivo menor que o cabeçalho
  fs_put("/vazio.bin", "ab");
  TEST_ASSERT_FALSE(loadBlob("/vazio.bin", 2, &r, sizeof(r)));
  // arquivo que não existe
  TEST_ASSERT_FALSE(loadBlob("/nao.bin", 2, &r, sizeof(r)));
}

UT_CASE(bloco_binario_falha_ao_gravar_nao_quebra) {
  Demo d = {1, 1};
  g_fs_open_w_fail = true;
  saveBlob("/demo.bin", 2, &d, sizeof(d));
  TEST_ASSERT_FALSE(fs_has("/demo.bin"));
}

UT_CASE(historico_de_clima_salva_e_carrega) {
  HourTrack h;
  h.hourKey = 123;
  h.mon = 4;
  h.match = 12;
  h.paid = true;
  saveHourTrack(h);
  HourTrack r;
  TEST_ASSERT_TRUE(loadHourTrack(r));
  TEST_ASSERT_EQUAL(123u, r.hourKey);
  TEST_ASSERT_EQUAL(4, r.mon);
  TEST_ASSERT_EQUAL(12, r.match);
  TEST_ASSERT_TRUE(r.paid);
}

UT_CASE(historico_de_clima_sem_arquivo_zera) {
  HourTrack r;
  r.hourKey = 55;
  TEST_ASSERT_FALSE(loadHourTrack(r));
  TEST_ASSERT_EQUAL(0u, r.hourKey);
  TEST_ASSERT_FALSE(r.paid);
}

UT_CASE(load_species_para_na_trinta_e_uma_entrada) {
  resetStore();
  std::string list = "[";
  for (int i = 0; i < MAX_SPECIES + 1; i++) {
    char id[8];
    snprintf(id, sizeof(id), "P%02d", i);
    putGif(id);
    if (i) list += ",";
    list += std::string("{\"id\":\"") + id + "\",\"type\":\"NOR\",\"d\":0}";
  }
  list += "]";
  fs_put("/species.json", list);
  loadMons();
  TEST_ASSERT_EQUAL(MAX_SPECIES, speciesCount);
}

UT_CASE(load_formato_antigo_com_lista_de_especies_cheia_ainda_cria_o_pokemon) {
  resetStore();
  std::string list = "[";
  for (int i = 0; i < MAX_SPECIES; i++) {
    char id[8];
    snprintf(id, sizeof(id), "P%02d", i);
    putGif(id);
    if (i) list += ",";
    list += std::string("{\"id\":\"") + id + "\",\"type\":\"NOR\",\"d\":0}";
  }
  list += "]";
  fs_put("/species.json", list);
  putGif("EXTRA");
  fs_put("/mons.json", "[{\"id\":\"EXTRA\",\"lv\":2,\"xp\":1}]");
  loadMons();
  TEST_ASSERT_EQUAL(MAX_SPECIES, speciesCount);
  TEST_ASSERT_EQUAL(1, monCount);
  TEST_ASSERT_NULL(findSpecies("EXTRA"));  // o Pokémon existe, mas a espécie não coube
  TEST_ASSERT_EQUAL_STRING("EXTRA", mons[0].sp);
  TEST_ASSERT_EQUAL(2, mons[0].lv);
  TEST_ASSERT_EQUAL_STRING("NOR", monType(&mons[0]));  // sem espécie: tipo Normal
}

UT_CASE(load_time_para_ao_chegar_em_seis_e_ignora_o_resto) {
  resetStore();
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3}]");
  std::string j = "{\"v\":2,\"next\":20,\"mons\":[";
  for (int i = 0; i < 8; i++) {
    if (i) j += ",";
    j += "{\"u\":" + std::to_string(i + 1) + ",\"sp\":\"BULBA\"}";
  }
  j += "]}";
  fs_put("/mons.json", j);
  fs_put("/team.txt", "1,2,3,4,5,6,7,8");
  loadMons();
  TEST_ASSERT_EQUAL(MAX_TEAM, teamCount);
  TEST_ASSERT_EQUAL(6, team[5]);
}

UT_CASE(load_sem_mudancas_nao_regrava_os_arquivos) {
  resetStore();
  putGif("BULBA");
  fs_put("/species.json", "[{\"id\":\"BULBA\",\"type\":\"PLA\",\"d\":3}]");
  fs_put("/mons.json", "{\"v\":2,\"next\":3,\"mons\":[{\"u\":1,\"sp\":\"BULBA\",\"n\":\"\",\"b\":0,\"lv\":1,\"xp\":0,\"t\":0,\"c\":0}]}");
  fs_put("/team.txt", "1");
  loadMons();
  TEST_ASSERT_EQUAL(1, teamCount);
  TEST_ASSERT_FALSE(starterNew);
  // se regravasse, o arquivo voltaria ao formato novo; como nada mudou, continua igual
  fs_put("/mons.json", "{\"v\":2,\"next\":3,\"mons\":[{\"u\":1,\"sp\":\"BULBA\"}]}");
  loadMons();
  TEST_ASSERT_EQUAL_STRING("{\"v\":2,\"next\":3,\"mons\":[{\"u\":1,\"sp\":\"BULBA\"}]}", fs_get("/mons.json").c_str());
}

UT_CASE(loadconfig_sem_as_chaves_de_id_e_nome_curto_de_gif) {
  resetStore();
  // ds e act ausentes: o padrão fica; a pasta /m tem um arquivo sem extensão (menor que ".gif")
  fs_put("/cfg.json", "{\"city\":\"ILHEUS\"}");
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("06036fbb-62c6-463b-8692-7fc7ed2b527c", cfg.dsId.c_str());
  TEST_ASSERT_EQUAL_STRING("429e6c68-1b68-8102-9d94-000b06977241", cfg.actDs.c_str());
  TEST_ASSERT_EQUAL_STRING("ILHEUS", cfg.city.c_str());
  // ds e act de outro tipo (número): também ignorados
  fs_put("/cfg.json", "{\"ds\":12,\"act\":true}");
  loadConfig();
  TEST_ASSERT_EQUAL_STRING("06036fbb-62c6-463b-8692-7fc7ed2b527c", cfg.dsId.c_str());
  TEST_ASSERT_EQUAL_STRING("429e6c68-1b68-8102-9d94-000b06977241", cfg.actDs.c_str());

  putGif("BULBA");
  fs_put("/m/X", "sem extensao");
  loadMons();
  TEST_ASSERT_EQUAL(1, speciesCount);
  TEST_ASSERT_EQUAL_STRING("BULBA", species[0].id);
}
