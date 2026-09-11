# Trabalho — Manipulador de Autômatos Finitos

## Visão geral

Este trabalho consiste no desenvolvimento de um programa capaz de receber a descrição de um ou, no máximo, dois autômatos por meio de um arquivo JSON e disponibilizar um conjunto de operações sobre esses autômatos.

O sistema será dividido em duas partes: um **motor de autômatos implementado integralmente em C** e uma **interface web implementada em React**. O motor em C será a única fonte de verdade do programa: toda validação, representação, conversão, minimização, teste de palavras, operação entre autômatos e exportação será executada nele.

O React terá somente a responsabilidade de oferecer uma experiência visual e interativa. Ele enviará comandos ao motor, receberá dados em JSON e exibirá autômatos, transições, mensagens, resultados e o progresso das operações. Nenhuma regra ou algoritmo de autômatos será implementado no navegador.

---

## Arquitetura técnica escolhida

### Opção recomendada: executável C com API HTTP/JSON local embutida

A opção mais simples e viável para cumprir as restrições é transformar o próprio programa em C em um servidor HTTP local. Dessa forma, não será necessário um backend em JavaScript para iniciar ou repassar chamadas ao motor. A biblioteca escolhida para essa camada será o [CivetWeb](https://github.com/civetweb/civetweb), usada somente para comunicação web.

```text
Usuário
   |
   v
Interface React
   |  HTTP/JSON para comandos e dados
   v
Executável do motor em C
   |
   +--> camada de comunicação web (CivetWeb)
   +--> camada JSON (cJSON)
   +--> motor de autômatos em C puro
```

O executável em C deverá:

- iniciar um servidor local, preferencialmente ligado a `127.0.0.1`;
- receber requisições HTTP da interface React;
- interpretar e gerar JSON usando exclusivamente a biblioteca escolhida para JSON;
- executar todas as operações usando apenas estruturas, funções e algoritmos desenvolvidos em C;
- devolver o estado completo dos autômatos e os resultados para a interface;
- gerar um rastro detalhado das etapas calculadas, para que a interface possa animá-las;
- imprimir no console cada etapa relevante executada pelo motor;
- opcionalmente servir os arquivos compilados do React no modo de entrega.

Em desenvolvimento, o React poderá ser executado pelo servidor de desenvolvimento do Vite e encaminhar as chamadas `/api` para o servidor C. Em uma versão de entrega, o build do React poderá ser servido pelo próprio executável C. Em ambos os casos, o navegador nunca executará o motor nem iniciará processos diretamente.

### Bibliotecas permitidas

| Parte | Escolha | Uso permitido |
|---|---|---|
| Motor | Biblioteca padrão da linguagem C | Memória, arquivos, strings, entrada/saída, estruturas e algoritmos do trabalho |
| JSON | [cJSON](https://github.com/DaveGamble/cJSON) | Apenas leitura, validação estrutural e serialização dos dados JSON |
| Comunicação web | [CivetWeb](https://github.com/civetweb/civetweb) | Apenas servidor HTTP local, endpoints JSON e, se necessário, entrega dos arquivos estáticos |
| Interface | React + Vite | Componentes, formulários, tabelas, visualização, animações e comunicação com a API |

O cJSON e o CivetWeb não poderão conter regras de autômatos. Também não será utilizada nenhuma biblioteca de AFN, AFN-λ, AFD, minimização, teoria da computação ou algoritmo equivalente. Todos esses algoritmos deverão ser escritos com a base da linguagem C.

### Divisão obrigatória de responsabilidades

#### Motor em C

- representar `AF1`, `AF2` e `AF Resultado`;
- carregar e validar o JSON;
- executar todas as conversões e operações;
- testar palavras pelo terminal, por arquivo e pela interface web;
- controlar memória e descartar estruturas corretamente;
- produzir o estado e o rastro necessários para a interface;
- registrar no console as etapas executadas e seus resultados;
- exportar os autômatos em JSON.

#### Interface em React

- permitir o carregamento de arquivos e a seleção de operações;
- enviar requisições para o programa em C;
- exibir estados, alfabeto, transições, autômatos e mensagens de erro;
- desenhar o grafo e animar o rastro recebido do motor;
- apresentar o resultado de testes de palavras;
- manter somente estado visual e de comunicação.

O React poderá calcular dimensões, posições, filtros visuais, temporização e animações necessárias para desenhar a tela. Porém, ele não poderá decidir se uma palavra é aceita, criar transições, descobrir estados alcançáveis, converter autômatos, minimizar, complementar ou realizar união, interseção e subtração. Esses dados deverão vir prontos do C.

### Comunicação entre React e C

O contrato inicial da API será baseado em JSON:

| Método | Rota | Responsabilidade |
|---|---|---|
| `POST` | `/api/import` | Carregar e validar `automato1` e, opcionalmente, `automato2` |
| `GET` | `/api/state` | Obter `AF1`, `AF2`, `AF Resultado` e o estado atual do motor |
| `POST` | `/api/operation` | Executar uma conversão ou operação entre autômatos |
| `POST` | `/api/word-test` | Testar uma palavra em um autômato escolhido |
| `POST` | `/api/file-test` | Testar as palavras recebidas de um arquivo `.txt` |
| `POST` | `/api/export` | Solicitar a exportação de um ou mais autômatos |

Exemplo conceitual de uma solicitação de operação:

```json
{
  "operation": "union",
  "source1": "AF1",
  "source2": "AF2"
}
```

Exemplo conceitual da resposta de um teste de palavra enviada pelo C:

```json
{
  "accepted": true,
  "word": "abba",
  "automato": "AF1",
  "trace": [
    {"step": 0, "symbol": "a", "from": ["q0"], "to": ["q1"]},
    {"step": 1, "symbol": "b", "from": ["q1"], "to": ["q2"]}
  ]
}
```

O campo `trace` será produzido pelo C. No caso de um AFD, ele poderá mostrar um caminho único; no caso de um AFN ou AFN-λ, deverá representar os estados e transições ativos em cada etapa. O React somente consumirá esse rastro para mostrar a palavra avançando, chegando aos estados e parando no resultado final.

O contrato poderá receber ajustes durante a implementação, mas a regra não muda: requisições e respostas transportarão dados; o C decidirá, calculará e registrará o comportamento do programa.

### Visualização de palavras e operações

Quando o usuário digitar uma palavra na interface, o React deverá enviá-la integralmente para `POST /api/word-test`. O motor em C será responsável por:

- verificar se a palavra é válida para o alfabeto;
- processar cada símbolo no autômato selecionado;
- calcular os estados e transições alcançados;
- montar o `trace` completo da execução;
- informar se a palavra foi aceita ou rejeitada;
- imprimir todas essas etapas no console.

Depois de receber a resposta, o React poderá:

- mostrar a palavra separada em símbolos;
- destacar o símbolo atualmente processado;
- mover uma representação visual pelas transições retornadas;
- destacar os estados ativos em cada passo;
- parar no estado ou conjunto de estados final;
- apresentar `ACEITA` ou `REJEITADA` conforme o resultado calculado pelo C.

O mesmo princípio será aplicado às conversões e operações entre autômatos: o C produzirá os estados, transições e etapas; o React apenas exibirá e animará essas informações.

### Console do motor em C

O console será uma parte obrigatória da demonstração. Cada requisição recebida pela interface deverá gerar registros no programa em C, por exemplo:

```text
[HTTP] POST /api/word-test
[CJSON] Requisição lida com sucesso
[MOTOR] Autômato selecionado: AF1
[MOTOR] Palavra recebida: abba
[MOTOR] Passo 1: símbolo 'a' | estados atuais: {q0} | próximos: {q1}
[MOTOR] Passo 2: símbolo 'b' | estados atuais: {q1} | próximos: {q2}
[MOTOR] Resultado: ACEITA
```

As mensagens deverão ser geradas por funções de log em C, usando a saída padrão ou a saída de erro. O JavaScript não poderá montar, alterar ou simular esses logs para aparentar que o processamento ocorreu no C.

### Modos de execução previstos

Os nomes dos executáveis e parâmetros abaixo são uma proposta para orientar a implementação:

```text
# Uso acadêmico pelo terminal
<programa-c> --cli entrada.json

# Uso com a interface web durante a entrega
<programa-c> --server --port 8080 --web ./frontend/dist
```

No desenvolvimento, o Vite poderá executar a interface em uma porta própria e encaminhar `/api` para `http://127.0.0.1:8080`. Na entrega, o React será compilado para arquivos estáticos e o CivetWeb poderá servi-los pelo próprio programa em C. Essa configuração mantém a mesma origem para a interface e a API, reduzindo problemas de CORS e eliminando a necessidade de um servidor Node.js em produção.

---

## Objetivo geral

O programa deverá:

- receber um arquivo JSON contendo **1 ou 2 autômatos**;
- validar as informações recebidas;
- manter os autômatos necessários disponíveis durante a execução;
- permitir que o usuário escolha uma operação;
- gerar um novo autômato quando a operação produzir um resultado;
- permitir testes de palavras;
- permitir exportar os autômatos disponíveis ao final das operações;
- disponibilizar as mesmas funcionalidades pelo terminal e pela interface React;
- mostrar visualmente as etapas relevantes de cada operação sem mover seu processamento para o navegador.

---

# 1. Entrada dos autômatos

## 1.1 Quantidade de autômatos

O arquivo de entrada poderá conter:

- `automato1` — obrigatório;
- `automato2` — opcional.

O programa deverá aceitar **no máximo dois autômatos de entrada**.

### Tarefas

- [ ] Ler o arquivo de entrada.
- [ ] Identificar se existe apenas `automato1` ou se existem `automato1` e `automato2`.
- [ ] Impedir a utilização de mais de dois autômatos de entrada.
- [ ] Informar claramente caso o arquivo não contenha nenhum autômato válido.
- [ ] Informar claramente quando uma operação exigir dois autômatos, mas apenas um tiver sido fornecido.

---

## 1.2 Estrutura do JSON de entrada

O arquivo de entrada deverá seguir uma estrutura fixa para que o programa consiga identificar e carregar os autômatos.

As chaves definidas para cada autômato serão:

- `alfabeto`
- `estados`
- `estados-finais`
- `estados-iniciais`
- `transicoes`

Todos os conjuntos serão representados como listas. Portanto, quando existirem vários estados iniciais ou finais, eles serão separados por vírgulas dentro da respectiva lista.

Exemplo:

```json
"estados-iniciais": ["q0", "q1"],
"estados-finais": ["q2", "q3"]
```

O símbolo especial utilizado para representar uma transição vazia será:

```text
&
```

O `&` poderá aparecer no terceiro campo de uma transição, mas **não fará parte do alfabeto do autômato**.

Cada transição será representada por três valores, nesta ordem:

```text
["estado-origem", "estado-destino", "simbolo"]
```

Exemplo:

```json
["q0", "q1", "a"]
```

Para uma transição vazia:

```json
["q1", "q2", "&"]
```

---

## 1.3 JSON com um autômato

Quando houver somente um autômato, o arquivo deverá possuir apenas `automato1`.

```json
{
  "automato1": {
    "alfabeto": ["a", "b"],
    "estados": ["q0", "q1", "q2"],
    "estados-finais": ["q2"],
    "estados-iniciais": ["q0"],
    "transicoes": [
      ["q0", "q0", "a"],
      ["q0", "q0", "b"],
      ["q0", "q1", "a"],
      ["q1", "q2", "b"],
      ["q1", "q2", "&"]
    ]
  }
}
```

Neste exemplo:

- o alfabeto é `{a, b}`;
- os estados são `{q0, q1, q2}`;
- `q0` é o estado inicial;
- `q2` é o estado final;
- `&` representa uma transição vazia.

---

## 1.4 JSON com dois autômatos

Quando uma operação necessitar de dois autômatos, o mesmo arquivo poderá conter `automato1` e `automato2`.

```json
{
  "automato1": {
    "alfabeto": ["a", "b"],
    "estados": ["q0", "q1", "q2"],
    "estados-finais": ["q2"],
    "estados-iniciais": ["q0"],
    "transicoes": [
      ["q0", "q0", "a"],
      ["q0", "q1", "b"],
      ["q1", "q2", "a"]
    ]
  },

  "automato2": {
    "alfabeto": ["a", "b"],
    "estados": ["p0", "p1"],
    "estados-finais": ["p1"],
    "estados-iniciais": ["p0"],
    "transicoes": [
      ["p0", "p1", "a"],
      ["p1", "p1", "b"]
    ]
  }
}
```

`automato2` é opcional. O arquivo de entrada não poderá possuir `automato3` ou qualquer terceiro autômato.

---

## 1.5 Exemplo com múltiplos estados iniciais e finais

Quando um autômato possuir mais de um estado inicial ou mais de um estado final, os estados deverão aparecer separados por vírgula dentro das listas correspondentes.

```json
{
  "automato1": {
    "alfabeto": ["a", "b"],
    "estados": ["q0", "q1", "q2", "q3"],
    "estados-finais": ["q2", "q3"],
    "estados-iniciais": ["q0", "q1"],
    "transicoes": [
      ["q0", "q2", "a"],
      ["q1", "q3", "b"],
      ["q2", "q3", "&"]
    ]
  }
}
```

---

## 1.6 Regras de validação do JSON

### Tarefas

- [ ] Fazer o parse e a serialização usando somente o cJSON.
- [ ] Verificar se existe a chave `automato1`.
- [ ] Verificar se existe, no máximo, a chave opcional `automato2`.
- [ ] Rejeitar arquivos que tentem declarar um terceiro autômato.
- [ ] Verificar se `alfabeto` foi informado.
- [ ] Verificar se `estados` foi informado.
- [ ] Verificar se `estados-iniciais` foi informado e possui ao menos um estado.
- [ ] Verificar se `estados-finais` foi informado.
- [ ] Verificar se todos os estados iniciais pertencem a `estados`.
- [ ] Verificar se todos os estados finais pertencem a `estados`.
- [ ] Verificar se cada transição possui exatamente três elementos.
- [ ] Interpretar cada transição como `[origem, destino, símbolo]`.
- [ ] Verificar se o estado de origem de cada transição existe.
- [ ] Verificar se o estado de destino de cada transição existe.
- [ ] Verificar se o símbolo da transição pertence ao alfabeto ou é `&`.
- [ ] Não exigir que `&` esteja presente em `alfabeto`.
- [ ] Informar claramente qualquer inconsistência encontrada no arquivo.

---

## 1.7 Integração com a interface web

A entrada poderá chegar ao motor pelo arquivo local, pelo terminal ou pela API HTTP. Independentemente da origem, o conteúdo deverá passar pelas mesmas funções de leitura e validação em C. A interface React não poderá validar regras semânticas por conta própria e depois enviar um resultado pronto.

### Tarefas

- [ ] Reutilizar no servidor web as mesmas funções do motor usadas pelo modo terminal.
- [ ] Receber corpos de requisição JSON no servidor C.
- [ ] Devolver respostas JSON com sucesso, resultado ou erro detalhado.
- [ ] Não executar algoritmos de autômatos em JavaScript/TypeScript.
- [ ] Definir mensagens de erro consistentes para o terminal e para a interface.

---

# 2. Gerenciamento dos autômatos durante a execução

De acordo com a orientação apresentada em sala, o programa deverá trabalhar mantendo separadamente os autômatos necessários para as operações.

## Autômatos mantidos

- `AF1` — primeiro autômato carregado;
- `AF2` — segundo autômato carregado, quando existir;
- `AF Resultado` — autômato produzido pela operação realizada.

### Comportamento esperado

```text
AF1
AF2
AF Resultado
```

O resultado de uma operação deverá ser mantido separadamente dos autômatos originais.

## 2.1 Fonte única do processamento

Os autômatos e seus resultados existirão somente na memória do motor em C. O React poderá manter uma cópia para renderização, mas essa cópia será descartável e nunca terá autoridade para alterar o resultado de uma operação.

O fluxo obrigatório será:

```text
React envia comando
        |
        v
C valida a requisição
        |
        v
C executa o algoritmo
        |
        v
C atualiza AF Resultado e envia JSON/eventos
        |
        v
React atualiza a visualização
```

Se a página for recarregada, o React deverá consultar `GET /api/state` para reconstruir a tela a partir do estado real mantido pelo C.

### Tarefas

- [ ] Manter `AF1` disponível enquanto ele ainda for necessário.
- [ ] Manter `AF2` disponível quando o arquivo possuir dois autômatos.
- [ ] Reservar um espaço lógico separado para o `AF Resultado`.
- [ ] Evitar perder `AF1` ou `AF2` quando uma operação gerar um novo autômato.
- [ ] Substituir o `AF Resultado` anterior quando uma nova operação produzir outro resultado, caso esse seja o comportamento definido para o trabalho.
- [ ] Garantir que todos os autômatos mantidos pelo programa possam ser corretamente encerrados/descartados ao final da execução.
- [ ] Garantir que resultados intermediários que deixarem de ser necessários também sejam descartados corretamente.

> A política exata para reutilizar o `AF Resultado` em novas operações ainda precisa ser confirmada.

---

# 3. Menu principal de operações

Após carregar e validar o arquivo de entrada, o programa deverá apresentar ao usuário as operações disponíveis.

## Operações previstas

1. Converter autômato com múltiplos estados iniciais para AFN-λ.
2. Converter AFN-λ para AFN.
3. Converter AFN para AFD.
4. Minimizar AFD.
5. Testar palavras.
6. Realizar união de autômatos.
7. Realizar interseção de autômatos.
8. Realizar subtração de autômatos.
9. Realizar complemento de autômato.
10. Exportar autômatos.

### Tarefas gerais do menu

- [ ] Exibir todas as operações disponíveis.
- [ ] Permitir ao usuário selecionar uma operação.
- [ ] Verificar se a operação escolhida pode ser realizada com os autômatos disponíveis.
- [ ] Informar quando uma operação exigir dois autômatos.
- [ ] Informar quando uma operação exigir um tipo específico de autômato.
- [ ] Permitir que o usuário realize novas operações sem precisar reiniciar o programa, caso esse comportamento faça parte da especificação final.
- [ ] Exibir mensagens claras de sucesso ou erro ao final de cada operação.

---

# 4. Conversão de múltiplos estados iniciais para AFN-λ

Esta operação deverá tratar um autômato que possua mais de um estado inicial.

A ideia apresentada em sala é criar um **novo estado inicial** e conectá-lo, por transições `&`, aos estados que originalmente eram iniciais.

## Resultado esperado

Antes:

```text
Inicial 1
Inicial 2
Inicial 3
...
```

Depois:

```text
          λ -> Inicial 1
Novo I -- λ -> Inicial 2
          λ -> Inicial 3
```

O novo estado passa a ser o estado inicial do autômato resultante.

### Tarefas

- [ ] Identificar todos os estados iniciais do autômato.
- [ ] Verificar se realmente existem múltiplos estados iniciais.
- [ ] Criar conceitualmente um novo estado inicial.
- [ ] Garantir que o nome do novo estado não entre em conflito com estados já existentes.
- [ ] Criar uma transição `&` do novo estado inicial para cada estado que originalmente era inicial.
- [ ] Retirar dos estados antigos a condição de estado inicial.
- [ ] Definir apenas o novo estado como inicial.
- [ ] Preservar os estados finais existentes.
- [ ] Preservar todas as transições originais.
- [ ] Gerar o novo autômato em `AF Resultado`.
- [ ] Permitir que o resultado seja posteriormente exportado.

---

# 5. Conversão de AFN-λ para AFN

Esta operação deverá receber um autômato que possua transições `&` e gerar um AFN equivalente sem transições `&`.

### Tarefas

- [ ] Verificar se o autômato selecionado possui transições `&`.
- [ ] Identificar os efeitos das transições `&` sobre os estados alcançáveis.
- [ ] Fazer com que o comportamento permitido pelas transições `&` continue existindo no autômato resultante.
- [ ] Ajustar as transições necessárias.
- [ ] Ajustar os estados finais quando a remoção das transições `&` alterar a possibilidade de aceitação.
- [ ] Remover as transições `&` do resultado.
- [ ] Preservar a linguagem reconhecida pelo autômato original.
- [ ] Gerar o novo autômato em `AF Resultado`.
- [ ] Permitir a exportação do resultado.

---

# 6. Conversão de AFN para AFD

Esta operação deverá transformar um autômato finito não determinístico em um autômato finito determinístico equivalente.

### Tarefas

- [ ] Verificar se o autômato selecionado é adequado para a conversão.
- [ ] Considerar todas as possibilidades de estados que podem ser alcançados para cada símbolo.
- [ ] Criar os estados necessários no autômato determinístico resultante.
- [ ] Determinar corretamente o estado inicial do novo autômato.
- [ ] Determinar corretamente os estados finais.
- [ ] Criar transições determinísticas para os símbolos do alfabeto.
- [ ] Garantir que o resultado reconheça a mesma linguagem do AFN original.
- [ ] Gerar o AFD em `AF Resultado`.
- [ ] Permitir a exportação do resultado.

---

# 7. Minimização de AFD

Esta operação deverá receber um AFD e produzir um AFD equivalente com a menor quantidade possível de estados, de acordo com os critérios utilizados na disciplina.

### Tarefas

- [ ] Verificar se o autômato selecionado é um AFD.
- [ ] Identificar estados que não influenciam o reconhecimento da linguagem.
- [ ] Identificar estados equivalentes.
- [ ] Agrupar ou eliminar estados quando permitido.
- [ ] Atualizar as transições do autômato resultante.
- [ ] Preservar corretamente o estado inicial.
- [ ] Preservar corretamente os estados finais.
- [ ] Garantir que a linguagem reconhecida permaneça a mesma.
- [ ] Gerar o autômato minimizado em `AF Resultado`.
- [ ] Permitir a exportação do resultado.

---

# 8. Teste de palavras

O programa deverá permitir verificar se determinadas palavras são aceitas ou rejeitadas por um autômato.

De acordo com o planejamento apresentado em sala, o teste deverá poder ocorrer de duas maneiras:

- entrada da palavra pelo terminal;
- leitura de palavras por arquivo `.txt`;
- digitação da palavra na interface React, sempre processada pelo motor em C.

---

## 8.1 Teste pelo terminal

### Tarefas

- [ ] Permitir selecionar qual autômato será utilizado no teste.
- [ ] Solicitar uma palavra ao usuário.
- [ ] Verificar se os símbolos da palavra pertencem ao alfabeto do autômato.
- [ ] Processar a palavra no autômato selecionado.
- [ ] Informar se a palavra foi aceita ou rejeitada.
- [ ] Permitir novos testes, caso previsto no fluxo do programa.

### Saída mínima esperada

```text
Palavra: ______
Resultado: ACEITA / REJEITADA
```

---

## 8.2 Teste por arquivo `.txt`

### Tarefas

- [ ] Permitir informar um arquivo contendo palavras para teste.
- [ ] Ler todas as palavras válidas presentes no arquivo.
- [ ] Testar cada palavra separadamente.
- [ ] Informar o resultado de cada palavra.
- [ ] Tratar linhas vazias conforme regra definida para o trabalho.
- [ ] Informar palavras que contenham símbolos inválidos.
- [ ] Apresentar os resultados de forma organizada.

### Formato conceitual da saída

```text
palavra1 -> ACEITA
palavra2 -> REJEITADA
palavra3 -> ACEITA
```

---

## 8.3 Teste pela interface React

### Tarefas

- [ ] Permitir selecionar `AF1`, `AF2` ou `AF Resultado`, quando disponíveis.
- [ ] Permitir digitar uma palavra na interface.
- [ ] Enviar a palavra para `POST /api/word-test` sem realizar o teste no JavaScript.
- [ ] Receber do C o resultado e o `trace` da execução.
- [ ] Exibir os símbolos da palavra em ordem.
- [ ] Animar a passagem da palavra pelas transições calculadas pelo C.
- [ ] Destacar os estados ativos em cada etapa.
- [ ] Parar a animação no resultado final e informar `ACEITA` ou `REJEITADA`.
- [ ] Exibir mensagens de erro produzidas pelo C para palavras inválidas.

O tempo da animação e a atualização dos componentes poderão ser controlados pelo React. A aceitação, os estados alcançados, as transições percorridas e o resultado final deverão ser calculados exclusivamente pelo C.

---

# 9. União de autômatos

Esta operação deverá utilizar **dois autômatos**, `AF1` e `AF2`.

O resultado deverá reconhecer todas as palavras reconhecidas por pelo menos um dos dois autômatos.

```text
L(AF Resultado) = L(AF1) ∪ L(AF2)
```

### Tarefas

- [ ] Verificar se existem dois autômatos carregados.
- [ ] Verificar a compatibilidade necessária entre os dois autômatos.
- [ ] Construir um novo autômato representando a união.
- [ ] Definir corretamente o estado inicial do resultado.
- [ ] Definir corretamente os estados finais.
- [ ] Definir corretamente as transições.
- [ ] Garantir que palavras aceitas por `AF1` ou por `AF2` sejam aceitas pelo resultado.
- [ ] Gerar o novo autômato em `AF Resultado`.
- [ ] Permitir a exportação do resultado.

---

# 10. Interseção de autômatos

Esta operação deverá utilizar **dois autômatos**, `AF1` e `AF2`.

O resultado deverá reconhecer apenas as palavras reconhecidas pelos dois autômatos simultaneamente.

```text
L(AF Resultado) = L(AF1) ∩ L(AF2)
```

### Tarefas

- [ ] Verificar se existem dois autômatos carregados.
- [ ] Verificar a compatibilidade necessária entre os dois autômatos.
- [ ] Construir um novo autômato representando a interseção.
- [ ] Definir corretamente o estado inicial.
- [ ] Definir corretamente os estados finais.
- [ ] Definir corretamente as transições.
- [ ] Garantir que somente palavras aceitas pelos dois autômatos sejam aceitas pelo resultado.
- [ ] Gerar o novo autômato em `AF Resultado`.
- [ ] Permitir a exportação do resultado.

---

# 11. Subtração de autômatos

Esta operação deverá utilizar **dois autômatos**, `AF1` e `AF2`.

O resultado deverá reconhecer as palavras pertencentes à linguagem do primeiro autômato, mas não à linguagem do segundo.

```text
L(AF Resultado) = L(AF1) - L(AF2)
```

### Tarefas

- [ ] Verificar se existem dois autômatos carregados.
- [ ] Definir claramente a ordem da operação: `AF1 - AF2`.
- [ ] Verificar a compatibilidade necessária entre os autômatos.
- [ ] Construir o autômato correspondente à diferença entre as linguagens.
- [ ] Definir corretamente o estado inicial.
- [ ] Definir corretamente os estados finais.
- [ ] Definir corretamente as transições.
- [ ] Garantir que palavras aceitas por `AF1` e não aceitas por `AF2` sejam aceitas no resultado.
- [ ] Gerar o novo autômato em `AF Resultado`.
- [ ] Permitir a exportação do resultado.

---

# 12. Complemento de autômato

Esta operação utilizará apenas **um autômato**.

O resultado deverá reconhecer as palavras que não pertencem à linguagem do autômato original, considerando o alfabeto utilizado.

```text
L(AF Resultado) = complemento de L(AF1)
```

### Tarefas

- [ ] Permitir selecionar o autômato que será complementado.
- [ ] Verificar se o autômato atende às condições necessárias para realizar o complemento.
- [ ] Garantir que o autômato possua comportamento definido para todos os símbolos necessários.
- [ ] Alterar a condição de aceitação dos estados conforme necessário.
- [ ] Preservar o alfabeto.
- [ ] Preservar o comportamento estrutural necessário.
- [ ] Garantir que palavras anteriormente aceitas passem a ser rejeitadas e vice-versa, dentro do universo considerado.
- [ ] Gerar o complemento em `AF Resultado`.
- [ ] Permitir a exportação do resultado.

---

# 13. Exportação dos autômatos

O programa deverá permitir exportar os autômatos disponíveis.

### Autômatos potencialmente exportáveis

- `AF1`;
- `AF2`, quando existir;
- `AF Resultado`, quando existir.

### Tarefas

- [ ] Permitir ao usuário escolher qual autômato deseja exportar.
- [ ] Permitir exportar mais de um autômato quando necessário.
- [ ] Gerar a saída seguindo o formato JSON definido para o trabalho.
- [ ] Incluir alfabeto, estados, estado(s) inicial(is), estado(s) final(is) e transições.
- [ ] Garantir que o arquivo exportado possa ser utilizado novamente como entrada do programa.
- [ ] Informar ao usuário quando a exportação for concluída.
- [ ] Impedir a exportação de um `AF Resultado` inexistente.

---

# 14. Regras para operações com um ou dois autômatos

## Operações que utilizam apenas um autômato

- conversão de múltiplos estados iniciais para AFN-λ;
- conversão de AFN-λ para AFN;
- conversão de AFN para AFD;
- minimização de AFD;
- teste de palavras;
- complemento.

## Operações que exigem dois autômatos

- união;
- interseção;
- subtração.

### Tarefas

- [ ] Bloquear operações binárias quando `AF2` não existir.
- [ ] Permitir escolher entre `AF1`, `AF2` e `AF Resultado` nas operações de um autômato, caso isso faça parte da especificação.
- [ ] Definir se `AF Resultado` poderá participar de uma nova operação.
- [ ] Definir se uma operação com dois autômatos poderá utilizar `AF Resultado` junto com `AF1` ou `AF2`.

---

# 15. Tratamento de erros e situações inválidas

O programa deverá evitar encerrar de forma inesperada quando receber dados incorretos.

### Situações que deverão ser tratadas

- [ ] arquivo de entrada inexistente;
- [ ] arquivo de entrada vazio;
- [ ] JSON inválido;
- [ ] ausência de `automato1`;
- [ ] presença de mais de dois autômatos;
- [ ] campos obrigatórios ausentes;
- [ ] estado inicial inexistente;
- [ ] estado final inexistente;
- [ ] transição utilizando estado não declarado;
- [ ] transição utilizando símbolo inválido;
- [ ] operação incompatível com o tipo do autômato;
- [ ] operação de dois autômatos sem `AF2`;
- [ ] tentativa de minimizar um autômato que não seja AFD;
- [ ] tentativa de converter AFN-λ quando não existirem transições `&`;
- [ ] palavra contendo símbolo fora do alfabeto;
- [ ] arquivo de palavras inexistente ou inválido;
- [ ] tentativa de exportar um resultado inexistente;
- [ ] opção de menu inválida.

---

# 16. Fluxo geral esperado do programa

```text
INÍCIO
  |
  v
Receber arquivo JSON
  |
  v
Validar conteúdo
  |
  v
Carregar AF1 e, opcionalmente, AF2
  |
  v
Apresentar menu
  |
  +--> Conversões
  |
  +--> Minimização
  |
  +--> Teste de palavras
  |
  +--> União / Interseção / Subtração
  |
  +--> Complemento
  |
  +--> Exportação
  |
  v
Quando houver operação que gere autômato:
armazenar em AF Resultado
  |
  v
Continuar ou encerrar
  |
  v
Liberar/descartar os autômatos mantidos
  |
  v
FIM
```

---

# 17. Plano de implementação por etapas

## Etapa 1 — Base do motor em C, entrada e validação

- [x] Definir o formato do JSON.
- [ ] Criar o executável do motor usando C.
- [ ] Integrar somente cJSON para leitura e escrita de JSON.
- [ ] Separar a camada de comunicação da camada de algoritmos.
- [ ] Receber um ou dois autômatos.
- [ ] Validar todos os campos.
- [ ] Manter `AF1` e `AF2` disponíveis para uso.

## Etapa 2 — Operações básicas com um autômato

- [ ] Conversão de múltiplos estados iniciais para AFN-λ.
- [ ] Conversão de AFN-λ para AFN.
- [ ] Conversão de AFN para AFD.
- [ ] Minimização de AFD.
- [ ] Complemento.

## Etapa 3 — Teste de palavras

- [ ] Teste por terminal.
- [ ] Teste por arquivo `.txt`.
- [ ] Exibição organizada dos resultados.

## Etapa 4 — Operações com dois autômatos

- [ ] União.
- [ ] Interseção.
- [ ] Subtração.

## Etapa 5 — Gerenciamento dos resultados

- [ ] Manter `AF Resultado`.
- [ ] Definir quando o resultado poderá ser reutilizado.
- [ ] Substituir ou descartar resultados anteriores corretamente.
- [ ] Garantir que os autômatos originais permaneçam disponíveis quando necessário.

## Etapa 6 — Exportação

- [ ] Exportar `AF1`.
- [ ] Exportar `AF2`.
- [ ] Exportar `AF Resultado`.
- [ ] Validar se o arquivo exportado pode ser utilizado novamente como entrada.

## Etapa 7 — Validação final

- [ ] Testar entradas válidas.
- [ ] Testar entradas inválidas.
- [ ] Testar autômato com múltiplos estados iniciais.
- [ ] Testar AFN-λ.
- [ ] Testar AFN.
- [ ] Testar AFD.
- [ ] Testar AFD minimizável.
- [ ] Testar operações com dois autômatos.
- [ ] Testar palavras aceitas.
- [ ] Testar palavras rejeitadas.
- [ ] Testar palavras com símbolos inválidos.
- [ ] Testar exportação e nova importação do arquivo gerado.
- [ ] Verificar o descarte correto de todos os autômatos ao encerrar.

## Etapa 8 — Interface React e comunicação com o motor C

- [ ] Criar a interface React para importação, seleção de operações e teste de palavras.
- [ ] Integrar um servidor HTTP local embutido no executável C usando somente CivetWeb para a comunicação web.
- [ ] Conectar o React aos endpoints JSON do C.
- [ ] Exibir `AF1`, `AF2` e `AF Resultado` de forma visual.
- [ ] Exibir transições, estados iniciais e estados finais no grafo.
- [ ] Permitir escolher as operações disponíveis sem duplicar suas regras no React.
- [ ] Permitir digitar uma palavra e enviá-la ao C para teste.
- [ ] Receber e animar o `trace` calculado pelo C, mostrando cada símbolo, estado e transição.
- [ ] Exibir o resultado final exatamente como retornado pelo C.
- [ ] Exibir no console do C cada requisição, validação, passo, transição e resultado executado.
- [ ] Exibir erros retornados pelo C sem duplicar sua lógica de validação.
- [ ] Confirmar que as operações continuam funcionando pelo terminal sem a interface React.
- [ ] Gerar o build da interface e, se desejado, servi-lo pelo próprio executável C.

---

# 18. Critérios de conclusão

O trabalho poderá ser considerado funcional quando:

- [ ] aceitar corretamente um arquivo com um autômato;
- [ ] aceitar corretamente um arquivo com dois autômatos;
- [ ] rejeitar entradas fora do formato esperado;
- [ ] executar todas as conversões solicitadas;
- [ ] minimizar AFD;
- [ ] testar palavras pelo terminal;
- [ ] testar palavras a partir de arquivo;
- [ ] realizar união;
- [ ] realizar interseção;
- [ ] realizar subtração;
- [ ] realizar complemento;
- [ ] manter corretamente `AF1`, `AF2` e `AF Resultado`;
- [ ] exportar os autômatos no formato definido;
- [ ] encerrar sem deixar informações desnecessárias mantidas em memória;
- [ ] executar as regras e algoritmos exclusivamente no motor em C;
- [ ] permitir que a interface React apenas envie comandos e apresente os dados recebidos;
- [ ] animar na interface o `trace` completo produzido pelo C;
- [ ] mostrar no console do C as etapas realizadas, permitindo comprovar a origem do processamento;
- [ ] disponibilizar o motor pelo terminal e pela API web sem duplicar a implementação dos algoritmos.

---

# 19. Pontos a confirmar com o professor

Os itens abaixo foram deixados em aberto porque não estão completamente definidos nas imagens da lousa.

| Questão | Definição |
|---|---|
| Nome oficial do trabalho | ______________________________ |
| O `AF Resultado` pode ser usado como entrada de uma nova operação? | ______________________________ |
| Em uma nova operação, o resultado anterior deve ser substituído automaticamente? | ______________________________ |
| O usuário poderá escolher entre `AF1`, `AF2` e `AF Resultado` em cada operação? | ______________________________ |
| União/interseção/subtração serão permitidas somente entre AFDs? | ______________________________ |
| Caso os alfabetos de `AF1` e `AF2` sejam diferentes, qual regra deverá ser utilizada? | ______________________________ |
| O programa deverá completar automaticamente transições ausentes quando necessário? | ______________________________ |
| Qual símbolo será utilizado para representar a palavra vazia? | ______________________________ |
| No arquivo `.txt`, haverá uma palavra por linha? | ______________________________ |
| Linhas vazias no `.txt` devem representar palavra vazia ou devem ser ignoradas? | ______________________________ |
| A exportação deverá gerar um único arquivo ou permitir arquivos separados? | ______________________________ |
| É necessário exportar também o tipo do autômato (`AFN`, `AFN-λ`, `AFD`)? | ______________________________ |

---

# 20. Resumo das funcionalidades

| Nº | Funcionalidade | Usa |
|---:|---|---|
| 1 | Múltiplos estados iniciais → AFN-λ | 1 autômato |
| 2 | AFN-λ → AFN | 1 autômato |
| 3 | AFN → AFD | 1 autômato |
| 4 | Minimização de AFD | 1 autômato |
| 5 | Teste de palavras pelo terminal | 1 autômato |
| 5 | Teste de palavras por arquivo `.txt` | 1 autômato |
| 6 | União | 2 autômatos |
| 7 | Interseção | 2 autômatos |
| 8 | Subtração | 2 autômatos |
| 9 | Complemento | 1 autômato |
| 10 | Exportação | AF disponível |

---

## Entrega

**Data indicada em sala:** 19/11.

---

> Este README representa o planejamento funcional e técnico inicial do trabalho. A decisão de arquitetura é manter todo o processamento de autômatos em C puro, usando cJSON somente para JSON e CivetWeb somente para comunicação web. O React será usado exclusivamente como mediador, visualizador e camada de animação.
