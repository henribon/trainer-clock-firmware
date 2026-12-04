// ui.cpp: telas (home com três páginas, batalha, cartão de treinador), GIFs e troca suave.
// A tela é simulada (test/mock/TFT_eSPI.h): os testes não olham pixels, olham o que o firmware faz.
// O tempo é o do teste: g_millis (millis) e g_epoch (hora), avançados por passa().
// A ordem importa: o primeiro caso roda antes de qualquer uiInit() (uiReady é estático).
#include "../common/harness.h"
#include "../../src/app.h"

static uint32_t gT = 500000;  // millis do teste; cada teste começa bem depois do anterior

static time_t brt(int ano, int mes, int dia, int h, int mi, int s) {
  struct tm t;
  memset(&t, 0, sizeof(t));
  t.tm_year = ano - 1900;
  t.tm_mon = mes - 1;
  t.tm_mday = dia;
  t.tm_hour = h;
  t.tm_min = mi;
  t.tm_sec = s;
  t.tm_isdst = 0;
  return mktime(&t);
}
static void relogio(int h, int mi = 0, int s = 0, int dia = 15, int mes = 6, int ano = 2026) {
  g_epoch = brt(ano, mes, dia, h, mi, s);
}
// Anda o tempo e deixa a tela reagir (a troca suave e o laço da tela).
static void passa(uint32_t ms) {
  gT += ms;
  g_millis = gT;
  g_epoch += ms / 1000;
  uiLoop();
}
static void assentar() {
  for (int k = 0; k < 400 && uiBusy(); k++) passa(50);
}
// Três páginas da home: deixa a troca suave correr (a página da vez é desenhada no caminho).
static void ciclo() {
  for (int k = 0; k < 3; k++) {
    passa(31000);
    assentar();
  }
}
static void zera() {
  cfg = Config();
  monCount = speciesCount = teamCount = taskCount = 0;
  tasksOk = false;
  trainer = Trainer();
  focus = Focus();
  enc = Encounter();
  wx = Weather();
  apMode = false;
  notionErr[0] = 0;
  starterNew = false;
  gT += 100000;
  g_millis = gT;
}
static void comeca(int h = 12, int mi = 0) {
  zera();
  relogio(h, mi);
  uiInit();
  uiDrawAll();
}
// Espécie com GIF no LittleFS (ou sem GIF, para o caso de não abrir).
static void especie(const char* sp, const char* tipo = "NOR", bool comGif = true) {
  upsertSpecies(sp, tipo);
  if (comGif) fs_put(std::string("/m/") + sp + ".gif", std::string("GIF89a") + std::string(40, 'x'));
}
static Mon* pokemon(const char* sp, bool noTime = true) {
  (void)noTime;
  Mon* m = addMon(sp);
  return m;
}
static void equipe(const Mon* m) {
  team[0] = m->uid;
  teamCount = 1;
}
static void clima(int codigo, bool ok = true) {
  wx.ok = ok;
  wx.temp = 23.4f;
  wx.code = codigo;
  wx.tMin0 = 17.2f;
  wx.tMax0 = 28.9f;
  wx.rain0 = 40;
  wx.tMax1 = 30.0f;
  wx.rain1 = 10;
}

// ---------- antes de qualquer uiInit ----------

UT_CASE(ui_sem_inicializar_nada_desenha) {
  zera();
  Mon* m = pokemon("pika");
  (void)m;
  especie("pika", "ELE");
  uiDrawAll();
  uiReloadGif();
  uiRefreshData();
  uiToast(String("AVISO"));
  uiLoop();
  uiStarter(&mons[0]);
  uiMessage("A", "B", "C");
  uiSetBacklight();
  TEST_ASSERT_FALSE(uiGifOk());
  TEST_ASSERT_FALSE(uiBusy());
  uiHoldGif(true);
  uiHoldGif(false);
  uiFreeGifForWeb();
  uiPauseGif();
  TEST_ASSERT_EQUAL(0, uiGifFails());
}

// ---------- texto ----------

UT_CASE(ui_maiusculas_sem_acento_e_sem_espacos_nas_pontas) {
  comeca();
  TEST_ASSERT_EQUAL_STRING("PIKACHU", asciiUpper(String("pikachu")).c_str());
  TEST_ASSERT_EQUAL_STRING("MEW", asciiUpper(String("  mew ")).c_str());
  TEST_ASSERT_EQUAL_STRING("", asciiUpper(String("")).c_str());
}

UT_CASE(ui_acentos_viram_a_letra_base) {
  comeca();
  // á é í ó ú ç ã õ ñ | À Ç È Ì Ò Ù Ñ | à ä â å ê ë î ï ô ö û ü è ì ò ù ÿ(fora) ß Æ
  String s = String("\xC3\xA1\xC3\xA9\xC3\xAD\xC3\xB3\xC3\xBA\xC3\xA7\xC3\xA3\xC3\xB5\xC3\xB1") +
             String("\xC3\x80\xC3\x87\xC3\x88\xC3\x8C\xC3\x92\xC3\x99\xC3\x91") +
             String("\xC3\xA0\xC3\xA4\xC3\xA2\xC3\xA5\xC3\xAA\xC3\xAB\xC3\xAE\xC3\xAF\xC3\xB4\xC3\xB6\xC3\xBB\xC3\xBC\xC3\xA8\xC3\xAC\xC3\xB2\xC3\xB9") +
             String("\xC3\x9F\xC3\x86");
  // ß e Æ não estão no mapa: viram espaço e somem no trim do fim
  TEST_ASSERT_EQUAL_STRING("AEIOUCAONACEIOUNAAAAEEIIOOUUEIOU", asciiUpper(s).c_str());
}

