#include "lfa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Terminal e web consultam as mesmas pré-condições que o motor usa ao executar. */
const char *operation_blocked(const char *op, const Automaton *a, const Automaton *b) {
    if (!a) return "Selecione um autômato existente.";
    if (!strcmp(op, "normalize_initial")) return automaton_initial_count(a) > 1 ? NULL : "Esta conversão exige múltiplos estados iniciais.";
    if (!strcmp(op, "remove_epsilon")) return automaton_has_epsilon(a) ? NULL : "O autômato já não possui transições λ.";
    if (!strcmp(op, "determinize")) return automaton_has_epsilon(a) ? "Remova as transições λ antes de determinizar." : NULL;
    if (!strcmp(op, "complete")) return automaton_is_dfa(a) ? NULL : "Converta para AFD antes de completar.";
    if (!strcmp(op, "union_epsilon")) return b ? NULL : "Selecione o segundo autômato.";
    if (!strcmp(op, "minimize") || !strcmp(op, "complement")) {
        if (!automaton_is_dfa(a)) return "Converta para AFD primeiro.";
        return automaton_is_complete(a) ? NULL : "Execute Completar AFD primeiro.";
    }
    if (!strcmp(op, "union") || !strcmp(op, "intersection") || !strcmp(op, "difference")) {
        if (!b) return "Selecione o segundo autômato.";
        if (!automaton_is_dfa(a) || !automaton_is_dfa(b)) return "Converta ambos os operandos para AFD.";
        if (!automaton_same_alphabet(a, b)) return "Complete cada AFD usando o alfabeto combinado e promova os resultados aos operandos.";
        return automaton_is_complete(a) && automaton_is_complete(b) ? NULL : "Complete os dois AFDs antes da operação.";
    }
    return "Operação desconhecida.";
}
/* Converte o motivo de bloqueio em um erro uniforme para os chamadores do motor. */
static bool allowed(const char *op, const Automaton *a, const Automaton *b, LfaError *e) {
    const char *reason = operation_blocked(op, a, b);
    if (reason) lfa_error(e, "PRECONDITION", "operation", "%s", reason);
    return !reason;
}
/* Insere os símbolos da origem. Se o destino já tiver símbolos, o efeito é a união dos alfabetos. */
static bool alphabet_copy(Automaton *to, const Automaton *from, LfaError *e) {
    for (int i = 0; i < from->alphabet_count; ++i) if (!automaton_add_symbol(to, from->alphabet[i], e)) return false;
    return true;
}
static int generated(Automaton *a, const char *prefix, const char *origin, LfaError *e) {
    /* Em um resultado novo, o contador também fornece um nome único. */
    char name[48]; snprintf(name, sizeof name, "%s%d", prefix, a->count);
    return automaton_add_state(a, name, origin, e);
}
/* Um conjunto aceita quando contém pelo menos um estado final da entrada. */
static bool final_in(const Automaton *a, const StateSet *set) {
    for (int q = 0; q < a->count; ++q) if (set->member[q] && a->final.member[q]) return true;
    return false;
}

/* 1. Cada caminho antigo continua possível por uma ligação λ a partir do novo
 * inicial. Nomes são procurados até encontrar um que não pertença à entrada. */
Automaton *algorithm_initial(const Automaton *a, Trace *t, LfaError *e) {
    if (!allowed("normalize_initial", a, NULL, e)) return NULL;
    Automaton *r = automaton_clone(a, e);
    if (!r) return NULL;
    char name[48]; int number = 0;
    do { snprintf(name, sizeof name, "inicio_%d", number++); } while (automaton_find_state(r, name) >= 0);
    int initial = automaton_add_state(r, name, "Novo inicial: ligações λ para os iniciais originais", e);
    if (initial < 0) goto fail;
    /* Troca só os iniciais da cópia. Os antigos ainda podem ser alcançados por λ. */
    memset(&r->initial, 0, sizeof r->initial); r->initial.member[initial] = 1;
    for (int q = 0; q < a->count; ++q) if (a->initial.member[q]) {
        if (!automaton_add_edge(r, initial, q, LFA_EPSILON, e)) goto fail;
        TraceEvent *event = trace_emit(t, e, "initial_link", "%s --λ→ %s: preserva a possibilidade de iniciar neste estado.", name, a->names[q]);
        if (t && !event) goto fail;
        if (event) { event->state = initial; event->after.member[q] = 1; }
    }
    return r;
fail: automaton_free(r); return NULL;
}

