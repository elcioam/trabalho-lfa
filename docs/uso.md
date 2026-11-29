# Guia de uso

[← Instalação e execução](instalacao.md) · [README principal](../README.md) · [Índice da documentação](README.md) · [Próximo: Fundamentos →](01-fundamentos.md)

## Sumário

1. [Terminal](#terminal)
2. [Interface web](#interface-web)
3. [Operações](#operações)
4. [Exemplos guiados](#exemplos-guiados)
5. [Preparar arquivos próprios](#preparar-arquivos-próprios)

O terminal e a web trabalham com os mesmos três espaços. **AF1** recebe `automato1` do JSON, **AF2** recebe `automato2` quando ele existe e **Resultado** recebe a saída da operação mais recente. O Resultado pode ser usado diretamente em outra operação ou copiado para AF1 ou AF2. **Restaurar** recupera a versão importada daquele espaço.

> [!IMPORTANT]
> Uma importação bem-sucedida substitui os autômatos e limpa o Resultado. Exporte o que quiser guardar antes de importar outro arquivo ou encerrar o programa. Abas abertas no mesmo servidor local compartilham a sessão.

## Terminal

![Menu do terminal com AF1 carregado e opções numeradas de operação, simulação, arquivos e sessão](imagens/terminal-menu.png)

Digite o número da opção e pressione Enter. **0** volta nos submenus e encerra no menu principal. Ao selecionar operandos, os números **1**, **2** e **3** correspondem a AF1, AF2 e Resultado, quando disponíveis (também é possível digitar `AF1`, `AF2`, `RESULT` ou o identificador da operação na API, como `minimize`).

| Opção | Ação | Opção | Ação |
| --- | --- | --- | --- |
| **1** | Ver autômato | **6** | Usar Resultado em AF1 ou AF2 |
| **2** | Fazer operação | **7** | Restaurar original |
| **3** | Testar palavra | **8** | Importar JSON |
| **4** | Testar arquivo TXT | **9** | Ver passo a passo |
| **5** | Exportar JSON | **10** | Alternar logs detalhados |
| **11** | Carregar exemplo | **0** | Sair |

### Primeiro teste no terminal

1. Escolha **11 → 1** para carregar [cadeia.json](../examples/cadeia.json). Use **1 → 1** para ver o tipo, o alfabeto, a descrição e a definição de AF1.
2. Use **3 → 1**, digite `abba` e pressione Enter. O resultado esperado é **ACEITA**. Use **9** para ver o fecho inicial, os símbolos consumidos e o resultado.
3. Repita **3 → 1** com `bbb`, que é **REJEITADA**, e com `az`, que é **INVÁLIDA** devido ao `z`. Para testar λ, pressione Enter com o campo de palavra vazio.
4. Use **4 → 1** e informe `examples/palavras.txt` para testar várias linhas. O terminal lista os vereditos e os totais.

**Importar e exportar.** A opção **8** recebe o caminho de um JSON. A opção **5** pede o espaço e o caminho do arquivo a salvar. Caminhos colados entre aspas simples ou duplas (como em *Copiar como caminho* no Windows ou ao arrastar um arquivo para o terminal) têm as aspas removidas automaticamente. Um arquivo exportado contém `automato1` na raiz e, ao ser importado, volta em AF1. Para executar uma sequência a partir de um arquivo, use o modo `--script`. [Roteiros JSON](04-formato-e-api.md#47-roteiros-no-terminal---script)

## Interface web

### Carregar um autômato e ler o grafo

1. Abra **Arquivos** e escolha **AFN-λ · contém pelo menos um a** para começar com um exemplo. Para usar outro JSON, escolha um arquivo, arraste-o para a área indicada ou use **Colar JSON**. Confirme com **Importar**.
2. Use as abas AF1, AF2 e **Resultado** para selecionar o autômato. Em **Detalhes**, a aba **Dados** mostra estados e transições, e a aba **JSON** mostra a definição. Descrições do arquivo aparecem em **Arquivos** e nos detalhes do autômato.
3. Arraste o grafo para mover a vista e use os controles de zoom ou **Ajustar à tela**. Uma seta que chega de fora indica um estado inicial. O círculo duplo indica um estado final. Durante a execução, o destaque mostra os estados ativos e as transições percorridas. O botão **Sincronizar**, ao lado do status de conexão, consulta a sessão no servidor novamente.

![Painel Arquivos com seleção de JSON e ações de sessão para AF1, AF2 e Resultado](imagens/web-arquivos.jpg)

### Simular uma palavra

1. Selecione o autômato, digite a palavra na barra inferior e clique em **Testar**. Use o botão **λ** para limpar o campo e testar a palavra vazia.
2. Em **Execução**, use o seletor de passos ou os botões para voltar ao início, avançar, retroceder, reproduzir ou pausar. A velocidade de reprodução é ajustável.
3. Abra **Detalhes → Passos** para consultar a mensagem e os estados associados a cada evento. Durante uma operação com vários autômatos, as abas da execução permitem alternar entre as entradas e o resultado.

| Veredito | Significado |
| --- | --- |
| **Aceita** | Após consumir toda a palavra, há pelo menos um estado final ativo. |
| **Rejeitada** | A palavra é válida para o alfabeto e termina sem estado final ativo. |
| **Inválida** | A entrada não pode ser simulada. Por exemplo, `az` contém um símbolo fora do alfabeto `{a, b}`. |

### Testar um arquivo de palavras

Selecione o autômato e use **Testar .txt**. O resumo e os resultados por linha aparecem em **Detalhes → Palavras**. Expanda uma linha inválida para ver o motivo. Clique numa linha válida para executar a simulação individual e acompanhar o rastro.

![Resultados em lote com três palavras aceitas, três rejeitadas e uma linha inválida](imagens/web-teste-em-lote.jpg)

*Resultado de `palavras.txt` em `cadeia.json`. O símbolo `z` da linha inválida está fora do alfabeto.*

### Executar e guardar uma operação

1. Abra **Operações**, escolha a ação e selecione a entrada. Para operações binárias, confira qual é o primeiro e qual é o segundo operando.
2. Leia a pré-condição exibida se a ação estiver bloqueada. Quando a operação estiver disponível, execute-a e abra **Resultado** para ver o novo autômato.
3. Em **Arquivos**, use **Usar resultado** na linha de AF1 ou AF2 para copiar o resultado. Use **Restaurar** se precisar recuperar a versão original do espaço.
4. Use o botão de download da aba ou **Arquivos → Exportar JSON** para salvar o autômato selecionado. Reimporte o arquivo para reutilizá-lo em AF1.

## Operações

Os números abaixo pertencem ao submenu **2 · Fazer operação** do terminal. A web oferece as mesmas ações agrupadas no painel **Operações**.

| Nº | Operação | Entrada exigida | O que produz |
| --- | --- | --- | --- |
| 1 | Unificar estados iniciais | Autômato com múltiplos iniciais | Um novo inicial com transições λ para os antigos. |
| 2 | Remover transições λ | Autômato com transições λ | Transições e finais recalculados pelos fechos-λ. |
| 3 | Converter para AFD | Autômato sem transições λ | AFD completo cujos estados representam subconjuntos de estados da entrada. |
| 4 | Completar AFD | AFD, com segundo operando opcional | AFD completo. Inclui o alfabeto adicional e um estado poço quando faltam transições. |
| 5 | Minimizar AFD | AFD completo | AFD equivalente com o menor número de estados. |
| 6 | União de AFDs | Dois AFDs completos no mesmo alfabeto | AFD que aceita quando pelo menos um aceita. |
| 7 | Interseção | Dois AFDs completos no mesmo alfabeto | AFD que aceita quando ambos aceitam. |
| 8 | Diferença | Dois AFDs completos no mesmo alfabeto | AFD que aceita quando o primeiro aceita e o segundo rejeita. |
| 9 | Complemento | AFD completo | AFD que inverte a aceitação dentro do alfabeto declarado. |
| 10 | União via λ | Dois autômatos disponíveis | AFN-λ que aceita quando pelo menos um dos operandos aceita. Admite alfabetos diferentes. |

Para uma operação de produto com alfabetos diferentes, complete AF1 usando AF2 como **Alfabeto adicional** e copie o Resultado para AF1. Em seguida, complete AF2 usando AF1 e copie o Resultado para AF2. Os dois passam a usar o alfabeto combinado e podem ser usados no produto. [Justificativa e exemplo de completamento](02-algoritmos.md#25-completar-afd-estado-poço-e-alfabeto)

## Exemplos guiados

### Converter um AFN-λ em AFD mínimo

1. Importe [cadeia.json](../examples/cadeia.json) em AF1. Ele tem dois estados iniciais e aceita palavras que contêm pelo menos um `a`.
2. Execute **Unificar estados iniciais** em AF1. No terminal, use **2 → 1 → 1**.
3. Execute **Remover transições λ** no Resultado com **2 → 2 → 3**, depois **Converter para AFD** no Resultado com **2 → 3 → 3**.
4. Execute **Minimizar AFD** no Resultado com **2 → 5 → 3**. O AFD mínimo tem **dois estados**. Teste `abba` e `bbb` no Resultado para conferir aceitação e rejeição.

### Comparar duas linguagens

1. Importe [pares.json](../examples/pares.json). AF1 aceita uma quantidade par de `a` e AF2 aceita palavras que terminam em `b`.
2. Execute **Interseção** com AF1 e AF2. No terminal, use **2 → 7 → 1 → 2**.
3. Teste `b`, `aab` e `ab` no Resultado. Os dois primeiros são aceitos. `ab` tem uma quantidade ímpar de `a` e é rejeitada.
4. Exporte o Resultado, reimporte o JSON e teste novamente em AF1.

### Outros arquivos para experimentar

| Arquivo | O que observar |
| --- | --- |
| [minimizavel.json](../examples/minimizavel.json) | A minimização reduz de quatro para dois estados. Um estado é inalcançável e dois são equivalentes. |
| [termina_ab_afn.json](../examples/termina_ab_afn.json) | A determinização preserva a linguagem das palavras terminadas em `ab`. |
| [termina_bb_redundante.json](../examples/termina_bb_redundante.json) | A minimização permite observar a marcação de pares em mais de uma rodada. |
| [a_par_b_impar.json](../examples/a_par_b_impar.json) | O mesmo JSON define dois autômatos e fornece uma descrição para cada um. |
| [alfabetos_diferentes.json](../examples/alfabetos_diferentes.json) | É possível igualar os alfabetos para usar o produto ou aplicar a união via λ diretamente. |
| [palavras.txt](../examples/palavras.txt) | Contém palavras aceitas, rejeitadas, inválidas e uma linha vazia. |

## Preparar arquivos próprios

Salve **JSON em UTF-8**. Declare `automato1` e, se quiser, `automato2`. Cada autômato tem alfabeto, estados, iniciais, finais e transições. As transições usam `[origem, destino, símbolo]`. No alfabeto, use um caractere ASCII visível por símbolo. O `&` é reservado para representar λ nas transições. O campo opcional `descricao` pertence a cada autômato.

Para o **TXT**, escreva uma palavra por linha em UTF-8. Uma linha vazia testa λ. Se o arquivo termina após a quebra de linha da última palavra, essa quebra por si só não adiciona outro teste. Os espaços são tratados como parte da entrada.

[Exemplo completo de JSON, regras de validação e limites](04-formato-e-api.md)

[← Instalação e execução](instalacao.md) · [Índice da documentação](README.md) · [Próximo: Fundamentos →](01-fundamentos.md)
