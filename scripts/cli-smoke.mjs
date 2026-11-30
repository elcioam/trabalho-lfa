import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = fileURLToPath(new URL('../', import.meta.url));
const executable = process.env.LFA_CLI ?? path.join(root, 'build', process.platform === 'win32' ? 'automatos-cli.exe' : 'automatos-cli');
const directory = mkdtempSync(path.join(root, 'build', 'cli-smoke-'));
const exported = path.join(directory, 'resultado.json');
const commands = [
  '2', '1', '1',
  '2', '2', '3',
  '2', '3', '3',
  '2', '5', '3',
  '3', '3', 'abba', '3', '3', 'bbb',
  '4', '3', path.join(root, 'examples/palavras.txt'),
  '5', '3', exported, '6', '1', '7', '1',
  '8', exported, '1', '1', '9', '10', '3', '1', 'a',
  '2', '4', '1', '', '11', '2', '2', '5', '1', '3', '1', '', '0', '',
];
const run = spawnSync(executable, ['--cli', path.join(root, 'examples/cadeia.json')], { input: commands.join('\n'), encoding: 'utf8', windowsHide: true });
assert.equal(run.status, 0, run.stderr);
assert.match(run.stdout, /Limite por autômato: 512 estados/);
assert.match(run.stdout, /RESULTADO: ACEITA/); assert.match(run.stdout, /RESULTADO: REJEITADA/); assert.match(run.stderr, /\[MOTOR\]/); assert.match(run.stdout, /EXEMPLOS PRONTOS/); assert.match(run.stdout, /Logs detalhados: DESLIGADOS/); assert.match(run.stdout, /ACEITA/); assert.match(run.stdout, /REJEITADA/); assert.match(run.stdout, /INVÁLIDA/);
assert.match(run.stdout, /Exportação concluída/); assert.match(run.stdout, /AF1 \| AFD completo/);
assert.equal(JSON.parse(readFileSync(exported, 'utf8')).automato1.estados.length, 2);
const missing = spawnSync(executable, ['--cli', path.join(directory, 'inexistente.json')], { encoding: 'utf8', windowsHide: true });
assert.equal(missing.status, 1);
console.log('OK: menu CLI, quatro conversões, palavras, arquivo, exportação/reimportação, promoção, restauração e arquivo inexistente.');

const binaries = spawnSync(executable, ['--cli', path.join(root,'examples/pares.json')], {input:['2','6','1','2','3','3','ab','2','7','1','2','3','3','ab','2','8','1','2','3','3','aa','2','9','1','3','3','a','0',''].join('\n'),encoding:'utf8',windowsHide:true});
assert.equal(binaries.status,0,binaries.stderr); assert.doesNotMatch(binaries.stderr,/ERRO/); for(const name of ['União','Interseção','Diferença','Complemento'])assert.ok(binaries.stdout.includes('CONCLUÍDO: '+name));
const empty=spawnSync(executable,['--cli'],{input:'42\n9\n3\n11\n0\n0\n',encoding:'utf8',windowsHide:true}); assert.equal(empty.status,0); assert.match(empty.stdout,/Opção inválida/); assert.match(empty.stdout,/Carregue um arquivo/);
const epsilonUnion = spawnSync(executable, ['--cli', path.join(root, 'examples/alfabetos_diferentes.json')], {
  input: '2\n10\n1\n2\n3\n3\naaa\n0\n', encoding: 'utf8', windowsHide: true,
});
assert.equal(epsilonUnion.status, 0, epsilonUnion.stderr);
assert.match(epsilonUnion.stdout, /CONCLUÍDO: União via lambda/);
assert.match(epsilonUnion.stdout, /RESULTADO: ACEITA/);
console.log('OK: operações binárias numeradas, complemento, início sem arquivo, cancelamento e opção inválida.');

// Depois de uma linha inválida, o próximo comando ainda deve chegar ao menu.
const cliRecovery = spawnSync(executable, ['--cli', path.join(root, 'examples/pares.json')], {
  input: `3\n1\na\u0000\n3\n1\n${'a'.repeat(4100)}\n3\n1\nb`,
  encoding: 'utf8', windowsHide: true, timeout: 5000,
});
assert.equal(cliRecovery.status, 0, cliRecovery.stderr);
assert.match(cliRecovery.stdout, /byte NUL não permitido/);
assert.match(cliRecovery.stdout, /Entrada longa demais/);
assert.deepEqual(cliRecovery.stdout.match(/RESULTADO: \w+/g), ['RESULTADO: ACEITA']);
assert.match(cliRecovery.stdout, /Palavra: b/);
assert.match(cliRecovery.stdout, /Alfabeto: \{a, b\}/);
console.log('OK: linha com NUL, entrada longa e último comando sem quebra de linha.');