UT_CASE(ui_caracteres_fora_do_alfabeto_viram_espaco_e_emoji_some) {
  comeca();
  // NBSP (C2 A0), lone C3 no fim, € (3 bytes), 😀 (4 bytes), byte solto de continuação (80)
  String a = String("A\xC2\xA0" "B");
  TEST_ASSERT_EQUAL_STRING("A B", asciiUpper(a).c_str());
  // byte inicial sem continuação no fim: o X inicial tem de sobrar
  TEST_ASSERT_EQUAL_INT('X', asciiUpper(String("X\xC3"))[0]);
  TEST_ASSERT_EQUAL_STRING("X", asciiUpper(String("X\xE2\x82\xAC")).c_str());
  TEST_ASSERT_EQUAL_STRING("X", asciiUpper(String("X\xF0\x9F\x98\x80")).c_str());
  TEST_ASSERT_EQUAL_STRING("X", asciiUpper(String("X\x80")).c_str());
}

// ---------- GIF da home ----------

UT_CASE(ui_gif_da_home_abre_e_desenha_os_trechos) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  TEST_ASSERT_TRUE(uiGifOk());
  // trechos: normal, com transparência, cortado à direita, largura zero, linha de fora, tudo transparente
  g_gif.draws = {
      {0, 0, 10, false, 0, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}},
      {5, 1, 8, true, 0, {0, 1, 1, 0, 2, 2, 0, 3}},
      {60, 2, 10, false, 0, {1, 1, 1, 1, 1, 1, 1, 1, 1, 1}},
      {64, 3, 5, false, 0, {1, 1, 1, 1, 1}},
      {0, 70, 4, false, 0, {1, 1, 1, 1}},
      {0, 4, 4, true, 7, {7, 7, 7, 7}},
  };
  g_gif.frame_reads = {100000, 16, -1};
  g_gif.frame_delay = 5;
  passa(100);
  passa(5);  // antes do próximo quadro (o atraso mínimo é 20 ms): nada toca
  TEST_ASSERT_TRUE(g_gif.frames > 0);
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_gif_quadro_que_acaba_recomeca_e_atraso_minimo) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  g_gif.frame_result = 0;  // acabou: volta ao começo
  passa(100);
  TEST_ASSERT_TRUE(g_gif.resets > 0);
  g_gif.frame_result = 1;
  g_gif.frame_delay = 0;  // abaixo do mínimo de 20 ms
  passa(100);
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_gif_que_nao_abre_conta_falha_e_some_sem_arquivo) {
  comeca();
  especie("pika", "ELE", false);  // sem arquivo: não abre
  equipe(pokemon("pika"));
  uiDrawAll();
  TEST_ASSERT_FALSE(uiGifOk());
  TEST_ASSERT_TRUE(uiGifFails() > 0);
  uint32_t fh, fb, down;
  uiGifDiag(&fh, &fb, &down);
  TEST_ASSERT_EQUAL(ESP.getFreeHeap(), fh);
  TEST_ASSERT_EQUAL(ESP.getMaxFreeBlockSize(), fb);
}

UT_CASE(ui_gif_sem_bloco_livre_ou_sem_memoria_nao_abre) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  g_max_block = 10;  // bloco pequeno demais para o GIF
  uiDrawAll();
  TEST_ASSERT_FALSE(uiGifOk());
  g_max_block = 20000;
  g_fail_nothrow_alloc = true;  // a alocação do GIF falha
  uiReloadGif();
  TEST_ASSERT_FALSE(uiGifOk());
  g_fail_nothrow_alloc = false;
  g_gif.open_ok = false;  // a biblioteca recusa o arquivo
  uiReloadGif();
  TEST_ASSERT_FALSE(uiGifOk());
  g_gif.open_ok = true;
  uiReloadGif();
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_gif_com_pouca_memoria_fecha_quando_pedido_do_painel) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  TEST_ASSERT_TRUE(uiGifOk());
  uiFreeGifForWeb();
  TEST_ASSERT_FALSE(uiGifOk());
  uiFreeGifForWeb();  // já fechado: nada a fazer
  TEST_ASSERT_FALSE(uiGifOk());
}

UT_CASE(ui_gif_com_rede_em_andamento_espera_e_reabre_ao_soltar) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  uiHoldGif(true);
  TEST_ASSERT_FALSE(uiGifOk());
  uiHoldGif(true);  // já segurado: nada muda
  uiReloadGif();    // com a rede em andamento, não abre
  TEST_ASSERT_FALSE(uiGifOk());
  uiHoldGif(false);
  TEST_ASSERT_TRUE(uiGifOk());
  uiHoldGif(false);  // já solto
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_gif_sem_time_fica_sem_gif) {
  comeca();
  uiDrawAll();  // sem Pokémon no time: nada para abrir
  TEST_ASSERT_FALSE(uiGifOk());
}

// ---------- cabeçalho, rodapé e home sem dados ----------

UT_CASE(ui_home_sem_dados_e_conexoes) {
  comeca(9, 5);
  g_wifi_status = WL_DISCONNECTED;  // cabeçalho "OFF"
  uiDrawAll();
  TEST_ASSERT_FALSE(uiGifOk());
  g_wifi_status = WL_CONNECTED;
  apMode = true;  // cabeçalho "AP" e IP do AP no rodapé
  uiDrawAll();
  apMode = false;
  uiDrawAll();
  TEST_ASSERT_FALSE(uiGifOk());
}

UT_CASE(ui_hora_com_hora_nao_sincronizada_e_datas_especiais) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  // sem hora: "--:--" e sem data
  g_epoch = 0;
  uiDrawAll();
  // Natal: feriado (etiqueta cheia)
  g_epoch = brt(2026, 12, 25, 10, 0, 0);
  uiDrawAll();
  // Dia do Professor: comemorativa (contorno), e com um Pokémon selvagem por perto
  g_epoch = brt(2026, 10, 15, 10, 0, 0);
  uiDrawAll();
  enc.active = true;
  strlcpy(enc.sp, "pika", sizeof(enc.sp));
  enc.lv = 3;
  uiDrawAll();
  enc.active = false;
  uiDrawAll();
}

