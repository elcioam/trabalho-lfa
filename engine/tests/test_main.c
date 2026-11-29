#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); } } while (0)
static LfaError error;

/* Oráculo independente: busca em configurações (estado, posição), sem fecho/move. */
static bool oracle(const Automaton *a, const char *word) {
    size_t len = strlen(word), cap = (len + 1) * (size_t)a->count;
    unsigned char *seen = calloc(cap, 1); size_t *queue = malloc(cap * sizeof *queue);
    CHECK(seen && queue); size_t head = 0, tail = 0;
    for (int q = 0; q < a->count; ++q) if (a->initial.member[q]) { seen[q] = 1; queue[tail++] = (size_t)q; }
    bool accepted = false;
    /* Codifica o par (estado, posição) em um único índice para controlar a visita. */
    while (head < tail) {
        size_t config = queue[head++], pos = config / (size_t)a->count; int state = (int)(config % (size_t)a->count);
        if (pos == len && a->final.member[state]) { accepted = true; break; }
        for (int j = 0; j < a->edge_count; ++j) if (a->edges[j].from == state) {
            Transition edge = a->edges[j]; size_t next_pos = pos;
            if (edge.symbol != LFA_EPSILON) { if (pos == len || edge.symbol != word[pos]) continue; ++next_pos; }
            size_t next = next_pos * (size_t)a->count + (size_t)edge.to;
            if (!seen[next]) { seen[next] = 1; queue[tail++] = next; }
        }
    }
    free(seen); free(queue); return accepted;
}
/* Executa o simulador real e transforma uma falha inesperada em falha do teste. */
static bool accepts(const Automaton *a, const char *word) {
    WordResult result; LfaError local = {0};
    bool valid = automaton_test(a, word, &result, NULL, &local);
    if (!valid) { CHECK(!strcmp(local.code, "INVALID_WORD")); return false; }
    return result.accepted;
}
/* Cria a configuração inicial de uma máquina de teste com nomes previsíveis. */
static Automaton *small(int states, const char *alphabet) {
    Automaton *a = automaton_new(&error); CHECK(a);
    for (int q = 0; q < states; ++q) { char name[32]; snprintf(name, sizeof name, "q%d", q); CHECK(automaton_add_state(a, name, NULL, &error) == q); }
    for (const char *p = alphabet; *p; ++p) CHECK(automaton_add_symbol(a, *p, &error));
    a->initial.member[0] = 1; return a;
}
/* Enumera palavras binárias em ordem de comprimento, começando pela vazia. */
static void word_number(unsigned value, char *out) {
    unsigned n = value + 1, bits = 0, tmp = n;
    while (tmp >>= 1) ++bits;
    for (unsigned i = 0; i < bits; ++i) out[i] = (n & (1u << (bits - i - 1))) ? 'b' : 'a';
    out[bits] = 0;
}
/* Compara o simulador e o oráculo sobre uma amostra enumerada de palavras. */
static void equivalent(const Automaton *a, const Automaton *b) {
    CHECK(b);
    char word[16];
    for (unsigned i = 0; i < 127; ++i) { word_number(i, word); CHECK(oracle(a, word) == oracle(b, word)); CHECK(accepts(a, word) == oracle(a, word)); CHECK(accepts(b, word) == oracle(b, word)); }
}
/* Equivalência exata de AFDs, completando implicitamente só no oráculo de teste. */
static void dfa_equivalent(const Automaton *a, const Automaton *b) {
    CHECK(automaton_is_dfa(a) && automaton_is_dfa(b));
    int width = b->count + 1; size_t cap = (size_t)(a->count + 1) * (size_t)width;
    unsigned char *seen = calloc(cap, 1); int *queue = malloc(cap * sizeof *queue); CHECK(seen && queue);
    int ia = 0, ib = 0; while (!a->initial.member[ia]) ++ia; while (!b->initial.member[ib]) ++ib;
    size_t head = 0, tail = 0; queue[tail++] = ia * width + ib; seen[queue[0]] = 1;
    while (head < tail) {
        int id = queue[head++], x = id / width, y = id % width;
        CHECK((x < a->count && a->final.member[x]) == (y < b->count && b->final.member[y]));
        for (int c = 33; c <= 126; ++c) if (automaton_symbol_index(a, (char)c) >= 0 || automaton_symbol_index(b, (char)c) >= 0) {
            int nx = x < a->count ? automaton_next(a, x, (char)c) : -1, ny = y < b->count ? automaton_next(b, y, (char)c) : -1;
            if (nx < 0) nx = a->count;
            if (ny < 0) ny = b->count;
            int next = nx * width + ny;
            if (!seen[next]) { seen[next] = 1; queue[tail++] = next; }
        }
    }
    free(seen); free(queue);
}
static unsigned seed = 173u;
static unsigned random_value(void) { seed = seed * 1664525u + 1013904223u; return seed; }

