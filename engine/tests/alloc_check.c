/* Instrumentação própria de teste. Não faz parte de nenhum executável entregue. */
#define LFA_ALLOC_IMPLEMENTATION
#include "alloc_check.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CAPACITY 65536u
typedef struct { void *pointer; size_t bytes; unsigned state; } Entry;
/* A tabela rastreia alocações ativas. As marcas de remoção preservam a busca
 * pelos ponteiros vizinhos que colidiram no mesmo índice. */
static Entry entries[CAPACITY];
static size_t live, current_bytes, peak_bytes;
static long fail_after = -1;
static void die(const char *message) { fprintf(stderr, "ALOCADOR: %s\n", message); abort(); }
/* Contagem regressiva para injetar uma falha de alocação no ponto indicado pelo teste. */
static int fail(void) { if (!fail_after) return 1; if (fail_after > 0) --fail_after; return 0; }
static size_t hash(void *p) { return ((uintptr_t)p >> 3u) % CAPACITY; }
/* Procura um endereço registrado. Liberar um endereço desconhecido indica erro no código testado. */
static size_t locate(void *p) {
    size_t at = hash(p);
    for (size_t i = 0; i < CAPACITY; ++i, at = (at + 1) % CAPACITY) {
        if (entries[at].state == 1 && entries[at].pointer == p) return at;
        if (!entries[at].state) break;
    }
    die("ponteiro desconhecido ou double free"); return 0;
}
/* Registra o bloco e atualiza as contagens de memória viva e de pico. */
static void record(void *p, size_t bytes) {
    size_t at = hash(p);
    for (size_t i = 0; i < CAPACITY; ++i, at = (at + 1) % CAPACITY) if (entries[at].state != 1) {
        entries[at] = (Entry){p, bytes, 1}; ++live; current_bytes += bytes;
        if (current_bytes > peak_bytes) peak_bytes = current_bytes;
        return;
    }
    die("capacidade da instrumentação excedida");
}
/* Marca a posição como removida para preservar a cadeia de sondagem da tabela. */
static void forget(size_t at) { current_bytes -= entries[at].bytes; entries[at].state = 2; entries[at].pointer = NULL; --live; }
void *lfa_test_malloc(size_t bytes) { if (fail()) return NULL; void *p = malloc(bytes ? bytes : 1); if (p) record(p, bytes); return p; }
void *lfa_test_calloc(size_t n, size_t bytes) {
    if (bytes && n > SIZE_MAX / bytes) return NULL;
    size_t total = n * bytes; void *p = lfa_test_malloc(total); if (p) memset(p, 0, total); return p;
}
void lfa_test_free(void *p) { if (!p) return; forget(locate(p)); free(p); }
/* Atualiza o registro só após sucesso, pois uma falha conserva o bloco original. */
void *lfa_test_realloc(void *p, size_t bytes) {
    if (!p) return lfa_test_malloc(bytes);
    if (!bytes) { lfa_test_free(p); return NULL; }
    size_t at = locate(p); if (fail()) return NULL;
    void *next = realloc(p, bytes); if (!next) return NULL;
    forget(at); record(next, bytes); return next;
}
size_t lfa_test_live(void) { return live; }
size_t lfa_test_peak(void) { return peak_bytes; }
void lfa_test_fail_after(long remaining) { fail_after = remaining; }
