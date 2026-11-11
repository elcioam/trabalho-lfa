#ifndef LFA_H
#define LFA_H

/* Somente C padrão neste cabeçalho e em todo o núcleo. */
#include <stdbool.h>
#include <stddef.h>

#define LFA_MAX_STATES 256
#define LFA_MAX_SYMBOLS 32
#define LFA_MAX_EDGES 8192
#define LFA_MAX_WORD 4096
#define LFA_MAX_WORDS 1000
#define LFA_MAX_BODY (2u * 1024u * 1024u)
#define LFA_MAX_TRACE_EVENTS 50000
#define LFA_MAX_TRACE_BYTES (32u * 1024u * 1024u)
#define LFA_MAX_NAME 128
#define LFA_EPSILON '&'

typedef struct { char code[48], message[512], path[192]; } LfaError;
/* Conjunto próprio: posição q indica presença do estado q (0/1). */
typedef struct { unsigned char member[LFA_MAX_STATES]; } StateSet;
/* Lista de adjacência própria: head[q] aponta para uma transição; next encadeia
 * as demais saídas de q. O índice da transição é também seu ID no rastro. */
typedef struct { int from, to, next; char symbol; } Transition;
typedef struct {
    int count, alphabet_count, edge_count, edge_capacity;
    char *names[LFA_MAX_STATES], *origins[LFA_MAX_STATES];
    char alphabet[LFA_MAX_SYMBOLS + 1];
    StateSet initial, final;
    int head[LFA_MAX_STATES];
    Transition *edges;
} Automaton;

typedef struct {
    char kind[32];
    char *message;
    StateSet before, after;
    int *edges, edge_count;
    int symbol, state, left, right, position;
    bool marked;
} TraceEvent;
typedef struct { TraceEvent *events; size_t count, capacity, bytes; } Trace;
typedef struct { bool accepted; int consumed; StateSet active; } WordResult;

void lfa_error(LfaError *, const char *, const char *, const char *, ...);
void lfa_logging(bool enabled);
char *lfa_strdup(const char *s);
Automaton *automaton_new(LfaError *);
void automaton_free(Automaton *);
Automaton *automaton_clone(const Automaton *, LfaError *);
int automaton_add_state(Automaton *, const char *, const char *, LfaError *);
bool automaton_add_symbol(Automaton *, char, LfaError *);
bool automaton_add_edge(Automaton *, int, int, char, LfaError *);
int automaton_find_state(const Automaton *, const char *);
int automaton_symbol_index(const Automaton *, char);
int automaton_initial_count(const Automaton *);
bool automaton_has_epsilon(const Automaton *);
bool automaton_is_dfa(const Automaton *);
bool automaton_is_complete(const Automaton *);
const char *automaton_type(const Automaton *);
int automaton_next(const Automaton *, int, char);
bool automaton_same_alphabet(const Automaton *, const Automaton *);
void automaton_closure(const Automaton *, StateSet *, int *, int *);
void automaton_move(const Automaton *, const StateSet *, char, StateSet *, int *, int *);
bool automaton_test(const Automaton *, const char *, WordResult *, Trace *, LfaError *);
void state_set_format(const Automaton *, const StateSet *, char *, size_t);

void trace_free(Trace *);
TraceEvent *trace_emit(Trace *, LfaError *, const char *, const char *, ...);
bool trace_edges(Trace *, TraceEvent *, const int *, int, LfaError *);

/* Retorno novo: o chamador é responsável por automaton_free. Entradas imutáveis. */
Automaton *algorithm_initial(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_remove_epsilon(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_determinize(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_complete(const Automaton *, const Automaton *, Trace *, LfaError *);
Automaton *algorithm_minimize(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_union(const Automaton *, const Automaton *, Trace *, LfaError *);
Automaton *algorithm_product(const Automaton *, const Automaton *, bool difference, Trace *, LfaError *);
Automaton *algorithm_complement(const Automaton *, Trace *, LfaError *);
const char *operation_blocked(const char *, const Automaton *, const Automaton *);

#endif
