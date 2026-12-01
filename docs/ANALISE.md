# 🚂 Comboio de Natal — Leitor MP3 ESP32-S3 com controlo BLE e LEDs
(Fetched from Notion, last edited 2026-11-30T22:17Z)

## Objetivo

Leitor de músicas de Natal escondido numa carruagem do comboio. O ESP32-S3 lê MP3 de um cartão microSD, toca numa coluna pequena através de um amplificador I2S e acende LEDs ao ritmo da música (graves, médios e agudos). O controlo é feito no Pixel por uma página web com Web Bluetooth (BLE) no Chrome: play/pause, seguinte/anterior, volume e lista de músicas.

Requisitos: alimentação independente do comboio (o motor mete ruído e gasta a bateria), Wi-Fi desligado por defeito para poupar energia, e montagem compacta.

## Lista de material

| Item | Qtd | Onde | Notas |
| --- | --- | --- | --- |
| ESP32-S3 DevKit | 1 | já tens | Confirmar se tem PSRAM (ex.: N8R2, N16R8). A biblioteca de áudio precisa de PSRAM para MP3 |
| Módulo MAX98357A (I2S, classe D, 3 W) | 1 | Mauser (pesquisar "MAX98357"), PTRobotics, Botnroll | Máximo 5,5 V |
| Altifalante 8 Ω | 1 | Mauser: Loudity LD-SP-U15.5/8A (1 W, Ø16 mm) ou Fonestar FE-385M (0,5 W, Ø76 mm, melhor som se couber) |  |
| Módulo leitor microSD (SPI, 3,3 V) | 1 | Mauser / PTRobotics | Usar um que funcione a 3,3 V |
| Cartão microSD ≤32 GB, FAT32 | 1 | qualquer loja |  |
| Pilhas AA NiMH recarregáveis | 4 | Worten, Leroy Merlin, IKEA (Ladda), Mauser (Eneloop) | 4 × 1,2 V = 4,8 V. NÃO usar alcalinas (6,4 V queima o MAX98357A) |
| Suporte 4×AA com fios | 1 | Mauser | Ligação em série |
| Interruptor deslizante pequeno | 1 | Mauser | No positivo das pilhas |
| Condensador eletrolítico 470–1000 µF / 10 V | 1 | Mauser | Junto ao VIN do amplificador, estabiliza picos |
| Resistências 220–330 Ω | 1 por cor de LED | Mauser |  |
| LEDs (tens) | — | — | Tricolores: confirmar se são de cátodo ou ânodo comum |
| Fios dupont / placa perfurada | — | Mauser |  |

Loja Mauser em Leiria: Rua Nossa Sra. das Dores 17A, Boa Vista. Fecha aos domingos e feriados. Levantamento gratuito de encomendas online.
(NOTE: "Mauser" here is a Portuguese electronics shop with a store in Leiria — NOT Mouser Electronics.)

## Alimentação

- Pilhas (+) → interruptor → pino 5V do DevKit S3 e VIN do MAX98357A.
- Pilhas (−) → GND comum (DevKit, MAX98357A, SD e LEDs).
- O regulador do DevKit gera os 3,3 V para o ESP32 e o módulo SD (alimentar o SD pelo pino 3V3).
- Condensador grande entre VIN e GND do MAX98357A.
- Não ligar o USB e as pilhas ao mesmo tempo sem confirmar o esquema do DevKit (díodo de proteção).
- Consumo estimado com volume moderado: 150–250 mA. Com NiMH de 2000 mAh dá umas 8 a 10 horas. Com o Wi-Fi ligado, o consumo sobe bastante.

## Ligações (pinos sugeridos, evitar pinos de strapping)

| Sinal | ESP32-S3 GPIO | Ligação |
| --- | --- | --- |
| I2S BCLK | 5 | MAX98357A BCLK |
| I2S LRC/WS | 6 | MAX98357A LRC |
| I2S DOUT | 7 | MAX98357A DIN |
| SD CS | 10 | SD CS |
| SD MOSI | 11 | SD MOSI |
| SD SCK | 12 | SD SCK |
| SD MISO | 13 | SD MISO |
| LED graves (vermelho) | 15 | via resistência |
| LED médios (verde) | 16 | via resistência |
| LED agudos (azul) | 17 | via resistência |
| LED extra / pico | 18 | opcional |

