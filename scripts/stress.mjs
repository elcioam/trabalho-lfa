// Gera arquivos reproduzíveis em build/, executando os binários reais do projeto.
import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { createServer } from 'node:net';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { automaton, compareLanguage, configurationOracle, minimumSize, randomAutomaton, randomGenerator } from './stress-oracle.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const seed = Number(process.env.LFA_STRESS_SEED ?? 20261117);
const cases = Number(process.env.LFA_STRESS_CASES ?? 96);
assert.ok(Number.isInteger(seed) && seed >= 0 && seed <= 0xffffffff);
assert.ok(Number.isInteger(cases) && cases >= 1 && cases <= 10000);
const dir = path.join(root, 'build', 'stress', `seed-${seed}`);
await mkdir(dir, { recursive: true });
const reportPath = path.join(dir, 'relatorio.json');
const writeReport = (report) => writeFile(reportPath, JSON.stringify({ seed, cases, ...report }, null, 2) + '\n');
// Se uma rodada for interrompida, não deixe um sucesso antigo com a mesma semente.
await writeReport({ status: 'em execução' });
const exe = (name) => path.join(root, 'build', name + (process.platform === 'win32' ? '.exe' : ''));
const web = process.env.LFA_WEB ?? exe('automatos-web');
const cli = process.env.LFA_CLI ?? exe('automatos-cli');
const stats = { files: 0, requests: 0, exactComparisons: 0, reachableTuples: 0, words: 0, traceSteps: 0, invalidInputs: 0, reordered: 0 };
const utf8 = new TextDecoder('utf-8', { fatal: true });

async function artifact(name, contents) {
  const filename = path.join(dir, name);
  await writeFile(filename, typeof contents === 'string' || Buffer.isBuffer(contents) ? contents : JSON.stringify(contents));
  stats.files++;
  return filename;
}

const socket = createServer();
await new Promise((resolve) => socket.listen(0, '127.0.0.1', resolve));
const port = socket.address().port;
await new Promise((resolve, reject) => socket.close((error) => error ? reject(error) : resolve()));
const base = `http://127.0.0.1:${port}`;
const server = spawn(web, ['--port', String(port), '--web', 'frontend/dist'], {
  cwd: root, windowsHide: true, stdio: ['pipe', 'ignore', 'pipe'],
});
let logs = '';
server.stderr.on('data', (chunk) => { logs = (logs + chunk).slice(-5500); });
const closed = new Promise((resolve) => {
  server.once('exit', resolve);
  server.once('error', (error) => { logs += error.message; resolve(1); });
});