const controls = path.join(directory, 'palavras-controle.txt');
writeFileSync(controls, 'b\ra\n\x1b[31m\nb\n');
const escapedRows = spawnSync(executable, ['--cli', path.join(root, 'examples/pares.json')], {
  input: ['4', '1', controls, '0', ''].join('\n'),
  encoding: 'utf8', windowsHide: true, timeout: 5000,
});
assert.equal(escapedRows.status, 0, escapedRows.stderr);
assert.match(escapedRows.stdout, /"b\\ra"/);
assert.match(escapedRows.stdout, /"\\u001b\[31m"/i);
assert.doesNotMatch(escapedRows.stdout, /\x1b|\r(?!\n)/);
assert.match(escapedRows.stdout, /Total: 3 \| Aceitas: 1 \| Rejeitadas: 0 \| Inválidas: 2/);
console.log('OK: linhas inválidas mostram os caracteres de controle sem executá-los no console.');

const describedInput = path.join(directory, 'entrada-com-descricao.json');
const describedExport = path.join(directory, 'exportado-com-descricao.json');
const pares = JSON.parse(readFileSync(path.join(root, 'examples/pares.json'), 'utf8'));
const descricao = 'A par e B ímpar\n\x1b[31m';
// A descrição fica dentro do autômato; a chave vem primeiro para provar que a ordem é livre.
const { descricao: _original, ...semDescricao } = pares.automato1;
const automato1 = { descricao, ...semDescricao };
writeFileSync(describedInput, JSON.stringify({ automato1, automato2: pares.automato2 }));
const described = spawnSync(executable, ['--cli', describedInput], {
  input: ['1', '1', '5', '1', describedExport, '8', describedExport, '1', '1', '0', ''].join('\n'),
  encoding: 'utf8', windowsHide: true, timeout: 5000,
});
assert.equal(described.status, 0, described.stderr);
assert.equal(described.stdout.match(/Descrição: "A par e B ímpar\\n\\u001b\[31m"/g)?.length, 2);
assert.doesNotMatch(described.stdout, /\x1b/);
const exportedText = readFileSync(describedExport, 'utf8');
assert.deepEqual(JSON.parse(exportedText), { automato1: { ...semDescricao, descricao } });
// Na exportação, descricao é sempre a última chave do autômato.
assert.equal(Object.keys(JSON.parse(exportedText).automato1).at(-1), 'descricao');
console.log('OK: descrição UTF-8 no menu, caracteres escapados, exportação e reimportação.');

const limitScript = path.join(directory, 'limite-estados.json');
const twoStates = { alfabeto: [], estados: ['q0', 'q1'], 'estados-iniciais': ['q0'], 'estados-finais': [], transicoes: [] };
writeFileSync(limitScript, JSON.stringify([
  { path: '/api/import', body: { automato1: twoStates } },
  { path: '/api/import', body: { automato1: { ...twoStates, estados: [...twoStates.estados, 'q2'] } } },
  { path: '/api/state' },
]));
const limited = spawnSync(executable, ['--max-states', '2', '--script', limitScript], { encoding: 'utf8', windowsHide: true, timeout: 5000 });
assert.equal(limited.status, 1, limited.stderr);
const [first, tooMany, preserved] = limited.stdout.trim().split('\n').map(line => JSON.parse(line));
assert.equal(first.state.limits.states, 2);
assert.equal(tooMany.error.code, 'STATE_LIMIT');
assert.match(tooMany.error.message, /2 estados/);
assert.deepEqual(preserved.state, first.state);
console.log('OK: limite configurável no terminal, importação no limite e sessão preservada após excesso.');

const numericScript = path.join(directory, 'numeros-json.json');
for (const number of ['01', '1.', '-.5', '1e+']) {
  writeFileSync(numericScript, `[ { "path": "/api/state", "extra": ${number} } ]`);
  const invalid = spawnSync(executable, ['--script', numericScript], { encoding: 'utf8', windowsHide: true, timeout: 5000 });
  assert.equal(invalid.status, 1, invalid.stderr);
  assert.match(invalid.stderr, /Número inválido no JSON/);
}
writeFileSync(numericScript, '[ { "path": "/api/state", "extra": [-1.25e+2, 0, 10] } ]');
const valid = spawnSync(executable, ['--script', numericScript], { encoding: 'utf8', windowsHide: true, timeout: 5000 });
assert.equal(valid.status, 0, valid.stderr);
assert.equal(JSON.parse(valid.stdout).ok, true);

const unknownField = path.join(directory, 'campo-invalido.json');
writeFileSync(unknownField, JSON.stringify({ ...pares, 'campo\ninexistente': true }));
const diagnostic = spawnSync(executable, ['--cli', unknownField], { encoding: 'utf8', windowsHide: true, timeout: 5000 });
assert.equal(diagnostic.status, 1, diagnostic.stderr);
assert.match(diagnostic.stderr, /campo\\u000ainexistente/);
assert.equal(diagnostic.stderr.trim().split(/\r?\n/).length, 1);
console.log('OK: gramática numérica do JSON e diagnósticos de importação em uma linha.');
