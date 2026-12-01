"""Gera src/certs.h com as autoridades raiz usadas para validar api.notion.com.

O Notion fica atrás da Cloudflare, que emite certificados por Google Trust Services, Let's Encrypt
ou SSL.com. Incluímos as raízes dessas três (versões EC e RSA mais comuns) para que a troca de
emissora não deixe o relógio sem acesso. Origem: pacote de raízes da Mozilla (certifi).

Uso: python tools/build_certs.py
"""
import pathlib
import re
import ssl

ROOT = pathlib.Path(__file__).resolve().parent.parent
LABELS = [
    "GTS Root R4",                   # cadeia atual do api.notion.com (WE1 -> GTS Root R4)
    "GTS Root R1",
    "ISRG Root X1",
    "ISRG Root X2",
    "SSL.com TLS ECC Root CA 2022",
]


def bundle_path() -> pathlib.Path:
    try:
        import certifi
        return pathlib.Path(certifi.where())
    except ImportError:
        from pip._vendor import certifi
        return pathlib.Path(certifi.where())


def main():
    text = bundle_path().read_text(encoding="utf-8")
    blocks = {}
    for m in re.finditer(r'# Label: "([^"]+)"\n.*?(-----BEGIN CERTIFICATE-----.+?-----END CERTIFICATE-----)', text, re.S):
        blocks[m.group(1)] = m.group(2)
    out = ["// Gerado por tools/build_certs.py. Não edite aqui.", "#pragma once", "#include <Arduino.h>", ""]
    names = []
    for i, label in enumerate(LABELS):
        if label not in blocks:
            raise SystemExit(f"raiz não encontrada no pacote: {label}")
        der = ssl.PEM_cert_to_DER_cert(blocks[label])
        rows = ",\n".join("  " + ", ".join(f"0x{b:02x}" for b in der[j:j + 20]) for j in range(0, len(der), 20))
        out.append(f"// {label}")
        out.append(f"static const uint8_t CA_{i}[] PROGMEM = {{\n{rows}\n}};")
        names.append(f"{{CA_{i}, sizeof(CA_{i})}}")
        print(f"{label}: {len(der)} bytes")
    out.append("")
    out.append("struct CaCert { const uint8_t* der; size_t len; };")
    out.append(f"static const CaCert CA_CERTS[] = {{{', '.join(names)}}};")
    (ROOT / "src/certs.h").write_text("\n".join(out) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
