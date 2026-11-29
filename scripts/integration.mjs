// Teste de integração com recursos nativos de Node; nenhum framework ou biblioteca C adicional.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:net';
import { request as httpRequest } from 'node:http';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = fileURLToPath(new URL('../', import.meta.url));
const temporary = createServer();
await new Promise(resolve => temporary.listen(0, '127.0.0.1', resolve));
const port = temporary.address().port;
await new Promise(resolve => temporary.close(resolve));
const executable = process.env.LFA_WEB ?? path.join(root, 'build', process.platform === 'win32' ? 'automatos-web.exe' : 'automatos-web');
const child = spawn(executable, ['--port', String(port), '--web', path.join(root, 'frontend/dist'), '--max-states', '1024'], { cwd: root, windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'] });
let diagnostics = '', exited = false;
child.stderr.on('data', chunk => { diagnostics = (diagnostics + chunk).slice(-12000); });
child.stdout.on('data', () => {});
const completion = new Promise((resolve, reject) => { child.on('error', reject); child.on('exit', code => { exited = true; resolve(code); }); });
const base = `http://127.0.0.1:${port}`;
const fixture = async name => JSON.parse(await readFile(path.join(root, 'examples', name), 'utf8'));
let requests = 0;
// As chamadas passam pelo servidor real e verificam o status antes de usar a resposta.
async function api(route, body, status = 200) {
  const response = await fetch(base + '/api/' + route, body === undefined ? {} : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: typeof body === 'string' ? body : JSON.stringify(body) });
  assert.equal(response.status, status, `${route}: ${await response.clone().text()}`);
  const data = await response.json(); assert.equal(data.ok, status < 400); ++requests; return data;
}
async function operation(operation, source1 = 'AF1', source2 = '', status = 200) { return api('operation', { operation, source1, source2 }, status); }
async function word(value, expected, source = 'RESULT') { const data = await api('word-test', { source, word: value }); assert.equal(data.result.accepted, expected, value || 'λ'); assert.equal(data.trace.events.filter(e => e.kind === 'word_step').length, value.length); assert.ok(data.trace.events.every(e => Array.isArray(e.edges))); return data; }

try {
  const deadline = Date.now() + 10000;
  while (true) {
    try { await fetch(base + '/api/state'); break; } catch (error) { if (exited || Date.now() > deadline) throw error; await new Promise(resolve => setTimeout(resolve, 100)); }
  }
  const index = await fetch(base); assert.equal(index.status, 200); assert.match(await index.text(), /id="root"/);
  const stateNames = Array.from({ length: 1024 }, (_, i) => `q${i}`);
  const largeDfa = {
    alfabeto: ['a', 'b'], estados: stateNames, 'estados-iniciais': ['q0'], 'estados-finais': stateNames.slice(512),
    transicoes: stateNames.flatMap((from, i) => [
      [from, stateNames[2 * i + 1] ?? from, 'a'], [from, stateNames[2 * i + 2] ?? from, 'b'],
    ]),
  };
  const configured = await api('import', { automato1: largeDfa });
  assert.equal(configured.state.limits.states, 1024);
  assert.equal(configured.state.slots.AF1.nodes.length, 1024);
  const stateOverflow = await api('import', { automato1: { ...largeDfa, estados: [...stateNames, 'q1024'] } }, 400);
  assert.equal(stateOverflow.error.code, 'STATE_LIMIT');
  const largeMinimum = await operation('minimize');
  assert.ok(largeMinimum.trace.events.some(event => event.kind === 'distinguishable_summary'));
  assert.ok(largeMinimum.state.slots.RESULT.nodes.length < 1024);
  const chain = await fixture('cadeia.json'); await api('import', chain);
  await operation('determinize', 'AF1', '', 422);
  await operation('normalize_initial'); await operation('remove_epsilon', 'RESULT'); await operation('determinize', 'RESULT');
  const minimized = await operation('minimize', 'RESULT'); assert.equal(minimized.state.slots.RESULT.nodes.length, 2);
  await word('', false); await word('bbb', false); const simulation = await word('abba', true); assert.equal(simulation.trace.events.length, 6);
  const reload = await api('state'); assert.deepEqual(reload.trace, simulation.trace);
  const oldRevision = reload.state.revision;
  await api('word-test', { source: 'RESULT', word: 'z' }, 400);
  await api('import', '{"automato1":{},"automato1":{}}', 400);
  assert.equal((await api('state')).state.revision, oldRevision);
  await api('promote', { target: 'AF1' }); await api('restore', { target: 'AF1' });
  assert.equal((await api('state')).state.slots.AF1.nodes.length, 3);
  await api('import', await fixture('pares.json'));
  await operation('intersection', 'AF1', 'AF2'); await word('b', true); await word('ab', false);
  await operation('difference', 'AF1', 'AF2'); await word('aa', true); await word('b', false);
  await operation('difference', 'AF2', 'AF1'); await word('ab', true); await word('aa', false);
  const union = await operation('union', 'AF1', 'AF2');
  assert.equal(union.state.slots.RESULT.type, 'AFD'); assert.equal(union.state.slots.RESULT.complete, true);
  assert.ok(union.trace.events.some(e => e.kind === 'product_pair'));
  await word('', true); await word('a', false); await word('ab', true);
  await operation('complement'); await word('a', true); await word('aa', false);
  await api('import', await fixture('alfabetos_diferentes.json'));
  await operation('union', 'AF1', 'AF2', 422);
  await operation('union_epsilon', 'AF1', 'AF2'); await word('aaa', true); await word('ab', false);
  await operation('intersection', 'AF1', 'AF2', 422);
  await operation('complete', 'AF1', 'AF2'); await api('promote', { target: 'AF1' });
  await operation('complete', 'AF2', 'AF1'); await api('promote', { target: 'AF2' });
  await operation('intersection', 'AF1', 'AF2'); await word('', true); await word('a', false); await word('b', false);
  const batch = await api('file-test', { source: 'RESULT', content: '\r\na\r\n\nb\nz\n' }); assert.equal(batch.result.total, 5); assert.equal(batch.result.accepted, 2); assert.equal(batch.result.invalid, 1);
  const exported = await api('export', { sources: ['AF1', 'AF2', 'RESULT'] }); assert.equal(exported.result.files.length, 3);
  for (const file of exported.result.files) { await api('import', file.content); assert.ok((await api('state')).state.slots.AF1); }
  // Base sem descricao, para medir o limite e testar o campo omitido.
  const original = await fixture('minimizavel.json'); delete original.automato1.descricao; await api('import', original);
  for (const change of [
    a => { a.alfabeto.push('&'); }, a => { a.estados.push('A'); },
    a => { a['estados-iniciais'] = []; }, a => { a['estados-finais'] = ['nao_existe']; },
    a => { a.transicoes[0] = ['A', 'nao_existe', 'a']; }, a => { a.transicoes[0][2] = 'z'; },
    a => { a.transicoes.push(a.transicoes[0]); }, a => { a.alfabeto = ['ab']; },
    a => { a.transicoes[0] = ['A', 'B']; }, a => { a.extra = true; },
  ]) { const document = structuredClone(original); change(document.automato1); await api('import', document, 400); }
  const before = await api('state'); assert.equal(before.state.slots.AF1.nodes.length, 4);
  // O limite é medido em bytes UTF-8. O exportador deve usar JSON compacto aqui.
  const limit = before.state.limits.bodyBytes;
  const remaining = limit - Buffer.byteLength(JSON.stringify({ automato1: { ...original.automato1, descricao: '' } }));
  const descricao = 'é'.repeat(Math.floor(remaining / 2)) + 'a'.repeat(remaining % 2);
  const describedDocument = { automato1: { ...original.automato1, descricao } };
  assert.equal(Buffer.byteLength(JSON.stringify(describedDocument)), limit);
  const described = await api('import', describedDocument);
  assert.ok(described.state.slots.AF1.definition.descricao === descricao);
  const largeExport = await api('export', { sources: ['AF1'] });
  const largeFile = largeExport.result.files[0].content;
  assert.equal(Buffer.byteLength(largeFile), limit);
  const reimported = await api('import', largeFile);
  assert.ok(reimported.state.slots.AF1.definition.descricao === descricao);
  const overflow = await api('import', { automato1: { ...original.automato1, descricao: descricao + 'a' } }, 413);
  assert.equal(overflow.error.code, 'BODY_LIMIT');
  const afterOverflow = await api('state');
  assert.ok(afterOverflow.state.slots.AF1.definition.descricao === descricao);
  assert.equal(afterOverflow.state.revision, reimported.state.revision);
  assert.ok(!Object.hasOwn((await api('import', original)).state.slots.AF1.definition, 'descricao'));
  // descricao na raiz não faz parte do formato: ela pertence a cada autômato.
  assert.equal((await api('import', { descricao: 'x', ...original }, 400)).error.path, 'descricao');
  // Mesmo autômato com as chaves embaralhadas e descricao no início: mesma leitura.
  const shuffled = Object.fromEntries([['descricao', 'embaralhado'], ...Object.entries(original.automato1).reverse()]);
  const fromShuffled = await api('import', { automato1: shuffled });
  assert.deepEqual(fromShuffled.state.slots.AF1.definition, { ...original.automato1, descricao: 'embaralhado' });
  await api('import', original);

  for (const [headers, method] of [[{ Origin: 'https://externo.invalid' }, 'POST']]) {
    const response = await fetch(base + '/api/state', { headers, method }); assert.equal(response.status, 403);
  }
  const badHost = await new Promise((resolve, reject) => { const req = httpRequest(base + '/api/state', { headers: { Host: 'externo.invalid' } }, res => { res.resume(); resolve(res.statusCode); }); req.on('error', reject); req.end(); }); assert.equal(badHost, 403);
  assert.equal((await fetch(base + '/api/import')).status, 405);
  await api('nao-existe', {}, 404);
  assert.equal((await fetch(base + '/api/state', { headers: { Origin: base } })).status, 200);
  console.log(`OK: ${requests} requisições JSON; conversões, linguagens, rastros, erros, exportação, restauração e servidor estático.`);
} catch (error) { console.error(diagnostics); throw error; }
finally {
  if (!exited) child.stdin.end('\n');
  const timer = setTimeout(() => { if (!exited) child.kill(); }, 5000);
  const code = await completion; clearTimeout(timer); assert.equal(code, 0, 'Encerramento limpo do servidor');
}