let context = 'inicialização';
// Exige JSON válido e confere o contrato tanto de respostas de sucesso quanto de erro.
async function api(route, body, status = 200) {
  const init = { signal: AbortSignal.timeout(25000) };
  if (body !== undefined) {
    init.method = 'POST';
    init.headers = { 'Content-Type': 'application/json' };
    init.body = typeof body === 'string' || Buffer.isBuffer(body) ? body : JSON.stringify(body);
  }
  const response = await fetch(`${base}/api/${route}`, init);
  const bytes = await response.arrayBuffer();
  const where = `${context} / ${route}`;
  let data;
  try {
    data = JSON.parse(utf8.decode(bytes));
  } catch (error) {
    throw new Error(`${where}: resposta inválida (HTTP ${response.status}, ${bytes.byteLength} bytes)`, { cause: error });
  }
  assert.equal(response.status, status, `${where}: ${JSON.stringify(data.error)}`);
  assert.equal(data.ok, status < 400, where);
  if (status >= 400) {
    assert.ok(data.error?.code && data.error?.message, where);
    assert.equal(typeof data.error.path, 'string', where);
    assert.ok(!('result' in data) && !('trace' in data) && !('state' in data), where);
    stats.invalidInputs++;
  }
  stats.requests++;
  return data;
}
// Executa uma transformação e confere se a saída e o rastro descrevem o mesmo autômato.
async function operation(operation, source1 = 'AF1', source2 = '') {
  const response = await api('operation', { operation, source1, source2 });
  assert.equal(response.trace.operation, operation, context);
  const result = response.state.slots.RESULT;
  assert.deepEqual(response.trace.result, result, context);
  assert.ok(response.trace.events.length > 0, context);
  assertDefinition(result.definition);
  return result;
}
function assertDefinition(definition) {
  const { estados, alfabeto, transicoes } = definition;
  assert.equal(new Set(estados).size, estados.length, context);
  assert.equal(new Set(alfabeto).size, alfabeto.length, context);
  assert.ok(definition['estados-iniciais'].length > 0, context);
  assert.ok([...definition['estados-iniciais'], ...definition['estados-finais']].every((q) => estados.includes(q)), context);
  const seen = new Set();
  for (const triple of transicoes) {
    const [from, to, symbol] = triple;
    assert.equal(triple.length, 3, context);
    assert.ok(estados.includes(from) && estados.includes(to) && (symbol === '&' || alfabeto.includes(symbol)), context);
    const key = JSON.stringify(triple);
    assert.ok(!seen.has(key), context);
    seen.add(key);
  }
}
// Percorre todos os conjuntos alcançáveis e compara a saída com a regra da operação.
function compare(view, inputs, decide, label) {
  const alphabet = [...new Set(inputs.flatMap((input) => input.alfabeto))].sort();
  assert.deepEqual(view.definition.alfabeto, alphabet, `${context} / ${label}`);
  stats.reachableTuples += compareLanguage(view.definition, inputs, decide, `${context} / ${label}`);
  stats.exactComparisons++;
}
function assertDfa(view, complete = true) {
  const { alfabeto, estados, transicoes } = view.definition;
  assert.equal(view.type, 'AFD', context);
  assert.equal(view.complete, complete, context);
  assert.equal(view.definition['estados-iniciais'].length, 1, context);
  assert.equal(new Set(transicoes.map(([state, , symbol]) => JSON.stringify([state, symbol]))).size, transicoes.length, context);
  assert.ok(transicoes.every(([, , symbol]) => alfabeto.includes(symbol)), context);
  if (complete) assert.equal(transicoes.length, estados.length * alfabeto.length, context);
}
// Confere a decisão e cada passo do rastro contra a busca por configurações.
async function wordTest(definition, value, source = 'AF1') {
  const { result, trace } = await api('word-test', { source, word: value });
  const oracle = configurationOracle(definition, value);
  assert.deepEqual(result, { word: value, accepted: oracle.accepted }, context);
  assert.equal(trace.events.length, value.length + 2, context);
  const states = (ids) => ids.map((id) => trace.source1.nodes[id]?.label).sort();
  for (let pos = 0; pos <= value.length; pos++) {
    const event = trace.events[pos];
    assert.equal(event.kind, pos === 0 ? 'word_initial' : 'word_step', context);
    assert.equal(event.position, pos, context);
    assert.equal(event.symbol, pos === 0 ? '' : value[pos - 1], context);
    assert.deepEqual(states(event.after), [...oracle.active[pos]].sort(), context);
    if (oracle.active[pos].size === 0) {
      assert.match(event.message, /→ ∅\.$/, context);
      assert.ok(!event.message.includes('{∅}'), context);
    }
    assert.deepEqual(states(event.before), [...(pos ? oracle.active[pos - 1] : definition['estados-iniciais'])].sort(), context);
    assert.deepEqual([...event.edges].sort((a, b) => a - b), [...oracle.edges[pos]].sort((a, b) => a - b), context);
    stats.traceSteps++;
  }
  const end = trace.events.at(-1);
  assert.equal(end.kind, 'word_result', context);
  assert.equal(end.marked, oracle.accepted, context);
  assert.deepEqual(states(end.after), [...oracle.active.at(-1)].sort(), context);
  stats.words++;
}
// Confere decisões ou erros por linha e reconcilia os totais do lote.
async function batchTest(definition, filename, expectedWords, source = 'AF1') {
  const content = await readFile(filename, 'utf8');
  const { result } = await api('file-test', { source, content });
  const totals = { accepted: 0, rejected: 0, invalid: 0 };
  assert.equal(result.rows.length, expectedWords.length, context);
  result.rows.forEach((row, index) => {
    const word = expectedWords[index];
    assert.equal(row.line, index + 1, context);
    assert.equal(row.word, word, context);
    const code = Buffer.byteLength(word) > 4096 ? 'WORD_LIMIT'
      : [...word].some((symbol) => !definition.alfabeto.includes(symbol)) ? 'INVALID_WORD' : null;
    assert.equal(row.valid, code === null, `${context} linha ${index + 1}`);
    if (code) {
      assert.equal(row.error.code, code, context);
      assert.equal(row.error.path, 'word', context);
      assert.ok(row.error.message && !('accepted' in row), context);
      totals.invalid++;
    } else {
      const expected = configurationOracle(definition, word).accepted;
      assert.equal(row.accepted, expected, `${context} linha ${index + 1}: ${JSON.stringify(word)}`);
      assert.ok(!('error' in row), context);
      totals[expected ? 'accepted' : 'rejected']++;
    }
  });
  const { rows, ...summary } = result;
  assert.deepEqual(summary, { total: expectedWords.length, ...totals }, context);
  stats.words += expectedWords.length;
}
async function importFile(name, document) {
  context = name;
  const fixture = await artifact(name, document);
  return api('import', await readFile(fixture));
}
const alphabetPool = ['a', 'b', 'c', '!', '7', '"', '\\', '~'];
const identity = (accepted) => accepted;
function shortWords(alphabet) {
  const words = [''];
  let layer = [''];
  for (let length = 1; length <= 4; length++) {
    layer = layer.flatMap((prefix) => alphabet.map((symbol) => prefix + symbol));
    words.push(...layer);
  }
  return words;
}
// Gera autômatos por semente e exercita conversões e operações em sequência.
async function generated() {
  const random = randomGenerator(seed);
  for (let i = 0; i < cases; i++) {
    const alphabet = i % 13 === 0 ? [] : Array.from({ length: 1 + random(3) }, (_, j) => alphabetPool[(i + j) % alphabetPool.length]);
    const type = ['nfa', 'dfa', 'partial'][i % 3];
    const original = randomAutomaton(random, alphabet, type);
    const other = randomAutomaton(random, [...alphabet].reverse(), 'dfa');
    const name = `caso-${String(i + 1).padStart(4, '0')}-${type}`;
    // Alterna texto, campo vazio e campo ausente entre importações na mesma sessão.
    const descricao = [`Cenário ${i + 1} — λ 🙂\nAlfabeto: "${alphabet.join(' ')}"`, '', undefined][i % 3];
    // A descricao pertence a cada autômato e vem ao final do objeto.
    const imported = await importFile(`${name}.json`, { automato1: { ...original, descricao }, automato2: { ...other, descricao: `Outro ${i + 1}` } });
    assert.equal(imported.state.slots.AF1.definition.descricao, descricao, context);
    assert.equal(imported.state.slots.AF2.definition.descricao, `Outro ${i + 1}`, context);
    const input = imported.state.slots.AF1.definition;
    assert.deepEqual(input.transicoes, original.transicoes, context);
    const words = [...shortWords(alphabet), '@', `${alphabet[0] ?? ''} `, 'é', '😀', '&', '\t', '\r'];
    const artifactPath = await artifact(`${name}.txt`, '\uFEFF' + words.map((word, line) => word + (word.endsWith('\r') || line % 2 === 0 ? '\r\n' : '\n')).join(''));
    await batchTest(input, artifactPath, words);
    await wordTest(input, '');
    if (alphabet.length) await wordTest(input, Array.from({ length: 7 }, () => alphabet[random(alphabet.length)]).join(''));
    let dfa;
    if (type === 'nfa') {
      const normalized = await operation('normalize_initial');
      compare(normalized, [input], identity, 'iniciais');
      assert.equal(normalized.type, 'AFN-λ', context);
      assert.equal(normalized.definition['estados-iniciais'].length, 1, context);
      const noLambda = await operation('remove_epsilon', 'RESULT');
      assert.ok(noLambda.definition.transicoes.every((edge) => edge[2] !== '&'), context);
      compare(noLambda, [input], identity, 'remoção de λ');
      dfa = await operation('determinize', 'RESULT');
      compare(dfa, [input], identity, 'determinização');
    } else {
      dfa = await operation('complete');
      compare(dfa, [input], identity, 'completamento');
    }
    assertDfa(dfa);
    const minimum = await operation('minimize', 'RESULT');
    assertDfa(minimum);
    assert.equal(minimum.nodes.length, minimumSize(dfa.definition), context);
    compare(minimum, [input], identity, 'minimização');
    await api('promote', { target: 'AF1' });
    const complement = await operation('complement', 'AF1');
    assertDfa(complement);
    compare(complement, [input], (a) => !a, 'complemento em Σ*');
    for (const [mode, decide] of [
      ['union', (a, b) => a || b], ['intersection', (a, b) => a && b], ['difference', (a, b) => a && !b],
    ]) {
      const result = await operation(mode, 'AF1', 'AF2');
      assertDfa(result);
      compare(result, [input, other], decide, mode);
    }
    if (i % 3 === 0) {
      const reverse = await operation('difference', 'AF2', 'AF1');
      compare(reverse, [other, input], (a, b) => a && !b, 'diferença inversa');
      await api('restore', { target: 'AF1' });
      const union = await operation('union_epsilon', 'AF1', 'AF2');
      assert.equal(union.type, 'AFN-λ', context);
      compare(union, [input, other], (a, b) => a || b, 'união via λ');
    }
    const exported = await api('export', { sources: ['AF1', 'AF2', 'RESULT'] });
    assert.deepEqual(exported.result.files.map((file) => file.name), ['AF1.json', 'AF2.json', 'RESULT.json'], context);
    for (const slot of ['AF1', 'AF2', 'RESULT']) {
      const file = exported.result.files.find((file) => file.name === `${slot}.json`);
      const definition = JSON.parse(file.content).automato1;
      assert.deepEqual(JSON.parse(file.content), { automato1: exported.state.slots[slot].definition }, context);
      if (Object.hasOwn(definition, 'descricao')) assert.equal(Object.keys(definition).at(-1), 'descricao', context);
    }
    const resultFile = exported.result.files[2];
    const exportedPath = await artifact(`${name}-resultado.json`, resultFile.content);
    const reimport = await api('import', await readFile(exportedPath));
    assert.deepEqual(reimport.state.slots.AF1.definition, exported.state.slots.RESULT.definition, context);
    assert.equal(reimport.state.slots.RESULT, null, context);
    if ((i + 1) % 24 === 0) console.log(`  ${i + 1}/${cases} cenários gerados verificados`);
  }
}