UT_CASE(ui_selvagem_na_tela_avisa_captura_e_troca_o_gif) {
  comeca();
  especie("pika", "ELE");
  especie("bulba", "PLA");
  equipe(pokemon("pika"));
  uiDrawAll();
  enc.active = true;
  strlcpy(enc.sp, "bulba", sizeof(enc.sp));
  enc.lv = 4;
  enc.until = (uint32_t)g_epoch + 600;
  uiReloadGif();  // o GIF passa a ser o do selvagem
  TEST_ASSERT_TRUE(uiGifOk());
  passa(1000);
  enc.active = false;
  passa(1000);
  TEST_ASSERT_TRUE(uiGifOk());
}

// ---------- páginas da home ----------

UT_CASE(ui_paginas_da_home_clima_com_todos_os_codigos) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  cfg.pageFixed = false;
  clima(0);
  // códigos: ausente, limpo, parcial, nublado, névoa, tempestade, neve (71-77, 85, 86), chuva
  const int codigos[] = {-1, 0, 2, 3, 45, 48, 95, 99, 70, 71, 77, 78, 85, 86, 87, 61};
  for (int c : codigos) {
    clima(c);
    uiDrawAll();
    ciclo();
  }
  clima(0, false);  // sem dados do clima
  uiDrawAll();
  ciclo();
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_paginas_da_home_tarefas_com_todos_os_casos) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  cfg.pageFixed = false;
  // sem tarefas: três mensagens
  tasksOk = false;
  uiDrawAll();
  ciclo();
  cfg.token = "tok";
  uiDrawAll();
  ciclo();
  tasksOk = true;
  uiDrawAll();
  ciclo();
  // tarefas: uma normal, uma urgente, uma longa demais (quebra em linhas e corte com "..")
  cfg.token = "tok";
  taskCount = 3;
  strlcpy(tasks[0].name, "Estudar piano", sizeof(tasks[0].name));
  tasks[0].urgent = false;
  strlcpy(tasks[1].name, "Entregar relatorio final do trimestre", sizeof(tasks[1].name));
  tasks[1].urgent = true;
  strlcpy(tasks[2].name, "Uma-palavra-muito-muito-longa-sem-espacos-nenhuns-aqui-dentro-ok", sizeof(tasks[2].name));
  tasks[2].urgent = false;
  for (int k = 0; k < 4; k++) {
    uiDrawAll();
    ciclo();
  }
  // tarefa da vez muda com o tempo (troca suave da página de tarefas)
  relogio(9, 10);
  uiDrawAll();
  TEST_ASSERT_TRUE(uiGifOk());
}

// ---------- batalha (foco) ----------

UT_CASE(ui_batalha_com_tempo_grande_e_pequeno_e_gym) {
  comeca(10, 0);
  especie("pika", "ELE");
  especie("bulba", "PLA");
  Mon* m = pokemon("pika");
  equipe(m);
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  uiDrawAll();  // batalha
  TEST_ASSERT_TRUE(uiGifOk());
  // tempo restante acima de 99:59 (fonte menor) e abaixo (fonte maior)
  focus.start = (uint32_t)g_epoch;
  focus.minutes = 120;
  uiDrawAll();
  focus.minutes = 25;
  focus.start = (uint32_t)g_epoch - 60;
  uiDrawAll();
  // ginásio: título e líder
  focus.gym = 0;
  focus.minutes = 50;
  focus.start = (uint32_t)g_epoch;
  uiDrawAll();
  // duração zero: barras sem divisão
  focus.gym = -1;
  focus.minutes = 0;
  uiDrawAll();
  focus.minutes = 25;
  focus.start = (uint32_t)g_epoch;
  // o Pokémon do foco sumiu do PC: batalha sem ele
  focus.uid = 4000;
  uiDrawAll();
  focus.uid = m->uid;
  focus = Focus();
  focus.active = false;
  uiDrawAll();
}

UT_CASE(ui_batalha_atualiza_tempo_avisos_e_gif_da_batalha) {
  comeca(10, 0);
  especie("pika", "ELE");
  especie("bulba", "PLA");
  Mon* m = pokemon("pika");
  equipe(m);
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  strlcpy(focus.foe, "bulba", sizeof(focus.foe));
  focus.foeLv = 6;
  uiDrawAll();
  passa(1100);  // troca de segundo: redesenha o tempo
  passa(1100);
  uiToast(String("VITORIA! +10 XP"));  // aviso na batalha
  passa(4200);  // expira: some a faixa e volta a dica
  // GIF da batalha caiu (sem memória): tenta de novo
  g_max_block = 10;
  passa(11000);
  g_max_block = 20000;
  passa(11000);
  TEST_ASSERT_TRUE(uiGifOk());
  // hold no meio da batalha: a imagem parada do adversário fica para depois
  uiHoldGif(true);
  uiHoldGif(false);
  // focus.uid sumiu: a tentativa de reabrir o GIF não acha o Pokémon
  focus.uid = 4000;
  g_max_block = 10;
  uiHoldGif(true);
  uiHoldGif(false);
  g_max_block = 20000;
  passa(11000);
  focus = Focus();
  passa(100);
}

UT_CASE(ui_batalha_com_tudo_nulo_e_toast) {
  comeca(10, 0);
  especie("pika", "ELE");
  String err;
  Mon* m = pokemon("pika");
  equipe(m);
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  focus.uid = 4000;  // sem Pokémon
  strlcpy(focus.foe, "pika", sizeof(focus.foe));
  uiDrawAll();
  uiToast(String("AVISO NA BATALHA"));
  passa(4500);
  focus = Focus();
}

