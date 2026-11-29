#include "lfa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int state_limit = LFA_DEFAULT_STATES;

bool lfa_configure_state_limit(const char *argument, LfaError *e) {
    long value = 0;
    if (argument && *argument && argument[strspn(argument, "0123456789")] == '\0')
        value = strtol(argument, NULL, 10);
    if (value < 1 || value > LFA_MAX_STATES) {
        lfa_error(e, "INVALID_STATE_LIMIT", "--max-states", "--max-states exige um inteiro de 1 a %d (padrão: %d).", LFA_MAX_STATES, LFA_DEFAULT_STATES);
        return false;
    }
    state_limit = (int)value;
    return true;
}

int lfa_state_limit(void) { return state_limit; }

/* Cria um autômato vazio com listas de saídas prontas para receber arestas. */
Automaton *automaton_new(LfaError *e) {
    Automaton *a = calloc(1, sizeof *a);
    if (!a) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return NULL; }
    /* calloc zera conjuntos e contadores, mas o índice 0 já pode ser uma aresta. */
    for (int i = 0; i < LFA_MAX_STATES; ++i) a->head[i] = -1;
    return a;
}
/* Desmonta também autômatos parcialmente construídos durante uma falha. */
void automaton_free(Automaton *a) {
    if (!a) return;
    /* Cada estado possui duas strings alocadas, além do vetor de transições. */
    for (int i = 0; i < a->count; ++i) { free(a->names[i]); free(a->origins[i]); }
    free(a->edges); free(a->description); free(a);
}
/* Substitui a descrição por uma cópia própria. NULL remove o campo. */
bool automaton_set_description(Automaton *a, const char *text, LfaError *e) {
    char *copy = NULL;
    if (text && !(copy = lfa_strdup(text))) { lfa_error(e, "MEMORY", "descricao", "Memória insuficiente."); return false; }
    free(a->description); a->description = copy;
    return true;
}
int automaton_find_state(const Automaton *a, const char *name) {
    /* Nomes externos só são convertidos para índices na entrada e nas consultas. */
    for (int i = 0; i < a->count; ++i) if (!strcmp(a->names[i], name)) return i;
    return -1;
}
/* O índice serve de ID. O nome e a explicação de origem têm cópias próprias. */
int automaton_add_state(Automaton *a, const char *name, const char *origin, LfaError *e) {
    if (a->count >= state_limit) { lfa_error(e, "STATE_LIMIT", "estados", "Limite de %d estados excedido; a sessão foi preservada.", state_limit); return -1; }
    if (!*name || strlen(name) > LFA_MAX_NAME || automaton_find_state(a, name) >= 0) {
        lfa_error(e, "INVALID_STATE", "estados", "Nome vazio, duplicado ou maior que %d bytes: %s.", LFA_MAX_NAME, name); return -1;
    }
    char *n = lfa_strdup(name), *o = lfa_strdup(origin ? origin : name);
    if (!n || !o) { free(n); free(o); lfa_error(e, "MEMORY", "", "Memória insuficiente."); return -1; }
    int id = a->count++;
    a->names[id] = n; a->origins[id] = o;
    return id;
}
/* Retorna -1 quando o símbolo está fora do alfabeto. */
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
    /* A ordem canônica permite comparar alfabetos listados em ordens diferentes. */
    int at = a->alphabet_count;
    while (at && a->alphabet[at - 1] > c) { a->alphabet[at] = a->alphabet[at - 1]; --at; }
    a->alphabet[at] = c; a->alphabet_count++;
    return true;
}
bool automaton_add_edge(Automaton *a, int from, int to, char c, LfaError *e) {
    if (from < 0 || from >= a->count || to < 0 || to >= a->count) {
        lfa_error(e, "INVALID_TRANSITION", "transicoes", "Transição referencia estado inexistente.");
        return false;
    }
    if (c != LFA_EPSILON && automaton_symbol_index(a, c) < 0) {
        const unsigned char byte = (unsigned char)c;
        if (byte >= 33 && byte <= 126)
            lfa_error(e, "INVALID_TRANSITION", "transicoes", "O símbolo '%c' da transição não pertence ao alfabeto.", byte);
        else
            lfa_error(e, "INVALID_TRANSITION", "transicoes", "A transição deve usar um símbolo do alfabeto ou & para λ.");
        return false;
    }
    /* Vários caminhos de uma construção podem gerar a mesma aresta. Guardamos uma só. */
    for (int i = a->head[from]; i >= 0; i = a->edges[i].next)
        if (a->edges[i].to == to && a->edges[i].symbol == c) return true;
    if (a->edge_count == LFA_MAX_EDGES) { lfa_error(e, "EDGE_LIMIT", "transicoes", "Limite de %d transições excedido.", LFA_MAX_EDGES); return false; }
    if (a->edge_count == a->edge_capacity) {
        /* Cresce em blocos para evitar realocar o vetor a cada inserção. */
        int cap = a->edge_capacity ? a->edge_capacity * 2 : 16;
        Transition *p = realloc(a->edges, (size_t)cap * sizeof *p);
        if (!p) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return false; }
        a->edges = p; a->edge_capacity = cap;
    }
    /* Insere na cabeça da lista de saídas; o ID continua sendo a posição no vetor. */
    int id = a->edge_count++;
    a->edges[id] = (Transition){from, to, a->head[from], c}; a->head[from] = id;
    return true;
}
/* A cópia pode ser alterada sem tocar no autômato de entrada. */
Automaton *automaton_clone(const Automaton *a, LfaError *e) {
    if (!a) return NULL;
    Automaton *b = automaton_new(e);
    if (!b) return NULL;
    for (int i = 0; i < a->alphabet_count; ++i) if (!automaton_add_symbol(b, a->alphabet[i], e)) goto fail;
    for (int i = 0; i < a->count; ++i) if (automaton_add_state(b, a->names[i], a->origins[i], e) < 0) goto fail;
    b->initial = a->initial; b->final = a->final;
    if (!automaton_set_description(b, a->description, e)) goto fail;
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
/* AFD incompleto continua determinístico. A completude é verificada à parte. */
bool automaton_is_dfa(const Automaton *a) {
    if (!a || automaton_initial_count(a) != 1 || automaton_has_epsilon(a)) return false;
    for (int q = 0; q < a->count; ++q) {
        /* Uma segunda aresta com o mesmo símbolo no estado rompe o determinismo. */
        unsigned char seen[128] = {0};
        for (int j = a->head[q]; j >= 0; j = a->edges[j].next)
            if (seen[(unsigned char)a->edges[j].symbol]++) return false;
    }
    return true;
}
/* Usado na construção determinística. -1 representa transição ausente. */
int automaton_next(const Automaton *a, int q, char c) {
    for (int j = a->head[q]; j >= 0; j = a->edges[j].next) if (a->edges[j].symbol == c) return a->edges[j].to;
    return -1;
}
bool automaton_is_complete(const Automaton *a) {
    if (!automaton_is_dfa(a)) return false;
    /* Completo significa ter exatamente uma saída por símbolo em todo estado. */
    for (int q = 0; q < a->count; ++q) for (int s = 0; s < a->alphabet_count; ++s)
        if (automaton_next(a, q, a->alphabet[s]) < 0) return false;
    return true;
}
/* A presença de λ tem precedência. Sem λ, a classificação depende do determinismo. */
const char *automaton_type(const Automaton *a) {
    return automaton_has_epsilon(a) ? "AFN-λ" : automaton_is_dfa(a) ? "AFD" : "AFN";
}
/* A ordem canônica permite comparar conjuntos de símbolos pelos bytes armazenados. */
bool automaton_same_alphabet(const Automaton *a, const Automaton *b) {
    return a->alphabet_count == b->alphabet_count && !memcmp(a->alphabet, b->alphabet, (size_t)a->alphabet_count);
}
void automaton_closure(const Automaton *a, StateSet *set, int *used, int *used_count) {
    /* Fila implementada em C; cada estado entra uma única vez, inclusive em ciclos λ. */
    int queue[LFA_MAX_STATES], head = 0, tail = 0;
    /* A busca parte de todos os membros, que já pertencem ao próprio fecho. */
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
    /* Reúne destinos de um único símbolo. O fecho-λ é uma etapa separada. */
    memset(to, 0, sizeof *to);
    if (!used || !used_count) {
        for (int q = 0; q < a->count; ++q) {
            if (!from->member[q]) continue;
            for (int j = a->head[q]; j >= 0; j = a->edges[j].next) {
                if (a->edges[j].symbol == c) to->member[a->edges[j].to] = 1;
            }
        }
        return;
    }
    /* Quando há rastro, preserva a ordem original dos IDs de transição. */
    for (int j = 0; j < a->edge_count; ++j) if (from->member[a->edges[j].from] && a->edges[j].symbol == c) {
        to->member[a->edges[j].to] = 1;
        used[(*used_count)++] = j;
    }
}
/* Produz a notação completa. ∅ representa a ausência de estados. */
void state_set_format(const Automaton *a, const StateSet *set, char *out, size_t size) {
    if (size == 0) return;
    out[0] = 0;
    if (size < 3) return;
    size_t pos = 1;
    out[0] = '{'; out[1] = 0;
    for (int i = 0; i < a->count; ++i) if (set->member[i]) {
        size_t available = size - pos - 1; /* Reserva espaço para fechar o conjunto. */
        int written = snprintf(out + pos, available, "%s%s", pos == 1 ? "" : ", ", a->names[i]);
        if (written < 0 || (size_t)written >= available) {
            const char *suffix = size >= 6 ? "...}" : "}";
            size_t prefix = lfa_utf8_prefix(out, size - strlen(suffix) - 1);
            snprintf(out + prefix, size - prefix, "%s", suffix);
            return;
        }
        pos += (size_t)written;
    }
    if (pos == 1 && size >= sizeof "∅") {
        snprintf(out, size, "∅");
        return;
    }
    out[pos++] = '}';
    out[pos] = 0;
}

void automaton_alphabet_format(const Automaton *a, char out[LFA_ALPHABET_TEXT]) {
    if (!a->alphabet_count) {
        strcpy(out, "∅");
        return;
    }
    size_t length = 0;
    out[length++] = '{';
    for (int i = 0; i < a->alphabet_count; ++i) {
        if (i) { out[length++] = ','; out[length++] = ' '; }
        out[length++] = a->alphabet[i];
    }
    out[length++] = '}';
    out[length] = 0;
}
/* Mostra o símbolo inválido e sua posição sem reproduzir caracteres de controle no terminal. */
static void invalid_word(const Automaton *a, const char *word, size_t position, LfaError *e) {
    const char *at = word + position;
    unsigned char byte = (unsigned char)*at;
    char symbol[32];
    if (byte == ' ') snprintf(symbol, sizeof symbol, "espaço");
    else if (byte == '\t') snprintf(symbol, sizeof symbol, "tabulação");
    else if (byte == '\n') snprintf(symbol, sizeof symbol, "quebra de linha");
    else if (byte == '\r') snprintf(symbol, sizeof symbol, "retorno de carro");
    else if (byte >= 33 && byte <= 126) snprintf(symbol, sizeof symbol, "'%c'", byte);
    else {
        unsigned long code;
        if (lfa_utf8_read(at, &code)) snprintf(symbol, sizeof symbol, "U+%04lX", code);
        else snprintf(symbol, sizeof symbol, "byte 0x%02X", (unsigned int)byte);
    }
    char alphabet[LFA_ALPHABET_TEXT];
    automaton_alphabet_format(a, alphabet);
    lfa_error(e, "INVALID_WORD", "word", "Símbolo %s fora do alfabeto na posição %u. Alfabeto: %s.%s",
        symbol, (unsigned)position + 1, alphabet,
        byte == LFA_EPSILON ? " Para testar λ, deixe a palavra vazia." : "");
}
/* Valida a palavra e acompanha os conjuntos ativos. O rastro é opcional no modo em lote. */
bool automaton_test(const Automaton *a, const char *word, WordResult *result, Trace *t, LfaError *e) {
    size_t len = strlen(word);
    if (len > LFA_MAX_WORD) { lfa_error(e, "WORD_LIMIT", "word", "Palavra excede %d símbolos.", LFA_MAX_WORD); return false; }
    /* Valida a palavra inteira, mesmo quando o autômato ficaria sem caminhos cedo. */
    for (size_t i = 0; i < len; ++i) if (automaton_symbol_index(a, word[i]) < 0) {
        invalid_word(a, word, i, e);
        return false;
    }
    StateSet active = a->initial;
    int edge_ids[LFA_MAX_EDGES], used_count = 0;
    int *used = t ? edge_ids : NULL;
    /* O autômato pode alcançar um final mesmo antes de consumir qualquer símbolo. */
    automaton_closure(a, &active, used, &used_count);
    char names[1024]; state_set_format(a, &active, names, sizeof names);
    TraceEvent *event = trace_emit(t, e, "word_initial", "Início: fecho-λ dos estados iniciais = %s.", names);
    if (t && !event) return false;
    if (event) { event->before = a->initial; event->after = active; event->position = 0; }
    if (!trace_edges(t, event, used, used_count, e)) return false;
    for (size_t i = 0; i < len; ++i) {
        /* Um passo consome o símbolo e segue as transições λ a partir dos destinos. */
        StateSet next; used_count = 0;
        automaton_move(a, &active, word[i], &next, used, &used_count);
        automaton_closure(a, &next, used, &used_count);
        state_set_format(a, &next, names, sizeof names);
        event = trace_emit(t, e, "word_step", "Passo %u: consumir '%c' e aplicar fecho-λ → %s.", (unsigned)i + 1, word[i], names);
        if (t && !event) return false;
        if (event) {
            event->before = active;
            event->after = next;
            event->symbol = word[i];
            event->position = (int)i + 1;
        }
        if (!trace_edges(t, event, used, used_count, e)) return false;
        active = next; /* A próxima iteração parte do fecho recém-calculado. */
    }
    /* Aceitar depende de um final ainda ativo depois da palavra inteira. */
    result->accepted = false;
    result->active = active;
    result->consumed = (int)len;
    for (int q = 0; q < a->count; ++q) if (active.member[q] && a->final.member[q]) result->accepted = true;
    event = trace_emit(t, e, "word_result", "%s: %s", result->accepted ? "ACEITA" : "REJEITADA", result->accepted ? "há estado final ativo ao terminar a palavra." : "nenhum estado final está ativo ao terminar a palavra.");
    if (t && !event) return false;
    if (event) { event->after = active; event->position = (int)len; event->marked = result->accepted; }
    return true;
}