MAX98357A: GAIN desligado = 9 dB (ligar a GND = 12 dB se precisar de mais volume). SD_MODE desligado = mistura L+R. Saída OUT+/OUT− diretamente ao altifalante, sem ligar nenhum ao GND.

LEDs tricolores de cátodo comum: cátodo ao GND e cada cor ao GPIO através da resistência. Se forem de ânodo comum: ânodo aos 3,3 V e lógica PWM invertida. Corrente máxima por GPIO: manter abaixo de 10–15 mA. Para muitos LEDs, usar transístores ou um driver.

## Software

- Arduino IDE / PlatformIO com o core ESP32 da Espressif (v3.x).
- ESP32-audioI2S (schreibfaz): descodificação de MP3 a partir do SD e saída I2S. Ativar PSRAM nas definições da placa.
- NimBLE-Arduino: servidor BLE leve, com emparelhamento seguro.
- arduinoFFT, ou filtros simples/Goertzel, para dividir o áudio em bandas.
- Preferences (NVS): guardar as credenciais Wi-Fi.
- WebServer / ESPAsyncWebServer: endpoint de upload (só ativo com o Wi-Fi ligado).
- LEDs com `ledcAttach`/`ledcWrite` (PWM) para brilho proporcional.

### Arquitetura do firmware

- `setup()`: inicializa o SD (SPI), o I2S (`audio.setPinout(5,6,7)`) e o BLE, carrega a lista de .mp3 da pasta `/natal` e toca a primeira. O Wi-Fi fica desligado.
- `loop()`: `audio.loop()` sempre a correr e sem `delay()`.
- Análise de áudio: usar o hook de processamento de amostras da biblioteca (`audio_process_i2s` ou equivalente; confirmar a assinatura na versão instalada). Copiar blocos de 256–512 amostras para um buffer, correr a FFT numa tarefa FreeRTOS no core 0 (o áudio fica no core 1), somar a energia por banda (graves 20–250 Hz, médios 250–2000 Hz, agudos 2–8 kHz), normalizar com média móvel e decaimento, e mapear para PWM.
- Fim de faixa (`audio_eof_mp3`) → passa à seguinte.

### Protocolo BLE

Serviço personalizado (UUIDs próprios, gerados uma vez). Emparelhamento com bonding e PIN (NimBLE security), e características sensíveis só acessíveis com ligação encriptada.

- Característica CMD (write): texto ASCII.
  - `PLAY`, `PAUSE`, `NEXT`, `PREV`
  - `VOL:n` (0–21)
  - `PLAYIDX:n`
  - `LIST`
  - `LEDS:ON`/`LEDS:OFF`
  - `SHUFFLE:ON`/`SHUFFLE:OFF`
  - `WIFI:ON`/`WIFI:OFF`
  - `SPACE`: pede o espaço livre no cartão
- Característica WIFICFG (write, encriptada): `SSID\nPASSWORD`, guardado em NVS. Nunca é devolvido por leitura.
- Característica STATUS (notify): JSON curto, ex.: `{"i":3,"t":"Jingle Bells.mp3","p":1,"v":12,"wifi":0,"free":1234567890}`. Quando o Wi-Fi liga, inclui `"ip":"192.168.x.x"`.
- Característica LIST (notify): envia os nomes um a um (`idx|nome`) e termina com `END`, por causa do limite de MTU.
- Anunciar com o nome `Comboio-Natal`. Depois de desligar, voltar a anunciar.

## Página web (Web Bluetooth)

