# Ligações

Esquema de ligação do ESP32-S3 DevKitC-1 N8R2 ao amplificador, ao cartão SD, aos LEDs e à
alimentação a pilhas.
Os números dos GPIO vêm de `firmware/include/config.h`; o esquema elétrico base é o da
análise do projeto (`docs/ANALISE.md`). Desligue a alimentação antes de ligar ou desligar
fios.

## Montagem final (como construída)

Esta secção descreve o comboio tal como ficou montado e a funcionar a pilhas em dezembro de
2026. O resto do documento explica cada ligação em pormenor.

### Lista de componentes

| # | Componente | Qtd | Notas |
| --- | --- | --- | --- |
| 1 | ESP32-S3 DevKitC-1 N8R2 (clone com duas portas USB-C) | 1 | 8 MB flash, 2 MB PSRAM. Ponte `IN-OUT` aberta: o pino `5Vin` só deixa entrar corrente |
| 2 | Amplificador I2S MAX98357A (classe D, mono) | 1 | |
| 3 | Altifalante Ø28 × 5,5 mm, 8 Ω, 1 W | 1 | |
| 4 | Shield data logger para D1 mini (microSD + relógio DS1307) | 1 | Usada só como leitor microSD, a 3,3 V |
| 5 | Cartão microSD 16 GB, FAT32 | 1 | Pasta `/natal` com os MP3 |
| 6 | Módulo regulador step-up/down automático XL6009 (potenciómetros `CV` e `CC`) | 1 | Saída acertada para 4,9 a 5,0 V |
| 7 | Suporte de pilhas 4×AA em série, com fios | 1 | |
| 8 | Pilhas AA alcalinas | 4 | |
| 9 | Interruptor deslizante ON-ON, 3 pinos | 1 | No positivo das pilhas (pino do meio e um dos de fora) |
| 10 | Condensador eletrolítico 1000 µF / 10 V | 1 | Soldado entre `VIN` e `GND` do amplificador |
| 11 | Resistência 100 kΩ | 1 | Entre `GAIN` do amplificador e GND (ganho de 15 dB) |
| 12 | LEDs de 5 mm de uma cor, 2 pinos | 4 | Graves, médios, agudos e batida |
| 13 | Resistências 330 Ω | 4 ou mais | Uma por LED (duas em paralelo nos LEDs azul ou branco, se ficarem fracos) |
| 14 | Cabos dupont | vários | |

### Esquema de ligações

```mermaid
flowchart LR
    BAT["4 pilhas AA alcalinas<br/>(suporte em série)"]
    SW["Interruptor"]
    XL["Regulador XL6009<br/>saída 4,9 V"]
    CAP["Condensador<br/>1000 µF / 10 V"]
    ESP["ESP32-S3 DevKitC-1 N8R2"]
    AMP["Amplificador MAX98357A"]
    R100["Resistência 100 kΩ"]
    SPK["Altifalante 8 Ω / 1 W"]
    SD["Shield microSD<br/>(D1 mini data logger)"]
    LEDB["LED graves"]
    LEDM["LED médios"]
    LEDT["LED agudos"]
    LEDP["LED batida"]
    GND(["GND comum"])

    BAT -- "+" --> SW
    SW -- "IN+" --> XL
    BAT -- "− → IN−" --> XL
    XL -- "OUT+ → 5Vin" --> ESP
    XL -- "OUT+ → VIN" --> AMP
    XL -- "OUT−" --- GND
    CAP -. "entre VIN e GND" .- AMP

    ESP -- "GPIO 5 → BCLK" --> AMP
    ESP -- "GPIO 6 → LRC" --> AMP
    ESP -- "GPIO 7 → DIN" --> AMP
    AMP -- "GAIN" --- R100
    R100 --- GND
    AMP -- "OUT+ / OUT−" --> SPK

    ESP -- "3V3 → 3V3" --> SD
    ESP -- "GPIO 10 → D8 (CS)" --> SD
    ESP -- "GPIO 11 → D7 (MOSI)" --> SD
    ESP -- "GPIO 12 → D5 (SCK)" --> SD
    SD -- "D6 (MISO) → GPIO 13" --> ESP

    ESP -- "GPIO 15 → 330 Ω" --> LEDB
    ESP -- "GPIO 16 → 330 Ω" --> LEDM
    ESP -- "GPIO 17 → 330 Ω" --> LEDT
    ESP -- "GPIO 18 → 330 Ω" --> LEDP

    ESP --- GND
    AMP --- GND
    SD --- GND
    LEDB --- GND
    LEDM --- GND
    LEDT --- GND
    LEDP --- GND
```

Notas da montagem:

- O ESP32-S3 e o amplificador ligam-se à saída do regulador **em paralelo**, cada um com o seu
  par de fios. O amplificador não é alimentado através do ESP32-S3.
