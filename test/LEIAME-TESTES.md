# Testes automatizados

## Firmware (host, PlatformIO)

Dois ambientes em `platformio.ini`, cada um com 9 suítes (356 casos):

- `native`: validação de certificado do Notion desligada (igual ao firmware de produção).
- `native-tls`: `-DNOTION_VERIFY_CERT=1`, para a configuração com validação ligada.

```powershell
python -m platformio test -e native
python -m platformio test -e native-tls
```

Cobertura (gcov, gcovr). Apague os `.gcda` antigos antes de medir:

```powershell
Get-ChildItem .pio/build -Recurse -Filter *.gcda | Remove-Item
python -m platformio test -e native
python -m platformio test -e native-tls
```

## Ferramentas Python (`tools/`)

```powershell
python -m pytest tests --cov=tools --cov-branch --cov-report=term-missing
```

Os testes rodam os scripts com a raiz trocada por uma pasta temporária: nada é gravado no repositório.

## Fora da cobertura (declarado)

- `design/*.html`: geradores de prévia, não são código do relógio.
- `src/panel_gz.h` e `src/certs.h`: gerados por `tools/` (já testados pelos testes de `tools/`).
- JS inline de `src/panel.html`: depende de DOM, `fetch` e CDN; não há jsdom no projeto.
- 2 ramos de `src/store.cpp` (linha 366, `saveHourTrack`): são ramos de inicialização estática gerados pelo gcc (`__static_initialization_and_destruction`), não código do programa.
