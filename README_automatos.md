# Laboratório didático de autômatos finitos

Motor de autômatos implementado em C, com terminal e interface React. O C valida entradas, executa todos os algoritmos, calcula a aceitação, gera rastros e exporta JSON. O navegador desenha os dados recebidos.

As escolhas do grupo ainda precisam ser alinhadas à disciplina. **O uso de CivetWeb não representa garantia dos dois pontos extras.** Todas as dúvidas e pendências estão exclusivamente em [README_PERGUNTAS_PROFESSOR.md](README_PERGUNTAS_PROFESSOR.md). O prazo antigo de 19/11 não é considerado confirmado.

## Dependências e separação

| Parte | Implementação |
|---|---|
| Motor, conjuntos, filas e algoritmos | Código próprio e biblioteca padrão de C, em `engine/src/automaton.c`, `algorithms.c` e `trace.c` |
| Importação, exportação e aplicação | cJSON 1.7.19, usado exclusivamente para JSON |
| Comunicação local e arquivos estáticos | CivetWeb 1.16, usado exclusivamente no executável web |
| Interface | React + TypeScript + Vite; SVG próprio para desenho, sem biblioteca de autômatos |
| Testes do motor | Executor e instrumentação de alocações próprios, em C padrão, sem frameworks |

Os fontes oficiais e suas licenças estão em `engine/vendor`, com versões e origem em `SOURCES.txt`. Foram mantidos somente os arquivos utilizados. SSL/OpenSSL, CGI, Lua, Duktape, zlib, SQLite, C++, WebSocket e HTTP/2 não são habilitados.

`automatos-cli` vincula o motor e cJSON. `automatos-web` reutiliza os mesmos módulos e acrescenta CivetWeb. As chamadas de sockets e threads do sistema operacional ficam na biblioteca de comunicação, sem dependência dessas APIs no motor.

## Compilar e executar no Windows

Requer GCC/MinGW e CMake. Verificado com MinGW.org GCC 6.3 e CMake 4.4. O adaptador `http_vendor.c` resolve diferenças de cabeçalhos do MinGW antigo sem alterar os fontes oficiais do CivetWeb.

Na raiz do repositório, em PowerShell:

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

Para abrir o terminal no Windows, execute `iniciar-terminal.cmd` (inclusive com duplo clique). Ele prepara a compilação exclusiva de terminal, sem CivetWeb, Node ou React. GCC/MinGW e CMake precisam estar instalados.

O menu é numerado em português: [11] carrega exemplos, [2] apresenta as nove operações, [3] testa palavras, [9] mostra os passos e [10] alterna os logs detalhados. Autômatos são escolhidos por [1] AF1, [2] AF2 e [3] Resultado; [0] volta. A versão resumida mantém as mensagens legíveis e os logs podem ser ativados também por `--verbose`.

Uso pelo terminal, com todas as operações:

```powershell
.\build\automatos-cli.exe --cli examples\cadeia.json
```

Também é possível iniciar sem argumento ou com `--cli` sem arquivo e importar pelo menu. A palavra vazia é informada pressionando Enter no campo de palavra. `&` só representa transição vazia no JSON, não uma palavra para teste.

Para compilar **sem o servidor HTTP**:

```powershell
cmake -S . -B build-cli -G "MinGW Makefiles" -DLFA_BUILD_WEB=OFF
cmake --build build-cli -j 4
ctest --test-dir build-cli --output-on-failure
```

Compilar a interface e iniciar a versão de entrega:

```powershell
npm --prefix frontend ci
npm --prefix frontend run build
.\build\automatos-web.exe --server --port 8080 --web frontend/dist
```

Abrir **http://127.0.0.1:8080**. Mantenha o terminal aberto; Enter encerra o servidor. Ao iniciar por outra ferramenta, mantenha a entrada padrão do processo aberta. O programa libera a sessão ao encerrar normalmente. Não é necessário um servidor Node para usar o build pronto.

