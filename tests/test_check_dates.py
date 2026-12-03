"""tools/check_dates.py: confere as regras de src/dates.cpp contra datas conhecidas."""
import shutil

import pytest


def _projeto(tmp_path, repo, dates_cpp=None):
    (tmp_path / "src").mkdir()
    if dates_cpp is None:
        shutil.copy(repo / "src/dates.cpp", tmp_path / "src/dates.cpp")
    else:
        (tmp_path / "src/dates.cpp").write_text(dates_cpp, encoding="utf-8")


def test_regras_do_firmware_conferem_com_as_datas_conhecidas(tmp_path, repo, run_tool, capsys):
    _projeto(tmp_path, repo)
    with pytest.raises(SystemExit) as saida:
        run_tool("check_dates.py", tmp_path)
    assert saida.value.code == 0
    out = capsys.readouterr().out
    assert "ERRO" not in out
    assert "dia da semana e Páscoa (domingo) conferidos de 2024 a 2040" in out


def test_data_esperada_errada_faz_sair_com_erro(tmp_path, repo, run_tool, capsys):
    _projeto(tmp_path, repo)
    with pytest.raises(SystemExit) as saida:
        run_tool("check_dates.py", tmp_path,
                 replace=[('(2026, 12, 25): ("NATAL", True)', '(2026, 12, 25): ("ERRADO", True)')])
    assert saida.value.code == 1
    assert "ERRO 2026-12-25" in capsys.readouterr().out


def test_tabela_com_numero_errado_de_datas_para_a_conferencia(tmp_path, repo, run_tool):
    _projeto(tmp_path, repo, dates_cpp='{1, 1, 1, "ANO NOVO"}\n')
    with pytest.raises(AssertionError):
        run_tool("check_dates.py", tmp_path)