/* 2. O fecho inclui o próprio estado e tudo que λ permite alcançar. Aplicá-lo
 * antes e depois do símbolo preserva caminhos com qualquer quantidade de λ.
 * A atualização dos finais preserva também a aceitação da palavra vazia. */
Automaton *algorithm_remove_epsilon(const Automaton *a, Trace *t, LfaError *e) {
    if (!allowed("remove_epsilon", a, NULL, e)) return NULL;
    Automaton *r = automaton_new(e);
    if (!r) return NULL;
    /* Cache indexado pelo estado. Cada linha é o fecho de um estado sozinho. */
    StateSet *closure = calloc((size_t)a->count, sizeof *closure);
    if (!closure) { lfa_error(e, "MEMORY", "", "Memória insuficiente para os fechos-λ."); goto fail; }
    if (!alphabet_copy(r, a, e)) goto fail;
    r->initial = a->initial;
    for (int q = 0; q < a->count; ++q) {
        if (automaton_add_state(r, a->names[q], a->origins[q], e) < 0) goto fail;
        closure[q].member[q] = 1; automaton_closure(a, &closure[q], NULL, NULL);
        /* No resultado, q já é final se havia um caminho vazio de q até um final. */
        r->final.member[q] = final_in(a, &closure[q]);
        char names[1024]; state_set_format(a, &closure[q], names, sizeof names);
        TraceEvent *event = trace_emit(t, e, "epsilon_closure", "Fecho-λ(%s) = %s; final no resultado: %s.", a->names[q], names, r->final.member[q] ? "sim" : "não");
        if (t && !event) goto fail;
        if (event) { event->state = q; event->after = closure[q]; event->marked = r->final.member[q] != 0; }
    }
    /* δ'(q,a) = fechoλ(move(fechoλ({q}),a)); F' testa interseção do fecho com F. */
    for (int q = 0; q < a->count; ++q) for (int s = 0; s < a->alphabet_count; ++s) {
        StateSet next;
        automaton_move(a, &closure[q], a->alphabet[s], &next, NULL, NULL);
        automaton_closure(a, &next, NULL, NULL);
        for (int j = 0; j < a->count; ++j) if (next.member[j] && !automaton_add_edge(r, q, j, a->alphabet[s], e)) goto fail;
        char names[1024]; state_set_format(a, &next, names, sizeof names);
        TraceEvent *event = trace_emit(t, e, "epsilon_transition", "δ'(%s, %c) = fecho-λ(move(fecho-λ(%s), %c)) = %s.", a->names[q], a->alphabet[s], a->names[q], a->alphabet[s], names);
        if (t && !event) goto fail;
        if (event) { event->state = q; event->symbol = a->alphabet[s]; event->before = closure[q]; event->after = next; }
    }
    free(closure);
    return r;
fail: free(closure); automaton_free(r); return NULL;
}

/* 3. Invariante: depois de cada prefixo, um estado D representa exatamente o
 * conjunto de estados ativos no AFN. Dois conjuntos iguais reutilizam o mesmo
 * identificador. O conjunto vazio recebe laços e funciona como estado poço. */
