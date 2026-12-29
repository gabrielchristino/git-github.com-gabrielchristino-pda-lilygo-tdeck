# T-Deck, relógio e celular

O celular guarda a versão principal das notas, contatos, eventos e alarmes. O
Tempus e o T-Deck conversam só com ele, por Bluetooth, sem internet. O app é o
fork `chronvs` do Gadgetbridge; o T-Deck aparece nele como "T-Deck PDA".

## Conectar

1. No T-Deck: **Celular → Conectar celular**. Aparece um código de 12 caracteres.
2. No app: **+**, escolha **T-Deck PDA** e digite o código em
   **Conexão e dados do T-Deck**.

A conexão volta sozinha quando os dois ficam perto. **Novo código** desfaz a
ligação com o celular anterior. O teclado Bluetooth do PDA é independente e pode
ficar em uso ao mesmo tempo.

No app, a lista de aparelhos abre primeiro; tocar em um abre a tela dele. A do T-Deck
mostra bateria, última sincronização, notas, alarmes, contatos e o próximo evento, faz o
T-Deck tocar para ser achado, mesmo com o som desligado, e muda brilho, tempo de tela e som. Também mostra a versão do
sistema e [atualiza o T-Deck](OTA.md). Com um aparelho só, o app abre direto na tela dele.

## O que é compartilhado

| Dado | Onde fica no celular | Tempus | T-Deck |
|---|---|---|---|
| Notas | app | 12 mais recentes, até 512 caracteres | até 32 |
| Contatos | app | 10 | todos que couberem |
| Eventos | calendário escolhido no app | próximos | criar e editar |
| Lembretes | calendário Tempus | criar e editar | só leitura |
| Alarmes | app, que também toca | criar os dele | criar e editar; só leitura nos do relógio |

Eventos repetidos e de outros calendários são somente leitura no PDA. O que não
cabe continua no celular; **Celular → Conexão** mostra quantos ficaram de fora.
O celular envia ainda avisos, resposta rápida, chamadas, música, clima com previsão, hora e
fuso. Avisos ficam apenas na RAM do T-Deck.

## Regras quando algo muda

- Mudou de um lado só: vale a mudança.
- Mudou dos dois lados: ficam os dois registros, o do T-Deck com "(T-Deck)" no
  nome. Nos alarmes vale o do T-Deck.
- Apagado de um lado e alterado do outro: a alteração vale e o registro volta.
- Texto aberto para edição não é enviado nem substituído até ser fechado.
- Trocar de celular ou apagar os dados do app não apaga nada no T-Deck: registros
  iguais são reconhecidos pelo conteúdo.

## Protocolo

Linhas de texto sobre o Nordic UART Service, no formato do Bangle.js: o celular
envia `\x10GB({...})\n` e o PDA responde JSON terminado em CRLF. XOFF/XON controlam
o fluxo.

O serviço Bluetooth é aberto; a proteção fica acima dele. A chave é
PBKDF2-HMAC-SHA256 do código (sal `T-Deck PDA`, 4096 rodadas). `pda` e `pda-hi`
trocam 16 bytes aleatórios de cada lado, e a chave da sessão é
HMAC-SHA256(chave, `pda1` + PDA + celular). Tudo depois disso vai em
`{"t":"x","c":contador,"d":base64}` com AES-256-GCM. Mensagens repetidas ou
alteradas são descartadas, e uma conexão que não prova ter o código cai em 15 s.
O código fica na NVS do PDA, fora da cópia exportada para o SD.

Um celular que já usa o T-Deck como teclado divide a mesma conexão entre os dois
usos, com dois cuidados. O Android guarda a lista de serviços de aparelhos pareados:
o app descarta a lista quando o UART não aparece e pergunta de novo. A inscrição nas
respostas continua ligada quando o app volta, sem aviso novo ao PDA: `hal/bluetooth`
lembra quem está inscrito, e um computador pareado só vira "celular" se escrever.

Sincronização: `sync-ask` pede as listas; o PDA manda `manifest` com o que tem e o
que mudou desde o último acordo; o celular decide e usa `get`/`rec` para ler, `ack`
para confirmar, `put` e `del` para mudar e `sync-done` no fim. Um `ack` só leva a
marca do registro quando o conteúdo ficou igual nos dois; sem ela, a próxima lista
corrige a diferença, mesmo que a conexão tenha caído antes do `put`.

SMS: `{"t":"sms","n":1,"tel":"...","msg":"..."}` do PDA, depois do `sim` da pessoa. O
celular responde `{"t":"sms","n":1,"ok":true}` quando a rede aceita todas as partes, ou
`"ok":false` com `why` (`permission`, `number`, `radio`, `unknown`). O PDA não repete o
envio: sem resposta em 2 minutos, ou se a conexão cair, avisa que ficou sem confirmação.
O número e o texto não vão para o registro do app. A permissão de SMS é pedida na tela
do T-Deck no app.

Conversas: o app Mensagens do PDA pede `{"t":"sms-get"}`. O celular manda até 120 mensagens,
da mais nova para a mais antiga, `{"t":"sms-msg","id":9,"tel":"...","me":false,"at":...,"msg":"...","new":true}`,
e termina com `{"t":"sms-end","ok":true}`, ou `ok:false` sem a permissão de ler SMS.
Até a conexão cair, cada mensagem nova segue sozinha. O PDA não grava as conversas.
Os textos vão com os emojis; o relógio continua recebendo a versão em letras.

Ajustes: ao conectar e a cada mudança, o PDA manda `{"t":"cfg","light":12,"off":120,"sound":true}`
(brilho de 1 a 16, segundos até a tela apagar com 0 para nunca, e som). O celular muda
um ou mais com a mesma mensagem, e o PDA responde com o que ficou valendo.

## Testes

- `tests/companion_test.cpp`: JSON, cifra, sincronização, avisos e alarmes.
- `tests/bluetooth_peers_test.cpp`: ligação do celular junto com o teclado.
- `tools/preview/phone_test.h`: telas do PDA.
- `TDeckSmsBoxTest` no app: conversas, mensagens novas e recusa, com uma caixa inventada.
- `TDeckSmsTest` no app: permissão, partes, falha e silêncio, sem enviar SMS real.
- `TDeckLinkTest` no app: conversa com o código real do PDA
  (`build/companion_host.exe`, criado por `tests/run.ps1`), com mudanças
  aleatórias e quedas. Precisa da variável `PDA_HOST` com o caminho do programa.
- Abrir a porta USB com DTR/RTS ligados (padrão do pyserial) reinicia o T-Deck.
- No aparelho: `PDA PHONE` pela USB mostra o estado e confere a cifra.
