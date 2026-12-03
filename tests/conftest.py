"""Testes das ferramentas de tools/.

Cada script calcula ROOT a partir do próprio caminho e grava arquivos dentro dele. Para não mexer
nos arquivos reais do projeto, o teste roda o código do script com essa única linha trocada por
uma pasta temporária. O resto do código é o do arquivo original (a cobertura aponta para ele) e o
bloco `if __name__ == "__main__"` roda como se fosse o comando de linha.
"""
import pathlib

import pytest

REPO = pathlib.Path(__file__).resolve().parent.parent
TOOLS = REPO / "tools"
ROOT_LINE = "ROOT = pathlib.Path(__file__).resolve().parent.parent"


def _run(name, root, replace=()):
    """Executa tools/<name> com ROOT = root. `replace` troca trechos (mesma quantidade de linhas)."""
    path = TOOLS / name
    src = path.read_text(encoding="utf-8")
    assert src.count(ROOT_LINE) == 1, name
    src = src.replace(ROOT_LINE, f"ROOT = pathlib.Path({str(root)!r})")
    for old, new in replace:
        assert src.count(old) == 1, old
        src = src.replace(old, new)
    ns = {"__name__": "__main__", "__file__": str(path)}
    exec(compile(src, str(path), "exec"), ns)


def _carrega(name):
    """Só as definições do script (sem rodar o bloco __main__): para testar as funções isoladamente."""
    path = TOOLS / name
    ns = {"__name__": "modulo_de_teste", "__file__": str(path)}
    exec(compile(path.read_text(encoding="utf-8"), str(path), "exec"), ns)
    return ns


@pytest.fixture
def load_tool():
    return _carrega


@pytest.fixture
def run_tool():
    return _run


@pytest.fixture
def repo():
    return REPO
