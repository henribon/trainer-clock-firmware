# AVISO: leia antes de mexer no firmware

Regras que vieram de erros reais neste relógio. Cada uma já travou o aparelho ou exigiu gravar pelo cabo (fios segurados na mão, sem solda). Quem for alterar o código (pessoa ou Claude) segue todas, sem exceção.

## 1. Nunca quebrar a atualização pelo Wi-Fi

O relógio só tem uma saída fácil: o painel (`/api/ota`). Se uma versão não consegue instalar a próxima, só o cabo resolve.

**O que aconteceu (v1.6.4 a v1.7.1):** a migalha de diagnóstico gravava no bloco 0 da RTC de usuário (`ESP.rtcUserMemoryWrite(0, ...)`). Esse endereço (`0x60001200`) é onde `Update.end()` deixa a ordem para o carregador instalar a imagem nova (`eboot_command`). A resposta do painel gravava a migalha logo depois e apagava a ordem. O painel dizia "Atualizado", o relógio reiniciava e voltava na mesma versão. Corrigido na v1.7.2.

Regras:

- **RTC de usuário, blocos 0 a 31 (os primeiros 128 bytes): proibido gravar.** São do carregador. Use do bloco 32 em diante (`CRUMB_SLOT` em `src/diag.cpp`).
- **Entre `Update.end()` e `ESP.restart()` não roda nada além de responder.** Nada de gravar na RTC, na flash ou no LittleFS. Novas chamadas que escrevam na RTC precisam respeitar `diagFreeze()`.
- **Não mexer em `handleOtaChunk`/`handleOtaDone` (`src/web.cpp`)** sem fazer o teste de saída abaixo.

### Teste de saída (obrigatório antes de distribuir qualquer versão)

Toda versão nova tem de provar que consegue instalar outra pelo Wi-Fi:

1. Grave a versão nova `X` no relógio.
2. Compile uma cópia idêntica com `FW_VERSION` = `"X-teste"` e envie o `.bin.gz` dela pelo painel.
3. O rodapé do painel tem de mostrar `X-teste` depois de reiniciar. Se continuar `X`, **a versão X não pode ser distribuída**: corrija antes.
4. Envie de novo o `.bin.gz` da `X` normal pelo painel.

## 2. Arquivo de atualização (`.bin.gz`)

- Gerar com cabeçalho sem nome de arquivo (byte 3 = `00`), igual aos que funcionaram:
  ```python
  import gzip
  data = open(".pio/build/relogio/firmware.bin", "rb").read()
  with open("relogio-pokemon-vX-atualizacao-wifi.bin.gz", "wb") as f:
      with gzip.GzipFile(filename="", mode="wb", fileobj=f, compresslevel=9) as g:
          g.write(data)
  ```
  Não use `gzip.open(caminho)`: ele grava o nome no cabeçalho.
- Conferir antes de entregar: `gzip.decompress(arquivo) == firmware.bin`, a versão certa dentro do binário e que o arquivo é o da versão certa (os nomes são parecidos).
- Os arquivos ficam em `firmware/` do checkout principal (não vão para o git).
- **Não grave 1.6.4, 1.6.5 nem 1.7.1.** Elas não instalam nada pelo Wi-Fi depois; só saem pelo cabo.

## 3. Memória (RAM)

O relógio já entrou em loop de reinício por falta de RAM (v1.5.0).

- Heap livre: ~33 KB sem GIF, ~9 KB com GIF aberto. O GIF precisa de ~24 KB **contínuos**; a conexão segura com o Notion precisa de ~28 KB (bloco de ~17,5 KB).
- **RAM fixa (linha `RAM:` do `python -m platformio run`) ≤ 40.000 bytes.** Compare com a versão anterior.
- `new` sempre com `(std::nothrow)`. Sem `String` global nem `String` que sobreviva entre fechar e reabrir o GIF.
- Textos fixos em `F()`, `PSTR()` ou `PROGMEM`, inclusive nos handlers web.
- Falta de memória em conexões (`new ClientContext`, pilha do BearSSL) **reinicia** o relógio: nada de rede ou de servir arquivos com o GIF aberto sem checar a memória antes.
- Não validar o certificado do Notion (`NOTION_VERIFY_CERT`): a v1.5.0 entrou em loop por isso.

## 4. Design das telas

- O design oficial é o das **telas simples (v1.7.0 em diante)**: sem cabeçalho na home, hora grande, Pokémon em 2× no canto de baixo à direita, nível sempre visível, datas especiais. Referência: `design/telas-simples.html` e `design/PLANO-telas-simples.md`.
- Correções sempre em cima do `main` atual. Nunca partir de um branch ou `ui.cpp` antigo: foi assim que a v1.6.5 voltou para o visual antigo.
- Antes de entregar, conferir no binário que a tela antiga não voltou (os textos `A SEGUIR` e `BOM PARA:` não podem estar no `firmware.bin`).

## 5. Notion

- A base Tarefas precisa da caixa **`XP dado`**; a base Atividades precisa da coluna número **`Passos`** e da opção **`Passos`** em `Tipo`. Sem elas, as buscas falham com "Notion respondeu 400".
- O token fica só no painel do relógio, nunca no código.

## 6. Gravar pelo cabo (último recurso)

- Passo a passo em `firmware/COMANDOS.txt`. Rodar o `esptool` **dentro da pasta `firmware`** do checkout principal (ou com o caminho completo do arquivo).
- Gravar só o programa (`write-flash 0x0 relogio-pokemon-vX.bin`) mantém Wi-Fi, token, Pokémon e insígnias.
- **Não usar `erase-flash`** nem o arquivo `-dados.bin` sem querer apagar tudo: o relógio volta do zero.

## Checklist antes de entregar uma versão

- [ ] Partiu do `main` atual; o design é o das telas simples.
- [ ] `python -m platformio run` sem erro; `RAM:` ≤ 40.000.
- [ ] Nenhuma escrita nos blocos 0 a 31 da RTC; nada roda entre `Update.end()` e o reinício.
- [ ] `.bin.gz` com byte 3 = `00`, conferido contra o `firmware.bin`.
- [ ] Teste de saída feito no relógio (a versão instalou uma `-teste` pelo painel).
- [ ] `FW_VERSION`, `LEIAME.md` e `firmware/COMANDOS.txt` com a versão nova.
