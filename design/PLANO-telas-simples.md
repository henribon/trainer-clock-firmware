# Plano: telas simples (opção B revisada) + datas especiais — v1.7.0

> **Implementado na v1.7.0.** Mudanças em relação ao plano: nenhuma no layout. As regras de data são conferidas por `tools/check_dates.py`.

Plano para implementar no firmware do Relógio Pokémon. Foi escrito para quem **não acompanhou** a conversa de design: tudo que precisa saber está aqui.

## 1. Contexto rápido

- Firmware PlatformIO/Arduino para **ESP8266** (ESP-12F, 4 MB), tela ST7789 **240×240** via TFT_eSPI, fonte embutida GLCD 5×7 (cada letra ocupa `6×size` por `8×size` px).
- Branch de trabalho: `claude/esp-firmware-pokemon-review-26d07e` (PR #1 aberto em `henribon/trainer-clock-firmware`). Versão atual: **1.6.3**.
- Telas ficam em `src/ui.cpp`. Hoje existem três modos: `M_HOME` (três páginas que se revezam: HORA, CLIMA, TAREFAS), `M_BATTLE` (foco) e `M_CARD` (cartão de treinador). **Este plano mexe só no `M_HOME`.** Batalha, cartão e a tela do inicial (`uiStarter`) ficam como estão.
- Referência visual aprovada: **`design/telas-simples.html`** (gerada por `tools/build_design_preview.py`, desenhada com a mesma fonte do relógio). As coordenadas abaixo são as dessa prévia. Em caso de dúvida, a prévia manda.

## 2. Regras de memória (leia antes de codar)

O relógio já entrou em loop de reinício por falta de RAM. Com o GIF aberto sobram só ~9–10 KB de heap; sem ele, ~33 KB.

1. **Só um GIF animado por vez**, e ele fica **sempre no mesmo lugar em todas as páginas** do `M_HOME`. Trocar de página **não** pode fechar/reabrir o GIF (reabrir fragmenta o heap: o decodificador precisa de um bloco contínuo de ~24 KB).
2. **Nada de `String` que sobreviva** entre fechar e reabrir o GIF (ex.: variáveis globais `String`). Use `char[]` de tamanho fixo. `String` temporário dentro de função é ok.
3. Textos fixos novos: `F("...")` / `PSTR("...")` / `PROGMEM`. A tabela de datas **tem** que ficar em `PROGMEM` (são ~1,2 KB de texto; em RAM não cabe).
4. `new` sempre com `(std::nothrow)`. `Serial.printf_P(PSTR(...))`.
5. **Meta:** RAM fixa (linha `RAM:` do `pio run`) **≤ 40.000 bytes**. Hoje está em 39.444.

## 3. O que muda no `M_HOME`

### 3.1 Sai
Cabeçalho (`drawHeader`/`drawHeaderBase` no home), rodapé (`drawFooter` no home: nome/cidade/IP), faixa de páginas (`drawBand`), tira da semana, linha "BOM PARA", lista "A SEGUIR" das tarefas, barra de progresso da tarefa (`bar(10,127,...)`), aviso de encontro na faixa e no cabeçalho. **As funções de cabeçalho/rodapé continuam existindo** porque batalha e cartão usam.

### 3.2 Comum às três páginas
Fundo preto. Cores: `C_W` branco, `C_LAV` lavanda, `C_ACC` destaque (verde/roxo), `C_GRY` cinza, `C_SEP` separador, `C_TRK` trilho de barra.

| Elemento | Posição / regra |
|---|---|
| **Pokémon (GIF 2×)** | caixa **128×128 em (108, 92)**. Mesmo lugar nas 3 páginas. Com encontro ativo, mostra a espécie selvagem (`enc.sp`); senão, `currentMon(hora)`. |
| Nome do Pokémon | tamanho 1 em (10, 172). `C_LAV`; `C_ACC` se for selvagem. Usar `monName(m)`; selvagem: `asciiUpper(enc.sp)`. |
| Nível | `"LV " + lv`, **tamanho 2** em (10, 184), `C_W`. Selvagem: `enc.lv`. |
| Barra de XP | `bar(10, 204, 92, 3, xp/needXp(lv))`. Selvagem: no lugar da barra, texto `SELVAGEM!` tamanho 1 em (10, 204) `C_ACC`. |
| Pontinhos das páginas | 3 quadrados 4×4 em (10 + i×8, 228). Página atual `C_LAV`, outras `C_SEP`. |
| Aviso de encontro | com `enc.active`: `CAPTURE NO` em (10, 140) e `PAINEL` em (10, 150), tamanho 1, `C_ACC`. Ocupa o lugar da etiqueta da data (a etiqueta some enquanto houver encontro). |
| Toast (`uiToast`) | faixa cheia `C_ACC` em **(0, 222, 240, 18)**, texto `C_B` centralizado em y 227. Some após 4 s (redesenha os pontinhos). |

**Nada pode invadir a caixa do Pokémon** (x ≥ 108 com y ≥ 92). Coluna da esquerda abaixo de y 92: largura máxima 96 px (x 10..106) → 16 letras no tamanho 1, 8 no tamanho 2.

### 3.3 Página HORA
| Elemento | Posição |
|---|---|
| Hora `HH:MM` | **tamanho 6** em (10, 18), `C_W` (ocupa 180×48). Sem hora válida: `--:--`. |
| Dia da semana | `DOWL[wday]` tamanho 1 em (10, 78), `C_LAV`. |
| Data | `"DD "` tamanho 2 em (10, 92) `C_W` + mês (`MON[]`) tamanho 2 em (46, 92) `C_ACC`. |
| Ano | tamanho 1 em (10, 112), `C_GRY`. |
| Etiqueta do dia | em (10, 128), só se houver data especial e **não** houver encontro. Ver 3.6. |

### 3.4 Página CLIMA
| Elemento | Posição |
|---|---|
| Temperatura | número arredondado **tamanho 6** em (10, 18), `C_W`; logo depois, símbolo de grau = círculo raio 5 (desenhar 2 círculos, r5 e r4, para ficar com 2 px) com centro em (10 + n×36 + 6, 25); depois `C` tamanho 6 em (10 + n×36 + 14, 18). `n` = nº de caracteres do número (inclui o `-`). |
| Condição | `wxLabel(wx.code)` em (10, 78), `C_ACC`: **tamanho 2 se `len×12 ≤ 96`**, senão tamanho 1 (ex.: `TEMPESTADE`). |
| Mín/máx | `MIN 19 MAX 26` tamanho 1 em (10, 100), `C_LAV`. |
| Chuva hoje | `CHUVA HOJE 54%` em (10, 112), `C_W`. |
| Amanhã | `AMANHA 29°C` em (10, 124), `C_GRY` (usar o `txtDeg` que já existe: `` ` `` vira grau). |
| Sem clima | `--` tamanho 6 em (10, 18) e `SEM DADOS DO CLIMA` em (10, 78) `C_GRY`. |

### 3.5 Página TAREFAS
| Elemento | Posição |
|---|---|
| Contador | `TAREFA 3 DE 11` tamanho 1 em (10, 18), `C_LAV`. |
| Nome da tarefa | tamanho 2, quebrado em linhas de **até 18 letras** (usar `wrapLines`), **no máximo 3 linhas** em y = 32 + i×18 (última termina em y 84, acima do Pokémon). Se sobrar texto, terminar a 3ª linha com `..`. |
| Urgente | etiqueta **cheia** `URGENTE` em (10, 96) (mesmo desenho da 3.6). |
| Sem tarefas | `NENHUMA TAREFA` tamanho 2 em (10, 32) + `TUDO FEITO!` / `BUSCANDO TAREFAS` / `CONFIGURE O NOTION` tamanho 1 em (10, 54), `C_GRY`. |

A tarefa da vez continua mudando a cada 5 min (`taskIndexFor`), com a troca suave que já existe (`startSwap(P_TAREFAS)`).

### 3.6 Etiqueta (data especial e URGENTE)
- Texto quebrado em linhas de **até 15 letras** (quebra em espaço). Largura = `maiorLinha×6 + 8`, altura = `linhas×10 + 4`.
- Texto em (x+4, y+3 + i×10).
- **Feriado** (e URGENTE): retângulo cheio `C_ACC`, texto `C_B`.
- **Comemorativa**: só contorno `C_ACC` (`drawRect`), texto `C_ACC`.

### 3.7 Desenho e troca de páginas
- `clearContent()` passa a apagar **só a coluna/área de conteúdo**: `fillRect(0, 0, 240, 92)` (faixa de cima, inteira) e `fillRect(0, 92, 108, 128)` (coluna esquerda até y 219). **Não** apagar a caixa do Pokémon nem a faixa do toast enquanto ele estiver visível.
- O bloco de nível (3.2) deve ser redesenhado depois de `clearContent()` e em `uiRefreshData()`.
- Manter: revezamento 30/15/15 s (`PAGE_SECS`), troca suave por fade da luz de fundo (`startSwap`/`fadeStep`), opção `cfg.pageFixed` ("Fixa em Hora e data"), `uiBusy()` segurando as buscas durante o fade.
- Atualização por minuto na HORA: redesenhar só a hora (texto com fundo preto por cima, sem `fillRect` antes, para não piscar). Na virada do dia, redesenhar a página inteira (data e etiqueta mudam).

## 4. GIF em 2× (128×128)

Os GIFs continuam 64×64 no arquivo; o relógio desenha cada pixel como 2×2.

- Adicionar `static uint8_t gifScale = 1;` em `ui.cpp`. `openGifAt(sp, bx, by)` ganha um parâmetro `scale` (padrão 1). O home usa `openGifAt(sp, 108, 92, 2)`; batalha (8, 116) e `uiStarter` continuam com 1.
- `gifOpenAt`: apagar a caixa `64×scale`; centralizar com `gifX = bx + (64×scale − cw×scale)/2`, `gifY = by + (64×scale − ch×scale)`.
- `gDraw`: com `gifScale == 2`, cada linha de origem vira **duas linhas na tela** e cada pixel vira dois. Buffer de linha estático de **128** `uint16_t` (hoje é 64). Para os trechos não transparentes: preencher o buffer com cada cor duplicada e chamar `tft.pushImage(x, y, n×2, 1, line)` para `y` e `y+1`. Posição na tela: `gifX + (iX + start)×2`, `gifY + (iY + linha)×2`. O recorte de 64 px continua valendo nas coordenadas de origem.
- `homeKey`/`syncHomeGif` continuam iguais (comparam só a espécie). A chave `gifKey` já inclui a posição.
- O retry de 10 s do GIF (`retryGif` no `uiLoop`) deve reabrir com `(108, 92, 2)` no home.
- **Não** muda a memória do decodificador; só o buffer de linha cresce 128 bytes.

## 5. Datas especiais (novo `src/dates.cpp`)

API (declarar em `app.h`):

```cpp
// Data especial do dia (feriado ou comemorativa), ou nullptr. holiday = true se for feriado.
const char* specialDay(const struct tm& t, bool* holiday);
```

- Guardar o resultado do dia num cache (`static int cachedYday = -1; static char label[24]; static bool hol;`), recalculando só quando muda o dia.
- Tabela fixa em `PROGMEM`: `struct FixedDay { uint8_t d, m; uint8_t holiday; char label[24]; };` lida com `memcpy_P`.
- Páscoa pelo algoritmo anônimo gregoriano (Meeus/Jones/Butcher):

```cpp
static void easter(int y, int* mo, int* da) {
  int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
  int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
  int m = (a + 11 * h + 22 * l) / 451;
  *mo = (h + l - 7 * m + 114) / 31;
  *da = ((h + l - 7 * m + 114) % 31) + 1;
}
```
  Para comparar datas móveis, converter tudo para "dia do ano" (ou epoch com `mktime`) e somar/subtrair dias.
- **Prioridade** quando cair mais de uma no mesmo dia: feriado fixo → feriado móvel → comemorativa móvel/domingo → comemorativa fixa.
- Textos já em maiúsculas sem acento (a fonte não tem acentos).

### 5.1 Datas fixas
| Data | Tipo | Etiqueta |
|---|---|---|
| 01/01 | Feriado | `ANO NOVO` |
| 06/01 | Comemorativa | `DIA DE REIS` |
| 25/01 | Feriado (municipal SP) | `ANIVERSARIO DE SP` |
| 27/02 | Comemorativa | `DIA DO POKEMON` |
| 08/03 | Comemorativa | `DIA DA MULHER` |
| 15/03 | Comemorativa | `DIA DO CONSUMIDOR` |
| 20/03 | Comemorativa | `DIA DA FELICIDADE` |
| 22/03 | Comemorativa | `DIA DA AGUA` |
| 01/04 | Comemorativa | `DIA DA MENTIRA` |
| 07/04 | Comemorativa | `DIA DA SAUDE` |
| 19/04 | Comemorativa | `DIA DOS POVOS INDIGENAS` |
| 21/04 | Feriado | `TIRADENTES` |
| 22/04 | Comemorativa | `DIA DA TERRA` |
| 23/04 | Comemorativa | `DIA DO LIVRO` |
| 01/05 | Feriado | `DIA DO TRABALHO` |
| 05/06 | Comemorativa | `DIA DO MEIO AMBIENTE` |
| 12/06 | Comemorativa | `DIA DOS NAMORADOS` |
| 24/06 | Comemorativa | `SAO JOAO` |
| 09/07 | Feriado (estadual SP) | `REVOLUCAO DE 32` |
| 13/07 | Comemorativa | `DIA DO ROCK` |
| 20/07 | Comemorativa | `DIA DO AMIGO` |
| 26/07 | Comemorativa | `DIA DOS AVOS` |
| 11/08 | Comemorativa | `DIA DO ESTUDANTE` |
| 22/08 | Comemorativa | `DIA DO FOLCLORE` |
| 07/09 | Feriado | `INDEPENDENCIA` |
| 21/09 | Comemorativa | `DIA DA ARVORE` |
| 01/10 | Comemorativa | `DIA DO CAFE` |
| 12/10 | Feriado | `DIA DAS CRIANCAS` |
| 15/10 | Comemorativa | `DIA DO PROFESSOR` |
| 31/10 | Comemorativa | `HALLOWEEN` |
| 02/11 | Feriado | `FINADOS` |
| 15/11 | Feriado | `PROCLAMACAO REPUBLICA` |
| 20/11 | Feriado | `CONSCIENCIA NEGRA` |
| 24/12 | Comemorativa | `VESPERA DE NATAL` |
| 25/12 | Feriado | `NATAL` |
| 31/12 | Comemorativa | `REVEILLON` |

### 5.2 Datas móveis
| Regra | Tipo | Etiqueta |
|---|---|---|
| Páscoa − 48 e − 47 (segunda e terça) | Feriado | `CARNAVAL` |
| Páscoa − 46 | Comemorativa | `QUARTA DE CINZAS` |
| Páscoa − 2 | Feriado | `SEXTA-FEIRA SANTA` |
| Páscoa | Comemorativa | `PASCOA` |
| Páscoa + 60 | Feriado (SP capital) | `CORPUS CHRISTI` |
| 2º domingo de maio | Comemorativa | `DIA DAS MAES` |
| 2º domingo de agosto | Comemorativa | `DIA DOS PAIS` |

### 5.3 Valores para conferir
| Ano | Carnaval | Cinzas | Sexta Santa | Páscoa | Corpus Christi | Mães | Pais |
|---|---|---|---|---|---|---|---|
| 2026 | 16 e 17/02 | 18/02 | 03/04 | 05/04 | 04/06 | 10/05 | 09/08 |
| 2027 | 08 e 09/02 | 10/02 | 26/03 | 28/03 | 27/05 | 09/05 | 08/08 |

Sugestão de verificação: um teste rápido no `setup()` atrás de `#ifdef DATES_SELFTEST` que imprime no serial o resultado de `specialDay` para essas datas; ou um script Python em `tools/` que replique as regras e compare. Não deixe o teste ligado no firmware final.

## 6. Prévia e documentação

- Atualizar `tools/build_design_preview.py` só se o layout mudar em relação à prévia (não é esperado).
- `LEIAME.md`, seção Regras: trocar a linha "Telas: ..." pela descrição nova (hora grande, Pokémon 2×, nível sempre visível, etiqueta de feriado/data comemorativa calculada no relógio, sem internet).
- `FW_VERSION` → `"1.7.0"` em `src/app.h`.

## 7. Como testar e entregar

1. `python tools/build_assets.py` (regera o painel compactado) e `python -m platformio run`. Sem erros e **sem warnings novos em `src/`**. RAM ≤ 40.000 bytes.
2. Conferir que `.bin.gz` cabe: `gzip -9` do `firmware.bin` (hoje ~430 KB; o limite do programa é ~1 MB).
3. Revisar coordenadas: nada desenhado em x ≥ 108 com y ≥ 92 além do GIF; coluna esquerda com no máximo 16 letras (tamanho 1) ou 8 (tamanho 2) abaixo de y 92.
4. Gerar `firmware/relogio-pokemon-v1.7.0.bin` e `firmware/relogio-pokemon-v1.7.0-atualizacao-wifi.bin.gz` (a pasta `firmware/*.bin*` é ignorada pelo git) e copiar o `.bin.gz` para `C:\Users\henri\Documents\dev\trainer-clock-firmware\firmware\` (pasta principal), apagando o `v1.6.3` de lá.
5. **Não gravar no relógio:** o painel tem senha e quem grava é o usuário, pela seção "Atualizar firmware" do painel (usuário `admin`).
6. Commit na branch `claude/esp-firmware-pokemon-review-26d07e`, `git push`, e acrescentar uma seção "v1.7.0" na descrição do PR #1 (`gh pr view 1 --json body`, editar, `gh pr edit 1 --body-file`). Mensagem de commit e PR em português.

## 8. Pegadinhas já encontradas neste projeto

- Heredoc no Bash do Windows já transformou `\n` em quebra de linha real dentro de `PSTR("...")`. Prefira escrever scripts de edição em arquivo (ou usar a ferramenta de edição) a colar código com `\n` em heredoc.
- O ESP8266 guarda literais de texto na RAM: use `F()`/`PSTR()`.
- `analogWrite` da luz de fundo é invertido (`cfg.blInvert`); use `setBacklightLevel()` que já trata isso.
- O GIF é desenhado linha a linha por `gDraw`; com 2× o custo de SPI sobe ~4×, ainda dentro do intervalo entre quadros (≥ 20 ms), mas confira que a hora/fade não ficam travados.
