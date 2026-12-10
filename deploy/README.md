# Publicar a página a partir das imagens do GHCR

Esta pasta é o que corre na máquina de produção (por exemplo o PC de casa): puxa as
imagens já publicadas pelo workflow `.github/workflows/images.yml`, sem construir nada.
As imagens são públicas e não têm segredos dentro; o `relay.env` só existe nesta máquina.

## O que copiar

Para o anfitrião, por exemplo para `~/comboio-natal`:

```sh
mkdir -p ~/comboio-natal
scp deploy/docker-compose.yml deploy/relay.env.example utilizador@anfitriao:~/comboio-natal/
```

Estes dois ficheiros bastam: o `docker-compose.yml` traz toda a configuração e o
`relay.env.example` é o modelo das variáveis do relay.

## Criar o relay.env

```sh
cd ~/comboio-natal
cp relay.env.example relay.env
chmod 600 relay.env
```

Edite `relay.env` e ponha em `UPLOAD_TOKEN` **o mesmo token** que está em
`firmware/include/secrets.h` (o valor com que o ESP32 foi compilado e gravado). Se ficar
vazio, o relay não envia token e o ESP32 responde 401 quando ele está definido.

`ESP_ALLOWED_CIDR` é obrigatório e tem de ser a rede privada onde está o ESP32 (RFC 1918 —
`10.x`, `172.16` a `172.31` ou `192.168`, com prefixo `/16` ou maior), por exemplo
`192.168.1.0/24`. Só são aceites endereços dentro dessa rede: qualquer outro alvo é recusado
com 400 antes de abrir a ligação, pelo que o `X-Upload-Token` nunca sai para fora dela. Sem
esta variável o relay não arranca. `ESP_IP` é opcional: preencha-o para fixar o endereço
exato do ESP32 dentro dessa rede (os restantes endereços da mesma rede passam a ser
recusados). Os outros valores podem ficar como estão: `MAX_UPLOAD_MB=50` e
`ESP_TIMEOUT_MS=30000`.

`ALLOWED_ORIGINS` é opcional: uma lista, separada por vírgulas, das origens do browser
(esquema, anfitrião e porta) que podem enviar ficheiros e abrir o WebSocket de progresso, por
exemplo `https://<máquina>.<tailnet>.ts.net:<porta>`. Os pedidos ao `/api/upload` e ao `/api/ws`
sem `Sec-Fetch-Site: same-origin` e com uma origem fora desta lista são recusados com 403
antes de o corpo ser lido ou de o socket subir. Vazia, só passam os pedidos com
`Sec-Fetch-Site: same-origin`.

O `relay.env` é ignorado pelo git. Nunca o copie para dentro de uma imagem nem o versione.

## Arrancar

```sh
docker compose pull
docker compose up -d
```

Por omissão usa a imagem `develop`: `ghcr.io/nfriacowboy/comboio-natal-web:develop` e
`ghcr.io/nfriacowboy/comboio-natal-relay:develop`. A página fica só em
`127.0.0.1:8098`; o HTTPS vem do Tailscale, na secção seguinte.

Antes disto, os dois pacotes do GHCR têm de ser públicos (ver abaixo), senão o `pull`
pede autenticação.

## Atualizar

```sh
docker compose pull
docker compose up -d
```

Para fixar uma versão publicada (tag `v*`):

```sh
export COMBOIO_TAG=v1.2.3
docker compose pull
docker compose up -d
```

O mesmo `COMBOIO_TAG` tem de estar definido nos dois comandos: a variável entra na
referência da imagem (`${COMBOIO_TAG:-develop}`). Sem ela, volta a `develop`.

## Verificar

```sh
docker compose ps
curl -sI http://127.0.0.1:8098/
curl -s http://127.0.0.1:8098/api/health
```

`docker compose ps` deve mostrar os dois contentores `running (healthy)`. O `curl -sI` deve
devolver `HTTP/1.1 200 OK` (a página) e o `/api/health` um JSON do relay.

## HTTPS com Tailscale

O HTTPS é dado pelo Tailscale da máquina, não pelo compose. Primeiro veja o que já está
publicado:

```sh
tailscale serve status
```

Se a porta 443 estiver livre:

```sh
tailscale serve --bg 8098
```

Se a 443 já estiver ocupada por outro serviço, use uma porta HTTPS explícita:

```sh
tailscale serve --https=8443 --bg 8098
```

A página fica em `https://<nome-da-máquina>.<tailnet>.ts.net/` (ou na porta escolhida) e o
telemóvel tem de estar na tailnet. O Web Bluetooth só existe em contexto seguro: em
`http://`, num IP da rede local ou no iPhone o browser não o expõe e a página avisa.

## Tornar os pacotes públicos (uma vez)

`ghcr.io/nfriacowboy/comboio-natal-web` e `ghcr.io/nfriacowboy/comboio-natal-relay` são
privados quando são criados. Torne-os públicos uma vez, no GitHub:

**GitHub → Packages → escolher o pacote → Package settings → Change visibility → Public.**

Faça-o para os dois pacotes. Enquanto forem privados, o `docker compose pull` no anfitrião
falha por falta de autenticação.

## O relay tem de chegar ao ESP32

O relay fala com o ESP32 pelo IP privado que o firmware devolve no `STATUS`
(`"wifi":2,"ip":"192.168.x.y"`), na rede de casa. O anfitrião do compose tem de ter rota
para essa rede (o normal é estar na mesma LAN ou numa VLAN com rota). O telemóvel não
precisa de mudar de rede: fala com a página por Tailscale e é o relay que chega ao ESP32.