// ---------- cartão de treinador ----------

UT_CASE(ui_cartao_de_treinador_na_virada_da_hora) {
  comeca(11, 29);
  especie("pika", "ELE");
  especie("bulba", "PLA");
  equipe(pokemon("pika"));
  pokemon("bulba");
  trainer.badges = 0x05;
  trainer.balls = 9;
  trainer.focusDone = 3;
  trainer.focusMin = 75;
  species[0].dex = DEX_SEEN;
  species[1].dex = DEX_SEEN | DEX_CAUGHT;
  uiDrawAll();
  relogio(11, 30, 0);  // passa() anda só 1 s por 1500 ms: ajusta a hora direto
  passa(300);  // 11:30: o cartão aparece por 15 s
  TEST_ASSERT_FALSE(uiGifOk());  // o cartão não tem GIF
  uiToast(String("LEVEL UP! PIKA"));  // com o cartão na tela, o aviso refaz a tela
  TEST_ASSERT_TRUE(uiGifOk());
  passa(16000);  // o cartão some e volta a home
  passa(100);
}

UT_CASE(ui_cartao_nao_abre_com_selvagem_nem_sem_hora) {
  comeca(11, 30);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  enc.active = true;
  strlcpy(enc.sp, "pika", sizeof(enc.sp));
  enc.lv = 2;
  enc.until = (uint32_t)g_epoch + 600;
  uiDrawAll();
  relogio(11, 30, 0);
  passa(300);  // 11:30 com selvagem: sem cartão, o GIF é o do selvagem
  TEST_ASSERT_TRUE(uiGifOk());
  enc.active = false;
  g_epoch = 0;  // hora não sincronizada: sem cartão
  passa(300);
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_cartao_em_outra_hora_e_com_sequencia) {
  comeca(14, 30);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  trainer.streak = 4;
  trainer.bestStreak = 9;
  trainer.lastFocusDay = 0;
  uiDrawAll();
  passa(1500);  // 14:30 (outra hora: cartão de novo)
  TEST_ASSERT_FALSE(uiGifOk());  // cartão na tela
  passa(20000);  // cartão some
  TEST_ASSERT_TRUE(uiGifOk());
  trainer.caught = 3;
  uiRefreshData();  // dados novos com o cartão fora da tela
  passa(100);
}

UT_CASE(ui_cartao_refresh_e_toast_com_o_cartao_na_tela) {
  comeca(12, 30);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();  // 12:30: o cartão abre no próximo laço
  passa(300);
  TEST_ASSERT_FALSE(uiGifOk());  // com o cartão na tela não há GIF
  uiRefreshData();  // cartão: não redesenha nada
  TEST_ASSERT_FALSE(uiGifOk());
  uiToast(String("TOAST NO CARTAO"));  // o aviso encerra o cartão e volta para a home
  TEST_ASSERT_TRUE(uiGifOk());
  passa(300);
}

// ---------- troca suave e laço ----------

UT_CASE(ui_troca_suave_das_paginas_e_pagina_fixa) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  cfg.pageFixed = false;
  uiDrawAll();
  TEST_ASSERT_FALSE(uiBusy());
  passa(31000);  // deu o tempo da página: troca suave começa
  TEST_ASSERT_TRUE(uiBusy());
  passa(100);  // ainda no meio: não troca de novo
  TEST_ASSERT_TRUE(uiBusy());
  uiDrawAll();  // desenhar no meio da troca para o fade
  TEST_ASSERT_FALSE(uiBusy());
  ciclo();
  cfg.pageFixed = true;  // fixa em Hora e data: volta para a primeira página
  passa(1000);
  assentar();
  passa(31000);
  assentar();
  cfg.pageFixed = false;
  ciclo();
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_virada_de_minuto_dia_e_hora_muda_o_pokemon) {
  comeca(12, 0);
  especie("pika", "ELE");
  especie("bulba", "PLA");
  Mon* a = pokemon("pika");
  Mon* b = pokemon("bulba");
  team[0] = a->uid;
  team[1] = b->uid;
  teamCount = 2;
  uiDrawAll();
  passa(60000);  // minuto novo: só a hora muda
  passa(60000);
  relogio(23, 59, 50, 15, 6, 2026);  // virada do dia
  passa(60000);
  passa(60000);
  relogio(13, 0, 0);  // virada da hora: outro Pokémon do revezamento
  passa(300);
  // troca do Pokémon sem reiniciar a home (time novo)
  teamCount = 1;
  team[0] = b->uid;
  passa(300);
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_laco_com_tarefa_da_vez_e_aviso) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  cfg.pageFixed = false;
  cfg.token = "tok";
  taskCount = 2;
  strlcpy(tasks[0].name, "Primeira", sizeof(tasks[0].name));
  strlcpy(tasks[1].name, "Segunda", sizeof(tasks[1].name));
  uiDrawAll();
  // aviso na home: some depois de 4 s e a faixa de baixo é refeita
  uiToast(String("LEVEL UP! PIKA"));
  passa(4500);
  // a tarefa da vez muda (5 minutos): troca suave se a página for a de tarefas
  relogio(12, 5);
  passa(300);
  assentar();
  relogio(12, 10);
  passa(300);
  assentar();
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_laco_com_gif_da_home_que_some_e_volta) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  // sem memória para o GIF: tenta de novo a cada 10 s e marca "3 min sem GIF"
  passa(10);  // o GIF está aberto agora: é a última vez que houve GIF
  g_max_block = 10;
  uiFreeGifForWeb();
  for (int k = 0; k < 200; k++) passa(1000);  // passa dos 3 min: a tela anota o GIF parado
  g_max_block = 20000;
  passa(11000);  // a tentativa é a cada 10 s; a troca de página, se começar, a adia
  assentar();
  passa(11000);  // próxima tentativa, sem troca de página no caminho
  TEST_ASSERT_TRUE(uiGifOk());
  // com o GIF aberto e o aviso expirando
  uiToast(String("OLA"));
  passa(4200);
  // sem GIF em andamento (rede): não tenta abrir
  assentar();  // uma troca de página em curso não chega até o laço do GIF
  uiHoldGif(true);
  passa(11000);
  uiHoldGif(false);
  passa(100);
}