const simple = automaton(['a', 'b'], ['q0', 'q1'], ['q0'], ['q1'], [
  ['q0', 'q1', 'a'], ['q0', 'q0', 'b'], ['q1', 'q1', 'a'], ['q1', 'q0', 'b'],
]);
// Confere que reordenar a descrição de um autômato preserva a linguagem.
async function reordering() {
  const random = randomGenerator(seed ^ 0x8E1E31C5);
  const labels = ['inicio_0', 'poco_0', 'D0', 'M0', 'P0', 'U0', 'nó 😀'];
  const u = ['a', 'b', 'c', '!', '2'];
  const count = Math.min(cases, 40);
  for (let i = 0; i < count; ++i) {
    const original = randomAutomaton(random, u, 'nfa');
    const rename = new Map(original.estados.map((state, index) => [state, labels[index]]));
    const reverse = (values) => values.map((state) => rename.get(state)).reverse();
    const shuffled = automaton(
      [...u].reverse(), reverse(original.estados),
      reverse(original['estados-iniciais']), reverse(original['estados-finais']),
      original.transicoes.map(([from, to, symbol]) => [rename.get(from), rename.get(to), symbol]).reverse(),
    );
    const imported = await importFile(`reordenado-${i + 1}.json`, { automato1: original, automato2: shuffled });
    compare(imported.state.slots.AF2, [original], identity, 'renomeação e reordenação');
    const normalized = await operation('normalize_initial', 'AF2');
    assert.equal(normalized.definition['estados-iniciais'].length, 1, context);
    assert.ok(!labels.includes(normalized.definition['estados-iniciais'][0]), context);
    compare(normalized, [original], identity, 'iniciais com nomes reservados pela construção');
    const fileWords = ['', 'a', 'b', 'abc!2', Array.from({ length: 16 }, () => u[random(u.length)]).join('')];
    await batchTest(original, await artifact(`reordenado-${i + 1}.txt`, fileWords.join('\n')), fileWords, 'AF2');
    await wordTest(shuffled, fileWords.at(-1), 'AF2');
    stats.reordered++;
  }
}
// Concentra os casos de borda e os limites da aplicação.
async function adversarial() {
  await importFile('controle.json', { automato1: { ...simple, descricao: 'Descrição original' } });
  await operation('complement');
  await wordTest(simple, 'ba');
  const before = await api('state');
  const rejects = async (route, body, code, field, status = 400) => {
    const { error } = await api(route, body, status);
    assert.equal(error.code, code, context);
    if (field !== undefined) assert.equal(error.path, field, context);
    return error;
  };
  const fixtures = [
    ['vazio', '', 'INVALID_JSON'], ['truncado', '{"automato1":', 'INVALID_JSON'],
    ['sufixo', JSON.stringify({ automato1: simple }) + ' {}', 'INVALID_JSON'],
    ['raiz-lista', '[]', 'FIELD_TYPE'], ['null', 'null', 'FIELD_TYPE'],
    ['sem-automato1', { automato2: simple }, 'MISSING_AUTOMATON', 'automato1'],
    ['duplicado', '{"automato1":{},"\\u0061utomato1":{}}', 'DUPLICATE_KEY', 'automato1'],
    ['extra-raiz', { automato1: simple, automato3: simple }, 'UNKNOWN_FIELD', 'automato3'],
    // A descricao agora fica dentro de cada autômato; na raiz ela é rejeitada.
    ['descricao-na-raiz', { automato1: simple, descricao: 'a' }, 'UNKNOWN_FIELD', 'descricao'],
    ['descricao-duplicada', '{"automato1":{"descricao":"a","desc\\u0072icao":"b"}}', 'DUPLICATE_KEY', 'descricao'],
    ['descricao-nul', { automato1: { ...simple, descricao: 'A\u0000B' } }, 'INVALID_JSON'],
    ['segundo-invalido', { automato1: simple, automato2: null }, 'FIELD_TYPE', 'automato2'],
    ['segundo-incompleto', { automato1: simple, automato2: {} }, 'MISSING_FIELD', 'automato2.alfabeto'],
    ['escape-nul', '{"automato1":"\\u0000"}', 'INVALID_JSON'],
    ['excesso-campos', Object.fromEntries(Array.from({ length: 33 }, (_, i) => [`x${i}`, i])), 'FIELD_LIMIT'],
  ];
  const mutation = (label, apply, code, field) => {
    for (const name of ['automato1', 'automato2']) {
      const document = { automato1: structuredClone(simple), automato2: structuredClone(simple) };
      apply(document[name]);
      fixtures.push([`${label}-${name}`, document, code, field ? `${name}.${field}` : name]);
    }
  };
  for (const key of Object.keys(simple)) {
    mutation(`sem-${key}`, (a) => delete a[key], 'MISSING_FIELD', key);
    for (const [i, wrong] of [null, 42, true, {}, 'a'].entries()) {
      mutation(`tipo-${key}-${i}`, (a) => { a[key] = wrong; }, 'FIELD_TYPE', key);
    }
  }
  mutation('campo-extra', (a) => { a.tipo = 'AFD'; }, 'UNKNOWN_FIELD');
  for (const [i, wrong] of [null, ['a'], { text: 'a' }, true, 42].entries()) {
    mutation(`descricao-tipo-${i}`, (a) => { a.descricao = wrong; }, 'FIELD_TYPE', 'descricao');
  }
  mutation('descricao-nome-incorreto', (a) => { a.Descricao = 'a'; }, 'UNKNOWN_FIELD');
  mutation('sem-estados', (a) => { a.estados = []; }, 'EMPTY_SET');
  mutation('sem-iniciais', (a) => { a['estados-iniciais'] = []; }, 'EMPTY_SET');
  mutation('estado-duplicado', (a) => a.estados.push('q0'), 'INVALID_STATE', 'estados[2]');
  mutation('nome-vazio', (a) => a.estados.push(''), 'INVALID_STATE', 'estados[2]');
  mutation('nome-longo', (a) => a.estados.push('á'.repeat(65)), 'INVALID_STATE', 'estados[2]');
  mutation('nome-controle', (a) => a.estados.push('linha\nquebrada'), 'INVALID_STATE', 'estados[2]');
  mutation('inicial-ausente', (a) => a['estados-iniciais'].push('???'), 'INVALID_REFERENCE', 'estados-iniciais[1]');
  mutation('final-duplicado', (a) => a['estados-finais'].push('q1'), 'INVALID_REFERENCE', 'estados-finais[1]');
  for (const [i, symbol] of ['a', '', 'ab', '&', 'λ', '😀', ' ', '\t', '\x7f'].entries()) {
    mutation(`simbolo-invalido-${i}`, (a) => a.alfabeto.push(symbol), 'INVALID_SYMBOL', 'alfabeto[2]');
  }
  mutation('tripla-curta', (a) => { a.transicoes[0] = ['q0', 'q1']; }, 'INVALID_TRANSITION', 'transicoes[0]');
  mutation('tripla-tipos', (a) => { a.transicoes[0][2] = 1; }, 'INVALID_TRANSITION', 'transicoes[0]');
  mutation('tripla-origem', (a) => { a.transicoes[0][0] = 'x'; }, 'INVALID_TRANSITION', 'transicoes[0]');
  mutation('tripla-destino', (a) => { a.transicoes[0][1] = 'x'; }, 'INVALID_TRANSITION', 'transicoes[0]');
  mutation('tripla-alfabeto', (a) => { a.transicoes[0][2] = 'z'; }, 'INVALID_TRANSITION', 'transicoes[0]');
  mutation('tripla-duplicada', (a) => a.transicoes.push(a.transicoes[0]), 'DUPLICATE_TRANSITION', 'transicoes[4]');
  for (const [name, doc, code, field] of fixtures) {
    context = `invalido-${name}.json`;
    const filename = await artifact(context, doc);
    const error = await rejects('import', await readFile(filename), code, field);
    if (name.startsWith('tripla-alfabeto')) assert.match(error.message, /'z'.*não pertence ao alfabeto/);
    assert.deepEqual(await api('state'), before, `${context}: sessão alterada`);
  }
  context = 'palavras fora do alfabeto e requisições incompletas';
  for (const [word, position, shown] of [
    ['z', 1, "'z'"], ['az', 2, "'z'"], ['baazb', 4, "'z'"], ['A', 1, "'A'"],
    ['a b', 2, 'espaço'], ['b\t', 2, 'tabulação'], ['ab\r', 3, 'retorno de carro'],
    ['aé', 2, 'U+00E9'], ['a😀b', 2, 'U+1F600'], ['λ', 1, 'U+03BB'], ['&', 1, 'deixe a palavra vazia'],
    ['ab\n', 3, 'quebra de linha'], ['\\u0000', 1, "'\\'"],
  ]) {
    const error = await rejects('word-test', { source: 'AF1', word }, 'INVALID_WORD', 'word');
    assert.match(error.message, new RegExp(`posição ${position}\\b`), context);
    assert.ok(error.message.includes(shown) && error.message.includes('{a, b}'), error.message);
    assert.deepEqual(await api('state'), before, context);
  }
  await rejects('word-test', { source: 'AF1', word: 1 }, 'FIELD_TYPE', 'word');
  await rejects('word-test', { source: 'AF1', word: 'a\u0000b' }, 'INVALID_JSON');
  await rejects('word-test', { source: 'AF2', word: 'a' }, 'MISSING_SOURCE', 'source');
  await rejects('word-test', { word: 'a' }, 'FIELD_TYPE', 'source');
  await rejects('operation', { operation: 'union', source1: 'AF1' }, 'PRECONDITION', 'operation', 422);
  await rejects('export', { sources: ['AF1', 'AF1'] }, 'MISSING_SOURCE', 'sources');
  await rejects('export', { sources: [] }, 'FIELD_TYPE', 'sources');
  await rejects('restore', { target: 'AF2' }, 'MISSING_SOURCE', 'target');
  await rejects('promote', { target: 'RESULT' }, 'INVALID_TARGET', 'target');
  assert.deepEqual(await api('state'), before, context);

  for (const [name, content, words] of [
    ['sem-linhas', '', []], ['somente-bom', '\uFEFF', []], ['uma-vazia', '\n', ['']],
    ['duas-vazias', '\r\n\n', ['', '']], ['sem-quebra-final', 'a\nb', ['a', 'b']],
    ['bom-duplicado', '\uFEFF\uFEFFa\nb', ['\uFEFFa', 'b']],
    ['cr-isolado', 'a\rb\r', ['a\rb\r']], ['vazias-e-espacos', '\uFEFF\na\n\n \r\n&\nz\na', ['', 'a', '', ' ', '&', 'z', 'a']],
    ['mil-linhas', 'a\n'.repeat(1000), Array(1000).fill('a')],
    ['tamanho-da-palavra', `${'a'.repeat(4096)}\n${'a'.repeat(4097)}\nb\n`, ['a'.repeat(4096), 'a'.repeat(4097), 'b']],
  ]) {
    context = `palavras-${name}.txt`;
    await batchTest(simple, await artifact(context, content), words);
  }
  context = 'limites de linhas, palavras e corpo';
  const longBatch = await artifact('palavras-1001-linhas.txt', 'a\n'.repeat(1001));
  await rejects('file-test', { source: 'AF1', content: await readFile(longBatch, 'utf8') }, 'BATCH_LIMIT', 'content');
  await rejects('word-test', { source: 'AF1', word: 'a'.repeat(4097) }, 'WORD_LIMIT', 'word');
  assert.deepEqual(await api('state'), before, context);
  await wordTest(simple, 'a'.repeat(4096));

  context = 'UTF-8 no rastro e JSON inválido';
  const names = Array.from({ length: 12 }, (_, i) => String.fromCharCode(65 + i) + '€'.repeat(42));
  const unicode = automaton([], names, names, [names.at(-1)], []);
  await importFile('nomes-utf8-no-limite.json', { automato1: unicode });
  await wordTest(unicode, '');
  const unicodeBefore = await api('state');
  for (const [name, body] of [
    ['controle-literal', JSON.stringify({ automato1: simple }).replace('"q1"', '"q\t1"')],
    ['branco-ilegal', '\v' + JSON.stringify({ automato1: simple })],
    ['surrogate-incompleto', '{"automato1":"\\uD800"}'],
    ['escape-hex-invalido', JSON.stringify({ automato1: simple }).replace('"q1"', '"q1\\u00G0descartado"')],
    ['byte-utf8-invalido', Buffer.concat([Buffer.from('{"automato1":"'), Buffer.from([0xc0, 0xaf]), Buffer.from('"}')])],
    ['byte-nul-corpo', Buffer.concat([Buffer.from(JSON.stringify({ automato1: simple })), Buffer.from([0])])],
  ]) {
    context = `invalido-${name}.json`;
    await rejects('import', await readFile(await artifact(context, body)), 'INVALID_JSON');
    assert.deepEqual(await api('state'), unicodeBefore, context);
  }
  context = 'limite HTTP em bytes';
  const document = JSON.stringify({ automato1: simple });
  const atLimit = await artifact('corpo-2mib.json', document.padEnd(2 ** 21, ' '));
  await api('import', await readFile(atLimit));
  const tooLarge = await artifact('corpo-acima-de-2mib.json', document.padEnd(2 ** 21 + 1, ' '));
  await rejects('import', await readFile(tooLarge), 'BODY_LIMIT', '', 413);

  const partial = automaton(['a', 'b'], ['poco_0', 'q1'], ['q1'], ['q1'], [['q1', 'q1', 'b']]);
  await importFile('poço-e-conjunto-vazio.json', { automato1: partial });
  await wordTest(partial, 'a');
  const blockedWord = await rejects('word-test', { source: 'AF1', word: 'az' }, 'INVALID_WORD', 'word');
  assert.match(blockedWord.message, /posição 2/, context);
  const deterministicPartial = await operation('determinize');
  compare(deterministicPartial, [partial], identity, 'determinização com conjunto vazio');
  assert.equal(deterministicPartial.nodes.filter((node) => node.origin === '∅').length, 1, context);
  const completed = await operation('complete');
  compare(completed, [partial], identity, 'poço sem colidir com nome importado');
  assert.ok(completed.definition.estados.includes('poco_1'), context);

  const alphabet = Array.from({ length: 33 }, (_, i) => String.fromCharCode(65 + i));
  const states = Array.from({ length: 513 }, (_, i) => `q${i}`);
  const limitDfa = automaton(alphabet.slice(0, 32), states.slice(0, 256), ['q0'], ['q0'],
    states.slice(0, 256).flatMap((q) => alphabet.slice(0, 32).map((symbol) => [q, q, symbol])));
  const maximum = await importFile('256-estados-32-simbolos-8192-transicoes.json', { automato1: limitDfa });
  assert.equal(maximum.state.slots.AF1.nodes.length, 256, context);
  assert.equal(maximum.state.slots.AF1.edges.length, 8192, context);
  const minimum = await operation('minimize');
  assert.deepEqual(minimum.definition['estados-finais'], minimum.definition.estados, context);
  assert.equal(minimum.nodes.length, 1, context);
  const atMaximum = await api('state');
  for (const [name, edit, code] of [
    ['simbolos-33', (a) => a.alfabeto.push(alphabet[32]), 'ALPHABET_LIMIT'],
    ['transicoes-8193', (a) => a.transicoes.push(['q0', 'q1', 'A']), 'EDGE_LIMIT'],
  ]) {
    const definition = structuredClone(limitDfa);
    edit(definition);
    context = `invalido-${name}.json`;
    await rejects('import', await readFile(await artifact(context, { automato1: definition })), code);
    assert.deepEqual(await api('state'), atMaximum, context);
  }
  assert.equal(atMaximum.state.limits.states, 512, context);
  const sparse = automaton([], states.slice(0, 512), ['q0'], [], []);
  const atStateLimit = await importFile('512-estados.json', { automato1: sparse });
  assert.equal(atStateLimit.state.slots.AF1.nodes.length, 512, context);
  const statesOverflow = { automato1: { ...sparse, estados: states } };
  await rejects('import', await readFile(await artifact('invalido-estados-513.json', statesOverflow)), 'STATE_LIMIT');
  assert.deepEqual(await api('state'), atStateLimit, context);
  function nthFromEnd(n) {
    const transitions = [['q0', 'q0', 'a'], ['q0', 'q0', 'b'], ['q0', 'q1', 'a']];
    for (let q = 1; q < n; q++) {
      for (const symbol of ['a', 'b']) transitions.push([`q${q}`, `q${q + 1}`, symbol]);
    }
    return automaton(['a', 'b'], states.slice(0, n + 1), ['q0'], [`q${n}`], transitions);
  }
  const fits = nthFromEnd(9);
  await importFile('determinizar-512-subconjuntos.json', { automato1: fits });
  const deterministic = await operation('determinize');
  assert.equal(deterministic.nodes.length, 512, context);
  assertDfa(deterministic);
  compare(deterministic, [fits], identity, 'determinização no limite');
  await importFile('determinizar-1024-subconjuntos.json', { automato1: nthFromEnd(10) });
  await wordTest(nthFromEnd(10), 'a' + 'b'.repeat(9));
  const beforeOverflow = await api('state');
  await rejects('operation', { operation: 'determinize', source1: 'AF1' }, 'STATE_LIMIT', 'estados');
  assert.deepEqual(await api('state'), beforeOverflow, context);

  function cycle(n) {
    const names = states.slice(0, n);
    return automaton(['a'], names, [names[0]], [names[0]],
      names.map((from, index) => [from, names[(index + 1) % n], 'a']));
  }
  await importFile('produto-513-pares-alcancaveis.json', { automato1: cycle(19), automato2: cycle(27) });
  await wordTest(cycle(19), 'a'.repeat(19));
  const beforeProductLimit = await api('state');
  for (const operation of ['union', 'intersection', 'difference']) {
    await rejects('operation', { operation, source1: 'AF1', source2: 'AF2' }, 'STATE_LIMIT', 'estados');
    assert.deepEqual(await api('state'), beforeProductLimit, context);
  }

  const dense = automaton(['a'], states.slice(0, 128), ['q0'], ['q127'], [['q0', 'q0', 'a']]);
  for (const from of dense.estados) {
    for (let j = 0; j < 64 && dense.transicoes.length < 8192; j++) {
      const destination = (Number(from.slice(1)) + j + 1) % dense.estados.length;
      dense.transicoes.push([from, `q${destination}`, '&']);
    }
  }
  await importFile('limite-rastro-ciclo-lambda-denso.json', { automato1: dense });
  await wordTest(dense, 'a');
  const beforeTraceLimit = await api('state');
  const traceError = await rejects('word-test', { source: 'AF1', word: 'a'.repeat(1200) }, 'TRACE_LIMIT', 'trace');
  assert.match(traceError.message, /arquivo \.txt/);
  assert.deepEqual(await api('state'), beforeTraceLimit, context);
  const batch = ['a'.repeat(1200), 'a?', 'a'];
  await batchTest(dense, await artifact('mesmas-palavras-sem-rastro.txt', batch.join('\n')), batch);

  // O JSON compacto cabe no limite, mas sua versão indentada pode ultrapassá-lo.
  const longNames = states.slice(0, 128).map((q) => q.padEnd(128, '\\'));
  const nearLimit = automaton(['a'], longNames, [longNames[0]], [], []);
  let size = Buffer.byteLength(JSON.stringify({ automato1: nearLimit }));
  outer: for (const from of longNames) {
    for (const to of longNames) {
      const edge = [from, to, 'a'];
      const bytes = Buffer.byteLength(JSON.stringify(edge)) + Number(nearLimit.transicoes.length > 0);
      if (size + bytes > 2 ** 21) break outer;
      nearLimit.transicoes.push(edge);
      size += bytes;
    }
  }
  await importFile('exportacao-perto-do-limite.json', { automato1: nearLimit });
  const exported = await api('export', { sources: ['AF1'] });
  const output = exported.result.files[0].content;
  assert.deepEqual(JSON.parse(output).automato1, nearLimit, context);
  const exportPath = await artifact('exportacao-perto-do-limite-resultado.json', output);
  await api('import', await readFile(exportPath));

  const visible = Array.from({ length: 94 }, (_, i) => String.fromCharCode(33 + i)).filter((symbol) => symbol !== '&');
  for (let start = 0; start < visible.length; start += 32) {
    const alphabet = visible.slice(start, start + 32);
    const machine = automaton(alphabet, ['q'], ['q'], ['q'], alphabet.map((symbol) => ['q', 'q', symbol]));
    const name = `ascii-visivel-${start / 32 + 1}`;
    await importFile(`${name}.json`, { automato1: machine });
    await wordTest(machine, alphabet.join(''));
    const words = ['', ...alphabet, '&', ' ', 'λ'];
    await batchTest(machine, await artifact(`${name}.txt`, words.join('\n')), words);
  }
}

