# Relógio Pokémon

Firmware para o Smart Weather Clock PRO (ESP-12F / ESP8266 com tela de 240×240).
Mostra a hora, o clima, as tarefas do Notion e um time de até 6 Pokémon em GIF que ganham XP.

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
esptool --port COM7 --before no-reset --baud 115200 write-flash 0x0 relogio-pokemon-v1.2.0.bin 0x200000 relogio-pokemon-v1.2.0-dados.bin
```

Na primeira vez, o relógio cria a rede **Relogio-Pokemon**. Conecte nela, abra `192.168.4.1` e configure o Wi-Fi (2,4 GHz) e o token do Notion.

## Atualizar depois (Wi-Fi)

No painel do relógio, em "Atualizar firmware", envie o arquivo `.bin.gz` (compactado). Ele cabe no espaço livre; o `.bin` comum não cabe.

## Regras

- Tarefas: todas as tarefas não finalizadas da base do Notion. Uma por vez, trocando a cada 5 minutos. Urgentes primeiro.
- Pokémon: um por hora, na ordem do time. Novos GIFs e o time são trocados pelo painel web do relógio.
- XP: tarefa concluída dá +10 XP para todo o time. Clima do tipo dá +5 XP para quem estava na tela naquela hora.
- Nível: precisa de 20 × nível atual de XP.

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
pio run                         # compila o programa
pio run -t buildfs              # gera a imagem da memória de arquivos
gzip -9 -k .pio/build/relogio/firmware.bin   # arquivo para atualizar pelo Wi-Fi
```

O token do Notion não fica no código: é configurado pelo painel do relógio.
Os GIFs de Pokémon são de terceiros e estão aqui só para uso pessoal.
