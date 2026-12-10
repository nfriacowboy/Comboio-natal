# Changelog

All notable changes are documented here. Format: [Keep a Changelog](https://keepachangelog.com/), versions:
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-12-10

### Added

- Firmware ESP32-S3 (PlatformIO, Arduino core 3.3.13, PSRAM): lê MP3 da pasta `/natal` do
  cartão SD e toca por I2S no MAX98357A, com playlist ordenada, shuffle sem repetir, volume,
  pausa, fim de faixa para a seguinte e `"err":"decode"` quando a lista não tem faixa tocável.
- Servidor BLE NimBLE `Comboio-Natal`: características CMD, STATUS, LIST e WIFICFG, bonding com
  PIN de 6 dígitos, `LIST` ritmada, `STATUS` JSON que cabe no MTU, volume/shuffle/LEDs em NVS.
- LEDs: análise das bandas 20–250 Hz, 250–2000 Hz e 2–8 kHz a partir do PCM, três canais PWM
  mais LED de pico, flag de polaridade, `LEDS:ON|OFF` e fade na pausa.
- Upload Wi-Fi no ESP32: `WIFI:ON|OFF` com tempos limite, `POST /upload` (nome, token, espaço,
  `.part` + rename), `GET /health`, releitura da pasta e notificação no fim.
- Página de controlo em `web/public/index.html` (Web Bluetooth, PWA) e relay Node 22 com upload
  em streaming, progresso por WebSocket, nginx, Dockerfiles e `docker-compose.yml`.
- Testes Unity para protocolo, playlist e bandas; testes `node --test` para o relay; documento
  de ligações, preparação do cartão SD e checklist de testes de hardware.
- Imagens publicadas no GHCR (`comboio-natal-web`, `comboio-natal-relay`) pelo workflow
  `images` (amd64 + arm64, trivy HIGH/CRITICAL antes do push) e `deploy/` para as correr na
  máquina de produção, com `relay.env` obrigatório e HTTPS por Tailscale.
- README: vídeo de demonstração do comboio montado (`docs/media/comboio-natal.mp4`) e GIF de
  pré-visualização.

### Changed

- Alimentação: as ligações passam a descrever 4 pilhas AA alcalinas através de um módulo
  regulador step-up/down XL6009 acertado para 5,0 V, em vez de pilhas NiMH ligadas
  diretamente. Só documentação (`README.md`, `docs/LIGACOES.md`, nota em `docs/ANALISE.md`).
- `docs/LIGACOES.md` ganhou a lista de componentes da montagem final e um esquema de
  ligações em Mermaid, e passou a descrever os quatro LEDs de uma cor e o `GAIN` a 15 dB.
- Consola série na porta USB nativa (USB Serial/JTAG `303a:1001`, por exemplo `/dev/ttyACM0` em Linux) e sem
  bloquear: sem host ligado os writes são descartados de imediato e o arranque não espera
  pela porta. A porta USB-C da ponte UART deixa de dar consola.
- Curva de volume: 0 é mudo e os níveis 1–21 são lineares em dB, de −20 dB (nível 1) a
  0 dB (nível 21, o máximo de sempre), para o som ficar audível em toda a escala com o
  MAX98357A a 12 dB. Protocolo BLE e página web sem alterações. O máximo não pode passar
  de 0 dB (a biblioteca limita a curva a [−60, 0] dB): mais volume tem de vir do hardware.

### Fixed

- LED de batida (GPIO 18) pisca em todas as batidas: deteção própria na banda 40–500 Hz
  (média exponencial de ~1 s, limiar de 1,5×, flanco ascendente e 170 ms de refractário) em
  vez do peak-hold das três bandas, que exigia cada batida mais forte que a anterior; brilho
  de 120 ms seguido de um fade de ~100 ms. Nova linha de diagnóstico `[leds]` a cada 10 s.

### Security

- O firmware deixa de compilar sem `firmware/include/secrets.h`, ou com a passkey, o token de
  exemplo ou um token vazio, em vez de usar em silêncio os valores públicos do
  `secrets.example.h`. O CI compila o ambiente `esp32s3-ci`, que aceita os valores de exemplo e
  recusa gravar.
- O workflow `images` só publica numa execução manual (`workflow_dispatch`) a partir do
  `main`, do `develop` ou de uma tag `v*`, nunca de outro branch.
- Todas as características BLE exigem ligação encriptada e autenticada; WIFICFG é só de
  escrita, nunca é devolvida e é apagada depois de lida.
- O upload exige `X-Upload-Token` (comparação em tempo constante), remove o `.part` em caso de
  falha e o relay só aceita IPv4 privado como destino (proteção SSRF).
- Contentores sem root, sistema de ficheiros só de leitura e `cap_drop: ALL`; CSP com hashes
  para o `index.html` e `Permissions-Policy` restrita; segredos fora do git.
