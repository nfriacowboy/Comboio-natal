# Testes de hardware

Checklist do que ainda não foi testado na placa. A ordem segue a ordem de trabalho da
análise do projeto: leitor, BLE, LEDs, Wi-Fi/upload e página web. Cada item diz como testar e
o resultado esperado. Use o monitor série na **porta USB nativa** (por exemplo `/dev/ttyACM0` em Linux, USB
Serial/JTAG `303a:1001`; `cd firmware && pio device monitor`, 115200 baud) e a app nRF
Connect no telemóvel. A outra porta USB-C (ponte UART) já não dá consola: o `Serial` do
firmware vai para a USB nativa.

Antes de começar: firmware gravado, cartão preparado como em [CARTAO_SD.md](CARTAO_SD.md) e
`secrets.h` preenchido. O `secrets.h` é obrigatório para compilar e gravar; o ambiente
`esp32s3-ci` (usado nos checks e no CI) só compila com os valores de exemplo e recusa o upload.

## 1. Leitor (SD + MAX98357A + altifalante)

- [ ] Gravar e abrir o monitor: o arranque não reinicia em ciclo e, com cartão, aparece
  `[player] SD mounted`; sem cartão, aparece `[player] SD mount failed`.
- [ ] Com duas ou mais faixas em `/natal`, o leitor toca a primeira por ordem alfabética
  durante pelo menos 30 s sem falhas nem cortes.
- [ ] No fim de uma faixa passa à seguinte; depois da última volta à primeira.
- [ ] Num ficheiro corrompido (por exemplo `99_bad.mp3` com texto lá dentro), o série mostra
  `[player] decoder stopped unexpectedly` e o leitor salta para a faixa seguinte.
- [ ] Com só ficheiros inválidos, depois de uma passagem completa pela lista o leitor fica
  pausado e o `STATUS` traz `"err":"decode"` (uma vez), em vez de tentar para sempre.
- [ ] Sem cartão, o aparelho continua a funcionar e responde por BLE; o `STATUS` traz
  `"i":-1,"t":""`.
- [ ] A pilhas, sem host USB ligado, o áudio toca sem cortes: a consola não bloqueia (os
  writes sem host são descartados, não esperam).

## 2. BLE

- [ ] No nRF Connect, a pesquisa encontra `Comboio-Natal`.
- [ ] Ligar e emparelhar: o Android/nRF pede um PIN de 6 dígitos; introduza o `BLE_PASSKEY` do
  `secrets.h` e aceite o bonding. As características ficam acessíveis.
- [ ] Com um PIN errado não há ligação nem acesso às características.
- [ ] Ler e subscrever `STATUS`: chega um JSON com `i`, `t`, `p`, `v`, `leds`, `sh`, `wifi` e
  `free`, por exemplo
  `{"i":0,"t":"01_jingle_bells.mp3","p":1,"v":10,"leds":1,"sh":0,"wifi":0,"free":1234567890}`.
- [ ] Escrever os comandos em `CMD`: `PLAY`, `PAUSE`, `NEXT`, `PREV`, `VOL:5`, `PLAYIDX:0`,
  `LEDS:ON`, `LEDS:OFF`, `SHUFFLE:ON`, `SHUFFLE:OFF`, `SPACE`, `LIST`; cada um muda o estado ou
  provoca o `STATUS` esperado.
- [ ] Comandos inválidos: `FOO` → `"err":"unknown"`, `VOL:22` → `"err":"range"`, `VOL:1a` →
  `"err":"format"`.
- [ ] `LIST`: uma notificação por faixa, no formato `idx|nome`, seguida de `END`; com uma lista
  grande (perto de 200 faixas) não se perde nenhuma linha, porque o envio é ritmado pelo loop
  principal.
- [ ] Desligar a ligação: o aparelho volta a anunciar-se e uma nova ligação funciona; com o
  bonding guardado não pede o PIN outra vez.
- [ ] Desligar e voltar a ligar a alimentação: o volume, o shuffle e os LEDs mantêm o estado
  guardado em NVS.
- [ ] Com o Wi-Fi ligado (`wifi` 1 ou 2), `PLAY`, `NEXT`, `PREV` e `PLAYIDX:n` são recusados com
  `"err":"wifi"`; os restantes comandos continuam a funcionar.

## 3. LEDs

- [ ] Com música, os três LEDs (graves, médios, agudos) acompanham a música e cada banda acende
  a cor correspondente.
