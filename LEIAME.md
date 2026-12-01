# Relógio Pokémon

Firmware para o Smart Weather Clock PRO (ESP-12F / ESP8266 com tela de 240×240).
Mostra a hora, o clima, as tarefas do Notion e um time de até 6 Pokémon em GIF que ganham XP. Tem modo foco em forma de batalha, Pokémon selvagens para capturar e 8 ginásios com insígnias.

## Instalar pela primeira vez (adaptador USB-serial)

O USB-C do relógio só dá energia. A gravação é feita com um adaptador USB-serial em 3,3V (FTDI, CH340 ou CP2102) e o [esptool](https://github.com/espressif/esptool).

**Não instale pela página de atualização do firmware original.** Ela não tem espaço para este firmware e grava o arquivo cortado, deixando a tela preta.

Ligação, com a antena do módulo para cima (fileira do lado do USB-C, de cima para baixo):

| Contato | Sinal | Adaptador |
|---|---|---|
| 1 | TX | RX |
| 2 | RX | TX |
| 5 | GPIO0 | ponte para o GND ao ligar (modo de gravação) |
| 8 | GND | GND (ou ligue o USB-C do relógio no mesmo computador) |

Passo a passo completo em [`firmware/COMANDOS.txt`](firmware/COMANDOS.txt). O comando principal:

```bash
esptool --port COM7 --before no-reset --baud 115200 write-flash 0x0 relogio-pokemon-v1.7.0.bin 0x200000 relogio-pokemon-v1.7.0-dados.bin
```

Na primeira vez, o relógio cria a rede **Relogio-Pokemon**. Conecte nela, abra `192.168.4.1` e configure o Wi-Fi (2,4 GHz), o token do Notion e a **senha do painel**.

## Atualizar depois (Wi-Fi)

No painel do relógio, na seção "Atualizar firmware", envie o arquivo `.bin.gz` (compactado). Ele cabe no espaço livre; o `.bin` comum não cabe.

## Segurança

- **Senha do painel** (usuário `admin`, 8 caracteres ou mais). Enquanto não existir, o painel fica aberto e mostra um aviso. Com ela definida, a rede Relogio-Pokemon (quando o relógio fica sem Wi-Fi) também passa a pedir essa senha. Esquecer a senha exige regravar pelo cabo.
- O painel só responde pelo IP do relógio (ou pelo nome `relogio-pokemon`) e as ações exigem um cabeçalho que outros sites não conseguem enviar.
- Mais de 10 senhas erradas em 1 minuto bloqueiam o painel até o minuto acabar.
- A conexão com o Notion é criptografada, mas **não confere o certificado do servidor**: a validação precisa de ~5 KB a mais de RAM e não cabe no ESP8266 junto com o GIF (a v1.5.0 entrou em loop de reinício por isso). O código continua pronto (`-DNOTION_VERIFY_CERT=1`, raízes em `src/certs.h`) para quando sobrar memória.
- Antes de cada conexão com o Notion, o relógio confere se há memória suficiente. Se não houver, pula aquela busca e mostra "Pouca memória" no painel, em vez de reiniciar.

## Regras

- Tarefas: todas as tarefas não finalizadas da base do Notion. Uma por vez, trocando a cada 5 minutos. Urgentes primeiro. Busca a cada 5 minutos; enquanto a primeira não der certo, a cada 1 minuto.
- Clima: Open-Meteo a cada 15 minutos. Se ele falhar, usa o wttr.in como reserva. Sem clima, tenta de novo a cada 1 minuto.
- Recomeçar jornada: botão no painel. Apaga PC, time, Pokébolas, insígnias e Pokédex e sorteia um inicial novo; mantém Wi-Fi, Notion e os GIFs.
- Pokémon: um por hora, na ordem do time (até 6).
- PC: todos os seus Pokémon (até 30, em 2 caixas de 15). Cada um guarda nível, XP, XP total, data de captura e apelido, dentro ou fora do time. Soltar apaga só aquele Pokémon.
- Espécies: os GIFs guardados no relógio (até 30), cada um com um tipo. Enviar um GIF novo pelo painel cria a espécie e coloca um Pokémon dela no PC. Ao atualizar da v1.3, os dados antigos são convertidos sozinhos.
- Tarefa concluída: +10 XP para todo o time. Conta quando a tarefa é marcada como Finalizado e estava aberta na busca anterior. Tarefa apagada, movida ou de outra base não conta, e a mesma tarefa não conta duas vezes. Trocar a base no painel recomeça a contagem do zero.
- Clima do tipo: +5 XP para o Pokémon na tela quando o clima combina com o tipo dele por 30 minutos dentro da mesma hora. Vale uma vez por hora; se o Pokémon da tela mudar, a contagem recomeça para o novo. Clima sem atualizar há mais de 45 minutos não conta.
- Nível: precisa de 20 × nível atual de XP. Não há nível máximo.
- Pokémon inicial: numa instalação nova, o relógio sorteia uma das espécies que já tem e começa só com ela. Pelo botão Recomeçar jornada, o painel sorteia 6 entre todos os 1025 Pokémon (só primeiras formas, nunca uma evolução) e você escolhe 1; o GIF animado e o tipo vêm da PokeAPI. Sortear não apaga nada: só confirmar a escolha (cada recomeço guarda mais uma espécie; o limite é 30, e dá para apagar GIFs sem uso na seção Espécies).
- Telas: três páginas se revezam (Hora e data 30 s, Clima 15 s, Tarefas 15 s), sem cabeçalho nem rodapé. A hora aparece bem grande; o Pokémon aparece em 2× (128×128) no canto de baixo à direita, no mesmo lugar em todas as páginas, com o nome, o nível e a barra de XP dele sempre visíveis ao lado. Na página Hora, uma etiqueta mostra o feriado (cheia) ou a data comemorativa do dia (só contorno), como Natal ou Dia da Felicidade: são 43 datas calculadas no próprio relógio, sem internet (lista em `src/dates.cpp`; `python tools/check_dates.py` confere as regras). A troca de página é suave (a luz apaga e acende devagar), e nas Configurações do painel dá para deixar a tela fixa em Hora e data. Com um Pokémon selvagem por perto, ele aparece no lugar do seu, com o aviso "CAPTURE NO PAINEL".
- Foco: começa pelo painel ou pelo Modo Foco do iPhone (veja `ATALHOS-IPHONE.md`), de 5 a 120 minutos. O Pokémon na tela entra em batalha; a vida do adversário cai conforme o tempo passa. Terminar dá 1 XP por minuto + 10, uma Pokébola e um dia na sequência, e o adversário fica 60 minutos esperando captura. Desistir faz o Pokémon desmaiar: sem XP, e a sequência volta a zero.
- Pokémon selvagens: aparecem ao vencer um foco, ao concluir tarefas (30% por tarefa) e de surpresa na virada da hora, das 8h às 21h (15%). Ficam 30 minutos. Espécies que combinam com o clima aparecem mais. Captura pelo painel, gastando uma Pokébola: a chance sobe com o nível do seu time e é maior para quem foi vencido no foco. Se escapar, metade das vezes ele foge.
- Pokébolas: começa com 5. +1 por tarefa concluída, +1 por foco vencido, +3 por ginásio.
- Ginásios: 8, em ordem (Normal, Planta, Água, Fogo, Elétrico, Psíquico, Gelo, Fantasma). O ginásio N pede um Pokémon de nível 5 + 3×(N−1) no time, 2×N focos concluídos e a insígnia anterior. A batalha é um foco de 50 minutos contra um líder do tipo do ginásio; terminar vale a insígnia, 30 XP de bônus e 3 Pokébolas.
- Cartão de treinador: aparece na tela por 15 segundos no minuto 30 de cada hora, com insígnias, Pokédex, Pokébolas, focos e sequência.

| Tipo | Ganha XP quando |
|---|---|
| Fogo | 28 °C ou mais |
| Elétrico | tempestade com raios |
| Fantasma | noite (18h às 6h) |
| Psíquico | céu limpo |
| Normal | céu nublado |
| Água | chuva |
| Planta | chuva ou sol de dia |
| Gelo | 15 °C ou menos |

## Desenvolver

```bash
python3 tools/build_assets.py   # gera src/panel_gz.h e a pasta data/ (GIFs)
python3 tools/build_certs.py    # gera src/certs.h (raízes para validar o Notion); só quando mudar a lista
pio run                         # compila o programa
pio run -t buildfs              # gera a imagem da memória de arquivos
gzip -9 -k .pio/build/relogio/firmware.bin   # arquivo para atualizar pelo Wi-Fi
```

O token do Notion não fica no código: é configurado pelo painel do relógio.
Os GIFs de Pokémon são de terceiros e estão aqui só para uso pessoal.
