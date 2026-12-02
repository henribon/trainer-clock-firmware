// Datas especiais do dia: feriados (nacionais e de São Paulo) e datas comemorativas.
// Tudo calculado no relógio, sem internet. As datas móveis vêm da Páscoa.
// Os textos ficam na flash (PROGMEM): em RAM a tabela não caberia.
#include "app.h"

struct FixedDay { uint8_t d, m, holiday; char label[24]; };

static const FixedDay FIXED[] PROGMEM = {
  {1, 1, 1, "ANO NOVO"},
  {6, 1, 0, "DIA DE REIS"},
  {25, 1, 1, "ANIVERSARIO DE SP"},
  {27, 2, 0, "DIA DO POKEMON"},
  {8, 3, 0, "DIA DA MULHER"},
  {15, 3, 0, "DIA DO CONSUMIDOR"},
  {20, 3, 0, "DIA DA FELICIDADE"},
  {22, 3, 0, "DIA DA AGUA"},
  {1, 4, 0, "DIA DA MENTIRA"},
  {7, 4, 0, "DIA DA SAUDE"},
  {19, 4, 0, "DIA DOS POVOS INDIGENAS"},
  {21, 4, 1, "TIRADENTES"},
  {22, 4, 0, "DIA DA TERRA"},
  {23, 4, 0, "DIA DO LIVRO"},
  {1, 5, 1, "DIA DO TRABALHO"},
  {5, 6, 0, "DIA DO MEIO AMBIENTE"},
  {12, 6, 0, "DIA DOS NAMORADOS"},
  {24, 6, 0, "SAO JOAO"},
  {9, 7, 1, "REVOLUCAO DE 32"},
  {13, 7, 0, "DIA DO ROCK"},
  {20, 7, 0, "DIA DO AMIGO"},
  {26, 7, 0, "DIA DOS AVOS"},
  {11, 8, 0, "DIA DO ESTUDANTE"},
  {22, 8, 0, "DIA DO FOLCLORE"},
  {7, 9, 1, "INDEPENDENCIA"},
  {21, 9, 0, "DIA DA ARVORE"},
  {1, 10, 0, "DIA DO CAFE"},
  {12, 10, 1, "DIA DAS CRIANCAS"},
  {15, 10, 0, "DIA DO PROFESSOR"},
  {31, 10, 0, "HALLOWEEN"},
  {2, 11, 1, "FINADOS"},
  {15, 11, 1, "PROCLAMACAO REPUBLICA"},
  {20, 11, 1, "CONSCIENCIA NEGRA"},
  {24, 12, 0, "VESPERA DE NATAL"},
  {25, 12, 1, "NATAL"},
  {31, 12, 0, "REVEILLON"},
};

// Dias desde 1970-01-01 (algoritmo de Howard Hinnant). Facilita somar dias à Páscoa.
static int32_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const uint32_t yoe = (uint32_t)(y - era * 400);
  const uint32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

// 0 = domingo
static int weekdayOf(int32_t days) { return (int)((days % 7 + 11) % 7); }

// Páscoa (algoritmo anônimo gregoriano: Meeus/Jones/Butcher)
static int32_t easterDays(int y) {
  int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
  int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
  int m = (a + 11 * h + 22 * l) / 451;
  int mo = (h + l - 7 * m + 114) / 31;
  int da = ((h + l - 7 * m + 114) % 31) + 1;
  return daysFromCivil(y, mo, da);
}

// Dia do mês do n-ésimo domingo (n = 1, 2, ...) de um mês
static int nthSunday(int y, int m, int n) {
  int first = weekdayOf(daysFromCivil(y, m, 1));
  return 1 + (7 - first) % 7 + 7 * (n - 1);
}

static bool fixedFor(int d, int m, bool wantHoliday, char* out, size_t len) {
  for (size_t i = 0; i < sizeof(FIXED) / sizeof(FIXED[0]); i++) {
    FixedDay f;
    memcpy_P(&f, &FIXED[i], sizeof(f));
    if (f.d == d && f.m == m && (bool)f.holiday == wantHoliday) { strlcpy(out, f.label, len); return true; }
  }
  return false;
}

// Calcula sem cache (usado pelo cache abaixo e por testes).
static const char* computeSpecial(int y, int m, int d, bool* holiday, char* out, size_t len) {
  int32_t today = daysFromCivil(y, m, d);
  int32_t off = today - easterDays(y);
  // 1) feriado fixo
  if (fixedFor(d, m, true, out, len)) { *holiday = true; return out; }
  // 2) feriado móvel
  const char* mov = nullptr;
  if (off == -48 || off == -47) mov = PSTR("CARNAVAL");
  else if (off == -2) mov = PSTR("SEXTA-FEIRA SANTA");
  else if (off == 60) mov = PSTR("CORPUS CHRISTI");
  if (mov) { strncpy_P(out, mov, len - 1); out[len - 1] = 0; *holiday = true; return out; }
  // 3) comemorativa móvel ou de domingo
  if (off == -46) mov = PSTR("QUARTA DE CINZAS");
  else if (off == 0) mov = PSTR("PASCOA");
  else if (m == 5 && d == nthSunday(y, 5, 2)) mov = PSTR("DIA DAS MAES");
  else if (m == 8 && d == nthSunday(y, 8, 2)) mov = PSTR("DIA DOS PAIS");
  if (mov) { strncpy_P(out, mov, len - 1); out[len - 1] = 0; *holiday = false; return out; }
  // 4) comemorativa fixa
  if (fixedFor(d, m, false, out, len)) { *holiday = false; return out; }
  return nullptr;
}

const char* specialDay(const struct tm& t, bool* holiday) {
  static int cachedKey = -1;
  static char label[24];
  static bool hol = false;
  static bool has = false;
  int key = (t.tm_year % 100) * 1000 + t.tm_yday;
  if (key != cachedKey) {
    cachedKey = key;
    has = computeSpecial(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, &hol, label, sizeof(label)) != nullptr;
  }
  if (holiday) *holiday = hol;
  return has ? label : nullptr;
}

#ifdef DATES_SELFTEST
// Compile com -DDATES_SELFTEST para conferir no serial (não deixar ligado no firmware final).
void datesSelfTest() {
  static const uint16_t CASES[][3] = {
    {2026, 2, 16}, {2026, 2, 17}, {2026, 2, 18}, {2026, 4, 3}, {2026, 4, 5}, {2026, 6, 4}, {2026, 5, 10}, {2026, 8, 9},
    {2027, 2, 8}, {2027, 2, 9}, {2027, 2, 10}, {2027, 3, 26}, {2027, 3, 28}, {2027, 5, 27}, {2027, 5, 9}, {2027, 8, 8},
    {2027, 3, 20}, {2026, 12, 25}, {2026, 12, 1},
  };
  char buf[24];
  for (auto& c : CASES) {
    bool h = false;
    const char* r = computeSpecial(c[0], c[1], c[2], &h, buf, sizeof(buf));
    Serial.printf_P(PSTR("[datas] %04u-%02u-%02u %s %s\n"), c[0], c[1], c[2], r ? r : "-", r ? (h ? "(feriado)" : "(comemorativa)") : "");
  }
}
#endif