try {
  console.log(`Estresse LFA | seed=${seed} | ${cases} cenários | ${dir}`);
  const deadline = Date.now() + 10000;
  for (;;) {
    try { await api('state'); break; }
    catch (error) {
      if (Date.now() > deadline) throw error;
      await new Promise((resolve) => setTimeout(resolve, 100));
    }
  }
  await adversarial();
  await generated();
  await reordering();
  context = 'terminal com JSON, arquivo TXT e símbolo fora do alfabeto';
  const input = [
    '4', '1', path.join(dir, 'palavras-vazias-e-espacos.txt'),
    '4', '1', path.join(dir, 'palavras-bom-duplicado.txt'),
    '3', '1', 'az', '3', '1', 'a', '0', '',
  ].join('\n');
  const run = spawnSync(cli, ['--cli', path.join(dir, 'controle.json')], {
    cwd: root, input, windowsHide: true, timeout: 20000,
  });
  assert.equal(run.status, 0, context);
  assert.match(utf8.decode(run.stderr), /fora do alfabeto na posição 2/);
  const stdout = utf8.decode(run.stdout);
  assert.match(stdout, /Total: 7 \| Aceitas: 2 \| Rejeitadas: 2 \| Inválidas: 3/);
  assert.match(stdout, /Total: 2 \| Aceitas: 0 \| Rejeitadas: 1 \| Inválidas: 1/);
  assert.match(stdout, /U\+FEFF fora do alfabeto/);
  assert.match(stdout, /RESULTADO: ACEITA/);
  const script = await artifact('roteiro-cli.json', [
    { path: '/api/import', body: { automato1: simple } },
    { path: '/api/word-test' },
    { body: { source: 'AF1', word: 'a' } },
    { path: '/api/word-test', body: { source: 'AF1', word: 'b' } },
  ]);
  const scripted = spawnSync(cli, ['--script', script], { cwd: root, windowsHide: true, timeout: 20000 });
  assert.equal(scripted.status, 1, context);
  const replies = utf8.decode(scripted.stdout).trim().split(/\r?\n/).map((line) => JSON.parse(line));
  assert.deepEqual(replies.map((response) => response.ok), [true, false, false, true], context);
  assert.equal(replies[1].error.code, 'INVALID_JSON', context);
  assert.deepEqual(replies[2].error, { code: 'FIELD_TYPE', path: 'path', message: 'Informe a rota em path como string.' }, context);
  assert.deepEqual(replies[3].result, { word: 'b', accepted: false }, context);
  await api('import', { automato1: simple });
  const webWord = await api('word-test', { source: 'AF1', word: 'b' });
  assert.deepEqual(replies[3].trace, webWord.trace, context);
} catch (error) {
  console.error(`Falha | seed=${seed} | ${context}\n${logs}`);
  await writeReport({ status: 'falhou', context, error: error.message, ...stats });
  throw error;
} finally {
  server.stdin.end('\n');
  const timer = setTimeout(() => server.kill(), 3000);
  const exit = await closed;
  clearTimeout(timer);
  assert.equal(exit, 0, 'servidor encerrou normalmente');
}
await writeReport({ status: 'passou', ...stats });
console.log('OK', JSON.stringify(stats));
