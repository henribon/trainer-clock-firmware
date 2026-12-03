// dates.cpp: feriados e datas comemorativas (fixas e móveis, pela Páscoa).
#include "../common/harness.h"
#include "../../src/app.h"

#ifdef DATES_SELFTEST
void datesSelfTest();
#endif

// tm com a data pedida (tm_yday e tm_wday preenchidos pelo mktime, como no relógio).
static struct tm dateAt(int y, int m, int d) {
  struct tm t;
  memset(&t, 0, sizeof(t));
  t.tm_year = y - 1900;
  t.tm_mon = m - 1;
  t.tm_mday = d;
  t.tm_hour = 12;
  mktime(&t);
  return t;
}

// Confere a etiqueta e se é feriado. Sem data especial, só a etiqueta importa (nulo).
static void expectDay(int y, int m, int d, const char* label, bool holiday) {
  struct tm t = dateAt(y, m, d);
  bool hol = !holiday;
  const char* got = specialDay(t, &hol);
  if (!label) {
    TEST_ASSERT_NULL(got);
    return;
  }
  TEST_ASSERT_NOT_NULL(got);
  TEST_ASSERT_EQUAL_STRING(label, got);
  TEST_ASSERT_EQUAL(holiday, hol);
}

UT_CASE(feriado_fixo_e_comemorativa_fixa) {
  expectDay(2026, 1, 1, "ANO NOVO", true);
  expectDay(2026, 2, 27, "DIA DO POKEMON", false);
  expectDay(2026, 12, 25, "NATAL", true);
  expectDay(2026, 12, 24, "VESPERA DE NATAL", false);
  expectDay(2026, 4, 21, "TIRADENTES", true);
  expectDay(2026, 10, 12, "DIA DAS CRIANCAS", true);
}

UT_CASE(sem_data_especial_devolve_nulo) {
  expectDay(2026, 12, 1, nullptr, false);
  expectDay(2026, 7, 2, nullptr, false);
}

UT_CASE(datas_moveis_pela_pascoa) {
  // 2026: Páscoa em 5 de abril
  expectDay(2026, 2, 16, "CARNAVAL", true);
  expectDay(2026, 2, 17, "CARNAVAL", true);
  expectDay(2026, 2, 18, "QUARTA DE CINZAS", false);
  expectDay(2026, 4, 3, "SEXTA-FEIRA SANTA", true);
  expectDay(2026, 4, 5, "PASCOA", false);
  expectDay(2026, 6, 4, "CORPUS CHRISTI", true);
  // 2027: Páscoa em 28 de março
  expectDay(2027, 2, 8, "CARNAVAL", true);
  expectDay(2027, 2, 9, "CARNAVAL", true);
  expectDay(2027, 2, 10, "QUARTA DE CINZAS", false);
  expectDay(2027, 3, 26, "SEXTA-FEIRA SANTA", true);
  expectDay(2027, 3, 28, "PASCOA", false);
  expectDay(2027, 5, 27, "CORPUS CHRISTI", true);
}

UT_CASE(dia_das_maes_e_dos_pais_segundo_domingo) {
  expectDay(2026, 5, 10, "DIA DAS MAES", false);   // 2º domingo de maio
  expectDay(2026, 5, 3, nullptr, false);           // 1º domingo: nada
  expectDay(2026, 5, 17, nullptr, false);          // 3º domingo: nada
  expectDay(2026, 8, 9, "DIA DOS PAIS", false);    // 2º domingo de agosto
  expectDay(2026, 8, 2, nullptr, false);
  expectDay(2027, 5, 9, "DIA DAS MAES", false);
  expectDay(2027, 8, 8, "DIA DOS PAIS", false);
}

UT_CASE(data_com_cache_e_sem_ponteiro_de_feriado) {
  // a mesma data duas vezes usa o cache; outra data troca o cache
  expectDay(2026, 2, 16, "CARNAVAL", true);
  expectDay(2026, 2, 16, "CARNAVAL", true);
  expectDay(2026, 12, 1, nullptr, false);
  expectDay(2026, 12, 1, nullptr, false);
  struct tm t = dateAt(2026, 12, 25);
  TEST_ASSERT_EQUAL_STRING("NATAL", specialDay(t, nullptr));  // holiday = nulo é aceito
  t = dateAt(2026, 12, 1);
  TEST_ASSERT_NULL(specialDay(t, nullptr));
}

UT_CASE(ano_muito_antigo_e_negativo_nao_quebra) {
  // anos antes de 1970 e negativos passam pela conta de dias sem crash
  struct tm t = dateAt(2026, 1, 1);
  t.tm_year = -2000;
  bool hol = false;
  (void)specialDay(t, &hol);
  t.tm_year = 1950 - 1900;
  t.tm_mon = 0;
  t.tm_mday = 1;
  (void)specialDay(t, &hol);
  TEST_PASS();
}

#ifdef DATES_SELFTEST
UT_CASE(selftest_do_serial_roda) {
  datesSelfTest();  // imprime na serial (descartada); só confere que não quebra
  TEST_PASS();
}
#endif
