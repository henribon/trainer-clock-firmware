"""tools/build_assets.py: gera src/panel_gz.h (painel compactado) e a pasta data/ (GIFs e espécies)."""
import gzip
import io
import json
import re

from PIL import Image

NOMES = ["aipom", "elekid", "spoink", "phantump"]


def _gif(path, quadros, dur=50, tamanho=(20, 20), lado=None):
    """GIF animado de teste. "c" = quadro com conteúdo; "t" = quadro quase transparente (sem conteúdo).
    O quadrado de "c" anda um pixel a cada quadro: o Pillow junta quadros iguais seguidos, e isso
    faria a contagem de quadros não bater."""
    imgs = []
    for i, kind in enumerate(quadros):
        im = Image.new("RGBA", tamanho, (0, 0, 0, 0))
        if kind == "c":
            tam = lado or 10
            dx = 2 + i % 5
            for x in range(dx, dx + tam):
                for y in range(2, 2 + tam):
                    im.putpixel((x, y), (255, 0, 0, 255))
        else:
            im.putpixel((tamanho[0] - 1, i % tamanho[1]), (0, 0, 0, 10))  # alfa baixo: conta como vazio
        imgs.append(im)
    path.parent.mkdir(parents=True, exist_ok=True)
    # disposal=2: cada quadro limpa a área ao sair. Sem isso, um quadro "t" herda o "c" anterior ao
    # ser lido, e a contagem de quadros fica errada.
    imgs[0].save(path, save_all=True, append_images=imgs[1:], duration=dur, loop=0, disposal=2)
    return path


def _projeto(tmp_path, nomes=NOMES):
    (tmp_path / "src").mkdir()
    (tmp_path / "src/panel.html").write_text("<html><body>painel</body></html>", encoding="utf-8")
    for nome in nomes:
        _gif(tmp_path / "assets/mons" / f"{nome}.gif", ["c", "c"])


def test_to_clock_gif_quadro_vazio_e_conteudo(tmp_path, load_tool):
    _gif(tmp_path / "elekid.gif", ["t", "c", "c", "t"])
    dados = load_tool("build_assets.py")["to_clock_gif"](tmp_path / "elekid.gif")
    im = Image.open(io.BytesIO(dados))
    assert im.format == "GIF"
    assert im.size == (64, 64)
    assert im.n_frames == 4


def test_to_clock_gif_com_muitos_quadros_reduz_a_30(tmp_path, load_tool):
    # 35 quadros, duração 0 (vira 60 ms): o script pega um quadro a cada dois
    _gif(tmp_path / "aipom.gif", ["c" if i % 3 else "t" for i in range(35)], dur=0)
    im = Image.open(io.BytesIO(load_tool("build_assets.py")["to_clock_gif"](tmp_path / "aipom.gif")))
    assert im.n_frames == 18  # ceil(35 / 30) = 2


def test_to_clock_gif_sprite_grande_usa_reamostragem_suave(tmp_path, load_tool):
    _gif(tmp_path / "phantump.gif", ["c", "c"], tamanho=(200, 200), lado=150)
    im = Image.open(io.BytesIO(load_tool("build_assets.py")["to_clock_gif"](tmp_path / "phantump.gif")))
    assert im.size == (64, 64)


def test_main_monta_data_e_o_cabecalho_do_painel(tmp_path, run_tool, capsys):
    _projeto(tmp_path)
    (tmp_path / "data").mkdir()
    (tmp_path / "data/panel.html.gz").write_bytes(b"velho")  # o build apaga a versão antiga
    (tmp_path / "data/team.txt").write_text("velho", encoding="utf-8")  # e o time antigo
    run_tool("build_assets.py", tmp_path)
    for nome in NOMES:
        assert (tmp_path / "data/m" / f"{nome}.gif").read_bytes().startswith(b"GIF")
    especies = json.loads((tmp_path / "data/species.json").read_text(encoding="utf-8"))
    assert especies == [{"id": n, "type": t, "d": 0}
                        for n, t in [("aipom", "NOR"), ("elekid", "ELE"), ("spoink", "PSI"), ("phantump", "FAN")]]
    assert not (tmp_path / "data/panel.html.gz").exists()
    assert not (tmp_path / "data/team.txt").exists()
    texto = (tmp_path / "src/panel_gz.h").read_text(encoding="utf-8")
    assert texto.startswith("// Gerado por tools/build_assets.py")
    bytes_do_painel = bytes(int(h, 16) for h in re.findall(r"0x([0-9a-f]{2})", texto))
    assert gzip.decompress(bytes_do_painel) == (tmp_path / "src/panel.html").read_bytes()
    assert "PANEL_GZ_LEN = " + str(len(bytes_do_painel)) in texto
    assert "painel compactado" in capsys.readouterr().out


def test_main_com_mons_json_antigo_apaga_tambem(tmp_path, run_tool):
    _projeto(tmp_path)
    (tmp_path / "data").mkdir()
    (tmp_path / "data/mons.json").write_text("[]", encoding="utf-8")
    run_tool("build_assets.py", tmp_path)
    assert not (tmp_path / "data/mons.json").exists()