Automaton *algorithm_determinize(const Automaton *a, Trace *t, LfaError *e) {
    if (!allowed("determinize", a, NULL, e)) return NULL;
    Automaton *r = automaton_new(e);
    if (!r) return NULL;
    /* subsets[i] guarda os estados do AFN representados pelo índice i do novo AFD. */
    StateSet *subsets = malloc((size_t)lfa_state_limit() * sizeof *subsets);
    if (!subsets) { lfa_error(e, "MEMORY", "", "Memória insuficiente para os subconjuntos."); goto fail; }
    if (!alphabet_copy(r, a, e)) goto fail;
    char names[1024]; state_set_format(a, &a->initial, names, sizeof names);
    if (generated(r, "D", names, e) < 0) goto fail;
    subsets[0] = a->initial; r->initial.member[0] = 1;
    /* Os índices pendentes formam uma fila; só subconjuntos alcançáveis são criados. */
    for (int q = 0; q < r->count; ++q) {
        r->final.member[q] = final_in(a, &subsets[q]);
        state_set_format(a, &subsets[q], names, sizeof names);
        TraceEvent *event = trace_emit(t, e, "subset", "%s representa %s; final se o subconjunto contém algum final original: %s.", r->names[q], names, r->final.member[q] ? "sim" : "não");
        if (t && !event) goto fail;
        if (event) { event->state = q; event->after = subsets[q]; event->marked = r->final.member[q] != 0; }
        for (int s = 0; s < a->alphabet_count; ++s) {
            StateSet next; automaton_move(a, &subsets[q], a->alphabet[s], &next, NULL, NULL);
            /* Os vetores de marcas são canônicos: mesmos bytes, mesmo subconjunto. */
            int id = 0; while (id < r->count && memcmp(&subsets[id], &next, sizeof next)) ++id;
            if (id == r->count) {
                state_set_format(a, &next, names, sizeof names);
                int created = generated(r, "D", names, e);
                if (created < 0) goto fail;
                subsets[created] = next;
            }
            if (!automaton_add_edge(r, q, id, a->alphabet[s], e)) goto fail;
            event = trace_emit(t, e, "subset_transition", "%s --%c→ %s: união dos destinos dos estados do subconjunto.", r->names[q], a->alphabet[s], r->names[id]);
            if (t && !event) goto fail;
            if (event) { event->state = q; event->right = id; event->symbol = a->alphabet[s]; event->before = subsets[q]; event->after = next; }
        }
    }
    free(subsets);
    return r;
fail: free(subsets); automaton_free(r); return NULL;
}

/* 4. Transições ausentes rejeitavam a execução. Substituí-las por um poço não
 * final mantém essa rejeição e torna δ total no alfabeto escolhido. */
Automaton *algorithm_complete(const Automaton *a, const Automaton *alphabet_source, Trace *t, LfaError *e) {
    if (!allowed("complete", a, NULL, e)) return NULL;
    Automaton *r = automaton_clone(a, e);
    if (!r) return NULL;
    if (alphabet_source && !alphabet_copy(r, alphabet_source, e)) goto fail;
    char alphabet[LFA_ALPHABET_TEXT];
    automaton_alphabet_format(r, alphabet);
    TraceEvent *event = trace_emit(t, e, "alphabet", "Alfabeto utilizado: %s. Símbolos novos exigem transições para o poço.", alphabet);
    if (t && !event) goto fail;
    int sink = -1;
    /* O poço nasce na primeira lacuna. Como r->count cresce, o laço também visita
     * o novo estado e preenche seus laços para todos os símbolos. */
    for (int q = 0; q < r->count; ++q) for (int s = 0; s < r->alphabet_count; ++s) if (automaton_next(r, q, r->alphabet[s]) < 0) {
        if (sink < 0) {
            char name[48]; int n = 0;
            do { snprintf(name, sizeof name, "poco_%d", n++); } while (automaton_find_state(r, name) >= 0);
            sink = automaton_add_state(r, name, "Poço: palavra já não pode ser aceita", e);
            if (sink < 0) goto fail;
        }
        if (!automaton_add_edge(r, q, sink, r->alphabet[s], e)) goto fail;
        event = trace_emit(t, e, "complete_transition", "%s --%c→ %s: completa transição ausente sem acrescentar palavras aceitas.", r->names[q], r->alphabet[s], r->names[sink]);
        if (t && !event) goto fail;
        if (event) { event->state = q; event->right = sink; event->symbol = r->alphabet[s]; }
    }
    return r;
fail: automaton_free(r); return NULL;
}

/* 5. Em AFD completo, toda palavra de Σ* termina em exatamente um estado.
 * Somente nessas condições inverter os finais inverte a aceitação. */
Automaton *algorithm_complement(const Automaton *a, Trace *t, LfaError *e) {
    if (!allowed("complement", a, NULL, e)) return NULL;
    Automaton *r = automaton_clone(a, e);
    if (!r) return NULL;
    char alphabet[LFA_ALPHABET_TEXT];
    automaton_alphabet_format(r, alphabet);
    for (int q = 0; q < r->count; ++q) {
        r->final.member[q] = !r->final.member[q];
        TraceEvent *event = trace_emit(t, e, "complement_state", "%s: final %s → %s. Universo: Σ* para Σ = %s.", r->names[q], a->final.member[q] ? "sim" : "não", r->final.member[q] ? "sim" : "não", alphabet);
        if (t && !event) { automaton_free(r); return NULL; }
        if (event) { event->state = q; event->marked = r->final.member[q] != 0; }
    }
    return r;
}

