import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('../', import.meta.url));
const standard = new Set(['stdio.h','stdlib.h','string.h','stdarg.h','stdbool.h','stddef.h','stdint.h','signal.h','ctype.h','limits.h','wchar.h','time.h']);
const core = ['engine/include/lfa.h','engine/src/automaton.c','engine/src/algorithms.c','engine/src/trace.c'];
for (const name of core) {
  const source = readFileSync(path.join(root, name), 'utf8');
  for (const include of source.matchAll(/^#include\s+[<"]([^>"]+)[>"]/gm)) assert.ok(standard.has(include[1]) || include[1] === 'lfa.h', `${name}: ${include[1]}`);
}
assert.deepEqual(readdirSync(path.join(root, 'engine/vendor')).sort(), ['SOURCES.txt', 'civetweb', 'cjson'].sort());
assert.deepEqual(readdirSync(path.join(root, 'engine/vendor/cjson')).sort(), ['cJSON.c','cJSON.h','LICENSE'].sort());
assert.deepEqual(readdirSync(path.join(root, 'engine/vendor/civetweb/src')).sort(), ['civetweb.c','md5.inl','sort.inl','match.inl','response.inl','sha1.inl','handle_form.inl'].sort());
const cmake = readFileSync(path.join(root, 'CMakeLists.txt'), 'utf8');
assert.match(cmake, /target_link_libraries\(automatos-cli PRIVATE lfa_app\)/);
assert.match(cmake, /target_link_libraries\(lfa_app PUBLIC lfa_core cjson\)/);
assert.match(cmake, /NO_SSL NO_CGI/);
console.log('OK: núcleo somente C padrão; CLI sem CivetWeb; vendor limitado a cJSON e aos fontes utilizados do CivetWeb.');
