# 5. Testes e verificação

[← Formato e API](04-formato-e-api.md) · [Índice](README.md)

A suíte compara as respostas do motor com **oráculos implementados separadamente**. Os testes de palavras conferem vereditos individuais. Os testes de equivalência percorrem todas as configurações alcançáveis e procuram uma palavra que separe as linguagens. A suíte também cobre memória, arquivos e integração das interfaces.

## Sumário

1. [Visão geral](#51-visão-geral)
2. [Testes de memória com falhas forçadas](#52-testes-de-memória-com-falhas-forçadas)
3. [Suíte do motor em C](#53-suíte-do-motor-em-c-engineteststest_mainc)
4. [Terminal e HTTP](#54-terminal-e-http)
5. [Bateria de estresse](#55-bateria-de-estresse)
6. [Geometria do grafo e dependências](#56-geometria-do-grafo-e-dependências)
7. [Como rodar](#57-como-rodar)

---

## 5.1 Visão geral

| Teste | Arquivo | O que garante |
| --- | --- | --- |
| Motor (CTest `motor`) | [engine/tests/test_main.c](../engine/tests/test_main.c) | Simulação, conversões, minimização, sessão, arquivos e limites, comparados a oráculos em C |
| Memória (CTest `memoria`) | mesma suíte + [alloc_check.c](../engine/tests/alloc_check.c) | Nenhum vazamento ou *double free*; a sessão sobrevive a falhas de `malloc` |
| Terminal | [scripts/cli-smoke.mjs](../scripts/cli-smoke.mjs) | Menu, exportação/reimportação, entradas inválidas, caracteres de controle escapados |
| HTTP | [scripts/integration.mjs](../scripts/integration.mjs) | Todas as rotas, erros, limites de 2 MiB, servidor estático e proteções |
| Estresse | [scripts/stress.mjs](../scripts/stress.mjs) + [stress-oracle.mjs](../scripts/stress-oracle.mjs) | Centenas de autômatos aleatórios, comparação exata de linguagens, entradas adversárias |
| Geometria | [scripts/graph-layout.test.mjs](../scripts/graph-layout.test.mjs) | O desenho do grafo não gera curvas inválidas nem cruzamentos evitáveis |
| Dependências | [scripts/audit-dependencies.mjs](../scripts/audit-dependencies.mjs) | O núcleo só usa a biblioteca padrão de C; o terminal não depende do CivetWeb |

---

## 5.2 Testes de memória com falhas forçadas

`lfa-memory-tests` recompila o motor incluindo [alloc_check.h](../engine/tests/alloc_check.h) em todos os arquivos. Isso substitui `malloc`, `calloc`, `realloc` e `free` por versões que:

1. registram cada ponteiro vivo numa tabela hash, abortando em `free` de ponteiro desconhecido ou repetido;
2. contam alocações vivas e o pico de bytes;
3. podem **falhar de propósito** depois de N alocações (`lfa_test_fail_after(N)`).

O teste varia N de 0 até centenas e, para cada valor, executa uma operação ou uma rota da API e confere que:

- o resultado é um erro `MEMORY` (status 500) ou um sucesso válido, nunca um estado inconsistente;
- **a sessão não mudou**: mesmos ponteiros em AF1/RESULT, mesma revisão e mesmo rastro;
- o número de alocações vivas voltou ao valor de antes. Nada vazou.

No fim, o programa exige **zero alocações pendentes**. Esse teste valida o desenho transacional de [§3.6](03-arquitetura.md#36-sessão-e-o-ciclo-de-uma-requisição-workspacec).

---

## 5.3 Suíte do motor em C (engine/tests/test_main.c)

### Oráculo de simulação

`oracle()` decide a aceitação **sem usar fecho nem `move`**. Ele faz uma busca em largura sobre **configurações** `(estado, posição na palavra)`:

```
começa em (i, 0) para todo inicial i
de (q, k), para cada transição q → p:
    se λ:           vai para (p, k)
    se símbolo wₖ:  vai para (p, k + 1)
aceita se alcançar (f, |w|) com f final
```

É a definição de "existe um caminho que consome a palavra", escrita de forma diferente da simulação por conjuntos do motor. As duas precisam concordar em todas as palavras testadas.

### Equivalência de AFDs

`dfa_equivalent(a, b)` percorre em largura os **pares** de estados `(δ̂_a(w), δ̂_b(w))` alcançáveis. Transições ausentes são tratadas como um poço implícito. Os AFDs são equivalentes se nenhum par alcançável tem um componente final e o outro não. É um teste **exato**, não por amostragem, porque cobre todas as palavras.

### Casos verificados

| Grupo | Conteúdo |
| --- | --- |
| `transformations` | 24 AFN-λ aleatórios de 5 estados, com dois iniciais e ciclo λ, passam por unificar → remover λ → determinizar → minimizar. Cada etapa é comparada com o oráculo nas **127 palavras** de comprimento ≤ 6 sobre `{a, b}`. Também confere que minimizar duas vezes não muda nada, que o complemento inverte toda resposta, que união/interseção/diferença seguem `x∨y`, `x∧y` e `x∧¬y`, que a união via λ equivale à união por produto e que o conjunto vazio aparece como poço na determinização. |
| `minimization_classes` | Caso montado à mão: inicial com índice alto, estado inalcançável e duas classes alternadas. Confere o número de estados, as transições e a equivalência. |
| `sessions` | Importação dos exemplos, operações, promoção, restauração, exportação e reimportação, inclusive o rollback quando uma etapa falha |
| `limits` | Configurações válidas e inválidas, `STATE_LIMIT` ao unificar com 512 estados, determinizações com 512 e 1.024 subconjuntos, `WORD_LIMIT`, `TRACE_LIMIT` e corpo acima de 2 MiB |
| `allocation_failures` | Só na versão de memória ([§5.2](#52-testes-de-memória-com-falhas-forçadas)) |

---

## 5.4 Terminal e HTTP

**[cli-smoke.mjs](../scripts/cli-smoke.mjs)** alimenta o menu por `stdin` e confere a saída:

- as quatro conversões, testes de palavra e de arquivo, exportação/reimportação, promoção e restauração;
- operações binárias, início sem arquivo, cancelamento e opção inválida;
- linha com NUL, linha longa e último comando sem quebra de linha;
- descrição com caracteres de controle exibida de forma escapada e exportada como última chave do autômato;
- limite de estados configurado na inicialização e sessão preservada após uma importação acima desse limite.

**[integration.mjs](../scripts/integration.mjs)** sobe `automatos-web` numa porta livre e faz cerca de 80 requisições:

- conversões e linguagens com os exemplos;
- importações inválidas, que precisam ser recusadas sem mudar a sessão;
- uma `descricao` que leva o corpo a exatamente 2 MiB (aceito), 1 byte a mais (413), e a exportação que precisa usar JSON compacto para caber;
- `descricao` na raiz (recusada) e chaves embaralhadas (lidas igual);
- `Origin` externa (403) e servidor de arquivos estáticos;
- importação e minimização com 1.024 estados, incluindo o resumo de marcações no rastro.

---

## 5.5 Bateria de estresse

[stress.mjs](../scripts/stress.mjs) gera cenários aleatórios **reproduzíveis por semente** e grava os arquivos e um relatório em `build/stress/seed-<semente>/`.

### Oráculos independentes ([stress-oracle.mjs](../scripts/stress-oracle.mjs))

| Função | Método |
| --- | --- |
| `configurationOracle` | Busca em configurações `(estado, posição)`, como no C, mas escrita em JavaScript |
| `compareLanguage(saída, entradas, regra)` | Simula em paralelo o autômato produzido e os de entrada, como **conjuntos de estados**, percorrendo todas as tuplas alcançáveis. Em cada tupla, confere `aceita(saída) = regra(aceita(entrada₁), aceita(entrada₂))`. Um erro vem com o **contraexemplo** (a palavra). |
| `minimumSize` | Calcula o número de estados do AFD mínimo por **refinamento de partições** (Moore), um algoritmo diferente da tabela de pares do motor |

As regras usadas: identidade (conversões), `!a` (complemento), `a || b` (união), `a && b` (interseção) e `a && !b` (diferença).

### Fases

| Fase | O que faz |
| --- | --- |
| `adversarial` | ~175 entradas inválidas: JSON truncado, chaves duplicadas por escape (`automato1`), tipos errados em cada campo, `descricao` na raiz, NUL, limites. Cada uma precisa falhar com o **código e o caminho** esperados e sem alterar a sessão. |
| `generated` | 96 cenários (padrão): AFN, AFD e AFD parcial aleatórios; a cadeia de conversões; minimização (tamanho conferido com `minimumSize`); complemento; união, interseção e diferença; união via λ; exportação e reimportação; testes de palavra com rastro e de arquivo com BOM, CRLF, `é`, emoji, `&` e tabulação |
| `reordering` | Renomeia estados com nomes que colidem com os gerados (`inicio_0`, `poco_0`, `D0`, …) e embaralha a ordem das listas. A linguagem precisa ser a mesma. |
| final | Terminal com TXT e símbolo inválido, e o modo `--script`, cujo rastro precisa ser **idêntico** ao da web |

Uma rodada típica: cerca de 540 arquivos, 1.950 requisições, 790 comparações exatas de linguagem e 7.000 palavras.

---

## 5.6 Geometria do grafo e dependências

- **[graph-layout.test.mjs](../scripts/graph-layout.test.mjs)**: para grafos completos de 2 a 8 estados, confere que não há coordenadas `NaN`, que cada seta termina na borda do círculo, que ida e volta ficam separadas, que a seta inicial não coincide com outra rota e que não há cruzamentos evitáveis.
- **[audit-dependencies.mjs](../scripts/audit-dependencies.mjs)**: lê os `#include` do núcleo e aceita apenas cabeçalhos da biblioteca padrão. Confere também que `automatos-cli` não vincula o CivetWeb e que o diretório `vendor` contém só o necessário.

---

## 5.7 Como rodar

Na raiz do repositório, gere a versão web e o frontend, com `LFA_MEMORY_TESTS=ON` na configuração do CMake. Execute os testes com os comandos abaixo. Os scripts que verificam a API iniciam o próprio servidor em uma porta disponível. [Guia de instalação e execução](instalacao.md)

```powershell
ctest --test-dir build --output-on-failure
node scripts/cli-smoke.mjs
node scripts/integration.mjs
node scripts/audit-dependencies.mjs
node scripts/graph-layout.test.mjs
node scripts/stress.mjs
```

Para repetir o estresse com outra semente e mais cenários:

```powershell
$env:LFA_STRESS_SEED = "18112026"
$env:LFA_STRESS_CASES = "256"
node scripts/stress.mjs
```

`LFA_CLI` e `LFA_WEB` apontam os scripts para executáveis em outra pasta de compilação. Uma falha no estresse imprime a semente e o contexto e grava o relatório, para que o caso possa ser reproduzido.

[← Formato e API](04-formato-e-api.md) · [Índice](README.md)