/* 6. Cópias disjuntas evitam confundir nomes iguais nos operandos. As ligações
 * λ permitem escolher qualquer operando; seus finais continuam sendo finais. */
Automaton *algorithm_union_epsilon(const Automaton *a, const Automaton *b, Trace *t, LfaError *e) {
    if (!allowed("union_epsilon", a, b, e)) return NULL;
    Automaton *r = automaton_new(e);
    if (!r) return NULL;
    if (!alphabet_copy(r, a, e) || !alphabet_copy(r, b, e) || generated(r, "U", "Inicial da união", e) < 0) goto fail;
    r->initial.member[0] = 1;
    const Automaton *sources[2] = {a, b};
    for (int side = 0; side < 2; ++side) {
        /* Somar o deslocamento remapeia cada índice para a cópia do seu operando. */
        const Automaton *source = sources[side]; int offset = r->count;
        for (int q = 0; q < source->count; ++q) {
            char origin[256]; snprintf(origin, sizeof origin, "Operando %d: %s", side + 1, source->names[q]);
            int id = generated(r, "U", origin, e);
            if (id < 0) goto fail;
            r->final.member[id] = source->final.member[q];
            if (source->initial.member[q] && !automaton_add_edge(r, 0, id, LFA_EPSILON, e)) goto fail;
        }
        for (int j = 0; j < source->edge_count; ++j) {
            Transition edge = source->edges[j];
            if (!automaton_add_edge(r, edge.from + offset, edge.to + offset, edge.symbol, e)) goto fail;
        }
        TraceEvent *event = trace_emit(t, e, "union_operand", "Copiado operando %d: %d estados; U0 ligado por λ aos iniciais. Aceita se qualquer operando aceitar.", side + 1, source->count);
        if (t && !event) goto fail;
        if (event) { event->left = side; for (int q = offset; q < r->count; ++q) event->after.member[q] = 1; }
    }
    return r;
fail: automaton_free(r); return NULL;
}

typedef enum { PRODUCT_UNION, PRODUCT_INTERSECTION, PRODUCT_DIFFERENCE } ProductKind;

/* Um par registra onde os dois AFDs chegam após o mesmo prefixo.
 * A fila constrói só pares alcançáveis. A operação define os finais. */
static Automaton *build_product(const Automaton *a, const Automaton *b, ProductKind kind, Trace *t, LfaError *e) {
    const char *operations[] = {"union", "intersection", "difference"};
    const char *rules[] = {"final em pelo menos um operando", "final nos dois operandos", "final no primeiro E não final no segundo"};
    if (!allowed(operations[kind], a, b, e)) return NULL;
    Automaton *r = automaton_new(e);
    if (!r) return NULL;
    if (!alphabet_copy(r, a, e)) goto fail;
    /* O estado de índice q no resultado representa (pair_a[q], pair_b[q]). */
    int pair_a[LFA_MAX_STATES], pair_b[LFA_MAX_STATES];
    int ia = 0, ib = 0;
    while (!a->initial.member[ia]) ++ia;
    while (!b->initial.member[ib]) ++ib;
    char origin[320]; snprintf(origin, sizeof origin, "(%s, %s)", a->names[ia], b->names[ib]);
    if (generated(r, "P", origin, e) < 0) goto fail;
    pair_a[0] = ia; pair_b[0] = ib; r->initial.member[0] = 1;
    for (int q = 0; q < r->count; ++q) {
        int left = pair_a[q], right = pair_b[q];
        bool left_final = a->final.member[left] != 0;
        bool right_final = b->final.member[right] != 0;
        switch (kind) {
            case PRODUCT_UNION: r->final.member[q] = left_final || right_final; break;
            case PRODUCT_INTERSECTION: r->final.member[q] = left_final && right_final; break;
            case PRODUCT_DIFFERENCE: r->final.member[q] = left_final && !right_final; break;
        }
        TraceEvent *event = trace_emit(t, e, "product_pair", "%s = (%s, %s). Final: %s; regra: %s.", r->names[q], a->names[left], b->names[right], r->final.member[q] ? "sim" : "não", rules[kind]);
        if (t && !event) goto fail;
        if (event) { event->state = q; event->left = left; event->right = right; event->marked = r->final.member[q] != 0; }
        /* A completude garante dois destinos válidos para o mesmo símbolo. */
        for (int s = 0; s < r->alphabet_count; ++s) {
            int na = automaton_next(a, left, r->alphabet[s]), nb = automaton_next(b, right, r->alphabet[s]);
            int id = 0; while (id < r->count && (pair_a[id] != na || pair_b[id] != nb)) ++id;
            if (id == r->count) {
                snprintf(origin, sizeof origin, "(%s, %s)", a->names[na], b->names[nb]);
                if (generated(r, "P", origin, e) < 0) goto fail;
                pair_a[id] = na; pair_b[id] = nb;
            }
            if (!automaton_add_edge(r, q, id, r->alphabet[s], e)) goto fail;
            event = trace_emit(t, e, "product_transition", "%s --%c→ %s: avançam os dois componentes simultaneamente.", r->names[q], r->alphabet[s], r->names[id]);
            if (t && !event) goto fail;
            if (event) { event->state = q; event->right = id; event->symbol = r->alphabet[s]; }
        }
    }
    return r;
fail: automaton_free(r); return NULL;
}

