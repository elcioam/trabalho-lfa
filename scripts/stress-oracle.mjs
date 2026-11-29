import assert from 'node:assert/strict';

// Monta uma definição no formato de importação usado pelos testes.
export function automaton(alphabet, states, initial, final, transitions) {
  return { alfabeto: alphabet, estados: states, 'estados-iniciais': initial, 'estados-finais': final, transicoes: transitions };
}

// Produz casos reproduzíveis a partir da semente registrada no relatório.
export function randomGenerator(seed) {
  let state = seed >>> 0;
  return (bound) => {
    state = (state + 0x6D2B79F5) >>> 0;
    let value = Math.imul(state ^ (state >>> 15), state | 1);
    value ^= value + Math.imul(value ^ (value >>> 7), value | 61);
    return ((value ^ (value >>> 14)) >>> 0) % bound;
  };
}

// Gera AFN, AFD completo ou AFD parcial para combinar em testes.
export function randomAutomaton(random, alphabet, kind) {
  const count = kind === 'nfa' ? 2 + random(6) : 1 + random(9);
  const states = Array.from({ length: count }, (_, i) => i % 2 ? `nó ${i}` : `q${i}`);
  const initial = kind === 'nfa' ? [states[0], states[1]] : [states[random(count)]];
  const final = states.filter(() => random(3) === 0);
  const transitions = [];
  for (const from of states) {
    for (const symbol of kind === 'nfa' ? [...alphabet, '&'] : alphabet) {
      if (kind === 'nfa') {
        for (const to of states) {
          if (random(8) === 0) transitions.push([from, to, symbol]);
        }
      } else if (kind === 'dfa' || random(3) !== 0) {
        transitions.push([from, states[random(count)], symbol]);
      }
    }
  }
  return automaton(alphabet, states, initial, final, transitions);
}

// Busca de configurações (estado, posição). Arestas λ mantêm a posição.
// Calcula também quais arestas devem estar no rastro de cada prefixo.
export function configurationOracle(definition, word) {
  const active = Array.from({ length: word.length + 1 }, () => new Set());
  const edges = Array.from({ length: word.length + 1 }, () => new Set());
  const byState = new Map(definition.estados.map((state) => [state, []]));
  definition.transicoes.forEach(([from, to, symbol], id) => byState.get(from).push({ to, symbol, id }));
  const queue = definition['estados-iniciais'].map((state) => {
    active[0].add(state);
    return [state, 0];
  });
  for (let head = 0; head < queue.length; head++) {
    const [state, offset] = queue[head];
    for (const { to, symbol, id } of byState.get(state)) {
      if (symbol !== '&' && symbol !== word[offset]) continue;
      const next = symbol === '&' ? offset : offset + 1;
      edges[next].add(id);
      if (active[next].has(to)) continue;
      active[next].add(to);
      queue.push([to, next]);
    }
  }
  return { active, edges, accepted: definition['estados-finais'].some((state) => active.at(-1).has(state)) };
}

// Para equivalência exata, enumera pares/triplas de subconjuntos alcançáveis.
// BigInt evita depender dos limites ou da representação de conjuntos do C.
function subsetOracle(definition) {
  const bit = new Map(definition.estados.map((state, i) => [state, 1n << BigInt(i)]));
  const transitions = definition.transicoes.map(([from, to, symbol]) => [bit.get(from), bit.get(to), symbol]);
  const alphabet = new Set(definition.alfabeto);
  const mask = (states) => states.reduce((value, state) => value | bit.get(state), 0n);
  const final = mask(definition['estados-finais']);
  function close(initial) {
    let current = initial;
    for (;;) {
      const previous = current;
      for (const [from, to, symbol] of transitions) {
        if (symbol === '&' && (current & from)) current |= to;
      }
      if (current === previous) return current;
    }
  }
  const cache = new Map();
  return {
    start: close(mask(definition['estados-iniciais'])),
    accepts: (states) => Boolean(states & final),
    next(states, symbol) {
      if (!alphabet.has(symbol)) return 0n;
      const key = `${states}/${symbol}`;
      if (cache.has(key)) return cache.get(key);
      let next = 0n;
      for (const [from, to, edge] of transitions) {
        if (edge === symbol && (states & from)) next |= to;
      }
      next = close(next);
      cache.set(key, next);
      return next;
    },
  };
}

export function compareLanguage(output, inputs, decide, context) {
  const machines = [output, ...inputs].map(subsetOracle);
  const alphabet = [...new Set([output, ...inputs].flatMap((a) => a.alfabeto))];
  const initial = machines.map((a) => a.start);
  const seen = new Set([initial.join(',')]);
  const queue = [[initial, '']];
  for (let head = 0; head < queue.length; head++) {
    const [tuple, word] = queue[head];
    const [actual, ...accepted] = tuple.map((states, i) => machines[i].accepts(states));
    assert.equal(actual, decide(...accepted), `${context}: contraexemplo ${JSON.stringify(word)}`);
    for (const symbol of alphabet) {
      const next = tuple.map((states, i) => machines[i].next(states, symbol));
      const key = next.join(',');
      if (!seen.has(key)) {
        seen.add(key);
        queue.push([next, word + symbol]);
      }
    }
  }
  return queue.length;
}

// Conta classes por refinamento de partições, independente da tabela de pares do motor.
export function minimumSize(definition) {
  const delta = new Map(definition.estados.map((state) => [state, new Map()]));
  for (const [from, to, symbol] of definition.transicoes) delta.get(from).set(symbol, to);
  const reachable = new Set(definition['estados-iniciais']);
  for (const state of reachable) {
    for (const symbol of definition.alfabeto) reachable.add(delta.get(state).get(symbol));
  }
  const final = new Set(definition['estados-finais']);
  let groups = new Map([...reachable].map((state) => [state, Number(final.has(state))]));
  for (;;) {
    const signatures = new Map();
    const next = new Map();
    for (const state of reachable) {
      const signature = [groups.get(state), ...definition.alfabeto.map((symbol) => groups.get(delta.get(state).get(symbol)))].join(',');
      if (!signatures.has(signature)) signatures.set(signature, signatures.size);
      next.set(state, signatures.get(signature));
    }
    if (signatures.size === new Set(groups.values()).size) return signatures.size;
    groups = next;
  }
}
