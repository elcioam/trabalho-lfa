# 3. Arquitetura e código

[← Algoritmos](02-algoritmos.md) · [Índice](README.md) · [Próximo: Formato e API →](04-formato-e-api.md)

Este capítulo descreve como o programa está organizado, que estruturas de dados representam um autômato e o que acontece, passo a passo, desde um clique na interface até a resposta do motor.

## Sumário

1. [Visão geral em camadas](#31-visão-geral-em-camadas)
2. [Mapa de arquivos](#32-mapa-de-arquivos)
3. [Estruturas de dados](#33-estruturas-de-dados)
4. [Núcleo: automaton.c e trace.c](#34-núcleo-automatonc-e-tracec)
5. [Leitura e escrita de JSON](#35-leitura-e-escrita-de-json-json_ioc)
6. [Sessão e o ciclo de uma requisição](#36-sessão-e-o-ciclo-de-uma-requisição-workspacec)
7. [Terminal](#37-terminal-clic)
8. [Servidor web](#38-servidor-web-serverc)
9. [Interface web](#39-interface-web-frontendsrc)
10. [Tratamento de erros e de memória](#310-tratamento-de-erros-e-de-memória)
11. [Compilação](#311-compilação-cmakeliststxt)

---

## 3.1 Visão geral em camadas

```mermaid
flowchart TB
    subgraph Entradas
        CLI["automatos-cli<br/>cli.c<br/>(menu e --script)"]
        WEB["automatos-web<br/>server.c + CivetWeb"]
        UI["Navegador<br/>React (frontend/src)"]
    end
    subgraph Aplicação["Aplicação (lfa_app)"]
        WS["workspace.c<br/>app_request(): rotas, sessão, commit"]
        JIO["json_io.c<br/>validação, importação, serialização"]
    end
    subgraph Núcleo["Núcleo (lfa_core) — só C11 padrão"]
        AUT["automaton.c<br/>representação, classificação,<br/>fecho-λ, simulação"]
        ALG["algorithms.c<br/>pré-condições e operações"]
        TR["trace.c<br/>rastro, erros, UTF-8"]
    end
    UI -- "HTTP JSON /api/*" --> WEB
    WEB -- "método, rota, corpo" --> WS
    CLI -- "mesmas rotas, em memória" --> WS
    WS --> JIO
    WS --> ALG
    JIO --> AUT
    ALG --> AUT
    ALG --> TR
    AUT --> TR
```

| Decisão | Motivação e efeito |
| --- | --- |
| **Motor único em C11** | O terminal monta a chamada em memória e a web a recebe por HTTP. Ambos passam por `app_request`, recebem as mesmas regras de validação e executam os mesmos algoritmos. |
| **JSON concentrado na aplicação** | `lfa_core` usa estruturas próprias em C e a biblioteca padrão. `lfa_app` usa a cJSON autorizada pelo professor para converter os documentos de entrada e saída. |
| **Web como extensão** | CivetWeb serve a página e faz o transporte HTTP. React apresenta os estados, as transições e o rastro calculados em C. O executável de terminal tem seu próprio menu e usa cJSON. |
| **Índices internos e nomes no arquivo** | IDs inteiros identificam os estados e as transições nos algoritmos e no rastro. Os JSONs de importação e exportação mantêm os nomes legíveis. |
| **Operandos preservados** | Cada operação produz um autômato novo. As cópias dos arquivos importados permitem restaurar AF1 e AF2 depois de promover um resultado. |
| **Alterações confirmadas após a resposta** | A sessão só muda quando a operação e a serialização terminam com sucesso. O usuário pode corrigir o arquivo ou a operação e continuar da mesma sessão. [Ciclo transacional](#o-ciclo-transacional) |

---

## 3.2 Mapa de arquivos

| Caminho | Camada | Conteúdo |
| --- | --- | --- |
| [engine/include/lfa.h](../engine/include/lfa.h) | núcleo | Limites, `Automaton`, `StateSet`, `Transition`, `Trace`, assinaturas do núcleo |
| [engine/include/app.h](../engine/include/app.h) | aplicação | `Workspace` (sessão) e funções JSON |
| [engine/src/automaton.c](../engine/src/automaton.c) | núcleo | Criar, copiar e liberar autômatos; classificar; fecho-λ; `move`; simulação |
| [engine/src/algorithms.c](../engine/src/algorithms.c) | núcleo | Pré-condições e as dez operações ([cap. 2](02-algoritmos.md)) |
| [engine/src/trace.c](../engine/src/trace.c) | núcleo | Eventos de rastro, `LfaError`, utilitários UTF-8 |
| [engine/src/json_io.c](../engine/src/json_io.c) | aplicação | Validação estrita do JSON, importação, exportação, visão para a interface |
| [engine/src/workspace.c](../engine/src/workspace.c) | aplicação | Sessão, rotas da API, commit/rollback |
| [engine/src/cli.c](../engine/src/cli.c) | entrada | Menu do terminal e modo `--script` |
| [engine/src/server.c](../engine/src/server.c) | entrada | Servidor HTTP local (CivetWeb) |
| [engine/src/http_vendor.c](../engine/src/http_vendor.c) | entrada | Inclui o código do CivetWeb com a configuração do projeto |
| [engine/vendor](../engine/vendor) | terceiros | cJSON 1.7.19 e CivetWeb 1.16, com versões, fontes e licenças descritas em [SOURCES.txt](../engine/vendor/SOURCES.txt) |
| [engine/tests](../engine/tests) | testes | Suíte em C e alocador instrumentado ([cap. 5](05-testes.md)) |
| [frontend/src](../frontend/src) | interface | React + TypeScript + Vite: telas, grafo SVG, geometria |
| [frontend/public/fonts](../frontend/public/fonts) | interface | Hanken Grotesk e IBM Plex Mono servidas localmente, com licenças |
| [scripts](../scripts) | testes | Testes do terminal, HTTP, grafo, dependências e estresse |
| [examples](../examples) | dados | Autômatos e palavras de exemplo |

---

## 3.3 Estruturas de dados

Definidas em [lfa.h](../engine/include/lfa.h).

### `Automaton`

```c
typedef struct {
    int count, alphabet_count, edge_count, edge_capacity;
    char *names[LFA_MAX_STATES], *origins[LFA_MAX_STATES];
    char alphabet[LFA_MAX_SYMBOLS + 1];
    StateSet initial, final;
    int head[LFA_MAX_STATES];
    Transition *edges;
    char *description;
} Automaton;
```

| Campo | Significado na 5-upla | Detalhe |
| --- | --- | --- |
| `count`, `names[q]` | `Q` | O estado é identificado pelo **índice** `q` (0 … count−1). O nome é só para entrada e saída. |
| `origins[q]` | — | Texto didático de onde o estado veio, como `{q0, q1}`, `(par, outro)` ou `Poço…`. |
| `alphabet`, `alphabet_count` | `Σ` | Sempre **ordenado** e terminado em `\0`. Dois alfabetos iguais têm os mesmos bytes. |
| `initial` | `I` | `StateSet` |
| `final` | `F` | `StateSet` |
| `edges`, `head` | `δ` | Lista de adjacência (abaixo). |
| `description` | — | Campo `descricao` do JSON. `NULL` quando omitido. |

### `StateSet`: subconjunto de `Q`

```c
typedef struct { unsigned char member[LFA_MAX_STATES]; } StateSet;
```

`member[q] = 1` significa `q ∈ S`. Essa é uma representação por **vetor característico**:

| Operação | Custo | Uso |
| --- | --- | --- |
| Pertinência `q ∈ S` | O(1) | Fecho, `move`, finais |
| Inserção | O(1) | Fecho, `move` |
| Igualdade `S = T` | `memcmp` de `LFA_MAX_STATES` bytes | Determinização: o subconjunto já existe? |
| Cópia | atribuição de `struct` | `subsets[i] = next` |

Como o vetor tem tamanho fixo e só guarda 0 ou 1, ele é **canônico**: o mesmo conjunto sempre tem os mesmos bytes, independentemente da ordem de inserção. É isso que permite comparar com `memcmp`.

### Transições: lista de adjacência em vetor

```c
typedef struct { int from, to, next; char symbol; } Transition;
```

```
edges[]:   id:  0          1          2          3
                q0→q1 &    q1→q0 &    q0→q0 b    q1→q2 a
                next=-1    next=-1    next=0     next=1

head[q0] = 2  →  edges[2] (q0→q0 b) → next=0 → edges[0] (q0→q1 &) → next=-1 (fim)
head[q1] = 3  →  edges[3] (q1→q2 a) → next=1 → edges[1] (q1→q0 &) → fim
```

- `edges` é um **vetor dinâmico** que dobra de capacidade quando enche (16, 32, 64, …).
- `head[q]` aponta para a **última** transição inserida que sai de `q`. `next` encadeia as demais. Percorrer as saídas de `q` custa O(grau(q)).
- O **índice no vetor é o ID da transição**. O rastro de uma palavra guarda esses IDs, e a interface os usa para acender as setas.
- `automaton_add_edge` **ignora** uma aresta idêntica já existente. Assim as construções podem inserir sem se preocupar com duplicatas. A importação, por outro lado, trata repetição no arquivo como erro (`DUPLICATE_TRANSITION`).
- `λ` é o caractere `'&'` (`LFA_EPSILON`), que nunca pode ser símbolo do alfabeto.

### Rastro: `Trace` e `TraceEvent`

```c
typedef struct {
    char kind[32];                 // tipo do evento: word_step, subset, ...
    char *message;                 // explicação em português
    StateSet before, after;        // conjuntos antes/depois do passo
    int *edges, edge_count;        // IDs de transições usadas
    int symbol, state, left, right, position;
    bool marked;                   // aceito / final / par marcado
} TraceEvent;

typedef struct { TraceEvent *events; size_t count, capacity, bytes; } Trace;
```

Cada algoritmo preenche só os campos que fazem sentido para o evento. Os demais ficam em `-1` ou vazios. A tabela completa de eventos está em [§4.5](04-formato-e-api.md#45-rastro-trace).

### `Workspace`: a sessão

```c
typedef struct {
    Automaton *slots[3];       // AF1, AF2, RESULT
    Automaton *originals[2];   // cópias de AF1 e AF2 como importados
    cJSON *last_trace;         // último rastro, já em JSON
    unsigned revision;         // conta alterações nos autômatos
} Workspace;
```

---

## 3.4 Núcleo: automaton.c e trace.c

| Função | O que faz |
| --- | --- |
| `automaton_new` / `automaton_free` | Aloca com `calloc` (conjuntos zerados) e inicia `head[]` com `-1`. Libera nomes, origens, transições e descrição. |
| `automaton_clone` | Cópia profunda: símbolos, estados, conjuntos, descrição e transições na **mesma ordem**, o que preserva os IDs. |
| `lfa_configure_state_limit` / `lfa_state_limit` | Valida o limite configurado na inicialização e informa o valor ativo. O padrão é 512, com teto de 1.024. |
| `automaton_add_state` | Aplica o limite de estados, valida o tamanho e a unicidade do nome e copia nome e origem. |
| `automaton_add_symbol` | Valida o símbolo (ASCII 33–126, diferente de `&`) e insere **ordenado** (inserção por deslocamento). |
| `automaton_add_edge` | Valida índices e símbolo, ignora duplicata e insere na cabeça da lista. |
| `automaton_is_dfa`, `automaton_is_complete`, `automaton_type` | Classificação ([§1.9](01-fundamentos.md#19-como-o-programa-classifica-um-autômato)). |
| `automaton_next(a, q, c)` | Destino único por `c`, ou `-1`. Usado nos algoritmos de AFD. |
| `automaton_closure`, `automaton_move`, `automaton_test` | Simulação ([§2.1](02-algoritmos.md#21-simulação-de-palavras-e-fecho-λ)). |
| `state_set_format` | Escreve `{q0, q1}` ou `∅`, cortando com `...}` sem quebrar um caractere UTF-8. |

Em [trace.c](../engine/src/trace.c):

| Função | O que faz |
| --- | --- |
| `trace_emit` | Formata a mensagem, imprime no log (`[MOTOR][tipo] …`, se ativo) e, havendo rastro, acrescenta o evento. Respeita os limites de 50.000 eventos e 32 MiB. |
| `trace_edges` | Copia os IDs de transição usados para dentro do evento. |
| `lfa_error` | Preenche `LfaError {code, message, path}`, cortando o texto em fronteira UTF-8. |
| `lfa_utf8_read`, `lfa_utf8_prefix` | Decodificação UTF-8 estrita (rejeita formas longas e substitutos) e corte seguro de textos. |

---

## 3.5 Leitura e escrita de JSON (json_io.c)

A importação é **estrita**: qualquer desvio do formato vira um erro com código e **caminho do campo**, por exemplo `automato2.transicoes[3]`.

```mermaid
flowchart TD
    T["Texto recebido"] --> V1["json_text_valid<br/>UTF-8 válido, sem controles,<br/>sem \\u0000"]
    V1 --> P["cJSON_ParseWithLengthOpts<br/>sintaxe + nada depois do JSON"]
    P --> K["unique_keys<br/>sem chave duplicada,<br/>≤ 32 campos por objeto"]
    K --> R["json_import<br/>raiz: só automato1 e automato2"]
    R --> A["parse_automaton<br/>(automato1, depois automato2)"]
    A --> A1["campos obrigatórios e tipos;<br/>descricao opcional e string;<br/>nenhum campo desconhecido"]
    A1 --> A2["alfabeto → estados →<br/>iniciais → finais → transições"]
    A2 --> OK["Automaton* pronto"]
```

Como `parse_automaton` monta o autômato. [json_io.c:184](../engine/src/json_io.c#L184)

- **A ordem das chaves é livre.** Cada campo é buscado **pelo nome** com `cJSON_GetObjectItemCaseSensitive`. Os nomes são exatos e diferenciam maiúsculas de minúsculas.
- **Ordem de construção.** Primeiro os símbolos e os nomes. Depois as referências: iniciais, finais e transições são convertidos de nomes para índices e validados contra o que já foi declarado.
- **Atomicidade.** Se o `automato2` for inválido, o `automato1` já construído é liberado e a importação inteira falha.

No sentido contrário:

| Função | Saída | Uso |
| --- | --- | --- |
| `json_definition` | O formato de arquivo (`alfabeto`, …, `transicoes`, `descricao` por último) | Exportação e aba JSON da interface |
| `json_view` | `{type, complete, definition, nodes[], edges[]}` | Desenho do grafo. `nodes` e `edges` trazem os **índices** usados pelo rastro. |
| `json_trace` | `{operation, source1, source2, result, events[]}` | Rastro com **cópias** dos autômatos da época |
| `json_error` | `{code, message, path}` | Respostas de erro |

---

## 3.6 Sessão e o ciclo de uma requisição (workspace.c)

### Espaços da sessão

| Espaço | Conteúdo | Muda com |
| --- | --- | --- |
| `AF1` | 1º autômato do arquivo | importar, promover, restaurar |
| `AF2` | 2º autômato (opcional) | importar, promover, restaurar |
| `RESULT` | resultado da última operação | operação; zerado ao importar |
| `originals[0..1]` | cópia de AF1/AF2 como importados | somente importar |

### Rotas e handlers

`app_request` valida a requisição e seleciona o tratamento de cada rota. [workspace.c:268](../engine/src/workspace.c#L268)

| Rota | Handler | Efeito |
| --- | --- | --- |
| `GET /api/state` | — | Só devolve o estado |
| `POST /api/import` | `import_request` | Substitui AF1/AF2, guarda originais, zera RESULT e rastro |
| `POST /api/operation` | `operation_request` | Executa o algoritmo, gera descrição, grava RESULT e rastro |
| `POST /api/word-test` | `word_request` | Simula com rastro. Não muda a revisão. |
| `POST /api/file-test` | `file_request` | Simula cada linha **sem** rastro |
| `POST /api/export` | `export_request` | Gera um arquivo JSON por espaço pedido |
| `POST /api/promote` | — | Copia RESULT para AF1 ou AF2 |
| `POST /api/restore` | — | Copia o original de volta para AF1 ou AF2 |

### O ciclo transacional

```mermaid
sequenceDiagram
    participant C as Chamador (CLI ou HTTP)
    participant R as app_request
    participant S as staged (cópia rasa)
    participant H as handler
    C->>R: método, rota, corpo
    R->>S: staged = *workspace
    R->>R: valida rota, método, tamanho, JSON
    R->>H: executa sobre staged
    H-->>S: novos ponteiros (ex.: RESULT novo)
    R->>R: monta resposta (state + trace + result)
    R->>R: serializa com cJSON_PrintUnformatted
    alt tudo certo
        R->>R: release_changed(workspace, staged) — libera os antigos substituídos
        R->>R: *workspace = staged — commit
    else qualquer erro (inclusive memória ao serializar)
        R->>R: release_changed(staged, workspace) — libera só os novos
    end
    R-->>C: texto JSON da resposta + status HTTP
```

1. `staged` é uma **cópia rasa** da sessão: os mesmos ponteiros.
2. O handler troca ponteiros em `staged` e nunca altera os objetos da sessão original.
3. A resposta é montada e **serializada antes do commit**. Se faltar memória nesse ponto, a operação é desfeita.
4. `release_changed(descartar, manter)` libera apenas os ponteiros que diferem entre as duas versões. Assim nada é liberado duas vezes e nada vaza.

Esse desenho garante que um erro nunca deixa a sessão pela metade. Os testes de memória verificam isso forçando falhas de alocação em centenas de pontos ([§5.2](05-testes.md#52-testes-de-memória-com-falhas-forçadas)).

### Disponibilidade das operações

`availability_json` calcula `operation_blocked` para cada operação × espaço do 1º operando × (sem 2º ou com cada espaço como 2º). São 10 × 3 × 4 = 120 linhas por resposta. A interface só consulta essa tabela para habilitar botões e mostrar o motivo do bloqueio.

### Descrição dos resultados

`describe_result` dá ao resultado uma `descricao` com o nome da operação e as descrições dos operandos, por exemplo `Interseção: Quantidade par de a | Palavras que terminam em b`. Cada parte é cortada em 480 bytes, para o texto não crescer sem limite em operações encadeadas.

---

## 3.7 Terminal (cli.c)

O terminal é um **cliente da mesma API**. A função `call` monta um `cJSON`, serializa, chama `app_request` e interpreta a resposta, como faria o navegador.

| Modo / flag | Comando | Comportamento |
| --- | --- | --- |
| Menu | `automatos-cli.exe` | Menu numerado (logs detalhados desligados por padrão). [Guia do terminal](uso.md#terminal) |
| Menu com arquivo | `automatos-cli.exe --cli arquivo.json` | Importa o arquivo e abre o menu (`--cli` sem arquivo equivale ao modo padrão) |
| Roteiro | `automatos-cli.exe --script roteiro.json` | Executa uma lista de `{path, body}` e imprime uma resposta JSON por linha. Termina com código ≠ 0 se algum passo falhar. |
| Logs do motor | `--verbose` | Ativa a impressão de `[MOTOR][tipo] …` em `stderr` já na inicialização (também alternável pela opção **10** do menu) |
| Limite de estados | `--max-states N` | Configura o limite de estados por autômato (1 a 1.024, padrão 512) |
| Ajuda | `--help` ou `-h` | Imprime o resumo de uso e encerra com código 0 |

Detalhes de robustez e usabilidade em [cli.c](../engine/src/cli.c):
- `input` ([cli.c:8](../engine/src/cli.c#L8)): cada leitura consome exatamente uma linha, recusa linhas longas demais e bytes NUL e remove o `\r` de CRLF. Uma entrada inválida não "vaza" para o próximo comando.
- `file_path` ([cli.c:135](../engine/src/cli.c#L135)): remove aspas simples ou duplas ao redor do caminho informado, permitindo colar caminhos copiados do Explorador de Arquivos.
- `select_slot` e `select_operation` ([cli.c:114](../engine/src/cli.c#L114), [cli.c:175](../engine/src/cli.c#L175)): além dos números do menu, aceitam os identificadores da API (`AF1`, `AF2`, `RESULT`, `minimize`, `determinize`, etc.).
- A descrição e as palavras inválidas de um `.txt` são exibidas como strings JSON. O terminal também escapa controles em mensagens de erro e nomes de campos inválidos.

---

## 3.8 Servidor web (server.c)

| Aspecto | Decisão |
| --- | --- |
| Endereço | Escuta só em `127.0.0.1:<porta>` (configurável com `--port N`, padrão `8080`) |
| Threads | `num_threads = 1`. As requisições são atendidas uma por vez, então a sessão não precisa de mutex. |
| Arquivos estáticos | `document_root = frontend/dist` (configurável com `--web CAMINHO`), sem listagem de diretório |
| Limite de estados | Configurável na inicialização com `--max-states N` (1 a 1.024, padrão 512) |
| `/api/*` | `handler` lê o corpo inteiro e chama `app_request` |
| Proteções | Recusa `Host` diferente de `127.0.0.1:porta`/`localhost:porta` (403) e `Origin` de outra página (403). Exige `Content-Length` (411). Recusa corpo acima de 2 MiB (413) e byte NUL. |
| Recursos desligados | SSL, CGI, cache, Lua, WebSocket e HTTP/2 não são compilados |
| Encerrar | Enter, `EOF` em `stdin` ou Ctrl+C (`SIGINT`/`SIGTERM`). Processos iniciados em segundo plano devem manter `stdin` aberto. |

As verificações de `Host` e `Origin` restringem o uso da API ao endereço local configurado e rejeitam requisições do navegador com outra origem.

---

## 3.9 Interface web (frontend/src)

| Arquivo | Responsabilidade |
| --- | --- |
| [main.tsx](../frontend/src/main.tsx) | Aplicação React: gavetas Arquivos/Operações/Detalhes, testes, reprodução do rastro |
| [Graph.tsx](../frontend/src/Graph.tsx) | Desenho SVG do autômato e destaque de estados e arestas ativos |
| [graph-layout.ts](../frontend/src/graph-layout.ts) | Geometria pura: posições, curvas, laços, rótulos e seta inicial |
| [types.ts](../frontend/src/types.ts) | Tipos TypeScript das respostas do motor |
| [Info.tsx](../frontend/src/Info.tsx) | Balões de ajuda |

### Fluxo de dados

1. Toda ação chama `api(rota, corpo)`. O arquivo importado é enviado **como texto, sem ser reconstruído**, para que o C valide exatamente o que o usuário escreveu, incluindo chaves duplicadas.
2. Quando a requisição é bem-sucedida, a interface atualiza `state` e `trace` com os dados devolvidos pelo motor.
3. Ao reproduzir um rastro, a tela usa os autômatos **guardados no rastro** (`source1`, `source2`, `result`), não os espaços atuais. Por isso promover ou restaurar depois não muda uma explicação antiga.
4. O destaque de cada passo vem dos campos do evento. Por exemplo, em `word_step` acendem `after` (estados) e `edges` (setas). Em `product_pair` acendem `left` em AF1, `right` em AF2 e `state` no resultado.

### Desenho do grafo

`positionsFor(n)` usa arranjos fixos para 1 a 4 estados, uma elipse até 12 e uma grade acima disso. `Graph.tsx` agrupa as transições de mesma origem e destino numa seta com vários rótulos, como `a, b`. Até 256 conexões visuais, `routesFor` pontua trajetórias para afastá-las dos nós e dos rótulos. Até 120, a pontuação também considera cruzamentos. Acima de 256 conexões, cada uma recebe uma trajetória direta ou curva, preservando os laços e a separação de ida e volta com menor custo de desenho.

---

## 3.10 Tratamento de erros e de memória

| Mecanismo | Como funciona |
| --- | --- |
| `LfaError` | As rotinas do motor e da aplicação usam `code` estável, `message` em português e `path` do campo. O retorno indica falha de acordo com a função, por exemplo `NULL`, `false` ou `-1`. |
| Status HTTP | `PRECONDITION` → 422; `BODY_LIMIT` → 413; `MEMORY` → 500; rota inexistente → 404; método errado → 405; demais → 400 |
| `goto fail` | Ponto único de limpeza em cada função que constrói objetos |
| Falhas do cJSON | `json_allocate` marca `json_failed` quando um `malloc` interno falha. As macros `cJSON_AddItemToObject`/`ToArray` (em [app.h](../engine/include/app.h)) liberam o filho se a inserção falhar. |
| Limites | São verificados conforme os dados são lidos ou produzidos. `automaton_add_state` aplica o mesmo limite na importação e nas construções. O rastro tem limites próprios de quantidade e memória. |
| Sessão | Commit/rollback descrito em [§3.6](#36-sessão-e-o-ciclo-de-uma-requisição-workspacec) |

---

## 3.11 Compilação (CMakeLists.txt)

```mermaid
flowchart LR
    cjson["cjson<br/>(estática)"]
    core["lfa_core<br/>automaton, algorithms, trace"]
    app["lfa_app<br/>json_io, workspace"]
    civet["civetweb<br/>(só com LFA_BUILD_WEB)"]
    cli["automatos-cli"]
    web["automatos-web"]
    tests["lfa-tests"]
    mem["lfa-memory-tests<br/>(lfa_checked + lfa_alloc)"]
    core --> app
    cjson --> app
    app --> cli
    app --> web
    civet --> web
    app --> tests
```

| Opção | Padrão | Efeito |
| --- | --- | --- |
| `LFA_BUILD_WEB` | `ON` | Inclui os alvos CivetWeb e `automatos-web`. Os alvos do terminal e dos testes em C são independentes do servidor HTTP. |
| `LFA_MEMORY_TESTS` | `ON` | Recompila o motor com o alocador de teste para `lfa-memory-tests` |
| `LFA_SANITIZERS` | `OFF` | ASan/UBSan em GCC/Clang fora do Windows |

O código do núcleo e da aplicação compila em **C11 estrito** (`CMAKE_C_EXTENSIONS OFF`) com `-Wall -Wextra -Wpedantic`. O lançador [iniciar-terminal.cmd](../iniciar-terminal.cmd) configura `build-cli` com `LFA_BUILD_WEB=OFF` e abre o menu.

[← Algoritmos](02-algoritmos.md) · [Índice](README.md) · [Próximo: Formato e API →](04-formato-e-api.md)