static void minimization_classes(void) {
    Automaton *a = small(6, "ab");
    /* q4 é inicial, mas q0 será o representante de sua classe.
     * q5 não é alcançável. 'a' alterna as classes e 'b' permanece na mesma. */
    a->initial.member[0] = 0;
    a->initial.member[4] = 1;
    a->final.member[1] = a->final.member[3] = a->final.member[5] = 1;
    const int by_a[] = {1, 2, 1, 4, 3, 5};
    const int by_b[] = {4, 3, 0, 1, 2, 5};
    for (int q = 0; q < a->count; ++q) {
        CHECK(automaton_add_edge(a, q, by_a[q], 'a', &error));
        CHECK(automaton_add_edge(a, q, by_b[q], 'b', &error));
    }
    Automaton *minimum = algorithm_minimize(a, NULL, &error);
    CHECK(minimum && minimum->count == 2 && minimum->edge_count == 4);
    CHECK(minimum->initial.member[0] && minimum->final.member[1]);
    CHECK(automaton_next(minimum, 0, 'a') == 1 && automaton_next(minimum, 0, 'b') == 0);
    CHECK(automaton_next(minimum, 1, 'a') == 0 && automaton_next(minimum, 1, 'b') == 1);
    dfa_equivalent(a, minimum);
    automaton_free(minimum);
    automaton_free(a);
}

