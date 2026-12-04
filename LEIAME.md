# Relógio Pokémon

Firmware para o Smart Weather Clock PRO (ESP-12F / ESP8266 com tela de 240×240).
Mostra a hora, o clima, as tarefas do Notion e um time de até 6 Pokémon em GIF que ganham XP. Tem modo foco em forma de batalha, Pokémon selvagens para capturar e 8 ginásios com insígnias.

> **Vai mexer no código?** Leia antes o [`AVISO.md`](AVISO.md): as regras que impedem o relógio de travar ou de deixar de aceitar atualização pelo Wi-Fi.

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
esptool --port COM7 --before no-reset --baud 115200 write-flash 0x0 relogio-pokemon-v1.8.0.bin 0x200000 relogio-pokemon-v1.8.0-dados.bin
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
- Com pouca memória livre, o relógio também recusa pedidos do painel (resposta 503 "Relógio ocupado") em vez de aceitar mais uma conexão, que no ESP8266 reiniciaria o aparelho. O painel tenta de novo sozinho.
- Os GIFs ficam no cache do navegador por 7 dias e o painel só os baixa de novo quando o firmware muda ou quando você envia um GIF novo daquela espécie. O painel só se atualiza sozinho (a cada minuto) enquanto a aba está visível.

## Diagnóstico de reinícios

No painel, a seção **Diagnóstico** (fechada por padrão) mostra a memória, o estado do GIF e os últimos 8 reinícios: o motivo (exceção, watchdog, queda de energia...), o que o relógio estava fazendo (buscando tarefas, servindo um GIF, abrindo o GIF...) e a menor memória livre até ali. O mesmo dado está em `/api/diag`. Útil para saber **por que** o relógio reiniciou.

**GIF sumiu da tela:** o relógio tenta reabrir o GIF a cada 10 segundos e, se os quadros começarem a dar erro, fecha e reabre na hora. Quando o GIF fica 1 minuto fora, o painel mostra o aviso "O POKEMON SUMIU DA TELA", com o motivo e os botões **Recarregar GIF** e **Reiniciar relógio**. Se ficar 5 minutos sem GIF por falta de memória contínua (e o relógio estiver ligado há pelo menos 15 minutos), ele reinicia sozinho: time, foco, encontro e passos ficam salvos. Se dois reinícios seguidos não resolverem, ele para de tentar, e o Diagnóstico mostra "reinício para recuperar o GIF".

## Regras