- Nos LEDs, a perna comprida (ânodo) fica do lado da resistência e do GPIO; a perna curta
  (cátodo) vai ao GND.
- Nesta placa o pino `5Vin` só deixa entrar corrente (ponte `IN-OUT` aberta), por isso com a
  placa alimentada por USB não há 5 V nesse pino. A porta USB-C marcada UART deixou de
  alimentar esta placa em concreto; grava-se e lê-se o registo pela outra porta USB-C.
- Para gravar por USB, desligue primeiro o interruptor das pilhas.

## Pinos

| Sinal | GPIO do ESP32-S3 | Liga a |
| --- | --- | --- |
| I2S BCLK | 5 | `BCLK` do MAX98357A |
| I2S LRC / WS | 6 | `LRC` do MAX98357A |
| I2S DOUT | 7 | `DIN` do MAX98357A |
| SD CS | 10 | `CS` / `SS` do módulo SD |
| SD MOSI | 11 | `MOSI` / `DI` do módulo SD |
| SD SCK | 12 | `SCK` / `CLK` do módulo SD |
| SD MISO | 13 | `MISO` / `DO` do módulo SD |
| LED graves (vermelho) | 15 | resistência → LED |
| LED médios (verde) | 16 | resistência → LED |
| LED agudos (azul) | 17 | resistência → LED |
| LED da batida | 18 | resistência → LED |

Os GPIO do ESP32-S3 são de 3,3 V. Não ligue 5 V a nenhum deles.

## Amplificador MAX98357A

