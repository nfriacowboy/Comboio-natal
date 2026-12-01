# Cartão SD

O firmware lê os MP3 da pasta `/natal` do cartão microSD. O cartão é também o destino dos
uploads feitos pela página de controlo.

## Formato

- **FAT32**, com a pasta `/natal` na raiz.
- Cartão de 32 GB ou menos, como recomenda a análise do projeto.
- Cartões maiores vêm formatados em exFAT, que a biblioteca SD do ESP32 não lê. Se só tiver um
  cartão maior, formate-o em FAT32 com uma ferramenta que o permita; acima de 32 GB não está
  testado no aparelho (a confirmar).
- Introduza e retire o cartão com o aparelho desligado.

## Ficheiros

- Só ficheiros **`.mp3`** (a extensão é comparada sem distinguir maiúsculas de minúsculas).
- Os ficheiros ficam **diretamente em `/natal`**; subpastas são ignoradas.
- Nome com **5 a 63 caracteres** (o mínimo é `a.mp3`), formado apenas por letras (`A-Z`,
  `a-z`), números (`0-9`), ponto, hífen e underscore. Sem acentos, sem espaços, sem barras e
  sem começar por ponto. Exemplo: `01_jingle_bells.mp3`.
- No máximo **200 faixas**. As que ficarem além das primeiras 200 encontradas não entram na
  lista.
- Nomes repetidos são ignorados (fica só o primeiro).
- Ficheiros escondidos do macOS começam por ponto (`._nome.mp3`, `.DS_Store`) e são ignorados,
  porque nomes a começar por `.` não são aceites.

A regra do nome é a mesma do upload (`isValidUploadName` em `firmware/lib/protocol/`). É por
isso que os nomes não podem ter acentos nem espaços: o nome viaja nas notificações BLE `LIST`
e `STATUS` (JSON ASCII que tem de caber no MTU) e o ESP32 cria o ficheiro no cartão com
exatamente o nome recebido.

## Ordem de reprodução

As faixas são ordenadas por nome, sem distinguir maiúsculas de minúsculas (empates decididos
pelos bytes). Para garantir uma ordem, comece os nomes por números: `01_...`, `02_...`,
`03_...`.

## Conteúdo de áudio

MP3 a 128 kbps, 44,1 kHz, estéreo ou mono, é o formato recomendado na análise. A biblioteca
ESP32-audioI2S descodifica MP3 e o firmware salta as faixas que não consiga abrir ou
descodificar; se uma passagem completa pela lista não tocar nada, o leitor pára e o `STATUS`
traz `"err":"decode"`.

## Sem cartão ou sem faixas

O aparelho continua a funcionar e a anunciar-se por BLE. O `STATUS` mostra `"i":-1` e `"t":""`
e é possível configurar o Wi-Fi e enviar músicas por upload; depois de um upload, a pasta é
relida e a lista atualizada.
