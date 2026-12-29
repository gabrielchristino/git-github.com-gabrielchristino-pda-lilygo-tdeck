# Atualização pelo celular

O T-Deck recebe versões novas pelo app do celular, como o relógio Tempus. Não
precisa de cabo nem de Wi-Fi no T-Deck.

1. Uma tag `vX.Y.Z` neste repositório faz o GitHub compilar e publicar
   `pda-os-firmware.bin` e `pda-os-firmware.json` ([workflow](../.github/workflows/firmware.yml)).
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

Os emojis (0,33 MB) vão dentro do sistema e chegam pelo celular com ele. O mapa fica
na partição `assets`, fora do firmware, e só muda pelo cabo. A imagem declara o formato de `assets` que usa. Se uma versão futura
precisar de outro, o app avisa que ela só entra pelo cabo.

## Tempo medido

Em 28/12/2026, com 1,67 MB: 53 a 66 s com sinal bom (25 a 32 KB/s). Durante o envio
o T-Deck pede intervalo de conexão de 15 ms; com os 50 ms comuns do Android eram
4 minutos. Com sinal ruim fica bem mais lento e pode cair.

## Protocolo

Tudo dentro da ligação cifrada descrita em [Ecossistema](ECOSSISTEMA.md).

| Direção | Mensagem | Sentido |
|---|---|---|
| T-Deck → app | `ver` com `fw`, `hw`, `v`, `assets`, `next`, `bad` | versão em uso, formato do `assets`, versão esperando reinício, versão que falhou |
| T-Deck → app | `ota` `check` | procurar agora |
| app → T-Deck | `ota` `state` | `checking`, `latest`, `rolled`, `offline`, `failed`, `cable`, `sending` |
| app → T-Deck | `ota` `n` | começa uma imagem de `n` bytes |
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

- `python tools/version.py manifest IMAGEM.bin IMAGEM.json` gera o manifesto.
- O ambiente `tdeck_rollback_test` gera uma versão que nunca se confirma e desiste em
  60 s; com `PLATFORMIO_BUILD_FLAGS=-DPDA_HANG_TEST` ela congela aos 20 s.
- `PDA UPDATE` na USB mostra versão, cópia em uso, porcentagem e a última desfeita;
  `PDA ASSETS` confere o mapa; `PDA PHONE` mostra sinal e intervalo.
- No celular, `tdeck-release-url.txt` na pasta externa do app aponta para outro
  endereço de versões, no formato da API do GitHub.

Verificado no aparelho em 28/12/2026: envio completo e confirmação, envio cortado no
meio e refeito, versão que não se confirma, versão congelada e o botão de Ajustes.