- Um único `index.html` com JS e CSS embutidos, alojado num container nginx com HTTPS via Tailscale (o HTTPS é obrigatório para o Web Bluetooth). Funciona no Chrome do Android (Pixel). No iPhone não funciona.
- Fluxo: botão Ligar → `navigator.bluetooth.requestDevice({filters:[{name:'Comboio-Natal'}], optionalServices:[SERVICE_UUID]})` → `connect` → subscrever STATUS e LIST → enviar `LIST`.
- Interface: título, faixa atual, botões ⏮ ⏯ ⏭, slider de volume, lista de músicas clicável (`PLAYIDX`), interruptores dos LEDs e do shuffle, estado da ligação e espaço livre no cartão. Visual natalício e otimizado para o telemóvel.
- Ecrã de configuração: campos SSID e password (colar do 1Password), enviados uma vez por BLE para WIFICFG. A página não guarda a password.
- Opcional: guardar como atalho no ecrã inicial (manifest PWA).

## Alojamento da página de controlo (decisão)

- A página fica num container Docker pequeno com nginx a servir o `index.html`, na máquina do Nuno que já tem Docker e Tailscale.
- O HTTPS vem do Tailscale, que já está configurado. O Pixel acede pela tailnet.
- O computador entrega a página e faz de intermediário no upload. Os comandos BLE saem do Bluetooth do telemóvel: o JavaScript corre no Chrome do Pixel e fala diretamente com o S3.

## Upload de músicas (v1, obrigatório)

O S3 liga-se à rede Wi-Fi de casa só quando é preciso, e é o servidor que lhe envia o ficheiro. O telemóvel nunca muda de rede.

1. Configuração única: a página envia o SSID e a password por BLE (encriptado) e o S3 guarda-os em NVS.
2. A página pede `SPACE`, mostra o espaço livre e bloqueia o upload se o ficheiro não couber (margem ex.: 5 MB).
3. A página envia `WIFI:ON` por BLE. O S3 pausa a reprodução, liga-se à rede de casa, arranca o endpoint HTTP de upload e devolve o IP por STATUS.
4. O telemóvel envia o MP3 por HTTPS para o servidor (Tailscale), juntamente com o IP do S3.
5. O servidor faz `POST http://<ip>/upload` (multipart) para o S3, que escreve em `/natal`. Antes de escrever, o S3 confirma o espaço livre e recusa se não houver espaço (HTTP 507).
6. O servidor informa a página do progresso e do fim por WebSocket.
7. A página envia `WIFI:OFF`. O S3 desliga o Wi-Fi, volta a ler a lista e notifica por LIST e STATUS. Timeout automático (ex.: 5 min sem atividade) desliga o Wi-Fi.

Notas:
- HTTP em vez de FTP.
- O endpoint de upload só existe com o Wi-Fi ligado. Opcional: token partilhado no cabeçalho.
- Servidor: pequeno serviço (Node ou Python) no mesmo container ou ao lado do nginx, com `/api/upload` + WebSocket.
- Espaço livre: `SD.totalBytes() - SD.usedBytes()`.

## Preparação do cartão SD

- FAT32, pasta `/natal`, MP3 a 128 kbps, 44,1 kHz, estéreo ou mono.
- Nomes sem acentos nem caracteres especiais (ex.: `01_jingle_bells.mp3`).

## Ordem de trabalho

1. Testar o S3 + MAX98357A + altifalante a tocar um MP3 do SD, com alimentação USB.
2. Adicionar o BLE e testar os comandos com a app nRF Connect.
3. Fazer a página web e publicá-la no container nginx via Tailscale.
4. Adicionar a FFT e os LEDs.
5. Passar para as pilhas e medir o consumo.
6. Montar na carruagem.
7. Upload: configuração do Wi-Fi, endpoint no S3, serviço no servidor, WebSocket e verificação de espaço (v1).

## Pontos a confirmar

- Variante do S3: confirmada N8R2 (8 MB flash, 2 MB PSRAM). No Arduino IDE: PSRAM = QSPI PSRAM. LED RGB no GPIO 48.
- Espaço nas carruagens: largura interior ~35 mm, altura ~45 mm.
- Altifalante: a Fonestar de 76 mm NÃO cabe. Procurar redondo de 28–35 mm, 8 Ω, 1–2 W, deitado no fundo, virado para baixo, com furos. Loudity 16 mm como alternativa.
- Tipo de LED tricolor (cátodo ou ânodo comum).
- Disponibilidade do MAX98357A na Mauser.
