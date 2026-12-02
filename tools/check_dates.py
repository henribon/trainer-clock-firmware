"""Confere as regras de src/dates.cpp (replicadas aqui, fórmula por fórmula) contra datas conhecidas.

Uso: python tools/check_dates.py
As tabelas de datas fixas são lidas do próprio src/dates.cpp, então elas não se repetem aqui.
"""
import datetime as dt
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
src = (ROOT / "src/dates.cpp").read_text(encoding="utf-8")
FIXED = [(int(d), int(m), int(h), lab) for d, m, h, lab in re.findall(r'\{(\d+), (\d+), (\d), "([A-Z0-9 \-]+)"\}', src)]
assert len(FIXED) == 36, len(FIXED)


def days_from_civil(y, m, d):
    y -= m <= 2
    era = (y if y >= 0 else y - 399) // 400
    yoe = y - era * 400
    doy = (153 * (m + (-3 if m > 2 else 9)) + 2) // 5 + d - 1
    doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
    return era * 146097 + doe - 719468


def weekday_of(days):
    return (days % 7 + 11) % 7  # 0 = domingo


def easter_days(y):
    a, b, c = y % 19, y // 100, y % 100
    d, e, f = b // 4, b % 4, (b + 8) // 25
    g = (b - f + 1) // 3
    h = (19 * a + b - d - g + 15) % 30
    i, k = c // 4, c % 4
    l = (32 + 2 * e + 2 * i - h - k) % 7
    m = (a + 11 * h + 22 * l) // 451
    mo = (h + l - 7 * m + 114) // 31
    da = ((h + l - 7 * m + 114) % 31) + 1
    return days_from_civil(y, mo, da)


def nth_sunday(y, m, n):
    first = weekday_of(days_from_civil(y, m, 1))
    return 1 + (7 - first) % 7 + 7 * (n - 1)


def special(y, m, d):
    off = days_from_civil(y, m, d) - easter_days(y)
    for fd, fm, h, lab in FIXED:
        if (fd, fm, h) == (d, m, 1):
            return lab, True
    if off in (-48, -47): return "CARNAVAL", True
    if off == -2: return "SEXTA-FEIRA SANTA", True
    if off == 60: return "CORPUS CHRISTI", True
    if off == -46: return "QUARTA DE CINZAS", False
    if off == 0: return "PASCOA", False
    if m == 5 and d == nth_sunday(y, 5, 2): return "DIA DAS MAES", False
    if m == 8 and d == nth_sunday(y, 8, 2): return "DIA DOS PAIS", False
    for fd, fm, h, lab in FIXED:
        if (fd, fm, h) == (d, m, 0):
            return lab, False
    return None, False


EXPECT = {
    (2026, 2, 16): ("CARNAVAL", True), (2026, 2, 17): ("CARNAVAL", True), (2026, 2, 18): ("QUARTA DE CINZAS", False),
    (2026, 4, 3): ("SEXTA-FEIRA SANTA", True), (2026, 4, 5): ("PASCOA", False), (2026, 6, 4): ("CORPUS CHRISTI", True),
    (2026, 5, 10): ("DIA DAS MAES", False), (2026, 8, 9): ("DIA DOS PAIS", False),
    (2027, 2, 8): ("CARNAVAL", True), (2027, 2, 9): ("CARNAVAL", True), (2027, 2, 10): ("QUARTA DE CINZAS", False),
    (2027, 3, 26): ("SEXTA-FEIRA SANTA", True), (2027, 3, 28): ("PASCOA", False), (2027, 5, 27): ("CORPUS CHRISTI", True),
    (2027, 5, 9): ("DIA DAS MAES", False), (2027, 8, 8): ("DIA DOS PAIS", False),
    (2027, 3, 20): ("DIA DA FELICIDADE", False), (2026, 12, 25): ("NATAL", True), (2026, 12, 1): (None, False),
    (2026, 10, 12): ("DIA DAS CRIANCAS", True), (2027, 2, 27): ("DIA DO POKEMON", False),
}

fails = 0
for (y, m, d), want in EXPECT.items():
    got = special(y, m, d)
    ok = got == want
    fails += not ok
    print(f"{'ok ' if ok else 'ERRO'} {y}-{m:02}-{d:02} -> {got}{'' if ok else f'  (esperado {want})'}")

# dia da semana e Páscoa contra a biblioteca do Python, 2024..2040
for y in range(2024, 2041):
    for m, d in ((1, 1), (5, 1), (8, 1), (12, 31)):
        assert weekday_of(days_from_civil(y, m, d)) == (dt.date(y, m, d).weekday() + 1) % 7
    e = dt.date(1970, 1, 1) + dt.timedelta(days=easter_days(y))
    assert e.weekday() == 6, (y, e)  # Páscoa é sempre domingo
print("dia da semana e Páscoa (domingo) conferidos de 2024 a 2040")
labels = [lab for *_, lab in FIXED] + ["CARNAVAL", "SEXTA-FEIRA SANTA", "CORPUS CHRISTI", "QUARTA DE CINZAS", "PASCOA", "DIA DAS MAES", "DIA DOS PAIS"]
assert all(len(l) <= 23 for l in labels), [l for l in labels if len(l) > 23]
print("total de datas:", len(labels), "| maior etiqueta:", max(map(len, labels)), "letras")
raise SystemExit(1 if fails else 0)