| MAX98357A | Liga a |
| --- | --- |
| `VIN` | saída do regulador, 4,9 a 5,0 V (ver [Alimentação](#alimentação)) |
| `GND` | massa comum |
| `BCLK` | GPIO 5 |
| `LRC` | GPIO 6 |
| `DIN` | GPIO 7 |
| `GAIN` | aberto = 9 dB; ligado a GND = 12 dB; a GND por 100 kΩ = 15 dB (o usado na montagem); ligado a `VIN` = 6 dB |
| `SD_MODE` | aberto = mistura L+R |
| `OUT+` / `OUT−` | altifalante de 8 Ω, diretamente, sem ligar nenhum ao GND |

- Alimentação máxima do módulo: **5,5 V**. Nunca ligue as pilhas diretamente ao `VIN`: 4
  alcalinas novas dão 6 V ou mais e queimam o amplificador. O `VIN` recebe os 5,0 V do
  regulador.
- Condensador eletrolítico de **470–1000 µF / 10 V** entre `VIN` e `GND`, encostado ao módulo:
  estabiliza os picos de corrente do altifalante.
- O volume máximo depende do `GAIN`: aberto dá 9 dB, ligado a GND dá 12 dB e ligado a GND
  através de 100 kΩ dá 15 dB. Com o altifalante de 1 W, evite o volume máximo durante muito
  tempo e baixe se distorcer.
- O altifalante escolhido deve ser redondo de 28–35 mm, 8 Ω, 1–2 W, deitado no fundo da
  carruagem e virado para baixo, com furos. A Fonestar de 76 mm não cabe (a confirmar com a
  carruagem à mão).

## Módulo de cartão microSD

| Módulo SD | Liga a |
| --- | --- |
| `VCC` / `3V3` | pino `3V3` do DevKit |
| `GND` | massa comum |
| `CS` (ou `SS`) | GPIO 10 |
| `MOSI` (ou `DI`) | GPIO 11 |
| `SCK` (ou `CLK`) | GPIO 12 |
| `MISO` (ou `DO`) | GPIO 13 |

- O módulo tem de funcionar a **3,3 V**; o `3V3` do DevKit alimenta o cartão.
- O firmware usa SPI a 10 MHz, o que dá margem para fios compridos. Fios longos ou mal
  encostados são a causa mais comum de o cartão não montar.
- Os nomes dos pinos variam com o módulo (a confirmar no módulo que for usado).

## LEDs

Na montagem final são quatro LEDs de 5 mm de uma só cor, com PWM a 5 kHz e 8 bits. Cada um
tem a sua resistência de **330 Ω** em série, o que fica bem abaixo dos 10–15 mA por GPIO.

| LED | GPIO | Comportamento |
| --- | --- | --- |
| Graves | 15 | brilho proporcional aos graves |
| Médios | 16 | brilho proporcional aos médios |
| Agudos | 17 | brilho proporcional aos agudos |
| Batida | 18 | pisca em cada batida |

- Ligação: GPIO → resistência → perna comprida do LED (ânodo); perna curta (cátodo) → GND.
  É a ligação a que corresponde `LED_COMMON_ANODE = 0` em `firmware/include/config.h`.
- As cores são livres. Os LEDs azuis e brancos precisam de cerca de 3 V e com 330 Ω a 3,3 V
  ficam fracos; duas resistências de 330 Ω em paralelo (165 Ω) dão mais brilho, ainda dentro
  do limite do GPIO.
- Com LEDs tricolores de ânodo comum, o ânodo vai aos 3,3 V e é preciso `LED_COMMON_ANODE = 1`.
  Para muitos LEDs por canal, use transístores ou um driver em vez de carregar os GPIO.

## Alimentação

As pilhas passam por um conversor **XL6009 automático step-up/down** que dá
sempre 5 V ao DevKit e ao amplificador, mesmo quando as pilhas descem abaixo dos 4,5 V (nessa
altura tira mais corrente das pilhas para manter a potência).

```
pilhas + → interruptor → XL6009 IN+
pilhas − → XL6009 IN−
XL6009 OUT+ ─┬─→ DevKit pino 5V
             └─→ MAX98357A VIN   (+ condensador 1000 µF / 10 V junto ao VIN)
XL6009 OUT− ─┬─→ DevKit GND
             └─→ MAX98357A GND   (módulo SD e LEDs também à massa comum)
```

| Ligação | Detalhe |
| --- | --- |
| Pilhas (+) | pino do meio do interruptor ON-ON de 3 pinos; um dos pinos laterais vai ao `IN+` do regulador step-up/down e o outro fica livre (posição desligado) |
| Pilhas (−) | `IN−` do regulador |
| Regulador `OUT+` (4,9 a 5,0 V) | pino `5V` do DevKit **e** `VIN` do MAX98357A, cada um com o seu fio (em estrela) |
| Regulador `OUT−` | massa comum: DevKit, MAX98357A, módulo SD e LEDs |
| DevKit `3V3` | alimenta o módulo SD |
| Condensador | 1000 µF / 10 V entre `VIN` e `GND` do MAX98357A, com a risca (−) no GND |

Avisos:

- **As pilhas passam sempre pelo regulador.** São 4 pilhas AA alcalinas (cerca de 6,4 V novas,
  a descer até perto de 4 V no fim) e um módulo step-up/down automático XL6009, que sobe e
  desce a tensão e por isso mantém os 5,0 V durante toda a vida das pilhas. Um regulador
  linear (7805) ou um step-down simples não servem, porque deixam de dar 5 V quando as pilhas
  descem abaixo de cerca de 6 V.
- **Acerte a saída do regulador para 5,0 V antes de ligar o DevKit e o amplificador.** O módulo
  vem de fábrica com uma tensão qualquer, que pode estar muito acima de 5 V. Ligue só as
  pilhas à entrada, meça `OUT+`/`OUT−` com o multímetro e rode o potenciómetro até ler 5,0 V.
  Só depois ligue o resto.
- **Confirme que o módulo é mesmo step-up/down.** Há módulos XL6009 só step-up (uma bobina na
  placa), que não conseguem baixar a tensão; o step-up/down automático tem duas bobinas. O
  teste é o do ponto anterior: com 4 alcalinas novas à entrada, a saída tem de chegar aos
  5,0 V. Se não baixar da tensão das pilhas, o módulo é só step-up e, com ele, as alcalinas
  queimam o amplificador (usar pilhas NiMH nesse caso).
- O chip XL6009 está especificado para 5 V ou mais à entrada. Abaixo disso o comportamento do
  módulo não é garantido (a confirmar na montagem): troque as pilhas quando o ESP32 começar a
  reiniciar, em vez de as levar até ao fim.
- Se aparecer no altifalante um zumbido que não existe com alimentação USB, é ruído de
  comutação do regulador (a confirmar na montagem).
- **Nunca ligue o USB e as pilhas ao mesmo tempo sem confirmar o esquema do DevKit** (díodo de
  proteção). Se não estiver confirmado, desligue o interruptor das pilhas antes de ligar o USB
  para gravar.
- **O condensador de 470–1000 µF / 10 V é obrigatório** junto ao `VIN` do amplificador; sem
  ele, os picos do altifalante fazem o ESP32 reiniciar.
- **Massa comum em todo o circuito:** DevKit, amplificador, módulo SD e LEDs têm de partilhar o
  mesmo GND.

Consumo estimado com volume moderado: 150–250 mA à saída do regulador; com 4 alcalinas dá uma
estimativa de cerca de 8 horas (o regulador tira mais corrente das pilhas à medida que a
tensão delas desce). Com o Wi-Fi ligado o consumo sobe bastante, por isso o Wi-Fi só liga durante o upload.
A montagem dentro da carruagem (≈35 mm de largura por 45 mm de altura) e o consumo real ainda
não foram medidos (a confirmar).
