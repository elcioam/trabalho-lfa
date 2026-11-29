#include "lfa.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool log_enabled = true;

void lfa_logging(bool enabled) { log_enabled = enabled; }

/* Duplica texto com C padrão. O chamador passa a possuir a cópia. */
char *lfa_strdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

/* Retorna a largura de um ponto de código UTF-8 válido, ou zero em caso de erro. */
size_t lfa_utf8_read(const char *text, unsigned long *codepoint) {
    const unsigned char *bytes = (const unsigned char *)text;
    unsigned long value = bytes[0];
    size_t width = 1;
    unsigned long minimum = 0;
    if (value >= 0xc2 && value <= 0xdf) {
        width = 2; minimum = 0x80; value &= 0x1f;
    } else if (value >= 0xe0 && value <= 0xef) {
        width = 3; minimum = 0x800; value &= 0x0f;
    } else if (value >= 0xf0 && value <= 0xf4) {
        width = 4; minimum = 0x10000; value &= 0x07;
    } else if (value >= 0x80) return 0;
    for (size_t i = 1; i < width; ++i) {
        if ((bytes[i] & 0xc0) != 0x80) return 0;
        value = (value << 6) | (bytes[i] & 0x3f);
    }
    if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return 0;
    if (codepoint) *codepoint = value;
    return width;
}

size_t lfa_utf8_prefix(const char *text, size_t max_bytes) {
    /* Usado ao truncar mensagens: nunca deixa metade de um caractere na saída. */
    size_t length = 0;
    while (length < max_bytes && text[length]) {
        size_t width = lfa_utf8_read(text + length, NULL);
        if (!width || width > max_bytes - length) break;
        length += width;
    }
    return length;
}

/* Preenche o erro que chega ao usuário, preservando a codificação UTF-8 ao truncar. */
void lfa_error(LfaError *e, const char *code, const char *path, const char *fmt, ...) {
    va_list ap;
    if (!e) return;
    snprintf(e->code, sizeof e->code, "%s", code);
    snprintf(e->path, sizeof e->path, "%s", path ? path : "");
    va_start(ap, fmt);
    vsnprintf(e->message, sizeof e->message, fmt, ap);
    va_end(ap);
    e->message[lfa_utf8_prefix(e->message, sizeof e->message - 1)] = 0;
    e->path[lfa_utf8_prefix(e->path, sizeof e->path - 1)] = 0;
}

/* Libera todos os recursos de um rastro e o deixa pronto para reutilização. */
void trace_free(Trace *t) {
    if (!t) return;
    /* Cada evento possui cópias próprias da mensagem e dos IDs registrados. */
    for (size_t i = 0; i < t->count; ++i) {
        free(t->events[i].message);
        free(t->events[i].edges);
    }
    free(t->events);
    memset(t, 0, sizeof *t);
}

/* Produz a mensagem de log e, quando solicitado, guarda um evento dentro do orçamento do rastro. */
TraceEvent *trace_emit(Trace *t, LfaError *e, const char *kind, const char *fmt, ...) {
    char message[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof message, fmt, ap);
    va_end(ap);
    message[lfa_utf8_prefix(message, sizeof message - 1)] = 0;
    if (log_enabled) fprintf(stderr, "[MOTOR][%s] %s\n", kind, message);
    /* Lotes e testes sem rastro não reservam memória para os eventos. */
    if (!t) return NULL;
    /* O orçamento inclui o próprio evento, a mensagem e, em trace_edges, os IDs. */
    size_t cost = sizeof(TraceEvent) + strlen(message) + 1;
    if (t->count >= LFA_MAX_TRACE_EVENTS || cost > LFA_MAX_TRACE_BYTES - t->bytes) {
        lfa_error(e, "TRACE_LIMIT", "trace", "Rastro excede o limite de %d eventos ou 32 MiB.", LFA_MAX_TRACE_EVENTS);
        return NULL;
    }
    if (t->count == t->capacity) {
        size_t cap = t->capacity ? t->capacity * 2 : 16;
        TraceEvent *p = realloc(t->events, cap * sizeof *p);
        if (!p) { lfa_error(e, "MEMORY", "", "Memória insuficiente para o rastro."); return NULL; }
        t->events = p; t->capacity = cap;
    }
    TraceEvent *event = &t->events[t->count];
    memset(event, 0, sizeof *event);
    event->message = lfa_strdup(message);
    if (!event->message) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return NULL; }
    snprintf(event->kind, sizeof event->kind, "%s", kind);
    event->symbol = event->state = event->left = event->right = event->position = -1;
    t->count++; t->bytes += cost;
    return event;
}

/* Associa os IDs de transições ao evento copiando os dados do passo atual. */
bool trace_edges(Trace *t, TraceEvent *event, const int *edges, int count, LfaError *e) {
    if (!t || !event || !count) return true;
    size_t bytes = (size_t)count * sizeof(int);
    if (bytes > LFA_MAX_TRACE_BYTES - t->bytes) { lfa_error(e, "TRACE_LIMIT", "trace", "Rastro excede 32 MiB."); return false; }
    /* A origem costuma ser um vetor temporário reutilizado a cada passo. */
    event->edges = malloc(bytes);
    if (!event->edges) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return false; }
    memcpy(event->edges, edges, bytes); event->edge_count = count; t->bytes += bytes;
    return true;
}
