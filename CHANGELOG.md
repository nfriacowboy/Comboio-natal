# Changelog

All notable changes are documented here. Format: [Keep a Changelog](https://keepachangelog.com/), versions:
[Semantic Versioning](https://semver.org/).

## [Unreleased]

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

### Security

- Todas as características BLE exigem ligação encriptada e autenticada; WIFICFG é só de
  escrita, nunca é devolvida e é apagada depois de lida.
- O upload exige `X-Upload-Token` (comparação em tempo constante), remove o `.part` em caso de
  falha e o relay só aceita IPv4 privado como destino (proteção SSRF).
- Contentores sem root, sistema de ficheiros só de leitura e `cap_drop: ALL`; CSP com hashes
  para o `index.html` e `Permissions-Policy` restrita; segredos fora do git.