Durante desenvolvimento, iniciar o executável web em um terminal e a interface em outro:

```powershell
npm --prefix frontend run dev
```

O Vite informa a URL e encaminha `/api` para o C em `127.0.0.1:8080`. O servidor C aceita somente a interface de loopback, usa um worker para serializar a sessão e registra requisições e passos no console. A sessão é local e compartilhada entre abas; não há persistência após encerrar o processo.

## Formato de entrada

A raiz aceita exclusivamente `automato1` e, opcionalmente, `automato2`. Cada autômato usa exatamente as cinco chaves abaixo:

```json
{
  "automato1": {
    "alfabeto": ["a", "b"],
    "estados": ["q0", "q1"],
    "estados-iniciais": ["q0"],
    "estados-finais": ["q1"],
    "transicoes": [["q0", "q1", "a"], ["q1", "q1", "b"]]
  }
}
```

A ordem das transições é **`[origem, destino, símbolo]`**. Uma transição vazia usa `&`, que não pertence ao alfabeto.

Regras provisórias implementadas:

- Um caractere ASCII visível por símbolo, sem espaço nem `&` no alfabeto.
- Pelo menos um estado e um inicial; todos os iniciais e finais devem existir.
- Alfabeto, finais e transições podem ser vazios.
- Nomes não vazios, com até 128 bytes e sem caracteres de controle.
- Campos desconhecidos, chaves repetidas, conjuntos duplicados e transições idênticas repetidas são rejeitados.
- Uma importação só substitui a sessão depois de validar os dois operandos e guardar cópias dos originais.

## Operações e pré-condições

| Comando | Método | Pré-condição |
|---|---|---|
| `normalize_initial` | Novo inicial e ligações λ aos antigos | Múltiplos iniciais |
| `remove_epsilon` | Fechos-λ e reconstrução de transições/finais | Presença de λ |
| `determinize` | Subconjuntos alcançáveis; conjunto vazio quando necessário | Ausência de λ |
| `complete` | Completar transições com poço; opcionalmente ampliar Σ usando um segundo operando | AFD |
| `minimize` | Alcançabilidade e tabela de pares distinguíveis | AFD completo |
| `union` | Cópias dos operandos e novo inicial com λ | Dois operandos disponíveis |
| `intersection` | Produto; final nos dois componentes | AFDs completos com alfabetos iguais |
| `difference` | Produto; final no primeiro e não final no segundo | AFDs completos com alfabetos iguais |
| `complement` | Inversão dos finais, no universo Σ* | AFD completo |

O tipo é calculado no C: presença de λ implica AFN-λ; sem λ, um inicial e no máximo um destino por par estado/símbolo caracterizam AFD. A completude é informada separadamente. Um autômato determinístico já existente também pode passar pela construção por subconjuntos.

Na remoção de λ, `δ'(q,a) = fecho-λ(move(fecho-λ({q}),a))`, e um estado é final no resultado quando seu fecho alcança algum final original. Na minimização, descarta-se o inalcançável; estados que não levam à aceitação permanecem representados pela classe do poço quando necessária.

As conversões são **manuais**. Não há conversões ocultas para satisfazer pré-condições. As orientações e disponibilidade das operações vêm do C.

## Sessão e preparação de operandos

Existem três espaços visíveis: `AF1`, `AF2` e `RESULT` (AF Resultado). Todos podem ser usados como operandos. Cada operação cria um resultado separado; erros não substituem os autômatos existentes.

“Resultado → AF1/AF2” copia o resultado para o destino escolhido. “Restaurar AF1/AF2” recupera aquele autômato importado; os demais espaços permanecem disponíveis. Nova importação reinicia a sessão, inclusive os originais e o rastro anterior.

Para operar sobre dois AFNs, prepare o primeiro e promova seu resultado para AF1; prepare o segundo e promova para AF2. Para alfabetos diferentes, complete AF1 usando AF2 como alfabeto adicional e promova; depois complete AF2 usando AF1 e promova. Só então execute interseção ou diferença.

