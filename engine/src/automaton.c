#include "lfa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Automaton *automaton_new(LfaError *e) {
    Automaton *a = calloc(1, sizeof *a);
    if (!a) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return NULL; }
    for (int i = 0; i < LFA_MAX_STATES; ++i) a->head[i] = -1;
    return a;
}
void automaton_free(Automaton *a) {
    if (!a) return;
    for (int i = 0; i < a->count; ++i) { free(a->names[i]); free(a->origins[i]); }
    free(a->edges); free(a);
}
int automaton_find_state(const Automaton *a, const char *name) {
    for (int i = 0; i < a->count; ++i) if (!strcmp(a->names[i], name)) return i;
    return -1;
}
int automaton_add_state(Automaton *a, const char *name, const char *origin, LfaError *e) {
    if (a->count == LFA_MAX_STATES) { lfa_error(e, "STATE_LIMIT", "estados", "Limite de %d estados excedido; a sessão foi preservada.", LFA_MAX_STATES); return -1; }
    if (!*name || strlen(name) > LFA_MAX_NAME || automaton_find_state(a, name) >= 0) {
        lfa_error(e, "INVALID_STATE", "estados", "Nome vazio, duplicado ou maior que %d bytes: %s.", LFA_MAX_NAME, name); return -1;
    }
    char *n = lfa_strdup(name), *o = lfa_strdup(origin ? origin : name);
    if (!n || !o) { free(n); free(o); lfa_error(e, "MEMORY", "", "Memória insuficiente."); return -1; }
    int id = a->count++;
    a->names[id] = n; a->origins[id] = o;
    return id;
}
int automaton_symbol_index(const Automaton *a, char c) {
    for (int i = 0; i < a->alphabet_count; ++i) if (a->alphabet[i] == c) return i;
    return -1;
}
bool automaton_add_symbol(Automaton *a, char c, LfaError *e) {
    if ((unsigned char)c < 33 || (unsigned char)c > 126 || c == LFA_EPSILON) {
        lfa_error(e, "INVALID_SYMBOL", "alfabeto", "Símbolos devem ser ASCII visível, sem espaços e sem &."); return false;
    }
    if (automaton_symbol_index(a, c) >= 0) return true;
    if (a->alphabet_count == LFA_MAX_SYMBOLS) { lfa_error(e, "ALPHABET_LIMIT", "alfabeto", "Limite de %d símbolos excedido.", LFA_MAX_SYMBOLS); return false; }
    int at = a->alphabet_count;
    while (at && a->alphabet[at - 1] > c) { a->alphabet[at] = a->alphabet[at - 1]; --at; }
    a->alphabet[at] = c; a->alphabet_count++;
    return true;
}
bool automaton_add_edge(Automaton *a, int from, int to, char c, LfaError *e) {
    if (from < 0 || from >= a->count || to < 0 || to >= a->count || (c != LFA_EPSILON && automaton_symbol_index(a, c) < 0)) {
        lfa_error(e, "INVALID_TRANSITION", "transicoes", "Transição referencia estado ou símbolo inexistente."); return false;
    }
    for (int i = a->head[from]; i >= 0; i = a->edges[i].next)
        if (a->edges[i].to == to && a->edges[i].symbol == c) return true;
    if (a->edge_count == LFA_MAX_EDGES) { lfa_error(e, "EDGE_LIMIT", "transicoes", "Limite de %d transições excedido.", LFA_MAX_EDGES); return false; }
    if (a->edge_count == a->edge_capacity) {
        int cap = a->edge_capacity ? a->edge_capacity * 2 : 16;
        Transition *p = realloc(a->edges, (size_t)cap * sizeof *p);
        if (!p) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return false; }
        a->edges = p; a->edge_capacity = cap;
    }
    int id = a->edge_count++;
    a->edges[id] = (Transition){from, to, a->head[from], c}; a->head[from] = id;
    return true;
}
Automaton *automaton_clone(const Automaton *a, LfaError *e) {
    if (!a) return NULL;
    Automaton *b = automaton_new(e);
    if (!b) return NULL;
    for (int i = 0; i < a->alphabet_count; ++i) if (!automaton_add_symbol(b, a->alphabet[i], e)) goto fail;
    for (int i = 0; i < a->count; ++i) if (automaton_add_state(b, a->names[i], a->origins[i], e) < 0) goto fail;
    b->initial = a->initial; b->final = a->final;
    for (int i = 0; i < a->edge_count; ++i) if (!automaton_add_edge(b, a->edges[i].from, a->edges[i].to, a->edges[i].symbol, e)) goto fail;
    return b;
fail: automaton_free(b); return NULL;
}
int automaton_initial_count(const Automaton *a) {
    int n = 0; for (int i = 0; i < a->count; ++i) n += a->initial.member[i] != 0; return n;
}
bool automaton_has_epsilon(const Automaton *a) {
    for (int i = 0; i < a->edge_count; ++i) if (a->edges[i].symbol == LFA_EPSILON) return true;
    return false;
}
bool automaton_is_dfa(const Automaton *a) {
    if (!a || automaton_initial_count(a) != 1 || automaton_has_epsilon(a)) return false;
    for (int q = 0; q < a->count; ++q) {
        unsigned char seen[128] = {0};
        for (int j = a->head[q]; j >= 0; j = a->edges[j].next)
            if (seen[(unsigned char)a->edges[j].symbol]++) return false;
    }
    return true;
}
int automaton_next(const Automaton *a, int q, char c) {
    for (int j = a->head[q]; j >= 0; j = a->edges[j].next) if (a->edges[j].symbol == c) return a->edges[j].to;
    return -1;
}
bool automaton_is_complete(const Automaton *a) {
    if (!automaton_is_dfa(a)) return false;
    for (int q = 0; q < a->count; ++q) for (int s = 0; s < a->alphabet_count; ++s)
        if (automaton_next(a, q, a->alphabet[s]) < 0) return false;
    return true;
}
const char *automaton_type(const Automaton *a) {
    return automaton_has_epsilon(a) ? "AFN-λ" : automaton_is_dfa(a) ? "AFD" : "AFN";
}
bool automaton_same_alphabet(const Automaton *a, const Automaton *b) {
    return a->alphabet_count == b->alphabet_count && !memcmp(a->alphabet, b->alphabet, (size_t)a->alphabet_count);
}
void automaton_closure(const Automaton *a, StateSet *set, int *used, int *used_count) {
    /* Fila implementada em C; cada estado entra uma única vez, inclusive em ciclos λ. */
    int queue[LFA_MAX_STATES], head = 0, tail = 0;
    for (int i = 0; i < a->count; ++i) if (set->member[i]) queue[tail++] = i;
    while (head < tail) {
        int q = queue[head++];
        for (int j = a->head[q]; j >= 0; j = a->edges[j].next) if (a->edges[j].symbol == LFA_EPSILON) {
            if (used && used_count) used[(*used_count)++] = j;
            int to = a->edges[j].to;
            if (!set->member[to]) { set->member[to] = 1; queue[tail++] = to; }
        }
    }
}
void automaton_move(const Automaton *a, const StateSet *from, char c, StateSet *to, int *used, int *used_count) {
    memset(to, 0, sizeof *to);
    for (int j = 0; j < a->edge_count; ++j) if (from->member[a->edges[j].from] && a->edges[j].symbol == c) {
        to->member[a->edges[j].to] = 1;
        if (used && used_count) used[(*used_count)++] = j;
    }
}
void state_set_format(const Automaton *a, const StateSet *set, char *out, size_t size) {
    size_t pos = 0; bool first = true;
    if (!size) return;
    out[0] = 0;
    for (int i = 0; i < a->count; ++i) if (set->member[i]) {
        int written = snprintf(out + pos, size - pos, "%s%s", first ? "" : ", ", a->names[i]);
        if (written < 0 || (size_t)written >= size - pos) { if (size > 4) memcpy(out + size - 4, "...", 4); return; }
        pos += (size_t)written; first = false;
    }
    if (first) snprintf(out, size, "∅");
}
bool automaton_test(const Automaton *a, const char *word, WordResult *result, Trace *t, LfaError *e) {
    size_t len = strlen(word);
    if (len > LFA_MAX_WORD) { lfa_error(e, "WORD_LIMIT", "word", "Palavra excede %d símbolos.", LFA_MAX_WORD); return false; }
    for (size_t i = 0; i < len; ++i) if (automaton_symbol_index(a, word[i]) < 0) {
        lfa_error(e, "INVALID_WORD", "word", "Símbolo fora do alfabeto na posição %u (byte %u).", (unsigned)i + 1, (unsigned char)word[i]); return false;
    }
    StateSet active = a->initial;
    int used[LFA_MAX_EDGES], used_count = 0;
    automaton_closure(a, &active, used, &used_count);
    char names[1024]; state_set_format(a, &active, names, sizeof names);
    TraceEvent *event = trace_emit(t, e, "word_initial", "Início: fecho-λ dos estados iniciais = {%s}.", names);
    if (t && !event) return false;
    if (event) { event->before = a->initial; event->after = active; event->position = 0; }
    if (!trace_edges(t, event, used, used_count, e)) return false;
    for (size_t i = 0; i < len; ++i) {
        StateSet next; used_count = 0;
        automaton_move(a, &active, word[i], &next, used, &used_count);
        automaton_closure(a, &next, used, &used_count);
        state_set_format(a, &next, names, sizeof names);
        event = trace_emit(t, e, "word_step", "Passo %u: consumir '%c' e aplicar fecho-λ → {%s}.", (unsigned)i + 1, word[i], names);
        if (t && !event) return false;
        if (event) { event->before = active; event->after = next; event->symbol = word[i]; event->position = (int)i + 1; }
        if (!trace_edges(t, event, used, used_count, e)) return false;
        active = next;
    }
    result->accepted = false; result->active = active; result->consumed = (int)len;
    for (int q = 0; q < a->count; ++q) if (active.member[q] && a->final.member[q]) result->accepted = true;
    event = trace_emit(t, e, "word_result", "%s: %s", result->accepted ? "ACEITA" : "REJEITADA", result->accepted ? "há estado final ativo ao terminar a palavra." : "nenhum estado final está ativo ao terminar a palavra.");
    if (t && !event) return false;
    if (event) { event->after = active; event->position = (int)len; event->marked = result->accepted; }
    return true;
}