UT_CASE(ui_laco_so_com_gif_da_home_fechado_pelo_painel) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  uiFreeGifForWeb();
  TEST_ASSERT_FALSE(uiGifOk());
  passa(10500);  // passou dos 10 s: a tentativa reabre, ou uma troca de página a adia
  assentar();
  passa(11000);  // se a troca adiou, a próxima tentativa (10 s depois) reabre
  TEST_ASSERT_TRUE(uiGifOk());
}

// ---------- barra, iniciação e tela de aviso ----------

UT_CASE(ui_apresentacao_do_inicial_e_mensagem) {
  comeca(12, 0);
  especie("pika", "ELE");
  Mon* m = pokemon("pika");
  uiMessage(String("RELOGIO POKEMON"), String("v1.7.2"), String("CONECTADO"));
  uiStarter(m);  // 6 s com o GIF animado
  TEST_ASSERT_FALSE(uiGifOk());
  // sem GIF: a apresentação segue sem quadros
  especie("bulba", "PLA", false);
  Mon* n = pokemon("bulba");
  g_max_block = 10;
  uiStarter(n);
  g_max_block = 20000;
  // quadro que acaba e atraso pequeno
  g_gif.frame_result = 0;
  g_gif.frame_delay = 5;
  uiStarter(m);
  uiStarter(nullptr);  // sem Pokémon: não faz nada
  TEST_ASSERT_FALSE(uiGifOk());
}

UT_CASE(ui_tela_de_aviso_e_luz_de_fundo) {
  comeca(12, 0);
  cfg.blInvert = false;
  uiSetBacklight();
  cfg.blInvert = true;
  cfg.bright = 40;
  uiSetBacklight();
  uiMessage(String("UM"), String("DOIS"), String("TRES"));
  TEST_ASSERT_FALSE(uiBusy());
}

// ---------- cores ----------

UT_CASE(ui_cores_roxas_e_verdes) {
  comeca(12, 0);
  cfg.purple = true;
  uiDrawAll();
  cfg.purple = false;
  uiDrawAll();
}

// ---------- cartão e troca: caminhos menores ----------

UT_CASE(ui_refresh_em_cada_modo) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiRefreshData();  // home: redesenha os dados
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  uiRefreshData();  // o modo mudou (home -> batalha): redesenha tudo
  uiRefreshData();
  focus = Focus();
  uiRefreshData();
  uiRefreshData();
}

UT_CASE(ui_troca_suave_com_tela_ja_em_troca_e_apagar_no_meio) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  cfg.pageFixed = false;
  uiDrawAll();
  passa(31000);  // começa a troca
  uiDrawAll();   // desenhar no meio para o fade: para a troca
  TEST_ASSERT_FALSE(uiBusy());
  passa(31000);
  cfg.pageFixed = true;
  passa(31000);
  assentar();
  cfg.pageFixed = false;
  passa(31000);
  assentar();
  TEST_ASSERT_FALSE(uiBusy());
}

// ---------- cobertura: ramos que faltavam ----------

// Anda o tempo sem chamar uiLoop (o laço não roda: a tela só vê o relógio novo na próxima chamada).
static void avanca(uint32_t ms) {
  gT += ms;
  g_millis = gT;
  g_epoch += ms / 1000;
}

// Põe a home na página de tarefas: HORA (com a fixa), depois CLIMA e TAREFAS, uma troca por vez.
static void paginaTarefas() {
  cfg.pageFixed = true;
  passa(1000);
  assentar();
  cfg.pageFixed = false;
  passa(31000);
  assentar();
  passa(31000);
  assentar();
}

UT_CASE(ui_asciiupper_cada_codigo_de_um_dois_e_tres_bytes) {
  comeca();
  for (int c = 0x20; c < 0x7F; c++) {
    char b[2] = {(char)c, 0};
    TEST_ASSERT_TRUE(asciiUpper(String(b)).length() <= 1);
  }
  for (int lead = 0xC2; lead <= 0xDF; lead++) {
    for (int cont = 0x80; cont <= 0xBF; cont++) {
      char b[3] = {(char)lead, (char)cont, 0};
      String r = asciiUpper(String(b));
      TEST_ASSERT_TRUE(r.length() <= 1);
      TEST_ASSERT_TRUE(r.length() == 0 || (r[0] >= 'A' && r[0] <= 'Z'));
    }
  }
  for (int lead = 0xE0; lead <= 0xFF; lead++) {
    char b[5] = {(char)lead, (char)0x80, (char)0x80, (char)0x80, 0};
    TEST_ASSERT_TRUE(asciiUpper(String(b)).length() <= 1);
  }
}

UT_CASE(ui_barra_com_xp_acima_do_nivel_enche_sem_passar) {
  comeca();
  especie("pika", "ELE");
  Mon* m = pokemon("pika");
  equipe(m);
  m->xp = 999999;  // mais XP que o nível pede: a barra fica cheia
  uiDrawAll();
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_batalha_desenha_o_gif_na_escala_um) {
  comeca(10, 0);
  especie("pika", "ELE");
  Mon* m = pokemon("pika");
  equipe(m);
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  g_gif.draws = {
      {0, 0, 5, true, 0, {0, 1, 0, 2, 3}},
      {0, 1, 4, false, 0, {1, 1, 1, 1}},
  };
  uiDrawAll();  // batalha: GIF do Pokémon na escala 1
  passa(100);
  TEST_ASSERT_TRUE(g_gif.frames > 0);
  TEST_ASSERT_TRUE(uiGifOk());
  focus = Focus();
}

