"""tools/build_certs.py: gera src/certs.h com as raízes de confiança do Notion."""
import base64
import sys

import certifi
import pip._vendor.certifi as pip_certifi
import pytest

LABELS = ["GTS Root R4", "GTS Root R1", "ISRG Root X1", "ISRG Root X2", "SSL.com TLS ECC Root CA 2022"]


def _pacote(path, labels):
    """Um pacote de raízes no formato do certifi. O conteúdo DER é falso: o script só decodifica base64."""
    partes = []
    for i, label in enumerate(labels):
        der = bytes([0x30, 0x82, i]) + label.encode("utf-8")
        b64 = base64.encodebytes(der).decode("ascii")
        partes.append(f'# Label: "{label}"\n-----BEGIN CERTIFICATE-----\n{b64}-----END CERTIFICATE-----\n')
    path.write_text("".join(partes), encoding="utf-8")
    return path


def test_gera_certs_h_com_as_cinco_raizes_pelo_certifi(tmp_path, monkeypatch, run_tool):
    bundle = _pacote(tmp_path / "cacert.pem", LABELS)
    monkeypatch.setattr(certifi, "where", lambda: str(bundle))
    (tmp_path / "src").mkdir()
    run_tool("build_certs.py", tmp_path)
    texto = (tmp_path / "src/certs.h").read_text(encoding="utf-8")
    assert texto.startswith("// Gerado por tools/build_certs.py")
    for i in range(5):
        assert f"static const uint8_t CA_{i}[] PROGMEM" in texto
    assert "static const CaCert CA_CERTS[] = {{CA_0, sizeof(CA_0)}" in texto
    assert "// SSL.com TLS ECC Root CA 2022" in texto


def test_sem_certifi_usa_o_do_pip(tmp_path, monkeypatch, run_tool):
    bundle = _pacote(tmp_path / "pip-cacert.pem", LABELS)
    monkeypatch.setitem(sys.modules, "certifi", None)  # import certifi falha
    monkeypatch.setattr(pip_certifi, "where", lambda: str(bundle))
    (tmp_path / "src").mkdir()
    run_tool("build_certs.py", tmp_path)
    assert "CA_4" in (tmp_path / "src/certs.h").read_text(encoding="utf-8")


def test_importar_o_modulo_nao_gera_nada(tmp_path, load_tool):
    ns = load_tool("build_certs.py")  # sem o bloco __main__: só as definições
    assert callable(ns["main"]) and callable(ns["bundle_path"])


def test_raiz_que_falta_no_pacote_para_a_geracao(tmp_path, monkeypatch, run_tool):
    bundle = _pacote(tmp_path / "cacert.pem", [l for l in LABELS if l != "GTS Root R1"])
    monkeypatch.setattr(certifi, "where", lambda: str(bundle))
    (tmp_path / "src").mkdir()
    with pytest.raises(SystemExit, match="GTS Root R1"):
        run_tool("build_certs.py", tmp_path)
    assert not (tmp_path / "src/certs.h").exists()
