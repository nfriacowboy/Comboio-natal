# Ligações

Esquema de ligação do ESP32-S3 DevKitC-1 N8R2 ao amplificador, ao cartão SD e aos LEDs.
Os números dos GPIO vêm de `firmware/include/config.h`; o esquema elétrico base é o da
análise do projeto (`docs/ANALISE.md`). Desligue a alimentação antes de ligar ou desligar
fios.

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
| LED de pico (opcional) | 18 | resistência → LED |

Os GPIO do ESP32-S3 são de 3,3 V. Não ligue 5 V a nenhum deles.

## Amplificador MAX98357A

| MAX98357A | Liga a |
| --- | --- |
| `VIN` | +4,8 V das pilhas (depois do interruptor) |
| `GND` | massa comum |
| `BCLK` | GPIO 5 |
| `LRC` | GPIO 6 |
| `DIN` | GPIO 7 |
| `GAIN` | aberto = 9 dB; ligado a GND = 12 dB |
| `SD_MODE` | aberto = mistura L+R |
| `OUT+` / `OUT−` | altifalante de 8 Ω, diretamente, sem ligar nenhum ao GND |

- Alimentação máxima do módulo: **5,5 V**. As 4 pilhas NiMH dão 4,8 V; as alcalinas dão 6 V e
  queimam o amplificador.
- Condensador eletrolítico de **470–1000 µF / 10 V** entre `VIN` e `GND`, encostado ao módulo:
  estabiliza os picos de corrente do altifalante.
- Se precisar de mais volume, ligue `GAIN` a GND para 12 dB; para menos, deixe aberto (9 dB).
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

Os LEDs tricolores acendem com PWM a 5 kHz e 8 bits. Cada cor precisa de uma resistência em
série de **220–330 Ω** (a confirmar com o LED escolhido), para ficar bem abaixo dos 10–15 mA
por GPIO.

- **Cátodo comum:** o cátodo do LED vai ao GND e cada cor vai ao GPIO através da resistência.
- **Ânodo comum:** o ânodo do LED vai aos 3,3 V e o PWM é invertido. Nesse caso, ponha
  `LED_COMMON_ANODE = 1` em `firmware/include/config.h` (o valor `0`, por omissão, é para
  cátodo comum).

O tipo dos LEDs ainda não está confirmado (a confirmar com o multímetro ou a folha de dados).
Se a inversão estiver errada, os LEDs ficam acesos quando deviam estar apagados; basta trocar o
valor de `LED_COMMON_ANODE` e voltar a gravar. Para muitas cores ao mesmo tempo, use
transístores ou um driver em vez de carregar os GPIO.

## Alimentação

| Ligação | Detalhe |
| --- | --- |
| Pilhas (+) | interruptor deslizante → pino `5V` do DevKit **e** `VIN` do MAX98357A |
| Pilhas (−) | massa comum: DevKit, MAX98357A, módulo SD e LEDs |
| DevKit `3V3` | alimenta o módulo SD |
| Condensador | 470–1000 µF / 10 V entre `VIN` e `GND` do MAX98357A |

Avisos:

- **Só pilhas NiMH recarregáveis (4 × 1,2 V = 4,8 V). Nunca alcalinas:** 4 × 1,5 V = 6 V,
  acima dos 5,5 V máximos do MAX98357A.
- **Nunca ligue o USB e as pilhas ao mesmo tempo sem confirmar o esquema do DevKit** (díodo de
  proteção). Se não estiver confirmado, desligue as pilhas antes de ligar o USB para gravar.
- **O condensador de 470–1000 µF / 10 V é obrigatório** junto ao `VIN` do amplificador; sem
  ele, os picos do altifalante fazem o ESP32 reiniciar.
- **Massa comum em todo o circuito:** DevKit, amplificador, módulo SD e LEDs têm de partilhar o
  mesmo GND.

Consumo estimado com volume moderado: 150–250 mA; com NiMH de 2000 mAh dá cerca de 8 a 10
horas. Com o Wi-Fi ligado o consumo sobe bastante, por isso o Wi-Fi só liga durante o upload.
A montagem dentro da carruagem (≈35 mm de largura por 45 mm de altura) e o consumo real ainda
não foram medidos (a confirmar).
