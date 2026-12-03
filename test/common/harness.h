// Arcabouço comum dos testes. Cada pasta de teste (test/<módulo>/) vira um programa próprio:
// assim o estado estático de cada parte do firmware não vaza para as outras.
// Uso no arquivo da suite: #include "../common/harness.h" e depois os casos com UT_CASE(nome).
#pragma once
#include <unity.h>
#include <stdlib.h>
#include <vector>
#include "mock_impl.h"

struct UtCase {
  const char* name;
  void (*fn)(void);
};
static std::vector<UtCase>& ut_registry() {
  static std::vector<UtCase> r;
  return r;
}
struct UtRegistrar {
  UtRegistrar(const char* name, void (*fn)(void)) { ut_registry().push_back(UtCase{name, fn}); }
};

#define UT_CONCAT2(a, b) a##b
#define UT_CONCAT(a, b) UT_CONCAT2(a, b)
#define UT_CASE(name)                                       \
  static void name(void);                                   \
  static UtRegistrar UT_CONCAT(ut_reg_, name)(#name, name); \
  static void name(void)

// O Unity chama estas funções pelo nome C: precisam ter ligação C.
extern "C" void setUp(void) { mock_reset(); }
extern "C" void tearDown(void) {}

// Auto-teste do mock: ponteiro nulo vira texto vazio (o ramo nulo do mock aparece em todos os módulos).
UT_CASE(mock_string_de_ponteiro_nulo_vira_vazia) {
  String a(static_cast<const char*>(nullptr));
  String b = "x";
  b = static_cast<const char*>(nullptr);
  TEST_ASSERT_EQUAL(0, a.length());
  TEST_ASSERT_EQUAL(0, b.length());
}

int main(int, char**) {
  // Fuso de Brasília (-03), sem horário de verão: as contas de dia e de hora do firmware usam isso.
  _putenv("TZ=BRT3");
  _tzset();
  UNITY_BEGIN();
  for (const UtCase& c : ut_registry()) UnityDefaultTestRun(c.fn, c.name, 0);
  return UNITY_END();
}
