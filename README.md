# Comboio de Natal

Leitor de músicas de Natal escondido numa carruagem do comboio. Um ESP32-S3 lê MP3 de um
cartão microSD, toca num altifalante através de um amplificador I2S MAX98357A e acende três
LEDs (graves, médios e agudos) ao ritmo da música. O controlo é feito num telemóvel Android, numa página
web com Web Bluetooth no Chrome: play/pause, seguinte/anterior, volume, lista de músicas,
LEDs, shuffle e envio de ficheiros para o cartão.

[![O comboio de Natal a andar à volta da árvore, com os LEDs acesos](docs/media/comboio-natal.gif)](docs/media/comboio-natal.mp4)

O resultado final, a andar à volta da árvore. Clica na imagem para ver o
[vídeo com som](docs/media/comboio-natal.mp4) (18 s).

O projeto tem três partes:

- `firmware/` — firmware PlatformIO do ESP32-S3 (leitor, BLE, LEDs, Wi-Fi e upload).
- `web/public/` — a página de controlo, um único `index.html` com CSS e JavaScript embutidos.
- `web/server/` — o relay Node 22 que recebe o MP3 da página e o reenvia ao ESP32 pela rede
  de casa; `web/nginx/` e `docker-compose.yml` servem a página e fazem proxy do relay.

## O que é

- Toca os `.mp3` da pasta `/natal` do cartão por ordem alfabética, com fim de faixa a passar
  à seguinte, shuffle sem repetir e volume de 0 a 21 (guardados em NVS).
- Anuncia-se por BLE com o nome `Comboio-Natal`; todas as características exigem uma ligação
  encriptada e autenticada (bonding com PIN de 6 dígitos).
- Os LEDs são acionados pelas energias das bandas 20–250 Hz, 250–2000 Hz e 2–8 kHz, medidas
  a partir do PCM descodificado.
- O Wi-Fi está desligado por defeito. Liga-se só durante o upload de músicas, por comando BLE,
  e desliga-se 5 minutos depois da última atividade HTTP.
- Sem cartão ou sem faixas o aparelho continua a funcionar e responde por BLE (`"i":-1`).

## Material