UT_CASE(ui_batalha_com_rede_no_meio_guarda_a_imagem_parada) {
  comeca(10, 0);
  especie("pika", "ELE");
  especie("bulba", "PLA");
  equipe(pokemon("pika"));
  String err;
  uiHoldGif(true);  // rede em andamento antes de começar o foco
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  strlcpy(focus.foe, "bulba", sizeof(focus.foe));
  uiDrawAll();  // a imagem parada do adversário fica para depois
  TEST_ASSERT_FALSE(uiGifOk());
  uiHoldGif(false);  // soltou a rede: desenha a imagem parada e reabre o GIF do time
  TEST_ASSERT_TRUE(uiGifOk());
  uiHoldGif(false);  // já solto: nada muda
  TEST_ASSERT_TRUE(uiGifOk());
  focus = Focus();
}

UT_CASE(ui_cartao_expirado_que_o_laco_ainda_nao_fechou) {
  comeca(18, 29);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  relogio(18, 30, 0);
  passa(300);  // abre o cartão
  TEST_ASSERT_FALSE(uiGifOk());
  avanca(20000);  // os 15 s passaram, mas o laço ainda não rodou
  uiDrawAll();    // desenhar já mostra a home (o cartão venceu)
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_cartao_nao_abre_de_novo_no_mesmo_minuto_30) {
  comeca(19, 29);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  relogio(19, 30, 0);
  passa(300);  // abre o cartão
  TEST_ASSERT_FALSE(uiGifOk());
  passa(1000);  // ainda aberto: o laço vê o cartão e não mexe em nada
  TEST_ASSERT_FALSE(uiGifOk());
  passa(16000);  // fecha
  TEST_ASSERT_TRUE(uiGifOk());
  passa(1000);  // ainda no minuto 30 da mesma hora: não reabre
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_cabecalho_com_ap_e_wifi_fora_na_batalha_e_no_cartao) {
  comeca(10, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  String err;
  apMode = true;  // cabeçalho "AP" e IP do AP no rodapé
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  uiDrawAll();
  g_wifi_status = WL_DISCONNECTED;  // cabeçalho "OFF" na batalha
  uiDrawAll();
  focus = Focus();
  g_wifi_status = WL_CONNECTED;
  relogio(20, 29, 0);
  uiDrawAll();
  relogio(20, 30, 0);
  passa(300);  // cartão com o AP ligado
  TEST_ASSERT_FALSE(uiGifOk());
  apMode = false;
  g_wifi_status = WL_DISCONNECTED;  // cartão sem AP e sem Wi-Fi
  uiDrawAll();
  apMode = false;
  g_wifi_status = WL_CONNECTED;
}

UT_CASE(ui_tarefa_com_textos_de_todos_os_tamanhos) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  cfg.token = "tok";
  tasksOk = true;
  taskCount = 1;
  paginaTarefas();  // a página de tarefas
  // o nome cabe em 43 bytes: "a" + 18 letras + 20 letras. Três linhas e sobra texto (corta com "..").
  std::string tresLinhas = "a " + std::string(18, 'x') + " " + std::string(18, 'y') + " zzz";
  const char* nomes[] = {
      "",  // vazio: nenhuma linha
      "   ",                                                                     // só espaços
      "  Estudar piano  ",                                                       // espaços nas pontas
      tresLinhas.c_str(),                                                        // três linhas e mais
      "Relatorio",                                                               // uma linha
      "palavra-enorme-sem-nenhum-espaco-para-quebrar-em-lugar-nenhum-de-jeito-nenhum",  // sem espaço
      "Entregar relatorio final do trimestre ",                                   // espaço no fim
  };
  for (const char* nome : nomes) {
    strlcpy(tasks[0].name, nome, sizeof(tasks[0].name));
    tasks[0].urgent = nome[0] == 'p';
    uiDrawAll();  // redesenha a página de tarefas com o texto novo
  }
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_diag_do_gif_com_ele_aberto_e_fechado) {
  comeca();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  uint32_t fh, fb, down;
  uiGifDiag(&fh, &fb, &down);
  TEST_ASSERT_EQUAL(0, down);  // com o GIF aberto, o tempo sem GIF é zero
  uiFreeGifForWeb();
  uiGifDiag(&fh, &fb, &down);  // fechado: calcula o tempo desde a última vez com GIF
}

UT_CASE(ui_gif_com_nome_vazio_e_selvagem_sem_arquivo) {
  comeca();
  enc.active = true;
  enc.sp[0] = 0;  // selvagem sem nome: não há GIF para abrir
  enc.lv = 1;
  uiDrawAll();
  TEST_ASSERT_FALSE(uiGifOk());
  enc.active = false;
}

