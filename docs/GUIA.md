# Usando o PDA

O app **Assistente**, incluído no firmware padrão, consulta e cadastra pelos serviços
locais, sem abrir outros apps: **Enter** envia, a bola rola o histórico e **Shift + $**
limpa o chat. Veja [o guia do chat e seus limites](CHAT.md).

Para alertas audíveis, deixe **Ajustes → Som** ligado. **Testar som** emite o
mesmo aviso usado pelo timer e pela agenda. Veja [áudio e diagnóstico](AUDIO.md).

## Navegação

O início mostra o dia: a hora, o **clima**, o próximo compromisso, a última mensagem
e seus apps favoritos. Role a bola ou toque para escolher; clique ou Enter abre.
**Todos**, ou a barra de espaço, mostra os outros apps. Lá, a barra de espaço (ou um
toque longo) põe ou tira o app do início; cabem quatro favoritos, e um quinto entra
no lugar do mais antigo.

A **moldura grossa** mostra sempre onde você está. Um botão cheio de cor é a ação
principal da tela ou a opção escolhida.

Para ir direto, comece a digitar. A busca mostra aplicativos, contatos,
compromissos e notas; uma conta como `12*(3+4)` já aparece resolvida. As últimas
opções criam uma nota com o texto ou o enviam ao Assistente.

Segure o clique da bola por 700 ms para voltar um nível: o diálogo fecha, o
documento volta à lista e a lista volta ao início. Backspace fora de um campo e a
seta no canto da barra fazem o mesmo. No Bluetooth e no Assistente, segurar a bola
vai direto ao início.

O cartão do compromisso também mostra o temporizador em andamento ou um aviso de
salvamento. O da mensagem mostra a mais nova que você ainda não leu e quantas
conversas esperam; Enter abre a conversa.

Em **Ajustes → Tema**, escolha claro, escuro ou automático, que escurece das 18h às 6h.
A troca automática acontece ao abrir um app ou voltar ao início.

No calendário, na planilha e no desenho, a bola move o dia, célula ou cursor.
Em todos os apps, também é possível usar **W** (cima), **A** (esquerda), **S**
(baixo) e **D** (direita), sem Shift. O foco segue a posição dos botões na tela.
No início e nas listas, as letras buscam; Shift+$ libera WASD para mover.
No calendário, **N** cria um compromisso no dia e **H** volta a hoje.
Enter ativa o botão ou abre um campo para escrever. Os diálogos de confirmação
também aceitam WASD e Enter.
O botão **•••** guarda as ações menos usadas, como **Excluir**, **Nome** e
**Símbolos**. Na planilha e no desenho, `m` abre e fecha esse menu; no calendário,
`m` leva aos botões e volta aos dias. Em um campo de texto, clicar a bola encerra a
edição e permite selecionar outro campo ou botão. Clique no campo para voltar a
digitar.

As telas podem rolar. O foco acompanha o item selecionado para que os botões
fora da área visível continuem acessíveis pela bola.

### Texto, cursor e busca sem a bola

Nos campos abertos, todas as letras escrevem normalmente. **Shift + $** alterna
para o modo **Cursor WASD**, que move o cursor sem inserir essas letras; a mesma
combinação volta à digitação. Enter no modo de cursor encerra a edição para
navegar pelos campos e botões, inclusive em notas com várias linhas. Enter no
modo de texto continua adicionando linhas nas notas e confirmando campos simples.
O rodapé mostra o modo atual. Abrir um campo ou restaurar uma sessão começa em
modo de texto; a escolha temporária de navegação do cursor não é salva.

No início e nas listas, digitar busca imediatamente e o primeiro resultado fica
selecionado para o Enter. **Shift + $** troca para mover com WASD e volta à busca.
Se nada for encontrado em uma lista, **Novo** usa o texto digitado como título.

## Notas e contatos

Abra o app e selecione **Novo**. As notas aparecem em cartões, a mais nova primeiro.
A nota começa com o cursor no texto; o título está acima. Digite e use a bola para
mover o cursor. Enter adiciona linhas no texto. Clique para sair da edição; role
para o emoji, **•••** (símbolos, excluir) ou **Salvar**.

Um contato abre em uma ficha, com **Editar**, **SMS** e **Excluir**.

A **Agenda** mostra em cima o próximo compromisso e quanto falta para ele; abaixo,
os outros por dia: hoje, amanhã, esta semana e depois. A cor separa compromissos
(azul), os do dia todo (verde) e os lembretes do relógio (laranja). Enter abre o
compromisso inteiro, com **Editar** e **Excluir**.

Ajuste a hora em **Relógio** antes de usar lembretes. Em **Agenda**, crie um item,
preencha título e início no formato `DD/MM/AAAA HH:MM`. Fim e notas são opcionais.
Use minutos de antecedência no lembrete; `-1` desliga. **Salvar** valida os dados.
Um rascunho com data incompleta permanece salvo para continuar depois, mas só
vira o horário efetivo do evento após confirmar **Salvar**.

O calendário sublinha os dias com eventos e mostra ao lado os do dia escolhido. A
bola move um dia na horizontal e uma semana na vertical; Enter abre o dia. O botão
**Mês** retorna à visão mensal.
Use `m` para acessar mudança de mês e **Hoje**. Agenda e calendário usam os mesmos
eventos. Alarmes mostram um aviso em qualquer app e usam som se habilitado.

## Desenho

Crie um desenho. Role para mover o cursor; clique para alternar caneta ligada ou
cursor livre. `b` alterna a borracha. Pressione `m` para **Nome**, **Limpar**,
**Excluir** e **Lista**, que mostra os desenhos em miniatura. Touch desenha
diretamente. O cursor colorido não faz parte do arquivo salvo. Limpar e excluir
pedem confirmação. Os traços são salvos automaticamente.