- [ ] `LEDS:OFF` apaga tudo, mesmo com música a tocar; `LEDS:ON` volta a acender.
- [ ] Com o leitor em pausa, os LEDs apagam-se suavemente; ao retomar, voltam.
- [ ] O LED de pico (GPIO 18, se estiver montado) pisca em **cada batida**: com uma música de
  andamento regular, deve acender em todas as batidas (não uma de cada vez). O brilho dura
  ~120 ms e apaga-se com um fade curto, sem corte seco.
- [ ] Com o monitor série aberto, aparece uma linha a cada 10 s:
  `[leds] onsets=N beatMean=<x> beat=<y> sr=<hz>`. Leitura: `onsets` é o número de batidas
  detetadas nos últimos 10 s (a 120 BPM são ~20; 0 com música a tocar quer dizer que o limiar
  ou a banda 40–500 Hz não estão a apanhar a batida; muito acima do esperado é ruído ou
  reflexão do limiar); `beat` é a energia da banda 40–500 Hz no último bloco e `beatMean` a
  sua média (~1 s) — uma batida deve ter `beat` claramente acima de `beatMean`; `sr` é a
  taxa de amostragem da faixa. Os contadores zeram a cada linha.
- [ ] A polaridade está certa: se os LEDs ficam acesos quando deviam estar apagados, o valor de
  `LED_COMMON_ANODE` em `config.h` está trocado; corrija e volte a gravar.
- [ ] O som não tem cortes com os LEDs ligados (compare com `LEDS:OFF`); a análise corre numa
  tarefa separada e não pode bloquear o áudio.
- [ ] A corrente por GPIO fica abaixo de 10–15 mA com as resistências de 220–330 Ω (medir com o
  multímetro em série).

## 4. Wi-Fi e upload

- [ ] Enviar SSID e palavra-passe pela página (característica `WIFICFG`) e depois `WIFI:ON`: o
  `STATUS` passa por `"wifi":1` e chega a `"wifi":2,"ip":"..."`; a reprodução fica pausada.
- [ ] `WIFI:ON` sem credenciais guardadas → `"err":"nocfg"`; com palavra-passe errada, após 15 s
  o estado volta a `"wifi":0` e chega `"err":"wifi"`.
- [ ] Com o Wi-Fi ligado, a partir do PC: `curl http://<ip>/health` devolve
  `{"ok":true,"free":n}` com o espaço livre em bytes.
- [ ] Enviar um MP3 válido pela página: a barra de progresso avança, o envio termina com o nome
  e o tamanho, e depois de `WIFI:OFF` a faixa aparece na `LIST` e no cartão.
- [ ] `UPLOAD_TOKEN` diferente entre o relay e o `secrets.h` → HTTP 401 `token`.
- [ ] Enviar um ficheiro com nome que já existe → HTTP 409 `exists`.
- [ ] Forçar um ficheiro maior do que o espaço livre menos 5 MB → HTTP 507 `space` (a página
  bloqueia antes; use `curl` para testar o ESP32 diretamente).
- [ ] Durante um upload, enviar `WIFI:OFF`: o BLE continua a responder, o upload termina ou
  expira e só depois o Wi-Fi desliga.
- [ ] Sem atividade HTTP durante 5 minutos: o Wi-Fi desliga-se, a pasta é relida e a `LIST` e o
  `STATUS` são notificados; o leitor fica pausado.
- [ ] Depois de um upload, o `STATUS` mostra o novo espaço livre.

## 5. Página web

- [ ] Abrir a página por HTTPS (Tailscale) no Chrome do telemóvel Android: carrega e o Web Bluetooth está
  disponível.
- [ ] Tocar em **Ligar**, escolher `Comboio-Natal`, introduzir o PIN: a ligação fica ativa e a
  lista de faixas aparece.
- [ ] Usar anterior / play-pause / seguinte, o slider de volume, a lista clicável, os
  interruptores dos LEDs e do shuffle e ver o espaço livre.
- [ ] Sair do alcance e voltar: a página tenta religar-se automaticamente; se não conseguir,
  mostra a mensagem para tocar em **Religar**.
- [ ] Enviar uma música do princípio ao fim no telemóvel, com progresso e mensagens em português.
- [ ] Instalar a página no ecrã inicial como atalho (PWA) e abri-la a partir do atalho.
- [ ] No iPhone ou em `http://` a página avisa que o Web Bluetooth não está disponível.
- [ ] No ecrã de configuração Wi-Fi, a palavra-passe desaparece dos campos depois de enviada.

## Fora desta lista

A medição do consumo com as pilhas (item 5 da ordem de trabalho da análise) e a montagem
dentro da carruagem (item 6) ainda não foram feitas; ficam para depois destes testes, com a
placa já validada a USB.