/* Exercita as conversões e operações com máquinas pequenas e entradas pseudoaleatórias reproduzíveis. */
static void transformations(void) {
    for (int round = 0; round < 24; ++round) {
        Automaton *a = small(5, "ab"); a->initial.member[1] = 1;
        CHECK(automaton_add_edge(a, 0, 1, '&', &error)); CHECK(automaton_add_edge(a, 1, 0, '&', &error));
        for (int q = 0; q < 5; ++q) { a->final.member[q] = (unsigned char)(random_value() % 3 == 0); for (int k = 0; k < 3; ++k) CHECK(automaton_add_edge(a, q, (int)(random_value() % 5), k == 2 ? '&' : (char)('a' + k), &error)); }
        Automaton *initial = algorithm_initial(a, NULL, &error); equivalent(a, initial); CHECK(automaton_initial_count(initial) == 1);
        Automaton *nfa = algorithm_remove_epsilon(a, NULL, &error); equivalent(a, nfa); CHECK(!automaton_has_epsilon(nfa));
        Automaton *dfa = algorithm_determinize(nfa, NULL, &error); equivalent(a, dfa); CHECK(automaton_is_complete(dfa));
        Automaton *minimum = algorithm_minimize(dfa, NULL, &error); equivalent(dfa, minimum); dfa_equivalent(dfa, minimum); CHECK(minimum->count <= dfa->count);
        Automaton *twice = algorithm_minimize(minimum, NULL, &error); CHECK(twice && twice->count == minimum->count); dfa_equivalent(minimum, twice);
        Automaton *complement = algorithm_complement(minimum, NULL, &error); CHECK(complement);
        char word[16]; for (unsigned i = 0; i < 127; ++i) { word_number(i, word); CHECK(accepts(complement, word) != oracle(a, word)); }
        automaton_free(a); automaton_free(initial); automaton_free(nfa); automaton_free(dfa); automaton_free(minimum); automaton_free(twice); automaton_free(complement);
    }
    Automaton *a = small(1, "a"), *b = small(1, "b"); a->final.member[0] = b->final.member[0] = 1;
    CHECK(automaton_add_edge(a, 0, 0, 'a', &error)); CHECK(automaton_add_edge(b, 0, 0, 'b', &error));
    Automaton *ca = algorithm_complete(a, b, NULL, &error), *cb = algorithm_complete(b, a, NULL, &error); CHECK(ca && cb); dfa_equivalent(a, ca); dfa_equivalent(b, cb);
    CHECK(!algorithm_union(a, b, NULL, &error)); CHECK(!strcmp(error.code, "PRECONDITION"));
    Automaton *u = algorithm_union(ca, cb, NULL, &error), *inter = algorithm_product(ca, cb, false, NULL, &error), *diff = algorithm_product(ca, cb, true, NULL, &error);
    CHECK(u && inter && diff); CHECK(automaton_is_dfa(u) && automaton_is_complete(u));
    Automaton *epsilon_union = algorithm_union_epsilon(a, b, NULL, &error);
    CHECK(epsilon_union && automaton_has_epsilon(epsilon_union));
    equivalent(u, epsilon_union);
    automaton_free(epsilon_union);
    char word[16]; for (unsigned i = 0; i < 127; ++i) { word_number(i, word); bool x = oracle(a, word), y = oracle(b, word); CHECK(accepts(u, word) == (x || y)); CHECK(accepts(inter, word) == (x && y)); CHECK(accepts(diff, word) == (x && !y)); }
    automaton_free(a); automaton_free(b); automaton_free(ca); automaton_free(cb); automaton_free(u); automaton_free(inter); automaton_free(diff);
    a = small(1, ""); a->final.member[0] = 1; CHECK(automaton_is_complete(a)); b = algorithm_complement(a, NULL, &error); CHECK(b && !accepts(b, "")); automaton_free(a); automaton_free(b);
    a = small(2, "ab"); a->final.member[1] = 1;
    CHECK(automaton_add_edge(a, 0, 1, 'a', &error));
    b = algorithm_determinize(a, NULL, &error); CHECK(b && b->count == 3 && automaton_is_complete(b)); dfa_equivalent(a, b);
    Trace trace = {0}; WordResult result; CHECK(automaton_test(b, "abba", &result, &trace, &error)); CHECK(trace.count == 6); CHECK(trace.events[4].position == 4); trace_free(&trace);
    CHECK(!algorithm_complement(a, NULL, &error)); CHECK(!strcmp(error.code, "PRECONDITION"));
    automaton_free(a); automaton_free(b);
}
/* Chama a aplicação em memória, verifica o status esperado e devolve a resposta JSON. */
static cJSON *request(Workspace *w, const char *route, const char *body, bool expected) {
    int status; char *text = app_request(w, !strcmp(route, "/api/state") ? "GET" : "POST", route, body, &status);
    CHECK(text); cJSON *response = cJSON_Parse(text); cJSON_free(text); CHECK(response);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(response, "ok")) == expected); CHECK((status < 400) == expected); return response;
}
/* Confere o ciclo de vida dos espaços, os testes em TXT e a reimportação de saídas. */
static void sessions(const char *directory) {
    char path[1024]; snprintf(path, sizeof path, "%s/minimizavel.json", directory);
    char *fixture = app_read_file(path, &error); CHECK(fixture);
    for (int round = 0; round < 12; ++round) {
        Workspace w = {0}; cJSON *response = request(&w, "/api/import", fixture, true); cJSON_Delete(response);
        CHECK(w.slots[0]->count == 4); CHECK(w.originals[0] != w.slots[0]);
        response = request(&w, "/api/operation", "{\"operation\":\"minimize\",\"source1\":\"AF1\"}", true); cJSON_Delete(response); CHECK(w.slots[2]->count == 2);
        /* Uma falha posterior precisa preservar a revisão e o próprio resultado anterior. */
        unsigned revision = w.revision; Automaton *previous = w.slots[2];
        const char *invalid[] = {"{}", "{\"automato1\":null}", "{\"automato1\":{},\"automato3\":{}}", "{\"automato1\":{},\"automato1\":{}}", "{\"automato1\":{},\"automato2\":{}}", "{", "[]", "{\"a\":\"\\u0000\"}"};
        for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) { response = request(&w, "/api/import", invalid[i], false); cJSON_Delete(response); CHECK(w.revision == revision && w.slots[2] == previous); }
        response = request(&w, "/api/operation", "{\"operation\":\"intersection\",\"source1\":\"AF1\"}", false); cJSON_Delete(response); CHECK(w.slots[2] == previous);
        response = request(&w, "/api/promote", "{\"target\":\"AF2\"}", true); cJSON_Delete(response); CHECK(w.slots[1] && w.slots[1] != w.slots[2]);
        response = request(&w, "/api/operation", "{\"operation\":\"complement\",\"source1\":\"RESULT\"}", true); cJSON_Delete(response);
        response = request(&w, "/api/promote", "{\"target\":\"AF1\"}", true); cJSON_Delete(response);
        response = request(&w, "/api/restore", "{\"target\":\"AF1\"}", true); cJSON_Delete(response); CHECK(w.slots[0]->count == 4);
        response = request(&w, "/api/export", "{\"sources\":[\"AF1\",\"AF2\",\"RESULT\"]}", true);
        const cJSON *files = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(response, "result"), "files"); CHECK(cJSON_GetArraySize(files) == 3);
        for (int i = 0; i < 3; ++i) {
            const char *content = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(files, i), "content")->valuestring;
            Automaton *a = NULL, *b = NULL; cJSON *doc = json_parse(content, &error); CHECK(doc && json_import(doc, &a, &b, &error)); CHECK(!b); dfa_equivalent(w.slots[i], a); automaton_free(a); cJSON_Delete(doc);
        }
        cJSON_Delete(response);
        const char *content[] = {"", "\n", "a\n", "\na\n\nb\r\nz\n", "a\n\n"}; const int counts[] = {0,1,1,5,2};
        for (int i = 0; i < 5; ++i) {
            cJSON *body = cJSON_CreateObject(); cJSON_AddStringToObject(body, "source", "AF1"); cJSON_AddStringToObject(body, "content", content[i]); char *text = cJSON_PrintUnformatted(body);
            cJSON *batch = request(&w, "/api/file-test", text, true); CHECK(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(batch, "result"), "total")->valueint == counts[i]);
            if (i == 3) CHECK(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(batch, "result"), "invalid")->valueint == 1);
            cJSON_Delete(body); cJSON_free(text); cJSON_Delete(batch);
        }
        response = request(&w, "/api/word-test", "{\"source\":\"AF1\",\"word\":\"z\"}", false); cJSON_Delete(response);
        workspace_free(&w); CHECK(!w.slots[0] && !w.last_trace);
    }
    free(fixture);
}
/* Verifica que entradas e construções acima dos limites retornam erros específicos. */
static void limits(void) {
    CHECK(lfa_state_limit() == LFA_DEFAULT_STATES);
    const char *invalid[] = {NULL, "", "0", "-1", "+1", " 512", "512x", "1025", "999999999999999999999"};
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        CHECK(!lfa_configure_state_limit(invalid[i], &error));
        CHECK(lfa_state_limit() == LFA_DEFAULT_STATES);
    }
    Automaton *a = small(LFA_DEFAULT_STATES, "a"); a->initial.member[1] = 1;
    CHECK(!algorithm_initial(a, NULL, &error)); CHECK(!strcmp(error.code, "STATE_LIMIT")); CHECK(a->count == LFA_DEFAULT_STATES);
    char word[LFA_MAX_WORD + 2]; memset(word, 'a', sizeof word - 1); word[sizeof word - 1] = 0; WordResult result;
    CHECK(!automaton_test(a, word, &result, NULL, &error)); CHECK(!strcmp(error.code, "WORD_LIMIT"));
    Trace trace = {0}; trace.count = LFA_MAX_TRACE_EVENTS; CHECK(!trace_emit(&trace, &error, "test", "limite")); CHECK(!strcmp(error.code, "TRACE_LIMIT"));
    automaton_free(a);
    /* O n-ésimo símbolo a contar do fim exige 2^n estados no AFD. */
    for (int n = 9; n <= 10; ++n) {
        a = small(n + 1, "ab"); a->final.member[n] = 1;
        CHECK(automaton_add_edge(a, 0, 0, 'a', &error)); CHECK(automaton_add_edge(a, 0, 0, 'b', &error)); CHECK(automaton_add_edge(a, 0, 1, 'a', &error));
        for (int q = 1; q < n; ++q) { CHECK(automaton_add_edge(a, q, q + 1, 'a', &error)); CHECK(automaton_add_edge(a, q, q + 1, 'b', &error)); }
        Automaton *deterministic = algorithm_determinize(a, NULL, &error);
        if (n == 9) {
            CHECK(deterministic && deterministic->count == 512 && automaton_is_complete(deterministic));
            automaton_free(deterministic);
        } else {
            CHECK(!deterministic && !strcmp(error.code, "STATE_LIMIT") && a->count == n + 1);
            CHECK(lfa_configure_state_limit("1024", &error));
            deterministic = algorithm_determinize(a, NULL, &error);
            CHECK(deterministic && deterministic->count == 1024 && automaton_is_complete(deterministic));
            automaton_free(deterministic);
        }
        automaton_free(a);
    }
    CHECK(lfa_configure_state_limit("512", &error));
    Workspace workspace = {0}; int status;
    char *large = malloc(LFA_MAX_BODY + 2); CHECK(large); memset(large, ' ', LFA_MAX_BODY + 1); large[LFA_MAX_BODY + 1] = 0;
    char *response = app_request(&workspace, "POST", "/api/import", large, &status); CHECK(status == 413); cJSON_free(response); free(large); workspace_free(&workspace);
}
#ifdef LFA_CHECK_ALLOCATIONS
/* Injeta falhas em pontos selecionados e verifica a recuperação da sessão e da memória. */
static void allocation_failures(void) {
    Automaton *a = small(3, "ab"); a->final.member[2] = 1;
    CHECK(automaton_add_edge(a, 0, 1, '&', &error));
    CHECK(automaton_add_edge(a, 1, 2, 'a', &error));
    for (long fail_at = 0; fail_at < 64; ++fail_at) {
        /* Varia o ponto de falha e verifica se sobraram objetos da tentativa. */
        size_t baseline = lfa_test_live(); Trace trace = {0};
        lfa_test_fail_after(fail_at);
        Automaton *result = algorithm_remove_epsilon(a, &trace, &error);
        lfa_test_fail_after(-1);
        if (!result) CHECK(!strcmp(error.code, "MEMORY"));
        automaton_free(result); trace_free(&trace); CHECK(lfa_test_live() == baseline);
    }
    automaton_free(a);
    Workspace workspace = {0};
    /* Chaves fora da ordem do enunciado: a leitura é por nome, não por posição. */
    const char *document = "{\"automato1\":{\"descricao\":\"Importado\",\"transicoes\":[[\"q\",\"q\",\"a\"]],\"estados-finais\":[\"q\"],\"estados\":[\"q\"],\"alfabeto\":[\"a\"],\"estados-iniciais\":[\"q\"]}}";
    cJSON *response = request(&workspace, "/api/import", document, true);
    cJSON_Delete(response);
    CHECK(workspace.slots[0]->description && !strcmp(workspace.slots[0]->description, "Importado"));
    CHECK(workspace.originals[0]->description && !strcmp(workspace.originals[0]->description, "Importado"));
    /* Inclui a cópia do novo texto entre os pontos de falha da importação. */
    for (long fail_at = 0; fail_at < 160; ++fail_at) {
        int status;
        const Automaton *original_slot = workspace.slots[0];
        unsigned original_revision = workspace.revision;
        size_t baseline = lfa_test_live();
        lfa_test_fail_after(fail_at);
        char *text = app_request(&workspace, "POST", "/api/import", document, &status);
        lfa_test_fail_after(-1);
        cJSON_free(text);
        CHECK(status == 500);
        CHECK(workspace.slots[0] == original_slot && workspace.revision == original_revision);
        CHECK(lfa_test_live() == baseline);
    }
    const long fail_points[] = {0,1,2,3,4,5,8,12,18,25,40,60,80,100,150,200,300,500,800,1000,1500,2000,3000,5000};
    const char *routes[] = {"/api/import", "/api/operation", "/api/word-test", "/api/file-test", "/api/export"};
    const char *bodies[] = {
        document,
        "{\"operation\":\"complement\",\"source1\":\"AF1\"}",
        "{\"source\":\"AF1\",\"word\":\"aaa\"}",
        "{\"source\":\"AF1\",\"content\":\"a\\nz\\n\\n\"}",
        "{\"sources\":[\"AF1\"]}"
    };
    for (size_t route = 0; route < sizeof routes / sizeof *routes; ++route) for (size_t i = 0; i < sizeof fail_points / sizeof *fail_points; ++i) {
        Workspace before = workspace; size_t baseline = lfa_test_live(); int status;
        lfa_test_fail_after(fail_points[i]);
        char *text = app_request(&workspace, "POST", routes[route], bodies[route], &status);
        lfa_test_fail_after(-1); cJSON_free(text);
        if (status >= 400) {
            CHECK(workspace.slots[0] == before.slots[0] && workspace.slots[2] == before.slots[2]);
            CHECK(workspace.last_trace == before.last_trace && workspace.revision == before.revision);
            CHECK(lfa_test_live() == baseline);
        }
    }
    workspace_free(&workspace);
}
#endif
int main(int argc, char **argv) {
    lfa_logging(false);
    transformations();
    minimization_classes();
    sessions(argc > 1 ? argv[1] : "examples");
    limits();
#ifdef LFA_CHECK_ALLOCATIONS
    allocation_failures(); CHECK(lfa_test_live() == 0);
    printf("Memória: zero alocações pendentes; pico %u bytes; falhas de alocação verificadas.\n", (unsigned)lfa_test_peak());
#endif
    printf("OK: %d verificações; oráculo independente, equivalência de AFDs, sessão, arquivos e limites.\n", checks); return 0;
}
