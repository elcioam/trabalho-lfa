<h1 align="center">Laboratório de Autômatos Finitos</h1>

<p align="center">
  <strong>Simulação de autômatos e operações sobre linguagens regulares</strong><br>
  Trabalho da disciplina de Linguagens Formais e Autômatos (LFA)
</p>

<p align="center">
  <a href="docs/03-arquitetura.md#31-visão-geral-em-camadas"><img src="docs/imagens/selos/c11.svg" alt="Motor em C11"></a>
  <a href="docs/uso.md#terminal"><img src="docs/imagens/selos/terminal.svg" alt="Versão de terminal em C"></a>
  <a href="docs/04-formato-e-api.md#41-arquivo-de-autômatos-json"><img src="docs/imagens/selos/cjson.svg" alt="Leitura e escrita de JSON com cJSON"></a>
  <a href="docs/uso.md#interface-web"><img src="docs/imagens/selos/web.svg" alt="Interface web em React e TypeScript"></a>
</p>

<p align="center">
  <a href="#como-executar">Como executar</a> ·
  <a href="#funcionalidades">Funcionalidades</a> ·
  <a href="#documentação">Documentação</a> ·
  <a href="#equipe">Equipe</a>
</p>

<p align="center">
  <img src="docs/imagens/web-simulacao.jpg" width="960" alt="Simulação de abba no navegador. O estado final q2 está ativo no grafo."><br>
  <em>Teste de <code>abba</code> em <a href="examples/cadeia.json">cadeia.json</a>. A palavra é aceita com <code>q2</code> ativo no último passo.</em>
</p>

## Como executar

No GitHub, use **Code → Download ZIP**, extraia o arquivo e abra o **PowerShell** na pasta que contém `CMakeLists.txt`. Com Git instalado, use os comandos abaixo para obter o projeto e entrar na pasta.

```powershell
git clone https://github.com/elcioam/trabalho-lfa.git
Set-Location trabalho-lfa
```

Para preparar o terminal no Windows, instale CMake, GCC e Make juntos pelo MSYS2. Se essas ferramentas já funcionam no PowerShell, siga direto para o lançador. A interface web também requer Node.js com npm. [Instalação das ferramentas e instruções para Linux e macOS](docs/instalacao.md)

### Terminal em C

O lançador compila a versão de terminal e abre o menu.

```powershell
.\iniciar-terminal.cmd
```

Para conferir a instalação, selecione **11 → 1** para carregar o exemplo e depois **3 → 1** para testar `abba`. O programa deve mostrar **RESULTADO: ACEITA**. [Menu completo do terminal](docs/uso.md#terminal)

### Interface web

Compile o motor, instale as dependências do frontend a partir do arquivo de versões e gere a página.

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
npm.cmd --prefix frontend ci
npm.cmd --prefix frontend run build
.\build\automatos-web.exe --port 8080 --web frontend/dist
```

Com o servidor aberto, acesse `http://127.0.0.1:8080`. Em **Arquivos**, carregue **AFN-λ · contém pelo menos um a** e teste `abba`. Pressione Enter no terminal do servidor para encerrar. [Abrir o laboratório local](http://127.0.0.1:8080) · [Guia da interface web](docs/uso.md#interface-web)

> [!TIP]
> O limite padrão é de **512 estados por autômato**. Use `--max-states N` na inicialização para configurar de 1 a 1.024 estados. [Exemplos de configuração](docs/instalacao.md#limite-de-estados)

## Funcionalidades

| Recurso | O que é possível fazer |
| --- | --- |
| **Arquivos e inspeção** | Importar até dois autômatos, carregar exemplos e consultar descrições, estados, alfabeto e transições. O programa classifica AFD, AFN e AFN-λ e indica a completude dos AFDs. A web também aceita arquivo arrastado ou JSON colado. |
| **Reconhecimento** | Testar uma palavra, inclusive λ, ou um arquivo TXT com várias palavras. Cada entrada é classificada como aceita, rejeitada ou inválida. |
| **Conversões** | Unificar iniciais, remover transições λ, converter AFN em AFD, completar um AFD com estado poço e minimizar. O completamento também permite adotar o alfabeto combinado de dois autômatos. |
| **Operações de linguagem** | Calcular complemento, união, interseção e diferença ordenada de AFDs. A união via λ aceita dois autômatos finitos e produz um AFN-λ. |
| **Passo a passo** | Inspecionar o rastro de uma simulação ou operação. A web oferece reprodução, navegação e destaque no grafo. O terminal oferece rastro textual, logs detalhados e modo de roteiro com `--script`. |
| **Sessão e exportação** | Encadear operações usando **Resultado**, copiá-lo para AF1 ou AF2, restaurar os autômatos importados e salvar cada espaço ocupado em JSON reimportável. |

As pré-condições são verificadas pelo motor. Para união, interseção e diferença por produto, os dois AFDs precisam estar completos e usar o mesmo alfabeto. [Tabela de operações e exemplos guiados](docs/uso.md#operações)

## Implementação

O motor foi implementado em **C11**, com estruturas próprias e a biblioteca padrão de C. A leitura e a escrita de JSON usam **cJSON**, autorizada pelo professor. O terminal reúne todas as operações do trabalho. A interface web é um extra em **React e TypeScript** para visualizar o grafo e acompanhar a execução. O servidor local usa **CivetWeb** para entregar a página e encaminhar as requisições ao mesmo motor em C. [Arquitetura e decisões](docs/03-arquitetura.md)

## Documentação

| Página | O que explica |
| --- | --- |
| [Instalação e execução](docs/instalacao.md) | Pré-requisitos, compilação, inicialização, configuração e problemas comuns. |
| [Uso do terminal e da interface web](docs/uso.md) | Menus, controles, arquivos, pré-condições e roteiros com resultados esperados. |
| [Fundamentos](docs/01-fundamentos.md) | AFD, AFN, fecho-λ, completude, equivalência e linguagens regulares. |
| [Algoritmos](docs/02-algoritmos.md) | Definições, exemplos, pseudocódigo, custo e ligação com as funções em C. |
| [Arquitetura e decisões](docs/03-arquitetura.md) | Estruturas de dados, divisão em camadas, sessão, rastro e tratamento de falhas. |
| [Formatos, API e roteiros](docs/04-formato-e-api.md) | Campos e regras de JSON e TXT, rotas HTTP, limites, erros e modo `--script`. |
| [Testes e verificação](docs/05-testes.md) | Comandos para rodar as suítes e critérios usados para verificar os resultados. |

O código em C está em [engine/](engine/), a interface em [frontend/](frontend/) e os arquivos para experimentar em [examples/](examples/). O [índice da documentação](docs/README.md) reúne os exemplos e sugere caminhos de leitura.

## Equipe

| Integrante | GitHub |
| --- | --- |
| **EDUARDO DA SILVA TORRES GRILLO** | [@EduardoGrillo](https://github.com/EduardoGrillo) |
| **JOÃO ANTÔNIO MELO ZACARIAS** | [@JoaoAnt0nio](https://github.com/JoaoAnt0nio) |
| **LORENA AVILA DE SOUZA SILVA** | [@Lorenaavila20](https://github.com/Lorenaavila20) |
| **ÉLCIO COSTA AMORIM NETO** | [@elcioam](https://github.com/elcioam) |

**Professor:** ***EDUARDO GABRIEL REIS MIRANDA*** · [@eduardo-miranda97](https://github.com/eduardo-miranda97)
