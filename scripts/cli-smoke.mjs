import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync } from 'node:fs';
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
assert.match(run.stdout, /RESULTADO: ACEITA/); assert.match(run.stdout, /RESULTADO: REJEITADA/); assert.match(run.stderr, /\[MOTOR\]/); assert.match(run.stdout, /EXEMPLOS PRONTOS/); assert.match(run.stdout, /Logs detalhados: DESLIGADOS/); assert.match(run.stdout, /ACEITA/); assert.match(run.stdout, /REJEITADA/); assert.match(run.stdout, /INVÁLIDA/);
assert.match(run.stdout, /Exportação concluída/); assert.match(run.stdout, /AF1 \| AFD completo/);
assert.equal(JSON.parse(readFileSync(exported, 'utf8')).automato1.estados.length, 2);
const missing = spawnSync(executable, ['--cli', path.join(directory, 'inexistente.json')], { encoding: 'utf8', windowsHide: true });
assert.equal(missing.status, 1);
console.log('OK: menu CLI, quatro conversões, palavras, arquivo, exportação/reimportação, promoção, restauração e arquivo inexistente.');

const binaries = spawnSync(executable, ['--cli', path.join(root,'examples/pares.json')], {input:['2','6','1','2','3','3','ab','2','7','1','2','3','3','ab','2','8','1','2','3','3','aa','2','9','1','3','3','a','0',''].join('\n'),encoding:'utf8',windowsHide:true});
assert.equal(binaries.status,0,binaries.stderr); assert.doesNotMatch(binaries.stderr,/ERRO/); for(const name of ['União','Interseção','Diferença','Complemento'])assert.ok(binaries.stdout.includes('CONCLUÍDO: '+name));
const empty=spawnSync(executable,['--cli'],{input:'42\n9\n3\n11\n0\n0\n',encoding:'utf8',windowsHide:true}); assert.equal(empty.status,0); assert.match(empty.stdout,/Opção inválida/); assert.match(empty.stdout,/Carregue um arquivo/);
console.log('OK: operações binárias numeradas, complemento, início sem arquivo, cancelamento e opção inválida.');