- Tarefas: as tarefas não finalizadas da base do Notion (até 24 na tela). Uma por vez, trocando a cada 5 minutos. Urgentes primeiro. Busca a cada 5 minutos; enquanto a primeira não der certo, a cada 1 minuto. Tarefas, atividades e clima vão numa rodada de rede só, com o GIF fechado do começo ao fim.
- Clima: Open-Meteo a cada 15 minutos. Se ele falhar, usa o wttr.in como reserva. Sem clima, tenta de novo a cada 1 minuto.
- Recomeçar jornada: botão no painel. Apaga PC, time, Pokébolas, insígnias e Pokédex e sorteia um inicial novo; mantém Wi-Fi, Notion e os GIFs.
- Pokémon: um por hora, na ordem do time (até 6).
- PC: todos os seus Pokémon (até 30, em 2 caixas de 15). Cada um guarda nível, XP, XP total, data de captura e apelido, dentro ou fora do time. Soltar apaga só aquele Pokémon.
- Espécies: os GIFs guardados no relógio (até 30), cada um com um tipo. Enviar um GIF novo pelo painel cria a espécie e coloca um Pokémon dela no PC. Ao atualizar da v1.3, os dados antigos são convertidos sozinhos.
- Tarefa concluída: +10 XP para todo o time (e +1 Pokébola). Conta quando a tarefa está **Finalizado** e **XP dado** desmarcado (coluna da base Tarefas, caixa de seleção). O relógio marca "XP dado" no Notion e só dá o XP se o Notion confirmou, então a mesma tarefa nunca conta duas vezes, mesmo desmarcando e marcando de novo. Tarefa criada e finalizada entre duas buscas, ou com o relógio desligado, também conta. Só valem tarefas editadas depois de uma data de corte (guardada no relógio) para não premiar as antigas; trocar a base no painel move o corte para agora. A base de tarefas precisa da coluna **XP dado**.
- Passos do Apple Watch: o Atalho 5 (`ATALHOS-IPHONE.md`) registra o total de passos do dia na base Atividades (Tipo = Passos, coluna Passos). 500 passos = +1 XP para o time todo, até 20.000 passos por dia. Ao chegar em 10.000: +1 Pokébola, +1 Ultra Ball, +10 XP para Planta e Fantasma e um encontro garantido, que fica até você capturar ou deixar ir (se já houver outro encontro ou um foco, ele espera a vez). Também conta como dia de exercício. O relógio paga só a diferença desde a última vez; rodar o atalho várias vezes não dá XP em dobro. A base Atividades precisa da coluna **Passos** (número) e da opção **Passos** em Tipo.
- Clima do tipo: +5 XP para o Pokémon na tela quando o clima combina com o tipo dele por 30 minutos dentro da mesma hora. Vale uma vez por hora; se o Pokémon da tela mudar, a contagem recomeça para o novo. Clima sem atualizar há mais de 45 minutos não conta.
- Nível: precisa de 20 × nível atual de XP. Não há nível máximo.
- Pokémon inicial: numa instalação nova, o relógio sorteia uma das espécies que já tem e começa só com ela. Pelo botão Recomeçar jornada, o painel sorteia 6 entre todos os 1025 Pokémon (só primeiras formas, nunca uma evolução) e você escolhe 1; o GIF animado e o tipo vêm da PokeAPI. Sortear não apaga nada: só confirmar a escolha (cada recomeço guarda mais uma espécie; o limite é 30, e dá para apagar GIFs sem uso na seção Espécies).
- Telas: três páginas se revezam (Hora e data 30 s, Clima 15 s, Tarefas 15 s), sem cabeçalho nem rodapé. A hora aparece bem grande; o Pokémon aparece em 2× (128×128) no canto de baixo à direita, no mesmo lugar em todas as páginas, com o nome, o nível e a barra de XP dele sempre visíveis ao lado. Na página Hora, uma etiqueta mostra o feriado (cheia) ou a data comemorativa do dia (só contorno), como Natal ou Dia da Felicidade: são 43 datas calculadas no próprio relógio, sem internet (lista em `src/dates.cpp`; `python tools/check_dates.py` confere as regras). A troca de página é suave (a luz apaga e acende devagar), e nas Configurações do painel dá para deixar a tela fixa em Hora e data. Com um Pokémon selvagem por perto, ele aparece no lugar do seu, com o aviso "CAPTURE NO PAINEL".
- Foco: começa pelo painel ou pelo Modo Foco do iPhone (veja `ATALHOS-IPHONE.md`), de 5 a 120 minutos. O Pokémon na tela entra em batalha; a vida do adversário cai conforme o tempo passa. Terminar dá 1 XP por minuto + 10, uma Pokébola (foco de 25+ min: mais uma Great Ball; 50+ min: mais uma Ultra Ball) e um dia na sequência, e o adversário fica 60 minutos esperando captura. Desistir faz o Pokémon desmaiar: sem XP e sem Pokébola, mas a sequência de dias continua (ela só zera se passar um dia sem foco vencido).
- Pokémon selvagens: aparecem ao vencer um foco, ao concluir tarefas (30% por tarefa), na meta de 10.000 passos (garantido) e de surpresa na virada da hora, das 8h às 21h (15%). Ficam 30 minutos (o da meta de passos fica até você decidir). O relógio sorteia a raridade e o brilho e anota o clima; ao abrir o painel, ele sorteia a espécie entre todos os 1025 da PokeAPI e manda o GIF ao relógio (até lá a tela mostra "???" e "VEJA QUEM E NO PAINEL"). Raridade: lendário/mítico 1% (+2% com tempestade, +1% das 20h às 5h, o dobro na meta de passos), evoluído 20%, primeira forma o resto. Shiny (✨, \* na tela): 1 em 100, 1 em 50 na meta de passos. Em 60% das vezes o tipo combina com o clima e a hora do encontro (chuva traz Água e Planta, noite traz Fantasma e Sombrio...). Lendários são 10 níveis acima e mais difíceis de capturar (chance −30%). O adversário do foco também vem da PokeAPI, com as mesmas chances: ao começar o foco pelo painel, ele aparece na hora; pelo Modo Foco do iPhone, fica "???" até você abrir o painel (se vencer antes disso, o encontro guarda o mesmo sorteio). No ginásio, o líder usa um Pokémon evoluído do tipo do ginásio, também da PokeAPI. Captura pelo painel, escolhendo a bola: a chance sobe com o nível do seu time e é maior para quem foi vencido no foco. Se escapar, metade das vezes ele foge. Capturar uma espécie nova usa uma das 30 vagas de espécie; se não capturar, o GIF dele é apagado.
- Pokébolas: começa com 5. Quatro tipos: Pokébola (chance normal), Great Ball (+15%), Ultra Ball (+30%) e Master Ball (sempre captura, e é rara). As outras ficam em no máximo 95%.
  - A cada 3 horas: +1 Pokébola (1 em 5 vem Great Ball). Conta pelo horário, então vale também com o relógio desligado (até 8 de uma vez).
  - Tarefa concluída: +1 Pokébola.
  - Foco vencido: +1 Pokébola; 25+ min soma uma Great Ball, 50+ min uma Ultra Ball.
  - Meta de 10.000 passos: +1 Pokébola e +1 Ultra Ball.
  - Ginásio: +3 Pokébolas e uma Ultra Ball.
  - Cada 7 dias seguidos de foco (7, 14, 21...): uma Ultra Ball.
  - Sequência de exercício: um dia conta quando você registra uma atividade (Academia, Corrida, Esporte, Natação, Caminhada ou Exercício do dia; "Outro" não conta) ou bate a meta de 10.000 passos. Uma por dia; pular um dia zera a sequência. No 7º dia seguido (e no 21º, 35º...): uma Ultra Ball. No 14º (e no 28º, 42º...): uma **Master Ball**, a única forma de ganhar uma.
- Ginásios: 8, em ordem (Normal, Planta, Água, Fogo, Elétrico, Psíquico, Gelo, Fantasma). O ginásio N pede um Pokémon de nível 5 + 3×(N−1) no time, 2×N focos concluídos e a insígnia anterior. A batalha é um foco de 50 minutos contra um líder do tipo do ginásio; terminar vale a insígnia, 30 XP de bônus, 3 Pokébolas e uma Ultra Ball.
- Cartão de treinador: aparece na tela por 15 segundos no minuto 30 de cada hora, com insígnias, Pokédex, Pokébolas, focos, sequência de foco e sequência de exercício.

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
