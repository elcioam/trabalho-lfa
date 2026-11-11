#include "lfa.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool log_enabled = true;

void lfa_logging(bool enabled) { log_enabled = enabled; }

char *lfa_strdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

void lfa_error(LfaError *e, const char *code, const char *path, const char *fmt, ...) {
    va_list ap;
    if (!e) return;
    snprintf(e->code, sizeof e->code, "%s", code);
    snprintf(e->path, sizeof e->path, "%s", path ? path : "");
    va_start(ap, fmt);
    vsnprintf(e->message, sizeof e->message, fmt, ap);
    va_end(ap);
}

void trace_free(Trace *t) {
    if (!t) return;
    for (size_t i = 0; i < t->count; ++i) {
        free(t->events[i].message);
        free(t->events[i].edges);
    }
    free(t->events);
    memset(t, 0, sizeof *t);
}

TraceEvent *trace_emit(Trace *t, LfaError *e, const char *kind, const char *fmt, ...) {
    char message[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof message, fmt, ap);
    va_end(ap);
    if (log_enabled) fprintf(stderr, "[MOTOR][%s] %s\n", kind, message);
    if (!t) return NULL;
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

bool trace_edges(Trace *t, TraceEvent *event, const int *edges, int count, LfaError *e) {
    if (!t || !event || !count) return true;
    size_t bytes = (size_t)count * sizeof(int);
    if (bytes > LFA_MAX_TRACE_BYTES - t->bytes) { lfa_error(e, "TRACE_LIMIT", "trace", "Rastro excede 32 MiB."); return false; }
    event->edges = malloc(bytes);
    if (!event->edges) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return false; }
    memcpy(event->edges, edges, bytes); event->edge_count = count; t->bytes += bytes;
    return true;
}