## Palavras, rastros e exportação

O simulador aceita AFN-λ, AFN e AFD diretamente. Começa com o fecho-λ dos iniciais, consome cada símbolo e aplica novo fecho. Aceita quando, após consumir toda a palavra, algum estado ativo é final. Palavra com símbolo fora de Σ é **inválida**, não simplesmente rejeitada.

O `.txt` é interpretado no C, com uma palavra por linha:

- LF e CRLF são aceitos; espaços não são removidos.
- Linha vazia real testa λ; arquivo vazio realiza zero testes.
- `a\n` testa somente `a`; `a\n\n` testa `a` e λ.
- Palavras inválidas recebem erro por linha, sem impedir as outras.

Para `abba`, o rastro tem início, **quatro passos de consumo** e resultado. Todos os estados ativos, identificadores das transições percorridas e justificativas vêm do C. A interface guarda snapshots para que promover um resultado não altere retrospectivamente a explicação anterior.

O simulador ocupa a janela, com o grafo como área central e sem rolagem da página em 16:9. A barra superior organiza Arquivos, Operações e Detalhes em uma gaveta lateral à esquerda; somente o conteúdo extenso dessa gaveta tem rolagem. As operações são agrupadas em preparação/conversão, simplificação/complemento e combinação de dois autômatos. Teste de palavras e reprodução permanecem na parte inferior. O resultado completo ACEITA/REJEITADA é destacado assim que o C responde, independentemente do passo visual; explicações complementares ficam nos ícones de informação, acessíveis por clique, foco ou passagem do mouse.

A interface permite grafo com pan e zoom, tabelas, JSON, alternância entre snapshots dos operandos e resultado, avançar/voltar, reprodução, pausa, velocidade e seleção de passo. Na tabela didática, conjuntos e pares já calculados são apresentados com as justificativas do motor.

A tipografia usa Hanken Grotesk e IBM Plex Mono, hospedadas no próprio projeto, com licenças em `frontend/public/fonts`. O desenho agrupa os símbolos de uma mesma conexão, reserva portas separadas para ida/volta e evita cruzamentos quando há uma rota alternativa. Essas decisões são somente geométricas. A animação percorre as arestas recebidas no rastro do C e indica a chegada aos estados ativos; a preferência do sistema por movimento reduzido é respeitada.

Cada exportação gera um arquivo com um autômato sob `automato1`, sem metadados de tipo. Os três espaços podem ser exportados individualmente e reimportados. A API também permite solicitar os três arquivos na mesma requisição.

## Contrato HTTP/JSON

Respostas de sucesso usam `{ "ok": true, "state": ..., "trace": ..., "result": ... }`, sendo `result` específico da rota quando aplicável. Erros usam `{ "ok": false, "error": { "code": ..., "message": ..., "path": ... } }`.

`state` inclui os espaços, revisão, limites, restauração disponível e pré-condições das operações para cada seleção de operandos. `trace` inclui snapshots dos operandos e resultado, operação e eventos. Um evento apresenta `kind`, `message`, `before`, `after`, `edges`, `symbol`, `state`, `left`, `right`, `position` e `marked`; os índices se referem aos snapshots correspondentes. Dados específicos de cada algoritmo são interpretados apenas para apresentação.

| Método/rota | Corpo |
|---|---|
| `GET /api/state` | Sem corpo; reconstrói a tela e o último rastro |
| `POST /api/import` | Documento com `automato1` e opcionalmente `automato2` |
| `POST /api/operation` | `{"operation":"intersection","source1":"AF1","source2":"AF2"}` |
| `POST /api/word-test` | `{"source":"AF1","word":"abba"}` |
| `POST /api/file-test` | `{"source":"AF1","content":"a\n\nb\n"}` |
| `POST /api/export` | `{"sources":["AF1","AF2","RESULT"]}` |
| `POST /api/promote` | `{"target":"AF1"}` |
| `POST /api/restore` | `{"target":"AF1"}` |

