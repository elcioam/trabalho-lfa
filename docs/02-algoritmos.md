# 2. Algoritmos: teoria e implementação

[← Fundamentos](01-fundamentos.md) · [Índice](README.md) · [Próximo: Arquitetura →](03-arquitetura.md)

Cada seção segue o mesmo roteiro:

1. **Objetivo.** O que a operação recebe e devolve.
2. **Teoria.** A definição formal e o motivo de a linguagem resultante ser a esperada.
3. **Algoritmo.** Pseudocódigo independente da linguagem de programação.
4. **Exemplo executado.** Saída real do rastro do programa, obtida com os arquivos de [examples](../examples).
5. **No código.** Função, estruturas usadas e eventos de rastro emitidos.
6. **Custo.** Complexidade em função de `n = |Q|`, `k = |Σ|` e `m` = número de transições.

Todos os algoritmos estão em [algorithms.c](../engine/src/algorithms.c), exceto a simulação e o fecho-λ, que ficam em [automaton.c](../engine/src/automaton.c).

## Sumário

| § | Operação | Identificador na API | Entrada exigida |
| --- | --- | --- | --- |
| [2.0](#20-padrões-comuns-a-todos-os-algoritmos) | Padrões comuns | — | — |
| [2.1](#21-simulação-de-palavras-e-fecho-λ) | Simulação de palavras e fecho-λ | `word-test`, `file-test` | qualquer autômato |
| [2.2](#22-unificação-dos-estados-iniciais) | Unificar estados iniciais | `normalize_initial` | mais de um inicial |
| [2.3](#23-remoção-de-transições-λ) | Remover transições λ | `remove_epsilon` | tem λ |
| [2.4](#24-determinização-construção-de-subconjuntos) | Determinizar | `determinize` | sem λ |
| [2.5](#25-completar-afd-estado-poço-e-alfabeto) | Completar AFD | `complete` | AFD |
| [2.6](#26-minimização) | Minimizar | `minimize` | AFD completo |
| [2.7](#27-complemento) | Complemento | `complement` | AFD completo |
| [2.8](#28-produto-união-interseção-e-diferença) | União, interseção, diferença | `union`, `intersection`, `difference` | 2 AFDs completos, mesmo Σ |
| [2.9](#29-união-via-λ) | União via λ | `union_epsilon` | 2 autômatos quaisquer |
| [2.10](#210-pré-condições-e-encadeamento) | Pré-condições e encadeamento | — | — |
| [2.11](#211-resumo-de-custos) | Resumo de custos | — | — |

---

## 2.0 Padrões comuns a todos os algoritmos

Os algoritmos compartilham uma estrutura que garante três propriedades: **a entrada nunca é alterada**, **um erro não deixa memória vazando** e **o rastro explica cada decisão**.

```c
Automaton *algorithm_x(const Automaton *a, Trace *t, LfaError *e) {
    if (!allowed("x", a, NULL, e)) return NULL;      // 1. pré-condição
    Automaton *r = automaton_new(e);                 // 2. resultado novo (ou automaton_clone)
    if (!r) return NULL;
    ...                                              // 3. construção
    TraceEvent *event = trace_emit(t, e, "tipo", "mensagem %s", ...);
    if (t && !event) goto fail;                      // 4. falha no rastro aborta
    if (event) { event->state = q; event->after = conjunto; }
    ...
    return r;
fail: automaton_free(r); return NULL;                // 5. limpeza única
}
```

| Elemento | Papel |
| --- | --- |
| `const Automaton *a` | As entradas são somente leitura. O resultado é sempre um objeto novo. |
| `allowed(...)` | Consulta `operation_blocked`, a mesma função que a interface usa para habilitar os botões. O motor nunca confia que a interface já checou. |
| `generated(r, "D", origem, e)` | Cria um estado com nome `prefixo + índice` (`D0`, `D1`, …) e guarda em `origins[]` de onde ele veio, como `{q0, q1}`. |
| `trace_emit(t, …)` | Com `t == NULL` (teste em lote), só registra no log. Com rastro, cria um evento com mensagem e campos numéricos. |
| `goto fail` | Qualquer falha, como limite de estados, de transições ou de memória, libera o resultado parcial. O chamador recebe `NULL` e o erro em `LfaError`. |

Os conjuntos de estados são `StateSet`, um vetor `member[LFA_MAX_STATES]` de 0/1. Comparar dois conjuntos é um `memcmp` e uni-los é um laço. Os detalhes estão em [§3.3](03-arquitetura.md#33-estruturas-de-dados).

---

## 2.1 Simulação de palavras e fecho-λ

### Objetivo

Decidir se `w ∈ L(N)` para qualquer autômato (AFD, AFN ou AFN-λ) e registrar os estados ativos e as transições usadas em cada passo.

### Teoria

Pela definição de [§1.4](01-fundamentos.md#14-afn-com-transições-vazias-afn-λ):

```
ativos₀   = fecho-λ(I)
ativosᵢ   = fecho-λ( move(ativosᵢ₋₁, wᵢ) )
aceita    ⟺  ativos_|w| ∩ F ≠ ∅
```

A mesma rotina serve para os três tipos. Num AFD, o fecho não acrescenta nada e cada conjunto tem no máximo um estado, então a simulação percorre o caminho único do AFD.

### Algoritmo do fecho-λ (busca em largura)

```
fecho(S):
    fila ← todos os estados de S
    enquanto fila não vazia:
        q ← remove(fila)
        para cada transição q →λ p:
            se p ∉ S:  S ← S ∪ {p};  insere(fila, p)
    devolve S
```

Cada estado entra **no máximo uma vez** na fila, porque só é inserido quando ainda não pertence a `S`. Isso garante término mesmo com ciclos `λ`, como `q0 ⇄ q1` em `cadeia.json`.

### Algoritmo da simulação

```
testar(w):
    para cada símbolo de w:  se não ∈ Σ → erro INVALID_WORD (posição)
    ativos ← fecho(I)                              evento word_initial
    para i = 1 … |w|:
        ativos ← fecho(move(ativos, wᵢ))           evento word_step
    aceita ← ativos ∩ F ≠ ∅                        evento word_result
```

A palavra inteira é **validada antes** da simulação. Assim, `az` é **inválida** (símbolo `z` fora de Σ na posição 2), e não simplesmente rejeitada. A distinção importa: rejeitar é uma resposta sobre a linguagem, enquanto `az` nem é uma palavra de `Σ*`.

### Exemplo executado

`cadeia.json`, palavra `abba`: veja o rastro em [§1.4](01-fundamentos.md#14-afn-com-transições-vazias-afn-λ). Repare que o passo 1 sai de `{q0, q1}` (fecho dos iniciais) e chega a `{q2}` pela transição `q1 →a q2`.

### No código

| Parte | Local |
| --- | --- |
| Simulação | `automaton_test` em [automaton.c:252](../engine/src/automaton.c#L252) |
| Fecho-λ | `automaton_closure` em [automaton.c:158](../engine/src/automaton.c#L158) |
| `move` | `automaton_move` em [automaton.c:172](../engine/src/automaton.c#L172) |
| Mensagem de símbolo inválido | `invalid_word` em [automaton.c:231](../engine/src/automaton.c#L231) |

`automaton_closure` e `automaton_move` recebem, opcionalmente, um vetor `used`. Quando há rastro, eles anotam o **ID** de cada transição percorrida (`automaton_move` percorre `edges[]` de `0` a `edge_count − 1` para preservar a ordem original dos IDs). A interface usa esses IDs para acender exatamente as setas do grafo que participaram do passo. Sem rastro (teste em lote e construções), os vetores são `NULL` e `automaton_move` percorre diretamente as listas de adjacência `head[q]`.

| Evento | Campos preenchidos |
| --- | --- |
| `word_initial` | `before` = iniciais, `after` = fecho, `edges` = transições λ usadas, `position = 0` |
| `word_step` | `before`, `after`, `symbol`, `position = i`, `edges` |
| `word_result` | `after` = ativos finais, `marked` = aceita |

### Custo

Cada passo visita no máximo todas as transições uma vez em `move` e outra vez no fecho: **O(|w| · (n + m))**.

---

## 2.2 Unificação dos estados iniciais

### Objetivo

Transformar um autômato com vários iniciais `I = {i₁, …, iₖ}` num equivalente com **um único** inicial.

### Teoria

Cria-se um estado novo `s`, que passa a ser o único inicial, com transições `s →λ iⱼ` para cada antigo inicial:

```
Q' = Q ∪ {s}        I' = {s}        F' = F
δ' = δ ∪ { (s, λ, iⱼ) : iⱼ ∈ I }
```

**Por que preserva a linguagem.** `fecho-λ({s}) ⊇ I`. Logo, depois do fecho inicial, os ativos de `N'` contêm os ativos de `N`, mais o próprio `s`. Como `s` não tem transições por símbolo e não é final, ele não altera nenhum passo seguinte nem a aceitação.

> **Detalhe.** Se algum inicial antigo fosse final, `λ` continua aceita: `fecho-λ({s})` alcança esse final.

### Exemplo executado

`cadeia.json` (iniciais `q0` e `q1`):

```
[initial_link] inicio_0 --λ→ q0: preserva a possibilidade de iniciar neste estado.
[initial_link] inicio_0 --λ→ q1: preserva a possibilidade de iniciar neste estado.
```

O resultado tem estados `q0, q1, q2, inicio_0` e inicial `inicio_0`.

### No código

`algorithm_initial` em [algorithms.c:50](../engine/src/algorithms.c#L50).

1. Clona a entrada.
2. Escolhe o primeiro nome `inicio_0`, `inicio_1`, … que **não exista** na entrada. Isso evita colisão se o usuário já tiver um estado chamado `inicio_0`.
3. Zera `r->initial` e marca só o novo estado.
4. Adiciona uma aresta `&` para cada antigo inicial e emite `initial_link`.

O resultado continua sendo AFN-λ. Por isso o passo natural seguinte é **remover λ**.

**Custo:** O(n + m), dominado pela cópia.

---

## 2.3 Remoção de transições λ

### Objetivo

Dado um AFN-λ `N = (Q, Σ, δ, I, F)`, construir um AFN **sem λ** `N' = (Q, Σ, δ', I, F')` com os mesmos estados e `L(N') = L(N)`.

### Teoria

A ideia é "pré-calcular" os caminhos `λ` dentro das transições por símbolo:

```
δ'(q, a) = fecho-λ( move( fecho-λ({q}), a ) )
F'       = { q ∈ Q : fecho-λ({q}) ∩ F ≠ ∅ }
I'       = I
```

- **Transições.** Um passo de `N'` por `a` corresponde, em `N`, a: zero ou mais `λ`, depois `a`, depois zero ou mais `λ`. É exatamente o que a fórmula calcula.
- **Finais.** Em `N`, uma palavra pode ser aceita seguindo `λ` **depois** do último símbolo. Em `N'` não existe mais `λ`, então `q` deve ser final quando um final é alcançável de `q` só por `λ`. Isso também preserva a aceitação de `λ`: um inicial passa a ser final se seu fecho contém um final.

**Esboço da prova.** Por indução em `|w|`, os ativos de `N'` depois de ler `w`, fechados por `λ` em `N`, são iguais aos ativos de `N`. A regra de `F'` transforma "fecho ∩ F ≠ ∅" em "ativos ∩ F' ≠ ∅".

### Algoritmo

```
para cada q ∈ Q:
    C[q] ← fecho({q})                              evento epsilon_closure
    q ∈ F'  ⟺  C[q] ∩ F ≠ ∅
para cada q ∈ Q, para cada a ∈ Σ:
    destinos ← fecho(move(C[q], a))                evento epsilon_transition
    para cada p ∈ destinos:  adiciona q →a p
```

### Exemplo executado

Continuando de [§2.2](#22-unificação-dos-estados-iniciais) (resultado da unificação de `cadeia.json`):

```
[epsilon_closure] Fecho-λ(q0) = {q0, q1}; final no resultado: não.
[epsilon_closure] Fecho-λ(q1) = {q0, q1}; final no resultado: não.
[epsilon_closure] Fecho-λ(q2) = {q2}; final no resultado: sim.
[epsilon_closure] Fecho-λ(inicio_0) = {q0, q1, inicio_0}; final no resultado: não.
[epsilon_transition] δ'(q0, a) = fecho-λ(move(fecho-λ(q0), a)) = {q2}.
[epsilon_transition] δ'(q0, b) = fecho-λ(move(fecho-λ(q0), b)) = {q0, q1}.
[epsilon_transition] δ'(q1, a) = … = {q2}.
[epsilon_transition] δ'(q1, b) = … = {q0, q1}.
[epsilon_transition] δ'(q2, a) = … = {q2}.
[epsilon_transition] δ'(q2, b) = … = {q2}.
[epsilon_transition] δ'(inicio_0, a) = … = {q2}.
[epsilon_transition] δ'(inicio_0, b) = … = {q0, q1}.
```

Note `δ'(q1, b) = {q0, q1}`. Em `N`, `q1` não tem transição por `b`. Porém `q1 →λ q0 →b q0` e depois `q0 →λ q1`. A fórmula encontra esse caminho.

O resultado é um **AFN** (por exemplo, `q0` vai a `q0` e a `q1` por `b`), pronto para determinizar.

### No código

`algorithm_remove_epsilon` em [algorithms.c:73](../engine/src/algorithms.c#L73).

- `closure[q]` é um **cache**: o fecho de cada estado é calculado uma única vez e reutilizado para todos os símbolos.
- `final_in(a, &closure[q])` implementa `fecho ∩ F ≠ ∅`.
- O resultado mantém os nomes e as origens dos estados e os mesmos iniciais.
- `automaton_add_edge` ignora arestas repetidas, então a união de destinos não gera duplicatas.

**Custo:** n fechos de O(n + m) cada, mais n·k cálculos de `move` + fecho: **O(n·k·(n + m))**.

---

## 2.4 Determinização (construção de subconjuntos)

### Objetivo

Dado um AFN **sem λ** `N = (Q, Σ, δ, I, F)`, construir um AFD `D` com `L(D) = L(N)`.

### Teoria

Cada estado de `D` representa um **conjunto** de estados de `N`, exatamente o conjunto de ativos que `N` teria depois do mesmo prefixo:

```
Q_D  ⊆ 𝒫(Q)
q₀_D = I
δ_D(S, a) = move(S, a) = ⋃ { δ(q, a) : q ∈ S }
F_D  = { S : S ∩ F ≠ ∅ }
```

**Invariante.** Depois de ler `w`, o AFD está no estado que representa `δ̂_N(I, w)`. Logo `D` aceita `w` ⟺ esse conjunto contém um final ⟺ `N` aceita `w`.

**Só subconjuntos alcançáveis.** Existem `2ⁿ` subconjuntos, mas a construção cria apenas os que aparecem a partir de `I`. Em muitos casos práticos isso é bem menos que `2ⁿ`.

**O conjunto vazio.** Se `move(S, a) = ∅`, cria-se o estado `∅`. Como `move(∅, a) = ∅` para todo `a`, ele recebe laços automaticamente e funciona como **poço**. Por isso o AFD produzido aqui **já sai completo**.

### Algoritmo

```
D0 ← I;  fila ← [D0]
enquanto fila não vazia:
    S ← próximo da fila
    S é final  ⟺  S ∩ F ≠ ∅                     evento subset
    para cada a ∈ Σ:
        T ← move(S, a)
        se T ainda não é estado de D:  cria Dₖ = T;  insere na fila
        adiciona S →a T                             evento subset_transition
```

### Exemplo 1: o AFN de "termina em ab"

Arquivo [termina_ab_afn.json](../examples/termina_ab_afn.json):

```
[subset] D0 representa {p}; final se o subconjunto contém algum final original: não.
[subset_transition] D0 --a→ D1
[subset_transition] D0 --b→ D0
[subset] D1 representa {p, q}; …: não.
[subset_transition] D1 --a→ D1
[subset_transition] D1 --b→ D2
[subset] D2 representa {p, r}; …: sim.
[subset_transition] D2 --a→ D1
[subset_transition] D2 --b→ D0
```

```mermaid
stateDiagram-v2
    direction LR
    [*] --> D0
    D0 --> D1 : a
    D0 --> D0 : b
    D1 --> D1 : a
    D1 --> D2 : b
    D2 --> D1 : a
    D2 --> D0 : b
    D0 : D0 = {p}
    D1 : D1 = {p, q}
    D2 : D2 = {p, r} (final)
```

Dos `2³ = 8` subconjuntos possíveis, só 3 são alcançáveis.

### Exemplo 2: aparecimento do conjunto vazio

AFN com `s →a t` e nada mais, `Σ = {a, b}`:

```
[subset] D0 representa {s}; … não.
[subset_transition] D0 --a→ D1
[subset_transition] D0 --b→ D2
[subset] D1 representa {t}; … sim.
[subset_transition] D1 --a→ D2
[subset_transition] D1 --b→ D2
[subset] D2 representa ∅; … não.
[subset_transition] D2 --a→ D2
[subset_transition] D2 --b→ D2
```

`D2 = ∅` é o poço, criado sem nenhuma regra especial.

### Exemplo 3: continuação de `cadeia.json`

Aplicada ao resultado de [§2.3](#23-remoção-de-transições-λ), a determinização produz `D0 = {inicio_0}`, `D1 = {q2}` (final) e `D2 = {q0, q1}`.

### No código

`algorithm_determinize` em [algorithms.c:111](../engine/src/algorithms.c#L111).

- `subsets[i]` guarda o `StateSet` representado pelo estado `i` do AFD.
- **A fila é o próprio laço `for (q = 0; q < r->count; ++q)`**: como `r->count` cresce quando um subconjunto novo é criado, o laço visita os novos estados na ordem de criação. Isso é uma busca em largura sem estrutura de fila separada.
- A busca por um subconjunto já existente compara bytes com `memcmp`. Isso funciona porque `StateSet` é **canônico**: o mesmo conjunto tem sempre os mesmos bytes.
- Cada estado guarda em `origins[]` o texto `{p, q}`. A interface mostra essa origem ao lado do nome `D1`.
- A pré-condição é apenas "sem λ". Determinizar um AFD também funciona e produz um AFD completo equivalente.

O resultado respeita o limite de estados definido na inicialização. A suíte usa a linguagem em que o nono símbolo a partir do fim é `a` para verificar uma determinização com `2⁹ = 512` subconjuntos no limite padrão. A versão com o décimo símbolo exige `2¹⁰ = 1.024` e devolve `STATE_LIMIT` com a configuração padrão.

**Custo:** com `d` estados gerados, cada um faz k cálculos de `move` (O(n + m)) e uma busca linear entre os `d` existentes: **O(d·k·(n + m + d·n))**. No pior caso, `d = 2ⁿ`.

---

## 2.5 Completar AFD (estado poço e alfabeto)

### Objetivo

Dado um AFD possivelmente parcial, produzir um AFD **completo** equivalente. Opcionalmente, ampliar o alfabeto com os símbolos de outro autômato.

### Teoria

Veja [§1.6](01-fundamentos.md#16-afd-completo-e-estado-poço). Formalmente, com `Σ' = Σ ∪ Σ_extra` e um estado novo `⊥`:

```
δ'(q, a) = δ(q, a)   se definido
δ'(q, a) = ⊥         caso contrário (inclusive q = ⊥)
F' = F               (⊥ não é final)
```

**Por que preserva a linguagem.** Uma palavra que usava só transições definidas segue o mesmo caminho. Uma palavra que encontrava uma transição ausente morria e era rejeitada. Agora ela entra em `⊥`, nunca sai e é rejeitada do mesmo jeito.

**Alfabeto ampliado.** Ao acrescentar um símbolo `c` que não existia em `Σ`, toda transição por `c` vai para o poço. A linguagem, vista como conjunto de palavras, não muda: nenhuma palavra com `c` é aceita. O que muda é o **universo** `Σ'*`, o que importa para o complemento e para o produto.

### Algoritmo

```
r ← cópia de a;  Σ_r ← Σ_a ∪ Σ_extra             evento alphabet
poço ← nenhum
para q = 0 … (enquanto q < |Q_r|):                 # inclui o poço quando ele nasce
    para cada c ∈ Σ_r:
        se δ_r(q, c) não existe:
            se poço não existe: cria poço (não final)
            adiciona q →c poço                       evento complete_transition
```

### Exemplo executado

[alfabetos_diferentes.json](../examples/alfabetos_diferentes.json): AF1 aceita `a*` com `Σ = {a}`. Completar AF1 usando AF2 (`Σ = {b}`) como alfabeto adicional:

```
[alphabet] Alfabeto utilizado: {a, b}. Símbolos novos exigem transições para o poço.
[complete_transition] A --b→ poco_0: completa transição ausente sem acrescentar palavras aceitas.
[complete_transition] poco_0 --a→ poco_0: …
[complete_transition] poco_0 --b→ poco_0: …
```

```mermaid
stateDiagram-v2
    direction LR
    [*] --> A
    A --> A : a
    A --> poco_0 : b
    poco_0 --> poco_0 : a, b
    A : A (final)
```

Quando o AFD já é completo no alfabeto usado, como na saída da determinização, a operação só emite `alphabet` e devolve uma cópia.

### No código

`algorithm_complete` em [algorithms.c:152](../engine/src/algorithms.c#L152).

- `alphabet_source` é o segundo espaço escolhido na interface (opcional). `alphabet_copy` insere seus símbolos mantendo o alfabeto **ordenado**. A ordem canônica é o que permite `automaton_same_alphabet` comparar alfabetos com um `memcmp`.
- O poço é criado **na primeira lacuna**, com o primeiro nome livre `poco_0`, `poco_1`, ….
- Como o laço usa `r->count`, que aumenta quando o poço é criado, o próprio poço também é visitado e recebe seus laços. Não há código especial para isso.

**Custo:** O(n·k·grau) para verificar as lacunas, ou O(n·k + m) considerando a lista de saídas.

### Fluxo para alfabetos diferentes

Para combinar dois AFDs com alfabetos diferentes no produto:

1. Completar AF1 com AF2 como alfabeto adicional → **Usar resultado em AF1**.
2. Completar AF2 com o novo AF1 como alfabeto adicional → **Usar resultado em AF2**.
3. Agora ambos são completos sobre `Σ₁ ∪ Σ₂` e o produto está liberado.

---

## 2.6 Minimização

### Objetivo

Dado um AFD **completo** `M`, construir o AFD completo com o **menor número de estados** que reconhece `L(M)`.

### Teoria

Veja [§1.7](01-fundamentos.md#17-equivalência-de-estados-e-afd-mínimo). O algoritmo implementado é o **algoritmo de preenchimento da tabela** (*table-filling*, ou de Moore/Huffman). Ele calcula quais pares de estados são **distinguíveis**:

```
Base:     {p, q} é distinguível se exatamente um deles é final.      (palavra λ)
Indução:  {p, q} é distinguível se existe a ∈ Σ tal que
          {δ(p, a), δ(q, a)} já é distinguível.                       (palavra a·w)
Repete a indução até nenhum par novo ser marcado.
```

**Correção.**

- *Tudo que é marcado é distinguível.* A base usa `λ`. A indução monta a palavra `aw` a partir da palavra `w` que distingue os destinos.
- *Tudo que é distinguível é marcado.* Por indução no comprimento da menor palavra `w` que distingue o par: se `w = λ`, a base marca. Se `w = aw'`, então `w'` distingue os destinos por `a`. Eles foram marcados numa rodada anterior, e o par será marcado na rodada seguinte.
- *Término.* Cada rodada que continua marca pelo menos um par novo, e há no máximo `n(n−1)/2` pares.

Ao final, os pares **não marcados** são exatamente os equivalentes. As classes de equivalência viram os estados do AFD mínimo:

```
Q_min  = { [q] : q alcançável }
δ_min([q], a) = [δ(q, a)]           (bem definido: membros equivalentes vão a classes iguais)
q₀_min = [q₀]
F_min  = { [q] : q ∈ F }            (uma classe é toda final ou toda não final)
```

**Por que remover os inalcançáveis primeiro.** Um estado inalcançável nunca é usado por palavra nenhuma, mas pode não ser equivalente a ninguém. Se ficasse, o resultado não seria mínimo. O exemplo `minimizavel.json` tem exatamente esse caso.

### Algoritmo

```
1. R ← estados alcançáveis a partir de q₀ (BFS)          evento reachable
2. para cada par {p, q} ⊆ R:
       se p ∈ F xor q ∈ F:  marca {p, q}                evento distinguishable (λ)
3. repete:
       mudou ← falso
       para cada par {p, q} ⊆ R não marcado:
           para cada a ∈ Σ:
               se {δ(p,a), δ(q,a)} marcado:
                   marca {p, q}; mudou ← verdadeiro      evento distinguishable (a)
                   próximo par
   até não mudar
4. para cada p ∈ R ainda sem classe (em ordem de índice):
       classe nova Mₖ ← {p} ∪ { q ∈ R : {p, q} não marcado }   evento equivalence_class
5. transições de Mₖ ← transições do representante p, mapeadas para as classes
                                                          evento minimize_result
```

### Exemplo 1: estado inalcançável e estados equivalentes

[minimizavel.json](../examples/minimizavel.json): `A` inicial; `B` e `C` finais; `D` sem entradas.

```
[reachable] 3 de 4 estados são alcançáveis. Somente inalcançáveis serão descartados antes da tabela.
[distinguishable] Par (B, A) distinguível pela palavra vazia: apenas um estado é final.
[distinguishable] Par (C, A) distinguível pela palavra vazia: apenas um estado é final.
[equivalence_class] M0 = {A}: estados não distinguidos por nenhuma palavra.
[equivalence_class] M1 = {B, C}: estados não distinguidos por nenhuma palavra.
[minimize_result] Minimização concluída: 4 → 2 estados, preservando a linguagem.
```

`D` sai na etapa 1. O par `(B, C)` nunca é marcado: os dois são finais e, por `a` e por `b`, vão a `B` ou `C`, que formam um par não marcado.

### Exemplo 2: marcação em mais de uma rodada

[termina_bb_redundante.json](../examples/termina_bb_redundante.json): AFD completo para "termina em `bb`", com estados redundantes.

| δ | a | b |
| --- | --- | --- |
| → A | B | C |
| B | A | D |
| C | A | E |
| D | B | E |
| **E** (final) | A | E |

Rastro real:

```
[reachable] 5 de 5 estados são alcançáveis.
[distinguishable] Par (E, A) distinguível pela palavra vazia: apenas um estado é final.
[distinguishable] Par (E, B) distinguível pela palavra vazia: …
[distinguishable] Par (E, C) distinguível pela palavra vazia: …
[distinguishable] Par (E, D) distinguível pela palavra vazia: …
[distinguishable] Par (C, A) distinguível: 'b' leva ao par já marcado (E, C).
[distinguishable] Par (C, B) distinguível: 'b' leva ao par já marcado (E, D).
[distinguishable] Par (D, A) distinguível: 'b' leva ao par já marcado (E, C).
[distinguishable] Par (D, B) distinguível: 'b' leva ao par já marcado (E, D).
[equivalence_class] M0 = {A, B}
[equivalence_class] M1 = {C, D}
[equivalence_class] M2 = {E}
[minimize_result] Minimização concluída: 5 → 3 estados, preservando a linguagem.
```

A tabela final. `λ` indica marcado na base, `b` indica marcado pela indução com o símbolo `b` e `·` indica não marcado (equivalentes):

|   | A | B | C | D |
| --- | --- | --- | --- | --- |
| **B** | · | | | |
| **C** | b | b | | |
| **D** | b | b | · | |
| **E** | λ | λ | λ | λ |

Os pares `(A, B)` e `(C, D)` nunca são marcados. Em `(A, B)`, `a` leva a `(B, A)` e `b` a `(C, D)`, nenhum marcado. Em `(C, D)`, `a` leva a `(A, B)` e `b` a `(E, E)`. Resultado:

```mermaid
stateDiagram-v2
    direction LR
    [*] --> M0
    M0 --> M0 : a
    M0 --> M1 : b
    M1 --> M0 : a
    M1 --> M2 : b
    M2 --> M0 : a
    M2 --> M2 : b
    M0 : M0 = {A, B}
    M1 : M1 = {C, D}
    M2 : M2 = {E} (final)
```

Interpretação: `M0` = "não terminou em b", `M1` = "terminou em exatamente um b", `M2` = "terminou em bb".

### No código

`algorithm_minimize` em [algorithms.c:308](../engine/src/algorithms.c#L308), com `reachable_states` em [algorithms.c:290](../engine/src/algorithms.c#L290).

| Etapa | Implementação |
| --- | --- |
| Alcançáveis | BFS com fila de inteiros. Num AFD completo, `automaton_next` sempre devolve um destino válido. |
| Tabela | Matriz de `n × n` bytes, alocada conforme o tamanho da entrada e mantida **simétrica**. A consulta funciona em qualquer ordem. |
| Rodadas | `do { … } while (changed)`. Ao marcar um par, o `break` passa ao próximo par. |
| Classes | `group[q]` = classe de `q`. O representante de cada classe é o estado de **menor índice**. Basta comparar com ele porque, ao final, "não marcado" é uma relação de equivalência. |
| Inicial e finais | A classe é inicial se contém o inicial. É final se o representante é final, pois a classe é homogênea. |
| Transições | Usam o representante: `group[automaton_next(rep, a)]`. |

Os nomes `M0`, `M1`, … guardam em `origins[]` os membros da classe, como `{A, B}`.

Cada rodada percorre O(n²·k) pares e símbolos. Na rodada `r`, ficam marcados todos os pares distinguíveis por palavras de comprimento ≤ `r`, e a menor palavra que distingue dois estados tem comprimento < n. Há no máximo n rodadas úteis, com custo total de **O(n³·k)** e memória **O(n²)** para a tabela. O rastro detalha até 8.192 marcas (trocando nomes de estados por índices quando os quatro rótulos do passo somam mais de `2 · LFA_MAX_NAME` = 256 bytes, para preservar o limite de 32 MiB), resume as demais em `distinguishable_summary` e apresenta todas as classes de equivalência.

---

## 2.7 Complemento

### Objetivo

Dado um AFD **completo** `M` sobre `Σ`, construir `M̄` com `L(M̄) = Σ* − L(M)`.

### Teoria

```
M̄ = (Q, Σ, δ, q₀, Q − F)
```

Num AFD completo, toda palavra `w ∈ Σ*` termina em **exatamente um** estado `δ̂(q₀, w)`. Esse estado está em `F` ou em `Q − F`, nunca nos dois e nunca em nenhum. Trocar `F` por `Q − F` troca, portanto, a resposta de toda palavra.

**Por que exigir completude.** Num AFD parcial, uma palavra pode "morrer" sem terminar em estado nenhum. Ela é rejeitada por `M` e continuaria rejeitada por `M̄`, embora pertença ao complemento.

**Por que exigir AFD.** Num AFN, `w` pode levar a vários estados, alguns finais e outros não. Inverter os finais não inverte a regra "existe um final ativo".

### Exemplo executado

`pares.json`, AF1 (quantidade par de `a`):

```
[complement_state] par: final sim → não. Universo: Σ* para Σ = {a, b}.
[complement_state] impar: final não → sim. Universo: Σ* para Σ = {a, b}.
```

O resultado aceita as palavras com quantidade **ímpar** de `a`.

### No código

`algorithm_complement` clona o autômato e inverte cada marca de `final`. A mensagem do rastro registra o alfabeto `Σ` usado no complemento. [algorithms.c:182](../engine/src/algorithms.c#L182) · [Fechamento das linguagens regulares](01-fundamentos.md#18-propriedades-de-fechamento-das-linguagens-regulares)

**Custo:** O(n + m).

---

## 2.8 Produto: união, interseção e diferença

### Objetivo

Dados dois AFDs **completos** sobre o **mesmo** `Σ`, `M₁ = (Q₁, Σ, δ₁, s₁, F₁)` e `M₂ = (Q₂, Σ, δ₂, s₂, F₂)`, construir um AFD para `L₁ ∪ L₂`, `L₁ ∩ L₂` ou `L₁ − L₂`.

### Teoria

O **autômato produto** simula `M₁` e `M₂` em paralelo. Cada estado é um **par**:

```
Q = Q₁ × Q₂ (apenas os pares alcançáveis)
δ((p, q), a) = (δ₁(p, a), δ₂(q, a))
q₀ = (s₁, s₂)
```

**Invariante.** Depois de ler `w`, o produto está em `(δ̂₁(s₁, w), δ̂₂(s₂, w))`. A regra de finais escolhe a operação:

| Operação | Par `(p, q)` é final quando | Linguagem |
| --- | --- | --- |
| União | `p ∈ F₁` **ou** `q ∈ F₂` | `L₁ ∪ L₂` |
| Interseção | `p ∈ F₁` **e** `q ∈ F₂` | `L₁ ∩ L₂` |
| Diferença | `p ∈ F₁` **e** `q ∉ F₂` | `L₁ − L₂` |

**Por que mesmo alfabeto e completude.** O par só avança se **os dois** componentes têm transição pelo símbolo. Se `M₂` não tiver transição por `a` em `q`, o par morre, e a união perderia as palavras aceitas só por `M₁`. A diferença também falharia: palavras rejeitadas por "morte" em `M₂` deveriam ser aceitas.

### Algoritmo

```
P0 ← (s₁, s₂);  fila ← [P0]
enquanto fila não vazia:
    (p, q) ← próximo
    final segundo a regra                              evento product_pair
    para cada a ∈ Σ:
        destino ← (δ₁(p, a), δ₂(q, a))
        se destino é par novo: cria Pₖ; insere na fila
        adiciona (p, q) →a destino                      evento product_transition
```

### Exemplo executado: interseção

[pares.json](../examples/pares.json): AF1 = "quantidade par de `a`", AF2 = "termina em `b`".

```
[product_pair] P0 = (par, outro). Final: não; regra: final nos dois operandos.
[product_transition] P0 --a→ P1
[product_transition] P0 --b→ P2
[product_pair] P1 = (impar, outro). Final: não; …
[product_transition] P1 --a→ P0
[product_transition] P1 --b→ P3
[product_pair] P2 = (par, termina_b). Final: sim; …
[product_transition] P2 --a→ P1
[product_transition] P2 --b→ P2
[product_pair] P3 = (impar, termina_b). Final: não; …
[product_transition] P3 --a→ P0
[product_transition] P3 --b→ P3
```

```mermaid
stateDiagram-v2
    direction LR
    [*] --> P0
    P0 --> P1 : a
    P0 --> P2 : b
    P1 --> P0 : a
    P1 --> P3 : b
    P2 --> P1 : a
    P2 --> P2 : b
    P3 --> P0 : a
    P3 --> P3 : b
    P0 : P0 = (par, outro)
    P1 : P1 = (impar, outro)
    P2 : P2 = (par, termina_b) (final)
    P3 : P3 = (impar, termina_b)
```

Teste: `aab` termina em `P2` (aceita); `ab` termina em `P3` (rejeitada, pois tem um `a` só).

Com os mesmos operandos, a **diferença** `AF1 − AF2` produz os mesmos pares e transições, mudando só os finais: agora o único final é `P0 = (par, outro)`, que significa "par de `a` e não termina em `b`". Veja que `λ` é aceita, pois tem zero `a` e não termina em `b`.

### No código

`algorithm_union` e `algorithm_product` chamam `build_product` com a regra correspondente à união, interseção ou diferença. [algorithms.c:232](../engine/src/algorithms.c#L232)

- `pair_a[i]` e `pair_b[i]` guardam os componentes do estado `i` do resultado.
- Como na determinização, o laço sobre `r->count` funciona como **fila em largura**, e só pares alcançáveis são criados.
- Os nomes são `P0`, `P1`, …, com origem `(p, q)`.
- A interface mostra os dois operandos lado a lado. Ao reproduzir um `product_pair`, ela acende `left` no AF1, `right` no AF2 e `state` no resultado.

**Custo:** com `d ≤ |Q₁|·|Q₂|` pares alcançáveis, **O(d·k·(grau + d))**, por causa da busca linear do par.

---

## 2.9 União via λ

### Objetivo

Construir um autômato para `L₁ ∪ L₂` **sem exigir nada** dos operandos: podem ser AFN, AFN-λ, parciais e com alfabetos diferentes.

### Teoria

É a construção de Thompson para a união:

```
Q = {U0} ∪ cópia(Q₁) ∪ cópia(Q₂)         (cópias disjuntas)
Σ = Σ₁ ∪ Σ₂
I = {U0}
δ = δ₁ ∪ δ₂ ∪ { U0 →λ i : i ∈ I₁ ∪ I₂ }
F = F₁ ∪ F₂
```

A partir de `U0`, o fecho-λ ativa os iniciais dos dois operandos. Depois, as duas cópias evoluem de forma independente, porque não há transições entre elas. A palavra é aceita se uma das cópias termina num final.

As **cópias disjuntas** importam: se os dois operandos tiverem um estado chamado `q0`, eles continuam sendo estados diferentes no resultado.

Comparando com o produto: a união via λ é mais simples e aceita qualquer entrada, mas produz um **AFN-λ**. A união por produto exige preparar os operandos, mas já produz um **AFD**, pronto para complemento ou minimização.

### Exemplo executado

`alfabetos_diferentes.json` (AF1 = `a*`, AF2 = `b*`):

```
[union_operand] Copiado operando 1: 1 estados; U0 ligado por λ aos iniciais. Aceita se qualquer operando aceitar.
[union_operand] Copiado operando 2: 1 estados; U0 ligado por λ aos iniciais. Aceita se qualquer operando aceitar.
```

```mermaid
stateDiagram-v2
    direction LR
    [*] --> U0
    U0 --> U1 : λ
    U0 --> U2 : λ
    U1 --> U1 : a
    U2 --> U2 : b
    U1 : U1 = Operando 1, A (final)
    U2 : U2 = Operando 2, B (final)
```

O resultado aceita `a*` e `b*`, mas não `ab`.

### No código

`algorithm_union_epsilon` em [algorithms.c:199](../engine/src/algorithms.c#L199).

- Para cada operando, `offset = r->count` antes da cópia. Cada transição `(from, to)` vira `(from + offset, to + offset)`. Esse **deslocamento de índices** é o que torna as cópias disjuntas.
- Todos os estados ganham nomes novos (`U1`, `U2`, …). A origem `Operando 1: A` preserva o nome antigo para consulta.

**Custo:** O(n₁ + n₂ + m₁ + m₂).

---

## 2.10 Pré-condições e encadeamento

As pré-condições ficam **num único lugar**, `operation_blocked` em [algorithms.c:7](../engine/src/algorithms.c#L7). A função é usada:

- pelo próprio algoritmo, via `allowed`, antes de qualquer cálculo;
- pela sessão, que calcula a disponibilidade de **todas** as operações para **todas** as combinações de operandos e envia isso à interface (`state.availability`);
- pelo terminal e pela web, que mostram o motivo do bloqueio.

| Operação | Bloqueada quando | Mensagem |
| --- | --- | --- |
| `normalize_initial` | ≤ 1 inicial | Esta conversão exige múltiplos estados iniciais. |
| `remove_epsilon` | sem λ | O autômato já não possui transições λ. |
| `determinize` | tem λ | Remova as transições λ antes de determinizar. |
| `complete` | não é AFD | Converta para AFD antes de completar. |
| `minimize`, `complement` | não é AFD / não é completo | Converta para AFD primeiro. / Execute Completar AFD primeiro. |
| `union`, `intersection`, `difference` | falta operando, não são AFDs, alfabetos diferentes ou incompletos | uma mensagem para cada caso |
| `union_epsilon` | falta o segundo operando | Selecione o segundo autômato. |

### Pipeline completo: `cadeia.json` até o AFD mínimo

| Etapa | Entrada | Resultado | Estados |
| --- | --- | --- | --- |
| Original | — | AFN-λ, iniciais `{q0, q1}` | 3 |
| Unificar iniciais | AF1 | AFN-λ, inicial `inicio_0` | 4 |
| Remover λ | Resultado | AFN | 4 |
| Determinizar | Resultado | AFD completo: `{inicio_0}`, `{q2}`, `{q0, q1}` | 3 |
| Completar | Resultado | nada a fazer (já completo) | 3 |
| Minimizar | Resultado | `M0 = {D0, D2}`, `M1 = {D1}` | **2** |

O AFD mínimo final:

```mermaid
stateDiagram-v2
    direction LR
    [*] --> M0
    M0 --> M1 : a
    M0 --> M0 : b
    M1 --> M1 : a, b
    M1 : M1 (final)
```

É o AFD esperado para "contém pelo menos um `a`": `M0` = "ainda não vi `a`", `M1` = "já vi `a`".

---

## 2.11 Resumo de custos

`n` = estados, `k` = símbolos, `m` = transições e `d` = estados gerados no resultado.

| Operação | Custo | Tamanho do resultado |
| --- | --- | --- |
| Simulação de `w` | O(\|w\|·(n + m)) | — |
| Unificar iniciais | O(n + m) | n + 1 |
| Remover λ | O(n·k·(n + m)) | n estados, até n²·k transições |
| Determinizar | O(d·k·(n + m + d·n)) | d ≤ 2ⁿ |
| Completar | O(n·k + m) | n ou n + 1 |
| Minimizar | O(n³·k) | ≤ n |
| Complemento | O(n + m) | n |
| Produto | O(d·k·(grau + d)) | d ≤ n₁·n₂ |
| União via λ | O(n₁ + n₂ + m₁ + m₂) | n₁ + n₂ + 1 |

Cada autômato comporta 512 estados por padrão, 32 símbolos e 8.192 transições. O limite de estados pode ser configurado na inicialização. [Limites do motor](04-formato-e-api.md#46-limites)

[← Fundamentos](01-fundamentos.md) · [Índice](README.md) · [Próximo: Arquitetura →](03-arquitetura.md)
