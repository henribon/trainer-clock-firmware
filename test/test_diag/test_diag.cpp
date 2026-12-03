// diag.cpp: migalha na RTC (sobrevive a reinício) e o histórico dos últimos reinícios.
// Os estados estáticos do módulo (migalha iniciada, congelada) pedem ordem: o caso de
// diagFreeze fica por último, porque depois dele a RTC não é mais escrita neste programa.
#include "../common/harness.h"
#include "../../src/app.h"

static const uint32_t kMagic = 0xC1CADA02;
struct CrumbCopy { uint32_t magic; uint8_t stage; uint8_t pad; uint16_t heapMin, blockMin; uint16_t pad2; uint32_t upSec; };

// Lê a migalha que o módulo gravou no bloco 32 da RTC.
static CrumbCopy readCrumb() {
  CrumbCopy c;
  memset(&c, 0, sizeof(c));
  ESP.rtcUserMemoryRead(32, (uint32_t*)&c, sizeof(c));
  return c;
}

// Primeiro caso do programa: antes de qualquer etapa não há migalha iniciada.
UT_CASE(sem_migalha_antes_da_primeira_etapa) {
  TEST_ASSERT_EQUAL(0, diagGetStage());
  diagIdle();  // não faz nada sem migalha
  TEST_ASSERT_EQUAL(0, diagGetStage());
  TEST_ASSERT_EQUAL(0, g_rtc_write_blocks.size());
}

UT_CASE(migalha_grava_no_bloco_32_e_guarda_minimos) {
  g_free_heap = 5000;
  g_max_block = 3000;
  g_millis = 42000;
  diagStage(4);
  CrumbCopy c = readCrumb();
  TEST_ASSERT_EQUAL_HEX32(kMagic, c.magic);
  TEST_ASSERT_EQUAL(4, c.stage);
  TEST_ASSERT_EQUAL(5000, c.heapMin);
  TEST_ASSERT_EQUAL(3000, c.blockMin);
  TEST_ASSERT_EQUAL(42, c.upSec);
  // só escreve a partir do bloco 32: os blocos 0..31 são do carregador (AVISO.md)
  for (uint32_t b : g_rtc_write_blocks) TEST_ASSERT_GREATER_OR_EQUAL(32, b);
}

UT_CASE(minimos_so_descem_e_valores_grandes_saturam) {
  g_free_heap = 4000;   // menor que o mínimo anterior (5000): desce
  g_max_block = 9000;   // maior que o mínimo anterior (3000): fica
  diagStage(5);
  CrumbCopy c = readCrumb();
  TEST_ASSERT_EQUAL(4000, c.heapMin);
  TEST_ASSERT_EQUAL(3000, c.blockMin);
  g_free_heap = 70000;  // acima de 16 bits: satura em 65535
  g_max_block = 100000;
  diagStage(6);
  c = readCrumb();
  TEST_ASSERT_EQUAL(4000, c.heapMin);
  TEST_ASSERT_EQUAL(3000, c.blockMin);
}

UT_CASE(diag_get_stage_e_diag_idle) {
  diagStage(3);
  TEST_ASSERT_EQUAL(3, diagGetStage());
  diagIdle();  // etapa diferente de zero: volta para 0
  TEST_ASSERT_EQUAL(0, diagGetStage());
  diagIdle();  // já em zero: não mexe
  TEST_ASSERT_EQUAL(0, diagGetStage());
}

UT_CASE(boot_le_a_migalha_do_reinicio_anterior) {
  diagBoot();  // começa "do zero", como depois de um reinício: a migalha antiga não conta mais
  g_rst_reason = 2;
  g_rst_exccause = 28;
  g_rst_epc1 = 0x40201111;
  g_free_heap = 6000;
  g_max_block = 2500;
  g_millis = 99000;
  diagStage(7);
  diagBoot();
  BootLog log;
  TEST_ASSERT_TRUE(diagLoadBoots(log));
  const BootRec& r = log.r[log.n - 1];
  TEST_ASSERT_EQUAL(2, r.reason);
  TEST_ASSERT_EQUAL(28, r.exccause);
  TEST_ASSERT_EQUAL_HEX32(0x40201111, r.epc1);
  TEST_ASSERT_EQUAL(1, r.valid);
  TEST_ASSERT_EQUAL(7, r.stage);
  TEST_ASSERT_EQUAL(6000, r.heapMin);
  TEST_ASSERT_EQUAL(2500, r.blockMin);
  TEST_ASSERT_EQUAL(99, r.upSec);
  // depois do boot, a migalha volta na etapa 0 para este boot
  TEST_ASSERT_EQUAL(0, diagGetStage());
  diagIdle();
  TEST_ASSERT_EQUAL(0, diagGetStage());
}

UT_CASE(boot_sem_migalha_valida_marca_invalida) {
  g_rtc_read_ok = false;  // RTC não lê: nenhuma migalha
  g_rst_present = false;  // sem informação de reinício
  diagBoot();
  BootLog log;
  TEST_ASSERT_TRUE(diagLoadBoots(log));
  const BootRec& r = log.r[log.n - 1];
  TEST_ASSERT_EQUAL(0, r.valid);
  TEST_ASSERT_EQUAL(255, r.stage);
  TEST_ASSERT_EQUAL(255, r.reason);  // sem rst_info
  TEST_ASSERT_EQUAL(0, r.exccause);
  TEST_ASSERT_EQUAL(0, r.epc1);
  g_rtc_read_ok = true;
  memset(g_rtc, 0, sizeof(g_rtc));  // RTC zerada: magia não confere
  diagBoot();
  log = BootLog();
  TEST_ASSERT_TRUE(diagLoadBoots(log));
  TEST_ASSERT_EQUAL(0, log.r[log.n - 1].valid);
}

UT_CASE(historico_guarda_so_os_ultimos_8) {
  for (int i = 0; i < 10; i++) {
    g_rst_reason = (uint32_t)i;
    diagStage(1);
    diagBoot();
  }
  BootLog log;
  TEST_ASSERT_TRUE(diagLoadBoots(log));
  TEST_ASSERT_EQUAL(BOOT_LOG, log.n);
  TEST_ASSERT_EQUAL(9, log.r[BOOT_LOG - 1].reason);   // o mais novo
  TEST_ASSERT_EQUAL(2, log.r[0].reason);              // o mais antigo ainda guardado
}

UT_CASE(carrega_historico_invalido_zera) {
  BootLog log;
  memset(&log, 0x55, sizeof(log));
  TEST_ASSERT_FALSE(diagLoadBoots(log));  // sem arquivo
  TEST_ASSERT_EQUAL(0, log.n);

  BootLog bad;
  memset(&bad, 0, sizeof(bad));
  bad.n = BOOT_LOG + 1;                   // contagem absurda
  saveBlob("/boots.bin", 1, &bad, sizeof(bad));
  TEST_ASSERT_FALSE(diagLoadBoots(log));
  TEST_ASSERT_EQUAL(0, log.n);
}

// Por último: congela a RTC (atualização gravada, AVISO.md). Nada mais escreve depois disso.
UT_CASE(congelado_nao_escreve_na_rtc) {
  diagStage(2);  // garante que a migalha já existe
  size_t before = g_rtc_write_blocks.size();
  diagFreeze();
  diagStage(7);
  diagIdle();
  TEST_ASSERT_EQUAL(before, g_rtc_write_blocks.size());
}
