# Usando o PDA

O app **Assistente**, incluído no firmware padrão, consulta e cadastra pelos serviços
locais, sem abrir outros apps: **Enter** envia, a bola rola o histórico e **Shift + $**
limpa o chat. Veja [o guia do chat e seus limites](CHAT.md).

Para alertas audíveis, deixe **Ajustes → Som** ligado. **Testar som** emite o
mesmo aviso usado pelo timer e pela agenda. Veja [áudio e diagnóstico](AUDIO.md).

## Navegação

No início, role a bola ou toque para escolher um aplicativo; clique ou Enter abre.
Para ir direto, comece a digitar. A busca mostra aplicativos, contatos,
compromissos e notas; uma conta como `12*(3+4)` já aparece resolvida. As últimas
opções criam uma nota com o texto ou o enviam ao Assistente.

Segure o clique da bola por 700 ms para voltar um nível: o diálogo fecha, o
documento volta à lista e a lista volta ao início. Backspace fora de um campo e a
seta no canto da barra fazem o mesmo. No Bluetooth e no Assistente, segurar a bola
vai direto ao início.

O cartão ao lado do relógio mostra o próximo compromisso, o temporizador em
andamento ou um aviso de salvamento; toque nele para abrir. O número no ícone da
Agenda conta os compromissos de hoje.

No calendário, na planilha e no desenho, a bola move o dia, célula ou cursor.
Em todos os apps, também é possível usar **W** (cima), **A** (esquerda), **S**
(baixo) e **D** (direita), sem Shift. O foco segue a posição dos botões na tela.
No início e nas listas, as letras buscam; Shift+$ libera WASD para mover.
No calendário, **N** cria um compromisso no dia e **H** volta a hoje.
Enter ativa o botão ou abre um campo para escrever. Os diálogos de confirmação
também aceitam WASD e Enter.
Pressione `m` para usar os botões do menu; pressione `m` novamente para retornar
ao conteúdo. Em um campo de texto, clicar a bola encerra a edição e permite
selecionar outro campo ou botão. Clique no campo para voltar a digitar.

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

Abra o app e selecione **Novo**. Notas começam com o cursor no texto; o título
está acima. Digite e use a bola para mover o cursor. Enter adiciona linhas no
texto. Clique para sair da edição; role para selecionar outro campo, **Símbolos**,
**Salvar** ou **Excluir**.

Notas e campos de contato são salvos automaticamente. **Salvar** encerra a edição
e volta à lista. Excluir pede confirmação. Nas listas, digitar filtra os itens.

## Símbolos e português

A paleta **Símbolos** permite escolher `=`, operadores, números e letras como
`á`, `ã`, `ç`, `ê` pela bola. O caractere entra no cursor do último campo usado.
Não é necessário que o teclado físico tenha uma tecla dedicada para esse símbolo.

Composição opcional de pares: `_-` → `=`, `(+` → `[`, `+)` → `]`, `(-` → `<`,
`-)` → `>`, `_#` → `^`, `_/` → barra invertida, `-/` → `%`.
Use Ajustes para desligar se quiser escrever os pares literalmente.

### Emojis

Em qualquer campo de texto (notas, contatos, agenda, SMS, respostas e Assistente),
digite `::` ou toque em 😀. No painel, a bola ou WASD escolhe, **Enter** põe o emoji,
**Espaço** põe e deixa o painel aberto, e **1 a 7** trocam de aba; a primeira guarda os
usados há pouco. Segure a bola ou apague para fechar. Os mais novos que a fonte
aparecem como um contorno, e as bandeiras, como as letras do país.

## Agenda e calendário

Ajuste a hora em **Relógio** antes de usar lembretes. Em **Agenda**, crie um item,
preencha título e início no formato `DD/MM/AAAA HH:MM`. Fim e notas são opcionais.
Use minutos de antecedência no lembrete; `-1` desliga. **Salvar** valida os dados.
Um rascunho com data incompleta permanece salvo para continuar depois, mas só
vira o horário efetivo do evento após confirmar **Salvar**.

O calendário marca dias com eventos usando `*`. A bola move um dia na horizontal
e uma semana na vertical; Enter abre o dia. O botão **Mês** retorna à visão mensal.
Use `m` para acessar mudança de mês e **Hoje**. Agenda e calendário usam os mesmos
eventos. Alarmes mostram um aviso em qualquer app e usam som se habilitado.

## Desenho

Crie um desenho. Role para mover o cursor; clique para alternar caneta ligada ou
cursor livre. Pressione `m` para acessar **Borr.**, **Nome**, **Limpar** e **Lista**.
Touch desenha diretamente. O cursor colorido não faz parte do arquivo salvo.
Para excluir o arquivo, abra **Nome** e selecione **Excluir**. Limpar e excluir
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
é usado. Funções de célula exigem uma planilha.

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

Use **Ajustar hora** para data/hora local. O fuso padrão é UTC−3, alterável em
Ajustes como minutos de diferença de UTC. O relógio não pressupõe conexão de rede.
Cronômetro tem iniciar/pausa e zerar; temporizador recebe duração em minutos.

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
alarmes iguais no T-Deck, no celular e no Tempus. Teclas: `1`-`3` trocam de aba;
em um aviso com resposta, basta começar a escrever; em Música, espaço toca ou
pausa, `N` e `B` trocam a faixa. Numa chamada, a bola escolhe entre atender,
silenciar e recusar; a conversa fica no celular. Veja [ECOSSISTEMA.md](ECOSSISTEMA.md).

### SMS

O app **SMS** mostra as conversas do celular e envia mensagens pelo chip dele.
**N** abre os contatos que têm telefone: digite para buscar, ou digite um número.
Na conversa, **Enter** envia, sem outra confirmação. O balão mostra se saiu.
Para ver as conversas, toque em **Permitir** na tela do T-Deck no app do celular.
Elas ficam só na memória do T-Deck enquanto ele está ligado e voltam do celular
quando o app abre. MMS e conversas RCS não aparecem.

## Cópia em SD

Com um cartão inserido, escolha **Ajustes > Exportar cópia para SD**. Cada
exportação usa uma pasta nova em `/pda-export/copia-N`: inclui estado completo
`.pda`, notas `.txt`, contatos e agenda `.csv`, planilhas com valores `.csv` e
desenhos `.pbm`. O snapshot `.pda` preserva também fórmulas e rascunhos.
Importação de backups externos ainda não tem interface; recuperação automática
usa as duas cópias da flash interna. O PDA funciona sem cartão.