## Planilha e calculadora

Na planilha, crie um arquivo. A bola seleciona células; Enter abre a edição.
Digitar diretamente numa célula inicia um novo conteúdo. Enter confirma o valor
e volta à grade. O rodapé oferece `m` para acessar nome, exclusão e ajuda.
Use `a` para voltar às colunas anteriores, inclusive ao atravessar as páginas da
grade. `d` avança colunas, `w` sobe linhas e `s` desce. Para escrever `w`, `a`, `s`,
`d` ou `m` como primeiro caractere de uma célula, abra sua edição com Enter;
fora da edição, essas letras são comandos de navegação.

Digite números, texto ou fórmulas como `=A1+B1` e `=SUM(A1:A5)`. A grade mostra o
resultado, enquanto a faixa superior mostra o conteúdo original da célula.
Símbolos estão disponíveis no editor. As fórmulas são preservadas ao reiniciar.
Na calculadora, digite a expressão e pressione Enter; o mesmo avaliador aritmético
é usado. As últimas contas ficam na tela até desligar; escolha uma para usá-la de
novo. Funções de célula exigem uma planilha.

## Jogos

Abra **Jogos** no início. Inclui **2048**, **Sokoban**, **Campo Minado**, **Sudoku**
e **Forca** com palavras em português, além de **Batalha Naval**, **Cobrinha**,
**Senha Secreta**, **Caça-palavras** e **Masmorra**. A lista rola com W/S; teclas
1–9 e 0 abrem diretamente os dez jogos.
WASD move, M volta ao menu de jogos e N pede uma nova partida com confirmação.
As dez partidas são salvas separadamente. Na Forca, letras são tentativas,
Enter volta aos jogos e Backspace pede nova palavra; não é preciso digitar acentos.
No Sudoku, Enter alterna os números;
no Campo Minado, Enter abre e F marca bandeira. [Controles completos](JOGOS.md).

## Relógio e bateria

As abas são Relógio, Alarmes, Cronômetro e Timer; as teclas `1` a `4` trocam. A
primeira mostra o próximo alarme. Use **Ajustar** para data/hora local. O fuso padrão é UTC−3, alterável em
Ajustes como minutos de diferença de UTC. O relógio não pressupõe conexão de rede.
Cronômetro tem iniciar/pausa e zerar; o timer tem tempos prontos, e **Outro** recebe a duração em
minutos.

A tela pode apagar por inatividade sem encerrar os apps. A primeira ação apenas
acorda a tela. O aparelho continua funcionando pela bateria se ela estiver
conectada e o interruptor estiver ligado.

Antes de desligar, aguarde `salvo` no rodapé ou selecione **Salvar agora** em
Ajustes. Ao ligar novamente, o PDA restaura o app/documento em uso. Após perda
completa de alimentação, confira a hora; dados salvos permanecem na flash.

### Alarmes

Em **Relógio → Alarmes**, crie com **Novo**, escreva a hora (`7`, `730` ou
`07:30`) e marque os dias. Sem dia marcado, toca uma vez. O alarme toca por até
cinco minutos com o PDA ligado, mesmo com a tela apagada.

## Celular e relógio

O app **Celular** liga o PDA ao Gadgetbridge e deixa notas, contatos, agenda e
alarmes iguais no T-Deck, no celular e no Tempus. Teclas: `1` e `2` trocam entre
Música e Conexão; em Música, espaço toca ou pausa, `N` e `B` trocam a faixa. Numa
chamada, a bola escolhe entre atender, silenciar e recusar; a conversa fica no
celular. Veja [ECOSSISTEMA.md](ECOSSISTEMA.md).

### Clima

O cartão ao lado da hora mostra a temperatura, a máxima e a mínima, e abre o app
**Clima**: agora, as próximas horas e os próximos dias, com máxima, mínima e
chance de chuva, além de vento, umidade, UV e horários do sol. A bola para os
lados anda pelas horas; para cima e para baixo, pela página. **R** pede uma
leitura nova.

A previsão vem do celular a cada meia hora, pela localização aproximada dele.
Se o app pedir a localização, toque em **Clima** na tela do Tempus no celular. A
última previsão fica guardada: longe do celular, a temperatura de agora passa a
ser a prevista para a hora.

### Mensagens

O app **Mensagens** junta WhatsApp, SMS e os outros avisos do celular em uma lista, da
mais nova para a mais antiga. A cor mostra o app, a bolinha marca o que falta ler e
os avisos da mesma conversa ficam juntos. Em um aviso com resposta, basta começar a
escrever. **Limpar avisos** tira todos daqui e do celular; os SMS ficam.

**N** escreve um SMS, enviado pelo chip do celular: abre os contatos que têm telefone;
digite para buscar, ou digite um número. Na conversa de SMS, **Enter** envia, sem outra
confirmação. O balão mostra se saiu. Para ver os SMS, toque em **Permitir** na tela do
T-Deck no app do celular.
Elas ficam só na memória do T-Deck enquanto ele está ligado e voltam do celular
quando o app abre. MMS e conversas RCS não aparecem.

## Cópia em SD

Com um cartão inserido, escolha **Ajustes > Exportar cópia para SD**. Cada
exportação usa uma pasta nova em `/pda-export/copia-N`: inclui estado completo
`.pda`, notas `.txt`, contatos e agenda `.csv`, planilhas com valores `.csv` e
desenhos `.pbm`. O snapshot `.pda` preserva também fórmulas e rascunhos.
Importação de backups externos ainda não tem interface; recuperação automática
usa as duas cópias da flash interna. O PDA funciona sem cartão.