/* Seleciona a regra OU para os estados finais do produto. */
Automaton *algorithm_union(const Automaton *a, const Automaton *b, Trace *t, LfaError *e) {
    return build_product(a, b, PRODUCT_UNION, t, e);
}

/* Seleciona a regra de interseção ou de diferença para o produto já compartilhado. */
Automaton *algorithm_product(const Automaton *a, const Automaton *b, bool difference, Trace *t, LfaError *e) {
    return build_product(a, b, difference ? PRODUCT_DIFFERENCE : PRODUCT_INTERSECTION, t, e);
}

/* A fila guarda cada estado visitado uma vez. Em um AFD completo todo símbolo
 * tem exatamente um destino, por isso automaton_next devolve um índice válido. */
static int reachable_states(const Automaton *a, StateSet *reach) {
    *reach = a->initial;
    int queue[LFA_MAX_STATES], head = 0, tail = 0;
    for (int q = 0; q < a->count; ++q) if (reach->member[q]) queue[tail++] = q;
    while (head < tail) {
        int q = queue[head++];
        for (int s = 0; s < a->alphabet_count; ++s) {
            int next = automaton_next(a, q, a->alphabet[s]);
            if (reach->member[next]) continue;
            reach->member[next] = 1;
            queue[tail++] = next;
        }
    }
    return tail;
}

/* A tabela separa estados que respondem de modo diferente à mesma palavra.
 * Ao estabilizar, os pares sem marca podem ser agrupados. */
