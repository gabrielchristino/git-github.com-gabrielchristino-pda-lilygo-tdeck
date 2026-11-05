# Validação Bluetooth com três aparelhos

Data: 05/11/2026. Hardware: T-Deck original, PC Windows com adaptador Realtek,
notebook e celular do usuário. Uso: [Teclado e mouse Bluetooth](BLUETOOTH.md).

## Resultado mantido

- Até três aparelhos pareados e conectados ao mesmo tempo.
- Teclado, trackball e painel touch enviam reports somente ao destino escolhido.
- Trocar de destino libera os reports anteriores e preserva as conexões.
- `*` identifica o destino; `[on]` identifica uma conexão autenticada.
- Sair do app suspende anúncios e envio de entradas, mantendo os links existentes.
- Vínculos, nomes e destino ficam em NVS. Esquecer continua sendo uma ação
  explícita, com confirmação na interface.
- NimBLE-Arduino 1.4.3: três conexões, três bonds e 24 CCCDs. A falta de espaço
  recusa a gravação e mostra erro, sem apagar outro aparelho.

## Problemas corrigidos

O usuário reproduziu PC → celular com sucesso, seguido de falha na volta ao PC.
Reiniciar o Windows recuperava a primeira conexão. Anúncio direcionado e mudança
do motivo de desconexão não resolveram a alternância e foram removidos.
A implementação passou a preservar os links, com autenticação e assinaturas
independentes, usando notificações explícitas por handle para evitar broadcast.

Ao cadastrar o notebook como terceiro aparelho, o celular desapareceu. O limite
de oito CCCDs continuava ativo e o callback padrão da biblioteca removia bonds
antigos quando faltava espaço. A capacidade subiu para 24, e o callback passou
a recusar a escrita sem exclusão automática. O celular precisou ser pareado
novamente porque o vínculo já havia sido apagado pela versão anterior.

## Evidências no aparelho

O usuário confirmou a alternância entre PC, notebook e celular depois das
correções. O diagnóstico final registrou:

```text
BT PEERS COUNT=3
CONNECTED=1 em cada um dos três vínculos
LINKS=3
BT STORE CCCDS=10 FULL=0
```

Os dez CCCDs utilizados excedem o limite antigo de oito. Os três vínculos
permaneceram autenticados mesmo após sair do app (`ACTIVE=0`), com envio suspenso.
A instalação da revisão Bluetooth foi verificada por hash; a limpeza posterior
do código USB externo não exigiu nova gravação no aparelho.

## Verificações de software

- `tests/run.ps1`: suíte completa aprovada, incluindo layout de flash, modelo
  offline, Bluetooth, mapa, GPS, entrada, áudio, persistência, assistente,
  calendário e jogos.
- `bluetooth_peers_test.cpp`: conexões preservadas, roteamento de teclado/mouse
  por destino, assinaturas independentes, autenticação, liberação dos reports,
  perda de conexão, pareamento, esquecimento, timeout, falhas de memória/filtro
  e recusa de gravação sem remoção dos bonds.
- Renderer LVGL: fluxo Bluetooth e alternância entre links existentes aprovados;
  auditoria de fontes e limites da tela aprovada.
- `pio run -e tdeck`: compilação aprovada após a remoção do protótipo USB.

Build final do código limpo: aplicativo de 5.448.977 bytes, RAM estática de
40.460 bytes e imagem de 5.449.344 bytes, na partição factory de 13.107.200 bytes.
SHA-256 da imagem compilada localmente, sem nova gravação nesta etapa:

```text
4efcd2d0831d32993ba83c61e127326196df11f068b03fb7e1b0f952d1fe823d
```

## Experimento USB externo encerrado

O protótipo para receber o AJAZZ AKS068 por USB compilou, mas não foi instalado
nem validado fisicamente. O conector do T-Deck original não fornece os 5 V e
o papel de fonte necessários à ligação direta desejada. A adaptação externa
foi descartada pelo usuário e o protótipo foi removido dos fontes, testes,
configuração, interface e instruções. A justificativa está em
[Aprendizados](APRENDIZADOS.md#experimento-encerrado-teclado-usb-externo).

## Limites desta validação

A validação física cobre os três aparelhos usados e sua alternância. Não garante
recuperação de quedas espontâneas, reconexão após qualquer reinício de rádio,
consumo com três links, compatibilidade com outros hosts nem layout ABNT2.
O teclado original fornece caracteres; o envio permanece em toques/chords,
sem eventos físicos completos de pressionar/soltar de um teclado externo.
