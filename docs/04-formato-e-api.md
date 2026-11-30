# 4. Formato dos arquivos, API e rastro

[← Arquitetura](03-arquitetura.md) · [Índice](README.md) · [Próximo: Testes →](05-testes.md)

Referência completa do que o programa aceita e devolve. As mensagens e os caminhos de erro desta página foram copiados da saída real do motor.

## Sumário

1. [Arquivo de autômatos (JSON)](#41-arquivo-de-autômatos-json)
2. [Regras de validação e erros de importação](#42-regras-de-validação-e-erros-de-importação)
3. [Arquivo de palavras (TXT)](#43-arquivo-de-palavras-txt)
4. [API HTTP](#44-api-http)
5. [Rastro (`trace`)](#45-rastro-trace)
6. [Limites](#46-limites)
7. [Roteiros no terminal](#47-roteiros-no-terminal---script)
8. [Tabela de códigos de erro](#48-tabela-de-códigos-de-erro)

---

## 4.1 Arquivo de autômatos (JSON)

```json
{
  "automato1": {
    "alfabeto": ["a", "b"],
    "estados": ["aPar", "aImpar"],
    "estados-iniciais": ["aPar"],
    "estados-finais": ["aPar"],
    "transicoes": [
      ["aPar", "aImpar", "a"],
      ["aPar", "aPar", "b"],
      ["aImpar", "aPar", "a"],
      ["aImpar", "aImpar", "b"]
    ],
    "descricao": "Quantidade par de a"
  },
  "automato2": {
    "alfabeto": ["a", "b"],
    "estados": ["bPar", "bImpar"],
    "estados-iniciais": ["bPar"],
    "estados-finais": ["bImpar"],
    "transicoes": [
      ["bPar", "bPar", "a"],
      ["bPar", "bImpar", "b"],
      ["bImpar", "bImpar", "a"],
      ["bImpar", "bPar", "b"]
    ],
    "descricao": "Quantidade ímpar de b"
  }
}
```

Arquivo pronto: [a_par_b_impar.json](../examples/a_par_b_impar.json).

### Raiz

| Chave | Obrigatória | Conteúdo |
| --- | --- | --- |
| `automato1` | sim | Objeto de autômato. Vai para o espaço **AF1**. |
| `automato2` | não | Objeto de autômato. Vai para o espaço **AF2**. |

Nenhuma outra chave é aceita na raiz. Uma `descricao` na raiz é recusada com uma mensagem que indica movê-la para dentro do autômato.

### Objeto de autômato

| Chave | Obrigatória | Tipo | Regras |
| --- | --- | --- | --- |
| `alfabeto` | sim | lista de strings | Cada item tem **1 caractere** ASCII visível (códigos 33–126), sem repetição. Espaço e `&` são proibidos. Pode ser vazia. |
| `estados` | sim | lista de strings | Pelo menos 1. Nomes de 1 a 128 bytes UTF-8, sem caracteres de controle, sem repetição. |
| `estados-iniciais` | sim | lista de strings | Pelo menos 1. Cada um precisa estar em `estados`. Sem repetição. |
| `estados-finais` | sim | lista de strings | Cada um precisa estar em `estados`. Sem repetição. Pode ser vazia. |
| `transicoes` | sim | lista de triplas | Cada tripla é `[origem, destino, símbolo]`. O símbolo é do `alfabeto` ou `&` (λ). Sem triplas repetidas. Pode ser vazia. |
| `descricao` | não | string | Texto livre UTF-8, pode ser `""`. Por convenção, vem **ao final** do objeto. |

### Ordem das chaves

**A ordem das chaves não importa.** O programa procura cada campo pelo nome, então os dois objetos abaixo são lidos da mesma forma:

```json
{ "alfabeto": ["a"], "estados": ["q"], "estados-iniciais": ["q"],
  "estados-finais": ["q"], "transicoes": [["q","q","a"]], "descricao": "a*" }
```

```json
{ "descricao": "a*", "transicoes": [["q","q","a"]], "estados-finais": ["q"],
  "estados": ["q"], "alfabeto": ["a"], "estados-iniciais": ["q"] }
```

O que **é** exato:

- os **nomes** das chaves, inclusive maiúsculas, minúsculas e hífens;
- os **tipos** (lista, string);
- a **ordem dentro da tripla**: origem, destino, símbolo.

A ordem dos itens **dentro das listas** também não muda a linguagem. Ela só muda a ordem de exibição e os índices internos. O alfabeto é sempre guardado ordenado.

### O que o programa calcula sozinho

O arquivo **não** informa o tipo (AFD/AFN/AFN-λ) nem se é completo. Isso é calculado na importação ([§1.9](01-fundamentos.md#19-como-o-programa-classifica-um-autômato)). Um campo `tipo` no arquivo é recusado como desconhecido.

### Exportação

Cada espaço (AF1, AF2 ou Resultado) é exportado num arquivo separado, sempre sob a chave `automato1`, para poder ser reimportado. As chaves saem na ordem `alfabeto`, `estados`, `estados-iniciais`, `estados-finais`, `transicoes` e, se houver, `descricao` por último. O programa usa JSON indentado. Se ele ultrapassar 2 MiB, tenta a versão compacta. Se nem essa couber, devolve `BODY_LIMIT` sem gerar arquivo.

---

## 4.2 Regras de validação e erros de importação

A validação acontece em camadas ([§3.5](03-arquitetura.md#35-leitura-e-escrita-de-json-json_ioc)). O primeiro problema encontrado interrompe a importação e a sessão anterior continua intacta.

| Situação | Código | Caminho (`path`) | Mensagem |
| --- | --- | --- | --- |
| Sem `automato1` | `MISSING_AUTOMATON` | `automato1` | O objeto raiz deve conter automato1 e, opcionalmente, automato2. |
| Chave extra na raiz | `UNKNOWN_FIELD` | nome da chave | Campos permitidos na raiz: automato1 e automato2. |
| `descricao` na raiz | `UNKNOWN_FIELD` | `descricao` | A descricao fica dentro de cada autômato (…), não na raiz. |
| Campo obrigatório ausente | `MISSING_FIELD` | `automato1.estados` | Campo obrigatório ausente. |
| Campo desconhecido no autômato | `UNKNOWN_FIELD` | `automato1` | Campo desconhecido: tipo. |
| Tipo errado | `FIELD_TYPE` | `automato1.descricao` | A descrição deve ser um texto. |
| Símbolo com 0 ou 2+ caracteres, ou repetido | `INVALID_SYMBOL` | `automato1.alfabeto[0]` | Informe um caractere por símbolo, sem duplicatas. |
| Símbolo `&`, espaço ou não ASCII | `INVALID_SYMBOL` | `automato1.alfabeto[0]` | Símbolos devem ser ASCII visível, sem espaços e sem &. |
| Nenhum estado ou nenhum inicial | `EMPTY_SET` | `automato1` | É necessário ao menos um estado e um estado inicial. |
| Estado repetido ou nome inválido | `INVALID_STATE` | `automato1.estados[1]` | Nome vazio, duplicado ou maior que 128 bytes: q0. |
| Inicial/final não declarado ou repetido | `INVALID_REFERENCE` | `automato1.estados-finais[0]` | Estado não declarado ou repetido: zz. |
| Tripla sem 3 strings | `INVALID_TRANSITION` | `automato1.transicoes[0]` | Use exatamente [origem, destino, símbolo]. |
| Origem/destino não declarado | `INVALID_TRANSITION` | `automato1.transicoes[0]` | Estado de destino não declarado: x. |
| Símbolo fora do alfabeto | `INVALID_TRANSITION` | `automato1.transicoes[0]` | O símbolo 'c' da transição não pertence ao alfabeto. |
| Tripla repetida | `DUPLICATE_TRANSITION` | `automato1.transicoes[1]` | Transição duplicada. |
| Chave JSON duplicada | `DUPLICATE_KEY` | nome da chave | Chave JSON duplicada: … |
| Objeto com mais de 32 campos | `FIELD_LIMIT` | — | Um objeto JSON não pode conter mais de 32 campos. |
| Sintaxe, UTF-8 inválido, controle literal, `\u0000` | `INVALID_JSON` | — | indica a posição em bytes |

---

## 4.3 Arquivo de palavras (TXT)

- Uma palavra por linha, em UTF-8. Um BOM inicial é ignorado.
- O arquivo e o JSON do lote têm limite de 2 MiB cada. Aspas, barras inversas e quebras de linha ocupam mais bytes no JSON. Se o lote ultrapassar esse limite, divida o TXT em arquivos menores.
- **Linha vazia = λ.**
- A quebra de linha final não cria uma palavra extra: `a\n` testa só `a`, e `a\n\n` testa `a` e λ.
- CRLF e LF são aceitos. Apenas o `\r` imediatamente antes do `\n` é descartado.
- Espaços fazem parte da palavra e, por não estarem no alfabeto, tornam a linha **inválida**.
- No máximo 1.000 linhas.

Cada linha recebe uma de três respostas: **aceita**, **rejeitada** ou **inválida** (com o motivo). Exemplo pronto: [palavras.txt](../examples/palavras.txt).

---

## 4.4 API HTTP

O servidor escuta somente em `127.0.0.1`. Todos os corpos são JSON e as respostas usam `Content-Type: application/json; charset=utf-8`.

### Rotas

| Método e rota | Corpo | `result` na resposta |
| --- | --- | --- |
| `GET /api/state` | — | — |
| `POST /api/import` | documento do [§4.1](#41-arquivo-de-autômatos-json) | — |
| `POST /api/operation` | `{"operation": "intersection", "source1": "AF1", "source2": "AF2"}` | — |
| `POST /api/word-test` | `{"source": "AF1", "word": "abba"}` | `{"word", "accepted"}` |
| `POST /api/file-test` | `{"source": "AF1", "content": "a\n\nb\n"}` | `{"rows": [...], "total", "accepted", "rejected", "invalid"}` |
| `POST /api/export` | `{"sources": ["AF1", "AF2", "RESULT"]}` | `{"files": [{"name": "AF1.json", "content": "..."}]}` |
| `POST /api/promote` | `{"target": "AF1"}` | — |
| `POST /api/restore` | `{"target": "AF2"}` | — |

**Operações** (`operation`): `normalize_initial`, `remove_epsilon`, `determinize`, `complete`, `minimize`, `union`, `intersection`, `difference`, `complement`, `union_epsilon`.

- Operações unárias: omita `source2` ou use `""`.
- Em `complete`, `source2` é **opcional** e indica o espaço cujo alfabeto será acrescentado.
- `source1`/`source2` aceitam `AF1`, `AF2` ou `RESULT`.
- Em `POST /api/file-test`, erros em linhas individuais não falham a requisição (status `200`): cada item de `result.rows` traz `{"line": 1, "word": "abba", "valid": true, "accepted": true}` quando válida ou `{"line": 5, "word": "az", "valid": false, "error": {"code": "INVALID_WORD", "message": "...", "path": "word"}}` quando inválida.

### Resposta de sucesso

O exemplo mostra um AFD de um estado que aceita `a*`. A lista `availability` foi abreviada para mostrar apenas a linha de minimização.

```json
{
  "ok": true,
  "state": {
    "revision": 1,
    "slots": {
      "AF1": {
        "type": "AFD",
        "complete": true,
        "definition": {
          "alfabeto": ["a"],
          "estados": ["q"],
          "estados-iniciais": ["q"],
          "estados-finais": ["q"],
          "transicoes": [["q", "q", "a"]]
        },
        "nodes": [{ "id": 0, "label": "q", "origin": "q", "initial": true, "final": true }],
        "edges": [{ "id": 0, "from": 0, "to": 0, "symbol": "a" }]
      },
      "AF2": null,
      "RESULT": null
    },
    "restorable": { "AF1": true, "AF2": false },
    "availability": [
      { "operation": "minimize", "label": "Minimizar AFD", "source1": "AF1", "source2": "",
        "enabled": true, "reason": "Pré-condições atendidas." }
    ],
    "limits": { "states": 512, "symbols": 32, "edges": 8192, "word": 4096, "words": 1000,
                "bodyBytes": 2097152, "traceEvents": 50000, "traceBytes": 33554432 }
  },
  "trace": null
}
```

| Campo | Significado |
| --- | --- |
| `revision` | Aumenta a cada alteração dos autômatos. Testar palavras não altera a revisão. |
| `slots.X.definition` | Formato de arquivo, reimportável |
| `slots.X.nodes` / `edges` | Índices estáveis usados pelo grafo e pelo rastro |
| `restorable` | Existe original guardado para restaurar |
| `availability` | Pré-condição de cada operação para cada combinação de operandos ([§3.6](03-arquitetura.md#disponibilidade-das-operações)) |
| `trace` | Último rastro ([§4.5](#45-rastro-trace)) ou `null` |

### Resposta de erro

```json
{ "ok": false, "error": { "code": "PRECONDITION", "message": "Execute Completar AFD primeiro.", "path": "operation" } }
```

| Status | Quando |
| --- | --- |
| 200 | Sucesso |
| 400 | Entrada inválida (JSON, campos, palavra, espaço inexistente) |
| 403 | `Host` ou `Origin` não permitidos |
| 404 | Rota inexistente |
| 405 | Método incompatível com a rota |
| 411 | Falta `Content-Length` |
| 413 | Corpo acima de 2 MiB |
| 422 | Pré-condição da operação não atendida |
| 500 | Memória insuficiente |

### Modo de desenvolvimento do frontend

O Vite encaminha `/api` para o servidor C em `127.0.0.1:8080`. [Como iniciar os dois processos](instalacao.md#desenvolvimento-e-testes)

---

## 4.5 Rastro (`trace`)

O campo `trace` da resposta guarda um envelope com a operação executada (`"word_test"` na simulação individual ou o identificador da operação em `/api/operation`), cópias dos autômatos envolvidos no momento da execução (`source1`, `source2`, `result`) e o vetor `events`. Na simulação de palavra, a raiz de `trace` também traz `word` e `accepted`.

```json
{
  "operation": "word_test",
  "source1": { "type": "AFD", "complete": true, "definition": { "...": "..." }, "nodes": ["..."], "edges": ["..."] },
  "source2": null,
  "result": null,
  "word": "a",
  "accepted": true,
  "events": [
    {
      "kind": "word_step",
      "message": "Passo 1: consumir 'a' e aplicar fecho-λ → {q}.",
      "before": [0],
      "after": [0],
      "edges": [0],
      "symbol": "a",
      "state": -1,
      "left": -1,
      "right": -1,
      "position": 1,
      "marked": false
    }
  ]
}
```

- `before` e `after` são listas de **índices** de estados. `edges` é a lista de **IDs** de transições.
- `-1` e listas vazias indicam campo não usado.
- `source1`, `source2` e `result` são **cópias** dos autômatos no momento da execução. Os índices de cada evento se referem a essas cópias.

### Tipos de evento

| `kind` | Emitido por | Campos usados | Significado |
| --- | --- | --- | --- |
| `word_initial` | simulação | `before`, `after`, `edges`, `position` | Fecho-λ dos iniciais |
| `word_step` | simulação | `before`, `after`, `edges`, `symbol`, `position` | Consumiu um símbolo e aplicou o fecho |
| `word_result` | simulação | `after`, `position`, `marked` | Decisão: `marked` = aceita |
| `initial_link` | unificar iniciais | `state`, `after` | Aresta λ do novo inicial |
| `epsilon_closure` | remover λ | `state`, `after`, `marked` | Fecho de um estado; `marked` = vira final |
| `epsilon_transition` | remover λ | `state`, `symbol`, `before`, `after` | Cálculo de `δ'(q, a)` |
| `subset` | determinizar | `state`, `after`, `marked` | Estado do AFD e o subconjunto que ele representa |
| `subset_transition` | determinizar | `state`, `right`, `symbol`, `before`, `after` | Transição entre subconjuntos |
| `alphabet` | completar | — | Alfabeto usado |
| `complete_transition` | completar | `state`, `right`, `symbol` | Lacuna enviada ao poço |
| `reachable` | minimizar | `after` | Estados alcançáveis |
| `distinguishable` | minimizar | `left`, `right`, `symbol`, `marked` | Par marcado (sem `symbol` = pela palavra vazia) |
| `distinguishable_summary` | minimizar | — | Quantidade de marcas além do detalhamento individual |
| `equivalence_class` | minimizar | `state`, `after` | Classe de equivalência |
| `minimize_result` | minimizar | — | Resumo n → n' |
| `complement_state` | complemento | `state`, `marked` | Final invertido |
| `product_pair` | produto | `state`, `left`, `right`, `marked` | Par `(p, q)` e se é final |
| `product_transition` | produto | `state`, `right`, `symbol` | Transição entre pares |
| `union_operand` | união via λ | `left`, `after` | Operando copiado |

O teste em lote (`file-test`) **não gera rastro**: ele só decide cada linha, para caber no limite mesmo com muitas palavras.

---

## 4.6 Limites

Definidos em [lfa.h](../engine/include/lfa.h). Estados e transições **gerados** pelas operações também contam.

| Item | Limite | Constante |
| --- | --- | --- |
| Estados por autômato | 512 por padrão, configurável de 1 a 1.024 | `LFA_DEFAULT_STATES`, `LFA_MAX_STATES` |
| Símbolos no alfabeto | 32 | `LFA_MAX_SYMBOLS` |
| Transições por autômato | 8.192 | `LFA_MAX_EDGES` |
| Comprimento de nome de estado | 128 bytes | `LFA_MAX_NAME` |
| Comprimento de palavra | 4.096 símbolos | `LFA_MAX_WORD` |
| Linhas num TXT | 1.000 | `LFA_MAX_WORDS` |
| Corpo de requisição em JSON ou arquivo lido diretamente | 2 MiB | `LFA_MAX_BODY` |
| Rastro | 50.000 eventos ou 32 MiB | `LFA_MAX_TRACE_EVENTS`, `LFA_MAX_TRACE_BYTES` |

O terminal e o servidor web aceitam `--max-states N` na inicialização. A API informa o valor ativo em `state.limits.states`. Se uma operação ultrapassar um limite, como uma determinização que precise de mais estados que o configurado, o resultado parcial é descartado e a sessão é preservada. Se o rastro de uma palavra exceder o limite, o teste por arquivo ainda decide a palavra.

---

## 4.7 Roteiros no terminal (`--script`)

`automatos-cli.exe --script roteiro.json` executa uma lista de passos na mesma sessão e imprime **uma resposta JSON por linha**. O código de saída é diferente de zero se algum passo falhar.

```json
[
  { "path": "/api/import", "body": {
      "automato1": {
        "alfabeto": ["a"], "estados": ["q"], "estados-iniciais": ["q"],
        "estados-finais": ["q"], "transicoes": [["q", "q", "a"]],
        "descricao": "Qualquer sequência de a, incluindo a palavra vazia"
      } } },
  { "path": "/api/word-test", "body": { "source": "AF1", "word": "aaa" } },
  { "path": "/api/state" }
]
```

Esse modo é útil para reproduzir exatamente uma sequência de operações e para obter os rastros em texto. Os exemplos do [capítulo 2](02-algoritmos.md) foram gerados assim.

---

## 4.8 Tabela de códigos de erro

| Código | Origem | Significado |
| --- | --- | --- |
| `INVALID_JSON` | importação/HTTP | Sintaxe, UTF-8, caractere de controle, `\u0000` ou NUL |
| `DUPLICATE_KEY` | importação | Chave repetida num objeto |
| `FIELD_LIMIT` | importação | Objeto com mais de 32 campos |
| `MISSING_AUTOMATON` | importação | Falta `automato1` |
| `MISSING_FIELD` | importação | Campo obrigatório ausente |
| `UNKNOWN_FIELD` | importação | Campo não previsto |
| `FIELD_TYPE` | importação/API | Tipo incorreto |
| `EMPTY_SET` | importação | Sem estados ou sem inicial |
| `INVALID_SYMBOL` | importação | Símbolo inválido ou repetido |
| `INVALID_STATE` | importação | Nome de estado inválido ou repetido |
| `INVALID_REFERENCE` | importação | Inicial/final não declarado ou repetido |
| `INVALID_TRANSITION` | importação | Tripla malformada, estado ou símbolo inexistente |
| `DUPLICATE_TRANSITION` | importação | Tripla repetida |
| `STATE_LIMIT`, `ALPHABET_LIMIT`, `EDGE_LIMIT` | importação/operação | Limite de estados, símbolos ou transições |
| `INVALID_STATE_LIMIT` | inicialização | Valor de `--max-states` fora da faixa de 1 a 1.024 |
| `INVALID_WORD` | teste | Símbolo fora do alfabeto (informa a posição) |
| `WORD_LIMIT`, `BATCH_LIMIT` | teste | Palavra longa demais ou TXT com mais de 1.000 linhas |
| `TRACE_LIMIT` | teste/operação | Rastro excedeu o limite |
| `PRECONDITION` | operação | Pré-condição não atendida (HTTP 422) |
| `MISSING_SOURCE` | API | Espaço vazio, inexistente ou repetido |
| `INVALID_TARGET` | API | Destino de promover/restaurar diferente de AF1/AF2 |
| `BODY_LIMIT` | HTTP/exportação | Mais de 2 MiB (HTTP 413) |
| `NOT_FOUND`, `METHOD` | HTTP | Rota inexistente (404) ou método errado (405) |
| `INVALID_HOST`, `INVALID_ORIGIN` | HTTP | Proteção contra acesso de outras páginas (403) |
| `MISSING_LENGTH`, `INCOMPLETE_BODY` | HTTP | Falta `Content-Length` (411) ou corpo incompleto |
| `FILE_READ`, `FILE_WRITE` | terminal | Falha ao ler ou gravar arquivo |
| `MEMORY` | qualquer | Memória insuficiente (HTTP 500); a sessão é preservada |

[← Arquitetura](03-arquitetura.md) · [Índice](README.md) · [Próximo: Testes →](05-testes.md)