UT_CASE(ui_batalha_com_gif_do_adversario_que_nao_existe) {
  comeca(10, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  strlcpy(focus.foe, "nada", sizeof(focus.foe));  // sem arquivo: a imagem parada não abre
  uiDrawAll();
  TEST_ASSERT_TRUE(uiGifOk());  // o GIF do time abriu
  focus = Focus();
}

UT_CASE(ui_refresh_sem_time_e_com_gif_fechado) {
  comeca(12, 0);
  uiRefreshData();  // sem Pokémon: sem GIF
  TEST_ASSERT_FALSE(uiGifOk());
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  uiFreeGifForWeb();
  uiRefreshData();  // GIF fechado com a mesma espécie: reabre
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_cartao_conta_vistos_e_capturados_de_cada_jeito) {
  comeca(21, 29);
  especie("pika", "ELE");
  especie("bulba", "PLA");
  especie("mew", "PSI");
  especie("eevee", "NOR");
  equipe(pokemon("pika"));
  species[0].dex = 0;
  species[1].dex = DEX_CAUGHT;
  species[2].dex = DEX_SEEN | DEX_CAUGHT;
  species[3].dex = DEX_SEEN;
  relogio(21, 30, 0);
  passa(300);  // cartão
  TEST_ASSERT_FALSE(uiGifOk());
  passa(16000);
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_cartao_aberto_nao_reabre_o_gif_nem_muda_no_laco) {
  comeca(22, 29);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  relogio(22, 30, 0);
  passa(300);  // cartão aberto
  TEST_ASSERT_FALSE(uiGifOk());
  uiReloadGif();  // com o cartão na tela, não reabre o GIF
  TEST_ASSERT_FALSE(uiGifOk());
  passa(1000);  // laço no cartão: ainda aberto, nada muda
  TEST_ASSERT_FALSE(uiGifOk());
  passa(16000);
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_virada_do_dia_redesenha_a_home_na_pagina_de_hora) {
  comeca(23, 59);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  relogio(23, 59, 50, 15, 6, 2026);
  uiDrawAll();
  cfg.pageFixed = true;  // fica na página de hora, sem troca no meio
  passa(1000);
  assentar();
  passa(60000);  // virou o minuto e o dia
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_batalha_avisos_e_segundos_que_nao_mudam) {
  comeca(10, 0);
  especie("pika", "ELE");
  especie("bulba", "PLA");
  equipe(pokemon("pika"));
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  strlcpy(focus.foe, "bulba", sizeof(focus.foe));
  uiDrawAll();
  passa(300);  // mesmo segundo: o tempo não é redesenhado
  passa(300);
  uiToast(String("AVISO"));
  passa(300);  // o aviso ainda está na tela
  passa(4200);  // expirou: volta a dica
  focus = Focus();
}

UT_CASE(ui_aviso_na_home_que_ainda_nao_expirou) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();  // o GIF só abre com a espécie já cadastrada
  cfg.pageFixed = true;  // sem troca de página no meio do aviso
  passa(1000);
  assentar();
  uiToast(String("OLA"));
  passa(300);  // ainda na tela
  passa(4000);  // expirou
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_batalha_sem_gif_e_pokemon_sumido_tenta_de_novo) {
  comeca(10, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  g_max_block = 10;  // sem memória: a batalha fica sem GIF
  uiDrawAll();
  TEST_ASSERT_FALSE(uiGifOk());
  focus.uid = 4000;  // o Pokémon do foco não existe mais
  g_max_block = 20000;
  passa(11000);  // a tentativa não acha o Pokémon e não abre nada
  TEST_ASSERT_FALSE(uiGifOk());
  focus = Focus();
}

UT_CASE(ui_batalha_sem_gif_por_3_min_anota_o_buraco) {
  comeca(10, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  uiDrawAll();
  passa(10);  // GIF da batalha aberto: marca o último momento em que houve GIF
  g_max_block = 10;  // sem memória: o GIF não volta
  uiFreeGifForWeb();
  for (int k = 0; k < 200; k++) passa(1000);  // passa dos 3 min na batalha: a tela anota o buraco
  g_max_block = 20000;
  uint32_t fh = 0, fb = 0, down = 0;
  uiGifDiag(&fh, &fb, &down);
  TEST_ASSERT_TRUE(down >= 180);
  TEST_ASSERT_EQUAL(10u, fb);
  focus = Focus();
}

UT_CASE(ui_home_sem_time_no_laco) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();  // mostra o pika
  TEST_ASSERT_TRUE(uiGifOk());
  teamCount = 0;  // o time some: a home fica sem Pokémon
  cfg.pageFixed = true;
  passa(1000);
  assentar();
  passa(1000);  // laço sem Pokémon: o nome da tela vira vazio e o GIF fecha
  TEST_ASSERT_FALSE(uiGifOk());
  passa(11000);  // sem GIF e sem Pokémon: a tentativa não tem o que abrir
  TEST_ASSERT_FALSE(uiGifOk());
}

UT_CASE(ui_cartao_nao_abre_sem_hora_mesmo_no_minuto_30) {
  comeca(12, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  g_epoch = 1800;  // 00:30 UTC = 21:30 em Brasília, mas a hora não está sincronizada
  passa(300);
  TEST_ASSERT_TRUE(uiGifOk());  // sem cartão: a home segue
}

UT_CASE(ui_batalha_recupera_o_gif_do_time_quando_ha_memoria) {
  comeca(10, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  String err;
  g_max_block = 10;  // sem memória: a batalha começa sem GIF
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  uiDrawAll();
  TEST_ASSERT_FALSE(uiGifOk());
  g_max_block = 20000;
  passa(11000);  // a tentativa acha o Pokémon do foco e reabre o GIF
  TEST_ASSERT_TRUE(uiGifOk());
  focus = Focus();
}

// ---------- GIF que trava (v1.8.0): quadros com erro, recarregar pelo painel e o vigia ----------

UT_CASE(ui_gif_com_erro_nos_quadros_fecha_e_reabre) {
  comeca(12, 0);
  cfg.pageFixed = true;  // sem troca de página no meio
  assentar();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  TEST_ASSERT_TRUE(uiGifOk());
  g_gif.frame_result = -1;
  passa(100);  // 1º erro: volta ao começo e segue
  passa(100);  // 2º
  TEST_ASSERT_TRUE(uiGifOk());
  g_gif.frame_result = 1;
  passa(100);  // quadro bom: a conta de erros zera
  g_gif.frame_result = -1;
  passa(100);
  passa(100);
  TEST_ASSERT_TRUE(uiGifOk());
  passa(100);  // 3º erro seguido: fecha (o laço da tela vem só a cada 250 ms)
  TEST_ASSERT_FALSE(uiGifOk());
  TEST_ASSERT_EQUAL(GIF_WHY_FRAME, uiGifWhy());
  g_gif.frame_result = 1;
  passa(300);  // e reabre já, sem esperar os 10 s
  TEST_ASSERT_TRUE(uiGifOk());
}

UT_CASE(ui_recarregar_gif_pelo_painel) {
  comeca(12, 0);
  cfg.pageFixed = true;  // sem troca de página no meio
  assentar();
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  uiDrawAll();
  TEST_ASSERT_TRUE(uiGifOk());
  uiGifRetrySoon();  // com o GIF aberto: fecha e reabre daqui a ~1 s
  TEST_ASSERT_FALSE(uiGifOk());
  passa(1500);
  TEST_ASSERT_TRUE(uiGifOk());
  uiFreeGifForWeb();
  uiGifRetrySoon();  // já fechado: só agenda
  passa(1500);
  TEST_ASSERT_TRUE(uiGifOk());
  TEST_ASSERT_EQUAL(sizeof(AnimatedGIF) + 64, uiGifNeed());
}

UT_CASE(ui_batalha_contra_lendario_ainda_nao_revelado) {
  comeca(10, 0);
  especie("pika", "ELE");
  equipe(pokemon("pika"));
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  focus.tier = TIER_LEGEND;
  focus.foe[0] = 0;
  uiDrawAll();
  strcpy(focus.foe, "mewtwo-sh");
  uiDrawAll();
  focus = Focus();
}

// Fica por último: o vigia desiste de vez (estado estático) no fim deste caso.
UT_CASE(ui_vigia_do_gif_reinicia_e_desiste_depois_de_2) {
  comeca(12, 0);
  cfg.pageFixed = true;  // sem troca de página no meio
  assentar();
  especie("pika", "ELE");
  especie("bulba", "PLA", false);  // sem arquivo
  Mon* pika = pokemon("pika");
  Mon* bulba = pokemon("bulba");
  equipe(bulba);
  uiDrawAll();  // o arquivo falta: reiniciar não ajudaria
  TEST_ASSERT_EQUAL(GIF_WHY_FILE, uiGifWhy());
  passa(1000);
  TEST_ASSERT_FALSE(g_restarted);
  equipe(pika);
  uiDrawAll();
  passa(300);  // GIF aberto: o vigia não faz nada (e marca a última vez com GIF)
  TEST_ASSERT_TRUE(uiGifOk());
  g_max_block = 10;  // o heap ficou picado: o GIF não volta
  uiFreeGifForWeb();
  uint32_t salvo = gT;
  gT = 1000;  // recém-ligado: não reinicia
  passa(11000);  // a tentativa falha por memória
  TEST_ASSERT_EQUAL(GIF_WHY_MEM, uiGifWhy());
  passa(300);  // e o vigia vê que o relógio ligou há pouco
  TEST_ASSERT_FALSE(g_restarted);
  gT = salvo;
  passa(11000);  // ainda não deu 5 min sem GIF
  TEST_ASSERT_FALSE(g_restarted);
  g_update_running = true;  // atualização pelo Wi-Fi em andamento: nunca reinicia
  for (int k = 0; k < 320; k++) passa(1000);
  TEST_ASSERT_FALSE(g_restarted);
  g_update_running = false;
  uiHoldGif(true);  // rede em andamento: espera
  passa(1000);
  TEST_ASSERT_FALSE(g_restarted);
  uiHoldGif(false);
  teamCount = 0;  // sem Pokémon na tela: nada para recuperar
  passa(1000);
  TEST_ASSERT_FALSE(g_restarted);
  equipe(pika);
  passa(1000);  // sem reinícios anteriores: reinicia
  TEST_ASSERT_TRUE(g_restarted);
  g_restarted = false;
  BootLog log;
  memset(&log, 0, sizeof(log));
  log.n = 2;
  log.r[0].valid = 1;
  log.r[0].stage = 1;               // reinício por outro motivo
  log.r[1].valid = 1;
  log.r[1].stage = DIAG_GIF_RESTART;  // só 1 seguido do vigia: tenta de novo
  saveBlob("/boots.bin", 1, &log, sizeof(log));
  passa(1000);
  TEST_ASSERT_TRUE(g_restarted);
  g_restarted = false;
  log.r[1].valid = 0;  // registro vazio
  saveBlob("/boots.bin", 1, &log, sizeof(log));
  passa(1000);
  TEST_ASSERT_TRUE(g_restarted);
  g_restarted = false;
  // na batalha: reinicia se o Pokémon do foco existe
  String err;
  TEST_ASSERT_TRUE(focusStart(25, -1, err));
  passa(1000);
  TEST_ASSERT_TRUE(g_restarted);
  g_restarted = false;
  focus.uid = 4000;
  passa(1000);
  TEST_ASSERT_FALSE(g_restarted);
  focus = Focus();
  uiDrawAll();
  // cartão de treinador na tela: não reinicia
  relogio(23, 30, 0);  // hora em que o cartão ainda não apareceu neste programa
  passa(300);  // o cartão abre
  passa(300);  // e o vigia o vê na tela
  TEST_ASSERT_FALSE(g_restarted);
  passa(16000);
  g_restarted = false;
  // 2 reinícios seguidos do vigia não resolveram: desiste
  log.n = 2;
  log.r[0].valid = log.r[1].valid = 1;
  log.r[0].stage = log.r[1].stage = DIAG_GIF_RESTART;
  saveBlob("/boots.bin", 1, &log, sizeof(log));
  passa(1000);
  TEST_ASSERT_FALSE(g_restarted);
  passa(1000);  // já desistiu
  TEST_ASSERT_FALSE(g_restarted);
  g_max_block = 20000;
}
