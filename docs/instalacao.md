# Instalação e execução

[README principal](../README.md) · [Guia de uso](uso.md) · [Índice da documentação](README.md)

## Sumário

1. [Windows](#windows)
2. [Linux e macOS](#linux-e-macos)
3. [Limite de estados](#limite-de-estados)
4. [Desenvolvimento e testes](#desenvolvimento-e-testes)
5. [Problemas comuns](#problemas-comuns)

| Quero executar | Ferramentas |
| --- | --- |
| **Terminal em C** | CMake, um compilador C11 e a ferramenta de compilação usada pelo CMake. No guia para Windows, são usados GCC e `mingw32-make`. |
| **Interface web** | As mesmas ferramentas, mais **Node.js 24 LTS** com npm para compilar a interface. A página é acessada no navegador com o servidor local em execução. |

Os fontes de cJSON e CivetWeb já estão no repositório. O terminal é vinculado com cJSON. CivetWeb é compilada para o servidor web. [Bibliotecas incluídas](../engine/vendor/SOURCES.txt)

## Windows

### 1. Obter o código

No GitHub, use **Code → Download ZIP**, extraia a pasta e abra o PowerShell nela. Com Git instalado, é possível obter o código com estes comandos.

```powershell
git clone https://github.com/elcioam/trabalho-lfa.git
Set-Location trabalho-lfa
```

A raiz é a pasta que contém `CMakeLists.txt`, `iniciar-terminal.cmd`, `engine` e `frontend`. Confira a localização com `Get-Location` e `Test-Path .\CMakeLists.txt`. Execute os comandos do guia a partir dessa pasta.

### 2. Preparar o compilador e o CMake

Para a **interface web** ou os testes em JavaScript, instale Node.js 24 LTS com npm antes de abrir o PowerShell em que fará a compilação. [Download oficial do Node.js](https://nodejs.org/en/download)

Se `cmake`, `gcc` e `mingw32-make` já funcionam no PowerShell, use essa instalação e siga para a execução. O `CMakeLists.txt` exige CMake 3.16 ou superior, e o comando `ctest --test-dir` usado nos testes requer CMake 3.20 ou posterior.

1. Em Windows x64, instale o **MSYS2** e abra **MSYS2 UCRT64** pelo menu Iniciar. [Instalador oficial do MSYS2](https://www.msys2.org/)
2. Na janela **MSYS2 UCRT64**, instale CMake, GCC e Make com um comando. Confirme a instalação quando o MSYS2 solicitar. [CMake UCRT64](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-cmake) · [GCC UCRT64](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-gcc) · [Make UCRT64](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-make)

   ```bash
   pacman -S --needed mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-make
   ```

3. Abra o **PowerShell** na pasta do projeto e execute a primeira linha abaixo para usar essas ferramentas nessa janela. Se o MSYS2 estiver em outra pasta, ajuste o caminho. Os três comandos de versão confirmam a instalação. [Gerador MinGW Makefiles](https://cmake.org/cmake/help/latest/generator/MinGW%20Makefiles.html)

   ```powershell
   $env:Path = "C:\msys64\ucrt64\bin;$env:Path"
   cmake --version
   gcc --version
   mingw32-make --version
   ```

Para usar o lançador com dois cliques no Explorador, adicione `C:\msys64\ucrt64\bin` ao `Path` da conta em **Editar as variáveis de ambiente da sua conta**. A configuração acima vale para a janela atual do PowerShell.

Para a versão web, confira também o Node.js e o npm na mesma janela.

```powershell
node --version
npm.cmd --version
```

### 3. Executar o terminal

Abra o lançador ou execute na raiz. Ele configura a compilação em `build-cli` e compila o alvo `automatos-cli` antes de abrir o menu.

```powershell
.\iniciar-terminal.cmd
```

Para compilar manualmente, use os mesmos alvos e opções do lançador.

```powershell
cmake -S . -B build-cli -G "MinGW Makefiles" -DLFA_BUILD_WEB=OFF -DLFA_MEMORY_TESTS=OFF
cmake --build build-cli --target automatos-cli --parallel 4
.\build-cli\automatos-cli.exe
```

Para começar com um arquivo em AF1, passe o caminho na inicialização.

```powershell
.\build-cli\automatos-cli.exe --cli examples/cadeia.json
```

Ao abrir sem arquivo, escolha **11 → 1** para carregar esse exemplo pelo menu. Use **3 → 1** para testar `abba` em AF1. Para sair, volte ao menu principal e digite **0**. [Menu e exemplos do terminal](uso.md#terminal)

### 4. Executar a interface web

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DLFA_BUILD_WEB=ON
cmake --build build --parallel 4
npm.cmd --prefix frontend ci
npm.cmd --prefix frontend run build
```

Os dois primeiros comandos geram `build\automatos-web.exe` e `build\automatos-cli.exe`. `npm ci` instala as versões registradas em `frontend/package-lock.json`. `npm run build` verifica o TypeScript e gera a interface em `frontend/dist`.

```powershell
.\build\automatos-web.exe --port 8080 --web frontend/dist
```

O terminal deve mostrar `Laboratório LFA: http://127.0.0.1:8080`. Com o PowerShell aberto, acesse esse endereço no navegador. Para encerrar, exporte os resultados que quiser guardar e pressione Enter no terminal do servidor. [Abrir o laboratório local](http://127.0.0.1:8080) · [Primeiros passos na web](uso.md#interface-web)

## Linux e macOS

Em um shell com CMake, compilador C11 e a ferramenta de compilação do gerador escolhido, como Make, use a raiz do repositório. A versão web também requer Node.js e npm.

**Terminal**

```bash
cmake -S . -B build-cli -DLFA_BUILD_WEB=OFF -DLFA_MEMORY_TESTS=OFF
cmake --build build-cli --target automatos-cli --parallel 4
./build-cli/automatos-cli --cli examples/cadeia.json
```

**Interface web**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLFA_BUILD_WEB=ON
cmake --build build --parallel 4
npm --prefix frontend ci
npm --prefix frontend run build
./build/automatos-web --port 8080 --web frontend/dist
```

Abra [127.0.0.1:8080](http://127.0.0.1:8080) com o servidor em execução.

## Limite de estados

O padrão é **512 estados por autômato**. `--max-states N` vale para a execução inteira e aceita inteiros de **1 a 1.024**. O mesmo limite é aplicado na importação e nas operações. O limite de **8.192 transições** é independente.

```powershell
.\iniciar-terminal.cmd --max-states 1024
.\build-cli\automatos-cli.exe --max-states 1024 --cli examples/cadeia.json
.\build\automatos-web.exe --port 8080 --web frontend/dist --max-states 1024
```

Escolha o comando da interface desejada. O terminal e o servidor informam o limite ativo ao iniciar. Na API, ele aparece em `state.limits.states`. [Limites do motor e códigos de erro](04-formato-e-api.md#46-limites)

## Desenvolvimento e testes

Para alterar a interface com recarregamento durante o desenvolvimento, mantenha o executável web em execução na porta `8080` e, em outro terminal, rode `npm.cmd --prefix frontend run dev` no Windows ou `npm --prefix frontend run dev` no Linux e macOS. Abra a URL impressa pelo Vite. O proxy encaminha `/api` ao servidor C em `127.0.0.1:8080`.

O terminal também aceita `--verbose` para logs e `--script roteiro.json` para sequências de operações. [Roteiros no terminal](04-formato-e-api.md#47-roteiros-no-terminal---script)

Para executar a suíte C, compile em `build` com `LFA_MEMORY_TESTS=ON` e use `ctest --test-dir build --output-on-failure`. Os testes de integração web também precisam de `frontend/dist`, gerado com npm. [Comandos de todos os testes](05-testes.md#57-como-rodar)

## Problemas comuns

| Sintoma | Como resolver |
| --- | --- |
| `cmake`, `gcc` ou `mingw32-make` está ausente ou falha ao abrir | Confira `Get-Command cmake,gcc,mingw32-make`, corrija o `PATH` e abra um novo PowerShell. Se apontar para uma instalação removida, reinstale a ferramenta ou ajuste o caminho. |
| O MSYS2 pede atualização ou falha ao baixar um pacote | Na janela UCRT64, execute `pacman -Syu`. Se o MSYS2 pedir para fechar a janela, abra UCRT64 novamente e repita a atualização antes de instalar os pacotes. [Atualização do MSYS2](https://www.msys2.org/docs/updating/) |
| O CMake informa outro gerador ou compilador na pasta de build | Use uma nova pasta com `-B build-novo`, faça a compilação nessa pasta e adapte o caminho do executável. |
| O PowerShell bloqueia `npm.ps1` | Use `npm.cmd` conforme os comandos deste guia. |
| A página não abre ou a porta 8080 está em uso | Confira se o servidor está em execução. Para o site compilado, troque para `--port 8081` e abra o endereço impresso, por exemplo `http://127.0.0.1:8081`. |
| O servidor inicia, mas a página está ausente | Execute `npm.cmd --prefix frontend run build`. Inicie o servidor a partir da raiz com `--web frontend/dist`. |
| Os acentos aparecem incorretamente no terminal Windows | Execute `chcp 65001` e abra o programa novamente na mesma janela. [Comando chcp](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/chcp) |
| O terminal Windows recusa um caminho com acentos ou emoji | Use um caminho relativo com caracteres ASCII, como `examples/cadeia.json`, ou selecione o arquivo pela interface web. O conteúdo dos arquivos continua em UTF-8. |
| Uma operação excede a quantidade de estados | Encerre a sessão após exportar o que quiser guardar e reinicie com um valor maior em `--max-states`. |
| Uma operação está bloqueada | Confira os operandos, a presença de λ, a completude e os alfabetos. [Pré-condições das operações](uso.md#operações) |
| Uma palavra excede o limite do rastro | Use o teste em lote com a palavra em um TXT. O modo em lote calcula a aceitação sem gerar o passo a passo. |
| Um TXT menor que 2 MiB excede o limite da requisição | Divida o TXT em arquivos menores. O lote é enviado em JSON, que pode ocupar mais bytes que o arquivo original. |

[README principal](../README.md) · [Índice da documentação](README.md) · [Próximo: Guia de uso →](uso.md)