A lista completa da montagem final e o esquema de ligações (diagrama) estão em
[docs/LIGACOES.md](docs/LIGACOES.md#montagem-final-como-construída).

| Item | Qtd | Notas |
| --- | --- | --- |
| ESP32-S3 DevKitC-1 N8R2 | 1 | 8 MB flash, 2 MB PSRAM (a biblioteca de áudio precisa de PSRAM para MP3) |
| Módulo MAX98357A (I2S, classe D, 3 W) | 1 | Máximo 5,5 V |
| Altifalante 8 Ω | 1 | Redondo de 28–35 mm, 1–2 W, deitado no fundo da carruagem; a Fonestar de 76 mm não cabe |
| Módulo leitor microSD (SPI, 3,3 V) | 1 | Tem de funcionar a 3,3 V |
| Cartão microSD, FAT32 | 1 | 32 GB ou menos (ver [docs/CARTAO_SD.md](docs/CARTAO_SD.md)) |
| Pilhas AA alcalinas | 4 | Sempre através do regulador, nunca diretamente ao amplificador |
| Módulo regulador step-up/down automático XL6009 | 1 | Acertar para 4,9 a 5,0 V com o multímetro **antes** de ligar o resto (ver [docs/LIGACOES.md](docs/LIGACOES.md)) |
| Suporte 4×AA com fios | 1 | Ligação em série |
| Interruptor deslizante pequeno | 1 | No positivo das pilhas, antes do conversor |
| Condensador eletrolítico 470–1000 µF / 10 V | 1 | Junto ao VIN do amplificador |
| Resistências 330 Ω | 4 | Uma em série com cada LED |
| LEDs de uma cor | 4 | Graves, médios, agudos e batida |
| Fios dupont / placa perfurada | — | |

## Ligações

O resumo: I2S nos GPIO 5 (BCLK), 6 (LRC) e 7 (DOUT); cartão SD nos GPIO 10 (CS), 11 (MOSI),
12 (SCK) e 13 (MISO); LEDs nos GPIO 15 (graves), 16 (médios), 17 (agudos) e 18 (batida),
cada um com a sua resistência de 330 Ω.

O esquema completo, a alimentação e os avisos estão em [docs/LIGACOES.md](docs/LIGACOES.md).

## Compilar e gravar

Pré-requisitos: PlatformIO Core (`pio`) e a placa ligada pela porta USB nativa. O PlatformIO
deteta a porta sozinho (por exemplo `/dev/ttyACM0` em Linux); se houver mais do que uma, indique-a
com `--upload-port` / `--port`.

```sh
cd firmware
pio run -e esp32s3            # compilar
pio run -e esp32s3 -t upload  # gravar
pio device monitor            # monitor série a 115200 baud
pio test -e native            # testes das bibliotecas no PC
```

O ambiente `esp32s3` usa o core Arduino 3.3.13 (plataforma pioarduino 55.03.313), a tabela de
partições `default_8MB.csv` e PSRAM em modo `qio_qspi`. O ambiente `native` compila só
`firmware/lib/` e `firmware/test/` com Unity.

O `firmware/include/secrets.h` é obrigatório para compilar e gravar: sem ele o build para com
um `#error` a explicar como o criar. Os checks e o CI, que não têm `secrets.h`, compilam o
ambiente `esp32s3-ci` — aceita os valores de exemplo e recusa o upload. É só para verificar o
build, nunca para gravar.

## secrets.h

O firmware lê os segredos de compilação de `firmware/include/secrets.h`, que é ignorado pelo
git. Copie o exemplo e preencha os valores:

```sh
cd firmware
cp include/secrets.example.h include/secrets.h
```

- `BLE_PASSKEY` — PIN de 6 dígitos do emparelhamento BLE (`uint32_t`).
- `UPLOAD_TOKEN` — token que o ESP32 exige no cabeçalho `X-Upload-Token` do upload. Tem de
  ser igual ao `UPLOAD_TOKEN` do `relay.env`.

Os valores do `secrets.example.h` (`123456` e `change-me`) são públicos, porque estão no
GitHub. Por isso a compilação falha de propósito:

- sem `secrets.h` (`#error ... secrets.h is missing`);
- se o `secrets.h` ainda tiver a passkey `123456` ou o token `change-me`;
- se o `UPLOAD_TOKEN` estiver vazio (desligaria a autenticação do upload).

Escolha uma passkey de 6 dígitos que não use noutro lado e um token longo e aleatório, por
exemplo com `openssl rand -hex 16`, e guarde os dois no 1Password. O CI e o
`.devsecops/checks.sh` compilam sem `secrets.h` pelo ambiente `esp32s3-ci`, que define
`-DCOMBOIO_ALLOW_EXAMPLE_SECRETS` e recusa gravar, só para provar que o código compila. Nunca use
essa opção num firmware que vai gravar no ESP32.

Nunca faça commit do `secrets.h`.

## Preparar o cartão SD

Formate o cartão em FAT32 e crie a pasta `/natal` na raiz; os MP3 ficam diretamente dentro
dela. Nomes sem acentos, sem espaços e só com letras, números, ponto, hífen e underscore
(máximo 63 caracteres, até 200 faixas). O firmware ignora ficheiros que não acabem em `.mp3`
e ficheiros escondidos do macOS (`.DS_Store`, `._nome.mp3`). Os detalhes e a ordem de
reprodução estão em [docs/CARTAO_SD.md](docs/CARTAO_SD.md).

## Emparelhar no telemóvel

1. Abra a página de controlo no Chrome do telemóvel Android, servida por HTTPS (ver a secção seguinte).
2. Ligue o Bluetooth do telemóvel e toque em **Ligar**.
3. Escolha `Comboio-Natal` na lista. O Android pede um PIN de 6 dígitos: é o `BLE_PASSKEY`
   do `secrets.h`.
4. Aceite o bonding. A página subscreve `STATUS` e `LIST` e envia `LIST`.

A ligação é encriptada e autenticada; com o PIN errado não há acesso às características.

## Alojar a página com Docker e Tailscale

A página é servida por nginx num contentor, ligado só a `127.0.0.1:8098`; o HTTPS vem do
Tailscale da máquina. O relay Node corre ao lado e reenvia os uploads ao ESP32.

```sh
cp web/relay.env.example web/relay.env
# editar web/relay.env: UPLOAD_TOKEN igual ao UPLOAD_TOKEN do firmware/include/secrets.h
docker compose up -d --build
```

Depois, uma vez, como utilizador com Tailscale:

```sh
tailscale serve --bg 8098
```

A página fica em `https://<nome-da-máquina>.<tailnet>.ts.net/` e o telemóvel tem de estar na
tailnet. O Web Bluetooth só funciona em contexto seguro: em `http://`, num IP da rede local
ou no iPhone o browser não expõe `navigator.bluetooth` e a página mostra o aviso.

Variáveis do `web/relay.env`: `UPLOAD_TOKEN` (token partilhado com o ESP32), `MAX_UPLOAD_MB`
(50 por omissão; tem de acompanhar o `client_max_body_size` de `web/nginx/default.conf`),
`ESP_TIMEOUT_MS` (30 s por omissão, limite de ligação e inatividade para o ESP32),
`ESP_ALLOWED_CIDR` (obrigatório: a rede privada onde está o ESP32, por exemplo
`192.168.1.0/24`; sem ele o relay não arranca) e `ESP_IP` (opcional: fixa o endereço exato do
ESP32 dentro dessa rede). Só endereços dentro do `ESP_ALLOWED_CIDR` são aceites como alvo; os
outros são recusados com 400 antes de qualquer ligação, pelo que o token de upload nunca sai
para fora dessa rede. O `web/relay.env` é ignorado pelo git.

`ALLOWED_ORIGINS` (opcional) lista, separada por vírgulas, as origens do browser autorizadas
a enviar e a abrir o WebSocket, por exemplo `https://<máquina>.<tailnet>.ts.net:<porta>`; sem
`Sec-Fetch-Site: same-origin` e fora da lista, o relay responde 403.

Para correr na máquina de produção a partir das imagens publicadas no GHCR (sem construir
nada e com o `relay.env` obrigatório), siga [deploy/README.md](deploy/README.md): copiar
`deploy/docker-compose.yml` e `deploy/relay.env.example`, criar o `relay.env`, e
`docker compose pull && docker compose up -d`.

## Enviar músicas

O telemóvel nunca muda de rede: a página fala com o relay por HTTPS/Tailscale e o relay fala
com o ESP32 na rede de casa.

1. Abra **Configuração Wi-Fi** na página e envie o SSID e a palavra-passe. Vão por BLE para a
   característica `WIFICFG` e ficam em NVS; a página limpa-os do ecrã. Só é preciso uma vez.
2. Escolha um ficheiro `.mp3`. O nome tem de obedecer à regra do cartão; a página recusa o
   resto antes de enviar.
3. A página pede `SPACE` e bloqueia o envio se o ficheiro, mais 5 MB de margem, não couber no
   cartão.
4. A página envia `WIFI:ON`. A reprodução pausa, o ESP32 liga-se à rede (15 s de tempo limite)
   e devolve o endereço no `STATUS` (`"wifi":2,"ip":"..."`).
5. A página envia o MP3 para `/api/upload` do relay; o relay faz `POST http://<ip>/upload` ao
   ESP32 com o `X-Upload-Token`. O progresso chega por WebSocket (`/api/ws`).
6. No fim, a página envia `WIFI:OFF`: o ESP32 desliga o Wi-Fi, volta a ler a pasta, notifica
   `LIST` e `STATUS` e fica pausado. Sem atividade HTTP durante 5 minutos, o Wi-Fi desliga-se
   sozinho da mesma forma.

Erros do upload (o código `error` do ESP32 e a mensagem da página):

| HTTP | `error` | Quando | O que fazer |
| --- | --- | --- | --- |
| 400 | `name` | nome fora da regra | renomear o ficheiro |
| 400 | `body` | pedido sem parte `file` | repetir o envio |
| 401 | `token` | `X-Upload-Token` errado ou ausente | igualar o `UPLOAD_TOKEN` do relay e do `secrets.h` |
| 409 | `exists` | já existe `/natal/<nome>` | escolher outro nome ou apagar o antigo |
| 409 | `busy` | já há um upload em curso | esperar pelo fim |
| 411 | `length` | `Content-Length` ausente | repetir o envio |
| 507 | `space` | `Content-Length` + 5 MB maior que o espaço livre | apagar músicas ou usar outro cartão |
| 500 | `open` / `write` / `rename` | erro no cartão SD; o `.part` é removido | verificar o cartão e repetir |
| 404 | `notfound` | caminho desconhecido | usar a página |
| 413 | `size` | ficheiro acima de `MAX_UPLOAD_MB` | aumentar o limite ou usar um ficheiro menor |

## Notas de segurança

- **BLE:** bonding com PIN estático de 6 dígitos (`BLE_PASSKEY`) e secure connections. Quem
  souber o PIN emparelha; não há gestão de chaves para além de apagar o emparelhamento.
- **Credenciais Wi-Fi:** ficam em NVS, na flash do ESP32, **sem encriptação** (não há flash
  encryption ativada). Quem tiver acesso físico à placa e souber ler a flash consegue ler o
  SSID e a palavra-passe da rede de casa. Se a placa se perder, mude a palavra-passe do Wi-Fi.
- **Token de upload:** o relay envia `X-Upload-Token` e o ESP32 compara-o; com o token vazio
  qualquer pedido é aceite, por isso só para desenvolvimento.
- **Wi-Fi:** desligado por omissão, ligado só para o upload e desligado 5 minutos após a
  última atividade HTTP.
- **Relay:** aceita apenas IPv4 privado (10/8, 172.16/12, 192.168/16) como destino, o que
  impede ser usado para chegar a outros endereços; só aceita `.mp3` e o tamanho máximo do
  `MAX_UPLOAD_MB`.
- **Página:** CSP com hashes SHA-256, `connect-src 'self'`, sem pedidos externos; o nginx
  também envia `Permissions-Policy: bluetooth=(self)` e `X-Content-Type-Options: nosniff`.

## Afinação

- **Polaridade dos LEDs:** `LED_COMMON_ANODE` em `firmware/include/config.h`. `0` (por
  omissão) para cátodo comum, `1` para ânodo comum; o valor inverte o duty do PWM. Se os LEDs
  estiverem acesos quando deviam estar apagados, troque o valor e volte a gravar.
- **Brilho:** `kLevelScale = 180.0f` em `firmware/lib/bands/src/bands.cpp`. Uma banda que
  iguala a sua média lê 180 de 255; subir o valor aproxima o brilho do máximo e descer
  acalma-o. Os vizinhos `kDecay` (decaimento da média, 0,99 por bloco), `kNoiseFloor` (silêncio)
  e `kOnsetFactor`/`kOnsetRefractory` (pico dos graves) ajustam o resto do comportamento.
- **Volume inicial:** `VOLUME_DEFAULT` em `config.h` (10). O volume, o shuffle e os LEDs
  ficam em NVS e sobrevivem a um reinício.

## Resolução de problemas

- **Não monta o cartão:** no monitor série aparece `[player] SD mount failed` e o `STATUS` traz
  `"i":-1,"t":""`. Confirme FAT32, a pasta `/natal` e as ligações SPI; o módulo tem de ser
  alimentado a 3,3 V.
- **Monta mas não há faixas:** os ficheiros têm de estar diretamente em `/natal` e acabar em
  `.mp3`. Use nomes sem acentos e sem espaços, como a regra do upload exige (até 63 caracteres).
- **`err` no `STATUS`:** `unknown` comando desconhecido; `format` argumento mal formado
  (`VOL:`, `VOL:1a`, `LEDS:on`); `range` número fora do intervalo; `wificfg` dados de Wi-Fi
  inválidos; `nocfg` `WIFI:ON` sem credenciais guardadas; `wifi` falha ou tempo limite da
  ligação Wi-Fi (ou comando de reprodução com o Wi-Fi ligado); `decode` uma passagem completa
  pela lista sem nenhuma faixa tocável.
- **O emparelhamento falha:** confirme o PIN de 6 dígitos do `secrets.h`. No Android, abra
  **Definições → Bluetooth → Comboio-Natal → Esquecer** (remover o emparelhamento) e volte a
  tentar; um bonding antigo com outro PIN bloqueia a ligação.
- **Web Bluetooth indisponível:** só funciona no Chrome Android em contexto seguro (HTTPS pelo
  Tailscale). No iPhone, em `http://` ou num IP local a página avisa que não é possível.
- **Upload 401:** `UPLOAD_TOKEN` do relay diferente do do firmware (ou vazio de um dos lados).
- **Upload 409:** o nome já existe no cartão (`exists`) ou há outro envio em curso (`busy`);
  espere ou mude o nome.
- **Upload 507:** não há espaço para o ficheiro mais 5 MB; apague músicas. Um 413 vem do
  limite `MAX_UPLOAD_MB` do relay/nginx, não do cartão.
- **A página não abre:** confirme `docker compose ps` e `tailscale serve --bg 8098`; o nginx
  só escuta em `127.0.0.1:8098`.
- **Alterou o `index.html` e a página ficou em branco:** a CSP usa hashes do script e do estilo
  inline. Corra `scripts/csp-hashes.sh`, atualize o cabeçalho `Content-Security-Policy` em
  `web/nginx/default.conf` e reconstrua (`docker compose up -d --build`).
  `scripts/csp-hashes.sh --check` confirma que os hashes batem certo.

## Desenvolvimento

- Branching: gitflow - see [CONTRIBUTING.md](CONTRIBUTING.md).
- Checks: `devsecops check . pre-push`, security: `devsecops scan .`, firmware: `pio run` / `pio test -e native`
- Documentation: [docs/](docs/README.md), incluindo [PLAN](docs/PLAN.md), [SPEC](docs/SPEC.md),
  [ANALISE](docs/ANALISE.md), [ligações](docs/LIGACOES.md), [cartão SD](docs/CARTAO_SD.md) e
  [testes de hardware](docs/TESTES_HARDWARE.md).

