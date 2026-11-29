# 1. Fundamentos teóricos

[← Índice](README.md) · [Próximo: Algoritmos →](02-algoritmos.md)

Este capítulo reúne a teoria que o programa implementa. Cada conceito traz a definição formal e a forma como aparece no projeto. Os capítulos seguintes partem destas definições.

## Sumário

1. [Alfabetos, palavras e linguagens](#11-alfabetos-palavras-e-linguagens)
2. [Autômato finito determinístico (AFD)](#12-autômato-finito-determinístico-afd)
3. [Autômato finito não determinístico (AFN)](#13-autômato-finito-não-determinístico-afn)
4. [AFN com transições vazias (AFN-λ)](#14-afn-com-transições-vazias-afn-λ)
5. [Equivalência entre os modelos](#15-equivalência-entre-os-modelos)
6. [AFD completo e estado poço](#16-afd-completo-e-estado-poço)
7. [Equivalência de estados e AFD mínimo](#17-equivalência-de-estados-e-afd-mínimo)
8. [Propriedades de fechamento](#18-propriedades-de-fechamento-das-linguagens-regulares)
9. [Como o programa classifica um autômato](#19-como-o-programa-classifica-um-autômato)
10. [Notação usada no projeto](#110-notação-usada-no-projeto)

---

## 1.1 Alfabetos, palavras e linguagens

| Conceito | Definição | Exemplo |
| --- | --- | --- |
| **Alfabeto** `Σ` | Conjunto finito e não vazio de símbolos. | `Σ = {a, b}` |
| **Palavra** (cadeia) | Sequência finita de símbolos de `Σ`. | `abba` |
| **Palavra vazia** `λ` | Palavra de comprimento 0. Alguns livros usam `ε`. | `λ` |
| **Comprimento** `|w|` | Quantidade de símbolos de `w`. | `|abba| = 4`, `|λ| = 0` |
| **Concatenação** `uv` | Os símbolos de `u` seguidos dos de `v`. `λ` é o elemento neutro: `λw = wλ = w`. | `ab · ba = abba` |
| **`Σ*`** | Conjunto de **todas** as palavras sobre `Σ`, incluindo `λ`. | `{λ, a, b, aa, ab, …}` |
| **`Σ⁺`** | `Σ*` sem a palavra vazia. | `{a, b, aa, …}` |
| **Linguagem** `L` | Qualquer subconjunto de `Σ*`. | `L = {w ∈ {a,b}* : w contém a}` |

Uma linguagem pode ser finita, como `{a, ab}`, ou infinita, como "todas as palavras com quantidade par de `a`". Um autômato finito descreve uma linguagem possivelmente infinita com uma quantidade **finita** de estados.

> **No projeto.** O alfabeto é a lista `alfabeto` do JSON. Cada símbolo é **um caractere ASCII visível**, por exemplo `a`, `0` ou `#`. Espaço e `&` não são permitidos como símbolo. O `&` é reservado para representar `λ` nas transições. No teste de palavras, o campo vazio representa `λ`.

---

## 1.2 Autômato finito determinístico (AFD)

Um **AFD** é uma 5-upla `M = (Q, Σ, δ, q₀, F)`:

| Componente | Significado | Chave no JSON |
| --- | --- | --- |
| `Q` | Conjunto finito de estados | `estados` |
| `Σ` | Alfabeto de entrada | `alfabeto` |
| `δ : Q × Σ → Q` | Função de transição. Cada par (estado, símbolo) leva a **no máximo um** estado. | `transicoes` |
| `q₀ ∈ Q` | Estado inicial, **único** | `estados-iniciais` (com 1 item) |
| `F ⊆ Q` | Estados finais (de aceitação) | `estados-finais` |

### Função de transição estendida

`δ` lê um símbolo. Para ler uma palavra inteira, define-se `δ̂ : Q × Σ* → Q` por recursão:

```
δ̂(q, λ)  = q
δ̂(q, wa) = δ(δ̂(q, w), a)        para w ∈ Σ*, a ∈ Σ
```

### Aceitação

```
M aceita w   ⟺   δ̂(q₀, w) ∈ F
L(M) = { w ∈ Σ* : M aceita w }
```

A computação de um AFD é um **único caminho**: começa em `q₀`, segue uma transição por símbolo e para. A palavra é aceita se o caminho termina num estado final.

### Exemplo: quantidade par de `a`

Arquivo [pares.json](../examples/pares.json), `automato1`:

```mermaid
stateDiagram-v2
    direction LR
    [*] --> par
    par --> impar : a
    impar --> par : a
    par --> par : b
    impar --> impar : b
    par : par (final)
```

| δ | a | b |
| --- | --- | --- |
| → **par** (final) | impar | par |
| impar | par | impar |

Leitura de `abaa`: `par →a impar →b impar →a par →a impar`. O último estado, `impar`, não é final, logo a palavra é **rejeitada** (ela tem três `a`).

---

## 1.3 Autômato finito não determinístico (AFN)

Um **AFN** é `N = (Q, Σ, δ, I, F)` com duas diferenças em relação ao AFD:

1. `δ : Q × Σ → 𝒫(Q)`. Um par (estado, símbolo) pode levar a **zero, um ou vários** estados. `𝒫(Q)` é o conjunto das partes de `Q`.
2. `I ⊆ Q`. Pode haver **vários estados iniciais**. Muitos livros usam um único inicial; este projeto aceita vários porque a conversão para um único inicial também faz parte do trabalho.

### Execução por conjuntos

Em vez de um caminho, o AFN mantém o **conjunto de estados ativos**. Para um conjunto `S` e um símbolo `a`:

```
move(S, a) = ⋃ { δ(q, a) : q ∈ S }
```

Estendendo para palavras:

```
δ̂(S, λ)  = S
δ̂(S, wa) = move(δ̂(S, w), a)

N aceita w   ⟺   δ̂(I, w) ∩ F ≠ ∅
```

Uma forma de ler isso: o AFN aceita se **existe pelo menos um** caminho que consome a palavra inteira e termina num final. Os caminhos que ficam sem transição simplesmente morrem, sem rejeitar a palavra por si só.

### Exemplo: palavras que terminam em `ab`

Arquivo [termina_ab_afn.json](../examples/termina_ab_afn.json):

```mermaid
stateDiagram-v2
    direction LR
    [*] --> p
    p --> p : a, b
    p --> q : a
    q --> r : b
    r : r (final)
```

Em `p`, lendo `a`, o autômato pode ficar em `p` ou "apostar" que este `a` inicia o sufixo `ab` e ir para `q`. Leitura de `bab`:

| Passo | Símbolo | Ativos |
| --- | --- | --- |
| início | — | `{p}` |
| 1 | `b` | `{p}` |
| 2 | `a` | `{p, q}` |
| 3 | `b` | `{p, r}` → contém `r`, **aceita** |

---

## 1.4 AFN com transições vazias (AFN-λ)

Um **AFN-λ** permite transições que **não consomem símbolo**: `δ : Q × (Σ ∪ {λ}) → 𝒫(Q)`. No JSON, essas transições usam o símbolo `&`.

### Fecho-λ

O **fecho-λ** de um conjunto `S` é o menor conjunto que contém `S` e é fechado sob transições `λ`:

```
fecho-λ(S) = S ∪ { p : existe caminho q →λ … →λ p com q ∈ S }
```

Todo estado pertence ao próprio fecho (caminho de zero passos). Um ciclo `λ` não causa repetição infinita, porque o fecho é um **conjunto**: cada estado entra uma única vez.

### Execução

```
ativos₀    = fecho-λ(I)
ativosᵢ₊₁  = fecho-λ( move(ativosᵢ, wᵢ₊₁) )

N aceita w   ⟺   ativos_|w| ∩ F ≠ ∅
```

O fecho é aplicado **no início** e **depois de cada símbolo**. Isso cobre caminhos com qualquer quantidade de `λ` antes, entre e depois dos símbolos. Para a palavra vazia, basta olhar `fecho-λ(I)`: o autômato aceita `λ` quando algum final é alcançável dos iniciais só por `λ`.

### Exemplo: palavras que contêm pelo menos um `a`

Arquivo [cadeia.json](../examples/cadeia.json). Tem **dois iniciais** e transições `λ` nos dois sentidos entre `q0` e `q1`:

```mermaid
stateDiagram-v2
    direction LR
    [*] --> q0
    [*] --> q1
    q0 --> q1 : λ
    q1 --> q0 : λ
    q0 --> q0 : b
    q1 --> q2 : a
    q2 --> q2 : a, b
    q2 : q2 (final)
```

Rastro real produzido pelo programa para `abba`:

```
[word_initial] Início: fecho-λ dos estados iniciais = {q0, q1}.
[word_step]    Passo 1: consumir 'a' e aplicar fecho-λ → {q2}.
[word_step]    Passo 2: consumir 'b' e aplicar fecho-λ → {q2}.
[word_step]    Passo 3: consumir 'b' e aplicar fecho-λ → {q2}.
[word_step]    Passo 4: consumir 'a' e aplicar fecho-λ → {q2}.
[word_result]  ACEITA: há estado final ativo ao terminar a palavra.
```

---

## 1.5 Equivalência entre os modelos

Dois autômatos são **equivalentes** quando reconhecem a mesma linguagem: `L(M₁) = L(M₂)`.

**Teorema (Rabin–Scott).** AFD, AFN e AFN-λ reconhecem exatamente a mesma classe de linguagens, as **linguagens regulares**.

- Todo AFD já é um AFN: basta ver cada `δ(q, a) = p` como o conjunto `{p}`.
- Todo AFN-λ pode ser convertido num AFN sem `λ`, com os mesmos estados. Isso é a **remoção de λ** ([§2.3](02-algoritmos.md#23-remoção-de-transições-λ)).
- Todo AFN pode ser convertido num AFD pela **construção de subconjuntos** ([§2.4](02-algoritmos.md#24-determinização-construção-de-subconjuntos)). O AFD pode ter até `2ⁿ` estados para um AFN de `n` estados. O não determinismo não aumenta o poder de reconhecimento, mas pode tornar a descrição exponencialmente menor.

O programa implementa essas conversões como uma **cadeia de etapas**, cada uma preservando a linguagem:

```mermaid
flowchart LR
    A["AFN-λ<br/>vários iniciais"] -->|Unificar iniciais| B["AFN-λ<br/>1 inicial"]
    B -->|Remover λ| C["AFN"]
    C -->|Determinizar| D["AFD"]
    D -->|Completar| E["AFD completo"]
    E -->|Minimizar| F["AFD mínimo"]
```

---

## 1.6 AFD completo e estado poço

Um AFD é **completo** quando `δ` é **total**: para todo estado `q` e todo símbolo `a ∈ Σ` existe `δ(q, a)`. Num AFD **parcial**, faltar uma transição significa que a computação morre ali e a palavra é rejeitada.

Para completar, cria-se um **estado poço** (também chamado de estado morto ou de erro):

- não é final;
- tem laços para todos os símbolos;
- recebe toda transição que faltava.

Entrar no poço tem o mesmo efeito que a transição ausente: a palavra nunca mais pode ser aceita. Por isso a linguagem não muda.

**Por que completar?** Três operações dependem de um `δ` total:

| Operação | Por que precisa de AFD completo |
| --- | --- |
| Complemento | Inverter os finais só inverte a aceitação se **toda** palavra terminar em algum estado. Num AFD parcial, as palavras que morrem continuariam rejeitadas depois da inversão. |
| Produto (união, interseção, diferença) | Os dois componentes avançam juntos. Se um deles morrer, o par deixa de existir e a **união** perderia palavras aceitas só pelo outro. |
| Minimização | O algoritmo de pares compara `δ(p, a)` e `δ(q, a)`. Ambos precisam existir. |

---

## 1.7 Equivalência de estados e AFD mínimo

Dois estados `p` e `q` de um AFD completo são **equivalentes** (`p ≡ q`) quando nenhuma palavra os distingue:

```
p ≡ q   ⟺   para toda w ∈ Σ*:   δ̂(p, w) ∈ F  ⟺  δ̂(q, w) ∈ F
```

Se existe `w` com `δ̂(p, w) ∈ F` e `δ̂(q, w) ∉ F` (ou o contrário), `w` **distingue** `p` e `q`.

**Observações usadas pelo algoritmo:**

1. `λ` distingue um final de um não final, porque `δ̂(p, λ) = p`.
2. Se o símbolo `a` leva `p` e `q` a um par já distinguido por `w`, então `aw` distingue `p` e `q`.
3. `≡` é uma **relação de equivalência** (reflexiva, simétrica e transitiva). Ela particiona os estados em classes.
4. Estados equivalentes vão, por cada símbolo, a estados equivalentes. Por isso uma classe inteira pode virar um único estado.

**Teorema (Myhill–Nerode, consequência).** Toda linguagem regular tem um AFD completo com o **menor número possível de estados**, único a menos de renomeação. Ele é obtido ao:

1. descartar os estados **inalcançáveis** a partir do inicial;
2. unir cada classe de estados equivalentes num só estado.

O algoritmo está em [§2.6](02-algoritmos.md#26-minimização).

---

## 1.8 Propriedades de fechamento das linguagens regulares

Se `L₁` e `L₂` são regulares sobre o mesmo `Σ`, também são regulares:

| Linguagem | Definição | Construção no projeto |
| --- | --- | --- |
| Complemento `L̄₁` | `Σ* − L₁` | Inverter finais de um AFD completo ([§2.7](02-algoritmos.md#27-complemento)) |
| União `L₁ ∪ L₂` | palavras de `L₁` **ou** de `L₂` | Produto com regra "ou" ([§2.8](02-algoritmos.md#28-produto-união-interseção-e-diferença)) ou união via λ ([§2.9](02-algoritmos.md#29-união-via-λ)) |
| Interseção `L₁ ∩ L₂` | palavras de `L₁` **e** de `L₂` | Produto com regra "e" |
| Diferença `L₁ − L₂` | de `L₁` e **não** de `L₂` | Produto com regra "e não". Equivale a `L₁ ∩ L̄₂`. |

A **diferença não é comutativa**: `L₁ − L₂ ≠ L₂ − L₁` em geral. Por isso a ordem dos operandos importa na interface.

O **universo** do complemento depende do alfabeto. Com `Σ = {a}`, o complemento de `a*` é vazio. Com `Σ = {a, b}`, é o conjunto das palavras que contêm `b`. O programa sempre exibe o `Σ` considerado.

---

## 1.9 Como o programa classifica um autômato

A classificação é calculada pelo motor a cada resposta, em [automaton.c](../engine/src/automaton.c), e nunca é lida do arquivo:

```mermaid
flowchart TD
    S{"Tem transição &<br/>(λ)?"} -->|sim| L["AFN-λ"]
    S -->|não| I{"Exatamente 1 inicial<br/>e no máximo 1 destino<br/>por (estado, símbolo)?"}
    I -->|não| N["AFN"]
    I -->|sim| D["AFD"]
    D --> C{"Todo (estado, símbolo)<br/>tem destino?"}
    C -->|sim| DC["AFD completo"]
    C -->|não| DP["AFD parcial"]
```

| Função | Regra |
| --- | --- |
| `automaton_has_epsilon` | Alguma transição usa `&`. |
| `automaton_is_dfa` | Sem `λ`, um inicial e nenhum estado com duas saídas pelo mesmo símbolo. |
| `automaton_is_complete` | É AFD e `automaton_next(q, a) ≥ 0` para todo `q` e `a`. |
| `automaton_type` | Devolve `"AFN-λ"`, `"AFD"` ou `"AFN"`, nessa prioridade. |

Um AFD parcial continua sendo AFD. A completude é uma propriedade à parte, mostrada na interface como "AFD completo".

---

## 1.10 Notação usada no projeto

| Na teoria | No JSON / código | Na tela |
| --- | --- | --- |
| `λ` (ou `ε`) | `&` (constante `LFA_EPSILON`) | `λ` |
| `Q` | `estados`, `Automaton.names[]` | círculos do grafo |
| `I` (iniciais) | `estados-iniciais`, `Automaton.initial` | seta vinda de fora |
| `F` (finais) | `estados-finais`, `Automaton.final` | círculo duplo |
| `δ(p, a) ∋ q` | `["p", "q", "a"]` (origem, destino, símbolo) | seta `p → q` com rótulo `a` |
| `S ⊆ Q` | `StateSet` (vetor de marcas 0/1) | `{q0, q1}` |
| `∅` | conjunto sem marcas | `∅` |
| AFD parcial / completo | `automaton_is_complete` | "AFD" / "AFD completo" |

[← Índice](README.md) · [Próximo: Algoritmos →](02-algoritmos.md)