Automaton *algorithm_minimize(const Automaton *a, Trace *t, LfaError *e) {
    if (!allowed("minimize", a, NULL, e)) return NULL;
    Automaton *r = automaton_new(e);
    if (!r) return NULL;
    size_t width = (size_t)a->count;
    unsigned char *marked = calloc(width, width);
    if (!marked) { lfa_error(e, "MEMORY", "", "Memória insuficiente para a tabela de pares."); goto fail; }
    /* Reserve espaço no rastro para as classes, mesmo quando há muitos pares. */
    const size_t pair_trace_limit = 8192;
    unsigned omitted_pairs = 0;
    /* Etapa 1: só os alcançáveis podem aparecer no resultado. */
    StateSet reach;
    int reachable_count = reachable_states(a, &reach);
    TraceEvent *event = trace_emit(t, e, "reachable", "%d de %d estados são alcançáveis. Somente inalcançáveis serão descartados antes da tabela.", reachable_count, a->count);
    if (t && !event) goto fail;
    if (event) event->after = reach;
    const size_t pair_trace_start = t ? t->count : 0;
    /* Etapa 2: λ separa imediatamente um estado final de um não final. */
    for (int i = 0; i < a->count; ++i) {
        if (!reach.member[i]) continue;
        for (int j = 0; j < i; ++j) {
            if (!reach.member[j] || a->final.member[i] == a->final.member[j]) continue;
            marked[(size_t)i * width + j] = marked[(size_t)j * width + i] = 1;
            if (t && t->count - pair_trace_start >= pair_trace_limit) { ++omitted_pairs; continue; }
            event = trace_emit(t, e, "distinguishable", "Par (%s, %s) distinguível pela palavra vazia: apenas um estado é final.", a->names[i], a->names[j]);
            if (t && !event) goto fail;
            if (event) {
                event->left = i;
                event->right = j;
                event->marked = true;
            }
        }
    }
    /* Se w separa os destinos de i e j após ler c, então cw separa i e j. */
    bool changed;
    do {
        changed = false;
        for (int i = 0; i < a->count; ++i) {
            if (!reach.member[i]) continue;
            for (int j = 0; j < i; ++j) {
                if (!reach.member[j] || marked[(size_t)i * width + j]) continue;
                for (int s = 0; s < a->alphabet_count; ++s) {
                    char symbol = a->alphabet[s];
                    int x = automaton_next(a, i, symbol);
                    int y = automaton_next(a, j, symbol);
                    if (!marked[(size_t)x * width + y]) continue;

                    /* A tabela é simétrica. Consultas podem chegar em qualquer ordem. */
                    marked[(size_t)i * width + j] = marked[(size_t)j * width + i] = 1;
                    changed = true;
                    if (t && t->count - pair_trace_start >= pair_trace_limit) { ++omitted_pairs; break; }
                    /* Evita repetir rótulos longos em cada marca do rastro. */
                    size_t label_bytes = strlen(a->names[i]) + strlen(a->names[j])
                                       + strlen(a->names[x]) + strlen(a->names[y]);
                    if (label_bytes <= 2 * LFA_MAX_NAME) {
                        event = trace_emit(t, e, "distinguishable", "Par (%s, %s) distinguível: '%c' leva ao par já marcado (%s, %s).", a->names[i], a->names[j], symbol, a->names[x], a->names[y]);
                    } else {
                        event = trace_emit(t, e, "distinguishable", "Par de índices (%d, %d) distinguível: '%c' leva ao par já marcado (%d, %d).", i, j, symbol, x, y);
                    }
                    if (t && !event) goto fail;
                    if (event) {
                        event->left = i;
                        event->right = j;
                        event->symbol = symbol;
                        event->marked = true;
                    }
                    break;
                }
            }
        }
    } while (changed);
    if (omitted_pairs && !trace_emit(t, e, "distinguishable_summary",
        "Mais %u pares distinguíveis foram marcados na tabela. O rastro detalha os primeiros %u.",
        omitted_pairs, (unsigned)pair_trace_limit)) goto fail;
    if (!alphabet_copy(r, a, e)) goto fail;
    /* Etapa 3: group[i] liga cada estado alcançável à sua classe de equivalência. */
    int group[LFA_MAX_STATES], representative[LFA_MAX_STATES];
    for (int i = 0; i < a->count; ++i) group[i] = -1;
    for (int i = 0; i < a->count; ++i) {
        if (!reach.member[i] || group[i] >= 0) continue;
        int id = r->count;
        representative[id] = i;
        StateSet members = {{0}};
        /* Basta comparar com o representante para identificar os membros da classe. */
        for (int j = i; j < a->count; ++j) {
            if (!reach.member[j] || marked[(size_t)i * width + j]) continue;
            group[j] = id;
            members.member[j] = 1;
            if (a->initial.member[j]) r->initial.member[id] = 1;
        }
        char names[1024];
        state_set_format(a, &members, names, sizeof names);
        if (generated(r, "M", names, e) < 0) goto fail;
        r->final.member[id] = a->final.member[i];
        event = trace_emit(t, e, "equivalence_class", "%s = %s: estados não distinguidos por nenhuma palavra.", r->names[id], names);
        if (t && !event) goto fail;
        if (event) { event->state = id; event->after = members; }
    }
    /* Etapa 4: por símbolo, todos os membros chegam à mesma classe de destino.
     * Uma transição do representante já descreve a transição de toda a classe. */
    for (int id = 0; id < r->count; ++id) {
        for (int s = 0; s < a->alphabet_count; ++s) {
            char symbol = a->alphabet[s];
            int next = automaton_next(a, representative[id], symbol);
            if (!automaton_add_edge(r, id, group[next], symbol, e)) goto fail;
        }
    }
    event = trace_emit(t, e, "minimize_result", "Minimização concluída: %d → %d estados, preservando a linguagem.", a->count, r->count);
    if (t && !event) goto fail;
    free(marked);
    return r;
fail: free(marked); automaton_free(r); return NULL;
}
