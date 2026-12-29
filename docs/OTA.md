# Atualização pelo celular

O T-Deck recebe versões novas pelo app do celular, como o relógio Tempus. Não
precisa de cabo nem de Wi-Fi no T-Deck.

1. Uma tag `vX.Y.Z` neste repositório faz o GitHub compilar e publicar
   `pda-os-firmware.bin`, `pda-os-map.bin` e `pda-os-firmware.json` ([workflow](../.github/workflows/firmware.yml)).
2. O app procura a versão, baixa, confere tamanho, SHA-256 e identificação da imagem.
3. Com o T-Deck conectado, envia em segundo plano. O PDA continua em uso e mostra
   só uma marca pequena com a porcentagem.
4. No fim aparece **Reiniciar** ou **Depois**. Sem ninguém usando por 30 s ele
   reinicia sozinho, exceto com timer, cronômetro, chamada ou app Bluetooth aberto.

Para pedir na hora: **Ajustes → Atualizar o sistema** no T-Deck, ou **Atualizar**
na tela do T-Deck no app.

## Duas cópias e volta automática

A flash guarda duas cópias do sistema ([partições](PARTICOES.md)). A nova é gravada
na que não está em uso; a atual só deixa de ser usada depois da imagem inteira
conferida. Envio interrompido não muda nada e recomeça do zero.

A versão nova tem 10 minutos para se ligar ao celular. Se conseguir, é confirmada.
Se não, ou se travar ou reiniciar antes disso, o bootloader volta à anterior. O
T-Deck informa ao app qual versão falhou (`bad`), e o app não a envia de novo
sozinho. Sem o celular por perto nesses 10 minutos, uma versão boa também é desfeita;
**Atualizar** a envia outra vez.

Quem desfaz é um reinício simples: uma imagem ainda não confirmada na partida
seguinte é descartada pelo bootloader. Um temporizador separado (mais 30 s) faz o
mesmo se o sistema estiver congelado.

## Mapa e emojis

Os emojis (0,33 MB) vão dentro do sistema e chegam com ele. O mapa (4,16 MB) fica na
partição `assets` e também chega pelo celular, sozinho, quando a versão publicada traz
um mapa diferente do instalado. Só vai para um T-Deck que já está nessa mesma versão:
primeiro chega o sistema, depois do reinício chega o mapa. Uma versão compilada no
computador nunca tem o mapa trocado pelo celular.

A `assets` é uma só e está em uso, então o arquivo espera em outro lugar
(`src/core/map_update.cpp`): os primeiros 3 MiB na cópia do sistema que não está em uso
e o resto no fim da `assets`, depois do mapa atual. O mapa atual funciona até o
reinício.

1. O T-Deck recebe tudo e confere os CRCs. Se a conexão cair antes, nada mudou.
2. Ele anota na NVS o tamanho e o identificador, e pede o reinício.
3. Ao ligar, antes da interface, copia para o começo da `assets` e confere de novo.
   Faltando energia, a cópia recomeça na próxima partida, até cinco vezes. Se não der
   certo, o mapa fica indisponível e o celular o envia outra vez.

A espera apaga a cópia anterior do sistema. Por isso ela é recusada enquanto a versão
em uso não foi confirmada. A próxima atualização do sistema refaz a segunda cópia.

O limite pelo celular é cerca de 4,98 MB, menos se o arquivo instalado for maior. Acima
disso, até 6,5 MiB, só pelo cabo. Se uma versão futura mudar o formato (`assetsFormat`),
o app avisa que ela só entra pelo cabo.

## Tempo medido

Em 28/12/2026, com 1,67 MB: 53 a 66 s com sinal bom (25 a 32 KB/s). Durante o envio
o T-Deck pede intervalo de conexão de 15 ms; com os 50 ms comuns do Android eram
4 minutos. Com sinal ruim fica bem mais lento e pode cair.

## Protocolo

Tudo dentro da ligação cifrada descrita em [Ecossistema](ECOSSISTEMA.md).

| Direção | Mensagem | Sentido |
|---|---|---|
| T-Deck → app | `ver` com `fw`, `hw`, `v`, `assets`, `map`, `next`, `bad` | versão em uso, formato do `assets`, identificador do mapa (CRC do cabeçalho, zeros sem mapa), versão esperando reinício, versão que falhou |
| T-Deck → app | `ota` `check` | procurar agora |
| app → T-Deck | `ota` `state` | `checking`, `latest`, `rolled`, `offline`, `failed`, `cable`, `sending` |
| app → T-Deck | `ota` `n` | começa uma imagem de `n` bytes; com `kind` `map`, um mapa |
| app → T-Deck | binário | byte 1, posição (u32 LE) e até 1536 bytes; 8 blocos em trânsito |
| T-Deck → app | `ota` `ack` | recebido até aqui |
| app → T-Deck | `ota` `end` ou `abort` | terminou ou desistiu |
| T-Deck → app | `ota` `ok` ou `err` | resultado |

## Publicar uma versão

```powershell
git tag v0.3.0
git push origin v0.3.0
```

`tools/version.py` grava a tag dentro da imagem. Fora de uma tag, a versão vem de
`git describe`.

## Testar sem publicar

- `python tools/version.py manifest IMAGEM.bin IMAGEM.json --map build/assets.bin` gera o manifesto.
- `tests/map_update_test.cpp` corta a energia em cada passo da instalação do mapa.
  `TDeckLinkTest`, no app, envia o mapa real ao PDA simulado (`PDA_HOST` e `PDA_MAP`).
- O ambiente `tdeck_rollback_test` gera uma versão que nunca se confirma e desiste em
  60 s; com `PLATFORMIO_BUILD_FLAGS=-DPDA_HANG_TEST` ela congela aos 20 s.
- `PDA UPDATE` na USB mostra versão, cópia em uso, porcentagem e a última desfeita;
  `PDA ASSETS` confere o mapa; `PDA PHONE` mostra sinal e intervalo.
- No celular, `tdeck-release-url.txt` na pasta externa do app aponta para outro
  endereço de versões, no formato da API do GitHub.

Verificado no aparelho em 28/12/2026: envio completo e confirmação, envio cortado no
meio e refeito, versão que não se confirma, versão congelada e o botão de Ajustes.
