"""tools/build_design_preview.py: gera design/telas-simples.html com a fonte do relógio e os GIFs."""
import pytest


def _projeto(tmp_path, celulas=256 * 5):
    fonte = tmp_path / ".pio/libdeps/relogio/TFT_eSPI/Fonts"
    fonte.mkdir(parents=True)
    tabela = ",".join("0x%02x" % (i % 256) for i in range(celulas))
    (fonte / "glcdfont.c").write_text("const unsigned char font[] PROGMEM = {\n" + tabela + "\n};\n",
                                      encoding="utf-8")
    (tmp_path / "data/m").mkdir(parents=True)
    (tmp_path / "data/m/spoink.gif").write_bytes(b"GIF89a-spoink")
    (tmp_path / "data/m/phantump.gif").write_bytes(b"GIF89a-phantump")
    (tmp_path / "design").mkdir()


def test_gera_a_previa_com_a_fonte_e_os_gifs(tmp_path, run_tool, capsys):
    _projeto(tmp_path)
    run_tool("build_design_preview.py", tmp_path)
    saida = (tmp_path / "design/telas-simples.html").read_text(encoding="utf-8")
    assert "__ROWS__" not in saida and "__FONT__" not in saida
    assert "__SPOINK__" not in saida and "__PHANTUMP__" not in saida
    assert "data:image/gif;base64," in saida
    assert "const FONT=[" in saida
    assert "<td>Feriado</td>" in saida and "<td>Comemorativa</td>" in saida
    assert "DIA DAS MAES" in saida
    assert str(tmp_path / "design/telas-simples.html") in capsys.readouterr().out


def test_fonte_com_tamanho_errado_para_a_conferencia(tmp_path, run_tool):
    _projeto(tmp_path, celulas=100)
    with pytest.raises(AssertionError):
        run_tool("build_design_preview.py", tmp_path)
