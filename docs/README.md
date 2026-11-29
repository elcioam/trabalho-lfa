# Documentação do Laboratório de Autômatos Finitos

[Voltar ao README principal](../README.md)

## Como começar

- [Instalação e execução](instalacao.md) para preparar as ferramentas, compilar e iniciar o terminal ou a interface web.
- [Guia de uso](uso.md) para conhecer as operações, preparar arquivos e seguir exemplos com resultados esperados.
- [Testes e verificação](05-testes.md#57-como-rodar) para executar as verificações automatizadas.

## Referência técnica

| # | Capítulo | Conteúdo |
| --- | --- | --- |
| 1 | [Fundamentos teóricos](01-fundamentos.md) | Alfabeto, linguagem, AFD, AFN, AFN-λ, completude, equivalência e minimização. |
| 2 | [Algoritmos](02-algoritmos.md) | Definição formal, justificativa, pseudocódigo, custo, execução e função em C para cada operação. |
| 3 | [Arquitetura e código](03-arquitetura.md) | Decisões de projeto, estruturas de dados, funções e ciclo de uma requisição. |
| 4 | [Formato dos arquivos, API e rastro](04-formato-e-api.md) | JSON, TXT, integração HTTP, roteiros, limites e códigos de erro. |
| 5 | [Testes e verificação](05-testes.md) | Oráculos independentes, verificação de memória, integração e bateria de estresse. |

## Roteiros de leitura

**Teoria aplicada.** [1 · Fundamentos](01-fundamentos.md) → [2 · Algoritmos](02-algoritmos.md) → [2.10 · Pipeline completo](02-algoritmos.md#pipeline-completo-cadeiajson-até-o-afd-mínimo).

**Entender o código.** [3 · Arquitetura](03-arquitetura.md) → [2 · Algoritmos](02-algoritmos.md), nas seções "No código" → [5 · Testes](05-testes.md).

**Integrar ou depurar.** [4 · Formato e API](04-formato-e-api.md) → [3.6 · Ciclo de uma requisição](03-arquitetura.md#36-sessão-e-o-ciclo-de-uma-requisição-workspacec).

**Apresentar o trabalho.** [Instalação](instalacao.md) → [Conversão de um AFN-λ em AFD mínimo](uso.md#converter-um-afn-λ-em-afd-mínimo) → [Interseção de dois AFDs](uso.md#comparar-duas-linguagens).

## Como as interfaces se conectam ao motor

```mermaid
flowchart LR
    CLI["Terminal em C"] --> APP["Aplicação em C<br/>JSON e sessão"]
    WEB["Interface React<br/>grafo SVG"] --> HTTP["Servidor HTTP local<br/>CivetWeb"]
    HTTP --> APP
    APP --> CORE["Motor C11<br/>simulação e algoritmos"]
```

## Exemplos usados na documentação

| Arquivo | Autômato(s) | Aparece em |
| --- | --- | --- |
| [cadeia.json](../examples/cadeia.json) | AFN-λ com dois iniciais: palavras que contêm `a` | simulação, pipeline completo |
| [termina_ab_afn.json](../examples/termina_ab_afn.json) | AFN: palavras que terminam em `ab` | AFN, determinização |
| [minimizavel.json](../examples/minimizavel.json) | AFD com estado inalcançável e estados equivalentes | minimização |
| [termina_bb_redundante.json](../examples/termina_bb_redundante.json) | AFD com marcação em duas rodadas | minimização |
| [pares.json](../examples/pares.json) | "par de `a`" e "termina em `b`" | complemento, produto |
| [a_par_b_impar.json](../examples/a_par_b_impar.json) | "par de `a`" e "ímpar de `b`" | formato do arquivo |
| [alfabetos_diferentes.json](../examples/alfabetos_diferentes.json) | `a*` e `b*` | completar com outro alfabeto, união via λ |
| [palavras.txt](../examples/palavras.txt) | lista de palavras | teste em lote |

## Glossário rápido

| Termo | Significado |
| --- | --- |
| **AF1, AF2** | Espaços da sessão com o 1º e o 2º autômato do arquivo |
| **Resultado** (`RESULT`) | Espaço com o autômato produzido pela última operação |
| **Promover** ("Usar resultado") | Copiar o Resultado para AF1 ou AF2 |
| **Restaurar** | Voltar AF1 ou AF2 à versão importada |
| **Rastro** | Lista de eventos que explica uma simulação ou operação |
| **Fecho-λ** | Estados alcançáveis só por transições vazias |
| **Poço** | Estado não final com laços em todos os símbolos |
| **Completo** | AFD com transição para todo par (estado, símbolo) |
| **Distinguível** | Par de estados separado por alguma palavra |
| **Produto** | Autômato cujos estados são pares de estados de dois AFDs |
| **Pré-condição** | Exigência de uma operação, como "AFD completo" |
| **`&`** | Representação de λ no arquivo JSON |
