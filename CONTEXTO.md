# Relógio Pokémon: contexto para continuar no meu PC

Cole isto numa conversa nova do Claude Code rodando no meu computador (Windows), na pasta onde descompactei `relogio-pokemon-projeto.zip`.

## Objetivo imediato

**Voltar o relógio para o firmware original**, gravando pelo adaptador USB-serial com o esptool. Não tenho ferro de solda: vou segurar os fios na placa com a mão ou com fita enquanto você roda os comandos.

Depois disso, com o relógio funcionando, retomamos o firmware próprio (veja "Projeto" abaixo).

## O aparelho

- Smart Weather Clock PRO, versão coreana. Firmware do fabricante: github.com/JUZIPi-tech/SD_PRO.
- Placa com módulo **ESP-12F (ESP8266MOD)**, flash de 4 MB em modo DIO, tela de 240×240 num conector flat.
- O **USB-C da placa só dá energia**: não existe chip USB-serial na placa (o Windows não mostra nada quando ele é ligado).
- O firmware original pode pedir licença ligada ao MAC (o fabricante envia por e-mail: ychj90@gmail.com).

## O que aconteceu

1. O firmware v1.0.0 (696 KB) foi enviado pelo OTA do original. Não cabia no espaço livre (cerca de 540 KB) e foi gravado cortado. O carregador mostrou `~ld` e `e:3` (falha ao ler o programa) e travou.
2. O relógio foi recuperado gravando o original pelo adaptador FTDI. A ligação que funciona: RX do adaptador no contato 1 (TX do ESP), TX do adaptador no contato 2, USB-C do relógio no mesmo PC (GND em comum), ponte do contato 5 (GPIO0) ao GND na hora de ligar, comandos com `--before no-reset`, porta COM7.
3. Nova versão v1.1.0: GIFs e painel foram para a memória de arquivos. Programa com 532 KB, gravado pelo USB. A atualização pelo Wi-Fi depois usa o `.bin.gz` (387 KB, cabe nos 504 KB livres).
4. Os pinos da tela ainda não foram testados, porque o firmware nunca rodou. Ver `firmware/COMANDOS.txt`.

## Material

- Adaptador **FTDI FT232RL** (vermelho, mini-USB), jumper em **3,3V**. Fileira de 6 pinos: DTR, RX, TX, VCC, CTS, GND. Aparece no Windows como "USB Serial Port", VID:PID 0403:6001.
- esptool v5.7.0 instalado (`esptool` e `python -m serial.tools...` funcionam no prompt).
- As portas COM3 a COM6 do meu PC são Bluetooth, não são o relógio.
- Arquivos (na pasta `firmware/` do zip):
  - `SDP_V1.1.8_20260611_174037.bin`: firmware original do fabricante (489 KB).
  - `relogio-pokemon-v1.0.1-diagnostico.bin`: firmware próprio com logs na serial (115200).

## Ligação (sem solda)

Energia: pelo **USB-C do próprio relógio**. Não ligar VCC nem 3,3V do adaptador.

Pinos do ESP-12F: com a **antena (zigue-zague dourado) para cima**, a fileira do **lado do USB-C fica à direita**. Contando de cima para baixo nessa fileira:

| Contato | Sinal | Liga em |
|---|---|---|
| 1º (perto da antena) | TX | RX do adaptador |
| 2º | RX | TX do adaptador |
| 5º | GPIO0 | fio solto: encostar no GND ao ligar para entrar em modo de gravação |
| 8º (o último) | GND | GND do adaptador |

Confirmar o GND antes de ligar (continuidade com a carcaça do USB-C, se houver multímetro).

## Plano

1. Achar a COM do adaptador: `python -m serial.tools.list_ports -v`.
2. Opcional: ler a saída serial do firmware atual com o GPIO0 solto (`python -m serial.tools.miniterm COMx 115200`, depois ligar o USB-C do relógio). Isso mostra onde o firmware próprio trava.
3. Modo de gravação: USB-C desligado, GPIO0 encostado no GND, ligar o USB-C, soltar o GPIO0 depois de 2 segundos.
4. Testar: `esptool --port COMx chip-id`.
5. Gravar só a área do programa, sem apagar o sistema de arquivos (onde devem estar as configurações e a licença do original):
   `esptool --port COMx --baud 460800 write-flash 0x0 SDP_V1.1.8_20260611_174037.bin`
   Se falhar no meio, repetir, ou usar `--baud 115200`.
6. Desligar e ligar o USB-C com o GPIO0 solto. Conferir se o relógio volta.

Como estou segurando os fios, prepare cada comando e me diga exatamente quando apertar Enter.

## Projeto (para depois)

Firmware próprio: PlatformIO + ESP8266, TFT_eSPI, AnimatedGIF, ArduinoJson. Mostra hora, clima (Open-Meteo, São Paulo), tarefas não finalizadas do Notion (base "Tarefas", data source `06036fbb-62c6-463b-8692-7fc7ed2b527c`, colunas Nome, Etapa, Finalizado), um time de até 6 Pokémon em GIF 64×64 que troca a cada hora e ganha XP (tarefa concluída: +10 para o time; clima do tipo: +5), e um painel web para adicionar GIFs e trocar o time.

- Código em `src/`. Painel em `src/panel.html`. `python tools/build_assets.py` gera `src/panel.h` e `src/default_mons.h`. Depois `pio run`.
- Pinos da tela que usei (palpite, não confirmados): MOSI 13, SCLK 14, sem CS, DC 0, RST 2, luz de fundo 5 (PWM, invertida), SPI modo 3, driver ST7789. **A causa provável da falha está aqui ou na inicialização.** A saída serial do firmware de diagnóstico vai confirmar.
- O token do Notion é configurado pelo painel, não está no código. O token que apareceu na conversa anterior deve ser renovado.
