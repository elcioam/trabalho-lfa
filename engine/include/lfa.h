#ifndef LFA_H
#define LFA_H

/* Somente C padrão neste cabeçalho e em todo o núcleo. */
#include <stdbool.h>
#include <stddef.h>

#define LFA_DEFAULT_STATES 512
#define LFA_MAX_STATES 1024
#define LFA_MAX_SYMBOLS 32
#define LFA_MAX_EDGES 8192
#define LFA_MAX_WORD 4096
#define LFA_MAX_WORDS 1000
#define LFA_MAX_BODY (2u * 1024u * 1024u)
#define LFA_MAX_TRACE_EVENTS 50000
#define LFA_MAX_TRACE_BYTES (32u * 1024u * 1024u)
#define LFA_MAX_NAME 128
#define LFA_ALPHABET_TEXT (3 * LFA_MAX_SYMBOLS + 2)
/* Sentinela de transição vazia, reservada fora do alfabeto de entrada. */
#define LFA_EPSILON '&'

/* Erros de regra carregam um código estável, uma mensagem e o caminho do campo. */
typedef struct { char code[48], message[512], path[192]; } LfaError;
/* Conjunto próprio: posição q indica presença do estado q (0/1). */
typedef struct { unsigned char member[LFA_MAX_STATES]; } StateSet;
/* Lista de adjacência própria: head[q] aponta para uma transição; next encadeia
 * as demais saídas de q. O índice da transição é também seu ID no rastro. */
typedef struct { int from, to, next; char symbol; } Transition;
typedef struct {
    /* Quantidades válidas; edge_capacity é o espaço reservado no vetor dinâmico. */
    int count, alphabet_count, edge_count, edge_capacity;
    /* O mesmo índice q encontra o nome e a descrição didática de origem do estado. */
    char *names[LFA_MAX_STATES], *origins[LFA_MAX_STATES];
    /* Ordenado e terminado por NUL para busca, comparação e exibição. */
    char alphabet[LFA_MAX_SYMBOLS + 1];
    StateSet initial, final;
    /* O valor -1 indica uma lista de saídas vazia. */
    int head[LFA_MAX_STATES];
    Transition *edges;
    /* Texto livre do campo "descricao" do autômato. NULL indica campo omitido. */
    char *description;
} Automaton;

/* Os índices só têm significado nos autômatos daquela execução.
 * kind define quais campos o evento preenche e a qual autômato se referem. */
typedef struct {
    char kind[32];
    char *message;
    StateSet before, after;
    int *edges, edge_count;
    int symbol, state, left, right, position;
    bool marked;
} TraceEvent;
/* bytes soma eventos, mensagens e IDs efetivamente registrados. */
typedef struct { TraceEvent *events; size_t count, capacity, bytes; } Trace;
typedef struct { bool accepted; int consumed; StateSet active; } WordResult;

void lfa_error(LfaError *, const char *, const char *, const char *, ...);
/* Configure uma vez na inicialização, antes de criar autômatos. */
bool lfa_configure_state_limit(const char *, LfaError *);
int lfa_state_limit(void);
void lfa_logging(bool enabled);
char *lfa_strdup(const char *s);
size_t lfa_utf8_read(const char *text, unsigned long *codepoint);
size_t lfa_utf8_prefix(const char *text, size_t max_bytes);
Automaton *automaton_new(LfaError *);
void automaton_free(Automaton *);
Automaton *automaton_clone(const Automaton *, LfaError *);
bool automaton_set_description(Automaton *, const char *, LfaError *);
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
void automaton_alphabet_format(const Automaton *, char out[LFA_ALPHABET_TEXT]);

void trace_free(Trace *);
/* Pode receber rastro NULL: nesse caso há apenas log, se habilitado. */
TraceEvent *trace_emit(Trace *, LfaError *, const char *, const char *, ...);
bool trace_edges(Trace *, TraceEvent *, const int *, int, LfaError *);

/* Retorno novo: o chamador é responsável por automaton_free. Entradas imutáveis. */
Automaton *algorithm_initial(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_remove_epsilon(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_determinize(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_complete(const Automaton *, const Automaton *, Trace *, LfaError *);
Automaton *algorithm_minimize(const Automaton *, Trace *, LfaError *);
Automaton *algorithm_union(const Automaton *, const Automaton *, Trace *, LfaError *);
Automaton *algorithm_union_epsilon(const Automaton *, const Automaton *, Trace *, LfaError *);
Automaton *algorithm_product(const Automaton *, const Automaton *, bool difference, Trace *, LfaError *);
Automaton *algorithm_complement(const Automaton *, Trace *, LfaError *);
const char *operation_blocked(const char *, const Automaton *, const Automaton *);

#endif