Em `complete`, `source2` é opcional e fornece o alfabeto adicional. Nas demais operações unárias pode ser omitido ou vazio. Erros de pré-condição retornam 422; formato/validação, 400; método, 405; rota inexistente, 404. O transporte impõe 2 MiB e exige Content-Length em corpos enviados; o navegador e o Vite o fornecem normalmente.

O terminal também aceita `--script arquivo.json`: lista de objetos com `path` e `body`, executados em uma única sessão. Imprime uma resposta JSON por comando; retorna código diferente de zero se algum comando falhar.

## Exemplos e roteiro para demonstração

1. Carregar `examples/cadeia.json`: reconhece palavras com pelo menos um `a`, com múltiplos iniciais e ciclo λ. Testar λ e `bbb` (rejeitadas), `a` e `abba` (aceitas). Executar unificação de iniciais, remoção de λ, determinização e minimização, selecionando RESULT nas operações seguintes. O mínimo tem dois estados.
2. Carregar `examples/minimizavel.json`: linguagem das palavras não vazias sobre `{a,b}`. D é inalcançável; B e C são equivalentes. A minimização reduz quatro estados a dois. Explicar a diferença entre inalcançabilidade e equivalência.
3. Carregar `examples/pares.json`: AF1 aceita quantidade par de `a`; AF2 aceita palavras terminadas em `b`. Interseção aceita `b` e `aab`, rejeita `ab`. AF1−AF2 aceita λ e `aa`, rejeita `b`. Inverter operandos e testar `ab` mostra que diferença depende da ordem.
4. Carregar `examples/alfabetos_diferentes.json`: linguagens `a*` e `b*`. Preparar alfabetos manualmente e mostrar que a interseção aceita somente λ.
5. Testar `examples/palavras.txt`, mostrar palavra inválida, exportar e reimportar. Demonstrar uma pré-condição recusada sem perder o resultado anterior e restaurar um original.

O ensaio e a divisão da apresentação entre integrantes são pendências registradas para o grupo.

## Verificação e limites

```powershell
ctest --test-dir build --output-on-failure
npm --prefix frontend run build
node scripts/integration.mjs
node scripts/cli-smoke.mjs
node scripts/audit-dependencies.mjs
node scripts/graph-layout.test.mjs
```

O teste de integração requer o build da interface e inicia seu próprio servidor em porta temporária, encerrando-o ao final. `LFA_WEB` permite indicar outro caminho para o executável web.

A suíte C usa um oráculo independente por configurações `(estado, posição)`, exemplos gerados de maneira determinística, equivalência exata de AFDs por busca em pares, propriedades de operações, arquivos, importação/exportação e sessão. A enumeração de palavras é um teste complementar, não uma prova geral de equivalência.

O alvo `lfa-memory-tests` repete a suíte com instrumentação própria de `malloc/calloc/realloc/free`, verifica alocações pendentes e double free e injeta falhas de alocação na remoção de λ, importação, operações e serialização das respostas. Uma sessão só é confirmada após montar a resposta completa. Essa instrumentação é exclusiva dos testes e não detecta toda forma de acesso fora de limites. `LFA_SANITIZERS=ON` habilita ASan/UBSan em plataformas compatíveis; esse modo não é presumido disponível no MinGW antigo.

Limites provisórios: 256 estados por autômato, 32 símbolos, 8.192 transições, 4.096 símbolos por palavra, 1.000 palavras por arquivo, 2 MiB por entrada, 50.000 eventos e 32 MiB de dados de rastro. Estados gerados também contam. Se um algoritmo atingir o limite, o resultado parcial é descartado e a sessão anterior é preservada. Os limites estão centralizados em `engine/include/lfa.h` e precisam de confirmação acadêmica.
