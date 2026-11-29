#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Os índices destes nomes são os mesmos dos vetores de Workspace. */
static const char *slot_names[] = {"AF1", "AF2", "RESULT"};
static const struct {
    const char *id;
    const char *label;
} operations[] = {
    {"normalize_initial", "Unificar estados iniciais"},
    {"remove_epsilon", "Remover λ"},
    {"determinize", "Determinizar"},
    {"complete", "Completar AFD / adequar alfabeto"},
    {"minimize", "Minimizar AFD"},
    {"union", "União de AFDs"},
    {"intersection", "Interseção"},
    {"difference", "Diferença (primeiro − segundo)"},
    {"complement", "Complemento"},
    {"union_epsilon", "União via λ"}
};

/* Libera os autômatos ativos, as cópias dos originais e o último rastro da sessão. */
void workspace_free(Workspace *w) {
    for (int i = 0; i < 3; ++i) automaton_free(w->slots[i]);
    for (int i = 0; i < 2; ++i) automaton_free(w->originals[i]);
    cJSON_Delete(w->last_trace);
    memset(w, 0, sizeof *w);
}
/* A cópia da sessão é rasa até o commit. Somente os objetos substituídos são
 * liberados; entradas compartilhadas temporariamente não são liberadas duas vezes. */
static void release_changed(const Workspace *discard, const Workspace *keep) {
    for (int i = 0; i < 3; ++i) if (discard->slots[i] != keep->slots[i]) automaton_free(discard->slots[i]);
    for (int i = 0; i < 2; ++i) if (discard->originals[i] != keep->originals[i]) automaton_free(discard->originals[i]);
    if (discard->last_trace != keep->last_trace) cJSON_Delete(discard->last_trace);
}
/* Traduz o nome público de um espaço para o índice do vetor em Workspace. */
static int slot_index(const char *name) {
    if (name) for (int i = 0; i < 3; ++i) if (!strcmp(slot_names[i], name)) return i;
    return -1;
}
/* Lê um campo textual obrigatório. O ponteiro ainda pertence à árvore JSON. */
static const char *string_field(const cJSON *body, const char *key, LfaError *e) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(body, key);
    if (!cJSON_IsString(item)) { lfa_error(e, "FIELD_TYPE", key, "Informe o campo %s como string.", key); return NULL; }
    return item->valuestring;
}
static Automaton *source_field(Workspace *w, const cJSON *body, const char *key, LfaError *e) {
    /* A rota recebe apenas o nome do espaço; o autômato vem da sessão. */
    const char *value = string_field(body, key, e);
    int index = slot_index(value);
    if (!value) return NULL;
    if (index < 0 || !w->slots[index]) { lfa_error(e, "MISSING_SOURCE", key, "Autômato não disponível: %s.", value); return NULL; }
    return w->slots[index];
}
/* Para cada par de espaços, lista as operações e o motivo de um eventual bloqueio.
 * O índice -1 representa a escolha de operar sem o segundo autômato. */
static cJSON *availability_json(const Workspace *w) {
    cJSON *availability = cJSON_CreateArray();
    for (int a = 0; a < 3; ++a) {
        for (int b = -1; b < 3; ++b) {
            const Automaton *second = b < 0 ? NULL : w->slots[b];
            for (size_t op = 0; op < sizeof operations / sizeof *operations; ++op) {
                const char *reason = operation_blocked(operations[op].id, w->slots[a], second);
                cJSON *row = cJSON_CreateObject();
                cJSON_AddStringToObject(row, "operation", operations[op].id);
                cJSON_AddStringToObject(row, "label", operations[op].label);
                cJSON_AddStringToObject(row, "source1", slot_names[a]);
                cJSON_AddStringToObject(row, "source2", b < 0 ? "" : slot_names[b]);
                cJSON_AddBoolToObject(row, "enabled", !reason);
                cJSON_AddStringToObject(row, "reason", reason ? reason : "Pré-condições atendidas.");
                cJSON_AddItemToArray(availability, row);
            }
        }
    }
    return availability;
}

/* A resposta combina as máquinas da sessão com a disponibilidade das ações. */
static cJSON *state_json(const Workspace *w) {
    cJSON *root = cJSON_CreateObject();
    cJSON *slots = cJSON_CreateObject();
    cJSON *restore = cJSON_CreateObject();
    cJSON *limits = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "revision", w->revision);
    for (int i = 0; i < 3; ++i) cJSON_AddItemToObject(slots, slot_names[i], json_view(w->slots[i]));
    for (int i = 0; i < 2; ++i) cJSON_AddBoolToObject(restore, slot_names[i], w->originals[i] != NULL);
    cJSON_AddNumberToObject(limits, "states", lfa_state_limit()); cJSON_AddNumberToObject(limits, "symbols", LFA_MAX_SYMBOLS); cJSON_AddNumberToObject(limits, "edges", LFA_MAX_EDGES); cJSON_AddNumberToObject(limits, "word", LFA_MAX_WORD); cJSON_AddNumberToObject(limits, "words", LFA_MAX_WORDS); cJSON_AddNumberToObject(limits, "bodyBytes", LFA_MAX_BODY); cJSON_AddNumberToObject(limits, "traceEvents", LFA_MAX_TRACE_EVENTS); cJSON_AddNumberToObject(limits, "traceBytes", LFA_MAX_TRACE_BYTES);
    cJSON_AddItemToObject(root, "slots", slots);
    cJSON_AddItemToObject(root, "restorable", restore);
    cJSON_AddItemToObject(root, "availability", availability_json(w));
    cJSON_AddItemToObject(root, "limits", limits);
    return root;
}
/* Só substitui a sessão depois de validar as duas entradas e preparar as cópias originais. */
static bool import_request(Workspace *w, const cJSON *body, LfaError *e) {
    Automaton *a = NULL, *b = NULL, *oa = NULL, *ob = NULL;
    if (!json_import(body, &a, &b, e)) return false;
    /* Guarda os originais para Restaurar, inclusive quando só AF1 foi importado. */
    oa = automaton_clone(a, e);
    if (!oa) goto fail;
    if (b) {
        ob = automaton_clone(b, e);
        if (!ob) goto fail;
    }
    /* Cada autômato já guarda a cópia da própria descricao (clonada também). */
    w->slots[0] = a;
    w->slots[1] = b;
    w->slots[2] = NULL;
    w->originals[0] = oa;
    w->originals[1] = ob;
    w->last_trace = NULL;
    ++w->revision;
    fprintf(stderr, "[CJSON] Importação validada; originais preservados.\n");
    return true;

fail:
    automaton_free(a);
    automaton_free(b);
    automaton_free(oa);
    automaton_free(ob);
    return false;
}
/* O resultado ganha uma descricao gerada: a operação e as descrições dos operandos.
 * O texto é limitado para não crescer a cada operação encadeada. */
static bool describe_result(Automaton *r, const char *op, const Automaton *a, const Automaton *b, LfaError *e) {
    enum { LIMIT = 480 };
    const char *label = op;
    for (size_t i = 0; i < sizeof operations / sizeof *operations; ++i) if (!strcmp(operations[i].id, op)) label = operations[i].label;
    char text[3 * LIMIT];
    size_t n = (size_t)snprintf(text, sizeof text, "%s", label);
    const Automaton *sources[2] = {a, b};
    const char *separator = ": ";
    for (int i = 0; i < 2; ++i) {
        const char *d = sources[i] ? sources[i]->description : NULL;
        if (!d || !*d) continue;
        size_t keep = lfa_utf8_prefix(d, LIMIT);
        n += (size_t)snprintf(text + n, sizeof text - n, "%s%.*s%s", separator, (int)keep, d, d[keep] ? "…" : "");
        separator = " | ";
    }
    return automaton_set_description(r, text, e);
}
/* Resolve operandos, chama o algoritmo e registra a saída e seu rastro na sessão temporária. */
static bool operation_request(Workspace *w, const cJSON *body, LfaError *e) {
    const char *op = string_field(body, "operation", e);
    if (!op) return false;
    Automaton *a = source_field(w, body, "source1", e), *b = NULL, *r = NULL;
    if (!a) return false;
    const cJSON *second = cJSON_GetObjectItemCaseSensitive(body, "source2");
    if (second && (!cJSON_IsString(second) || *second->valuestring)) {
        b = source_field(w, body, "source2", e); if (!b) return false;
    }
    const char *reason = operation_blocked(op, a, b);
    if (reason) { lfa_error(e, "PRECONDITION", "operation", "%s", reason); return false; }
    /* Cada comando cria um resultado novo e um rastro independente. */
    Trace trace = {0};
    if (!strcmp(op, "normalize_initial")) r = algorithm_initial(a, &trace, e);
    else if (!strcmp(op, "remove_epsilon")) r = algorithm_remove_epsilon(a, &trace, e);
    else if (!strcmp(op, "determinize")) r = algorithm_determinize(a, &trace, e);
    else if (!strcmp(op, "complete")) r = algorithm_complete(a, b, &trace, e);
    else if (!strcmp(op, "minimize")) r = algorithm_minimize(a, &trace, e);
    else if (!strcmp(op, "union")) r = algorithm_union(a, b, &trace, e);
    else if (!strcmp(op, "union_epsilon")) r = algorithm_union_epsilon(a, b, &trace, e);
    else if (!strcmp(op, "intersection") || !strcmp(op, "difference")) r = algorithm_product(a, b, !strcmp(op, "difference"), &trace, e);
    else if (!strcmp(op, "complement")) r = algorithm_complement(a, &trace, e);
    if (!r) { trace_free(&trace); return false; }
    if (!describe_result(r, op, a, b, e)) { automaton_free(r); trace_free(&trace); return false; }
    cJSON *snapshot = json_trace(&trace, a, b, r, op); trace_free(&trace);
    if (!snapshot) { automaton_free(r); lfa_error(e, "MEMORY", "", "Não foi possível guardar o rastro."); return false; }
    /* RESULT pode ser o próprio operando. O antigo só é liberado no commit,
     * depois de serializar a resposta; o snapshot fica independente dele. */
    w->slots[2] = r;
    w->last_trace = snapshot; w->revision++;
    return true;
}
/* Simula uma palavra e guarda uma fotografia da execução para reprodução. */
static cJSON *word_request(Workspace *w, const cJSON *body, LfaError *e) {
    Automaton *a = source_field(w, body, "source", e);
    if (!a) return NULL;
    const char *word = string_field(body, "word", e);
    if (!word) return NULL;
    Trace trace = {0}; WordResult result;
    if (!automaton_test(a, word, &result, &trace, e)) {
        trace_free(&trace);
        if (!strcmp(e->code, "TRACE_LIMIT"))
            lfa_error(e, "TRACE_LIMIT", "trace", "O passo a passo excedeu o limite de rastro. Use um arquivo .txt para testar a palavra sem rastro.");
        return NULL;
    }
    cJSON *snapshot = json_trace(&trace, a, NULL, NULL, "word_test"); trace_free(&trace);
    if (!snapshot) { lfa_error(e, "MEMORY", "", "Não foi possível guardar o rastro."); return NULL; }
    cJSON_AddStringToObject(snapshot, "word", word); cJSON_AddBoolToObject(snapshot, "accepted", result.accepted);
    /* Simular muda o último rastro, mas não os autômatos nem a revisão. */
    w->last_trace = snapshot;
    cJSON *out = cJSON_CreateObject(); cJSON_AddStringToObject(out, "word", word); cJSON_AddBoolToObject(out, "accepted", result.accepted); return out;
}
/* Simula cada linha em lote. Erros de uma palavra ficam na linha correspondente. */
static cJSON *file_request(Workspace *w, const cJSON *body, LfaError *e) {
    Automaton *a = source_field(w, body, "source", e);
    if (!a) return NULL;
    const char *content = string_field(body, "content", e);
    if (!content) return NULL;
    if (strlen(content) >= 3 && (unsigned char)content[0] == 0xef && (unsigned char)content[1] == 0xbb && (unsigned char)content[2] == 0xbf) content += 3;
    char *copy = lfa_strdup(content);
    if (!copy) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); return NULL; }
    cJSON *out = cJSON_CreateObject(), *rows = cJSON_CreateArray();
    int total = 0, accepted = 0, rejected = 0, invalid = 0;
    /* Cada LF encerra uma linha. Se aponta para o fim, não inventa uma linha vazia.
     * Apenas o CR de CRLF é descartado. Espaços ainda são parte da palavra. */
    char *line = copy;
    while (*line) {
        if (++total > LFA_MAX_WORDS) { lfa_error(e, "BATCH_LIMIT", "content", "Limite de %d palavras por arquivo.", LFA_MAX_WORDS); free(copy); cJSON_Delete(rows); cJSON_Delete(out); return NULL; }
        char *end = strchr(line, '\n'), *next = end ? end + 1 : line + strlen(line);
        if (end) { *end = 0; if (end > line && end[-1] == '\r') end[-1] = 0; }
        WordResult result; LfaError local = {0};
        /* Em lote só precisamos da decisão e do motivo de uma eventual falha. */
        bool valid = automaton_test(a, line, &result, NULL, &local);
        cJSON *row = cJSON_CreateObject();
        cJSON_AddNumberToObject(row, "line", total);
        cJSON_AddStringToObject(row, "word", line);
        cJSON_AddBoolToObject(row, "valid", valid);
        if (valid) {
            cJSON_AddBoolToObject(row, "accepted", result.accepted);
            if (result.accepted) ++accepted;
            else ++rejected;
        } else {
            cJSON_AddItemToObject(row, "error", json_error(&local));
            ++invalid;
        }
        cJSON_AddItemToArray(rows, row);
        line = next;
    }
    free(copy); cJSON_AddItemToObject(out, "rows", rows); cJSON_AddNumberToObject(out, "total", total); cJSON_AddNumberToObject(out, "accepted", accepted); cJSON_AddNumberToObject(out, "rejected", rejected); cJSON_AddNumberToObject(out, "invalid", invalid); return out;
}
/* Empacota cada espaço selecionado em seu próprio arquivo JSON reimportável. */
static cJSON *export_request(Workspace *w, const cJSON *body, LfaError *e) {
    const cJSON *sources = cJSON_GetObjectItemCaseSensitive(body, "sources");
    if (!cJSON_IsArray(sources) || !cJSON_GetArraySize(sources) || cJSON_GetArraySize(sources) > 3) { lfa_error(e, "FIELD_TYPE", "sources", "Selecione de um a três autômatos."); return NULL; }
    cJSON *out = cJSON_CreateObject(), *files = cJSON_CreateArray(); bool seen[3] = {false};
    const cJSON *item;
    cJSON_ArrayForEach(item, sources) {
        int index = cJSON_IsString(item) ? slot_index(item->valuestring) : -1;
        if (index < 0 || seen[index] || !w->slots[index]) { lfa_error(e, "MISSING_SOURCE", "sources", "Autômato inexistente, inválido ou repetido na exportação."); goto fail; }
        seen[index] = true;
        /* Qualquer espaço exportado reentra como AF1 no formato de importação. */
        cJSON *document = cJSON_CreateObject();
        cJSON_AddItemToObject(document, "automato1", json_definition(w->slots[index]));
        char *content = cJSON_Print(document);
        if (content && strlen(content) > LFA_MAX_BODY) {
            cJSON_free(content);
            content = cJSON_PrintUnformatted(document);
        }
        cJSON_Delete(document);
        if (!content) { lfa_error(e, "MEMORY", "", "Memória insuficiente."); goto fail; }
        if (strlen(content) > LFA_MAX_BODY) {
            cJSON_free(content);
            lfa_error(e, "BODY_LIMIT", "sources", "O JSON de %s excede 2 MiB mesmo sem indentação. Reduza o autômato antes de exportar.", slot_names[index]);
            goto fail;
        }
        cJSON *file = cJSON_CreateObject(); char name[32]; snprintf(name, sizeof name, "%s.json", slot_names[index]);
        cJSON_AddStringToObject(file, "name", name); cJSON_AddStringToObject(file, "content", content); cJSON_free(content); cJSON_AddItemToArray(files, file);
    }
    cJSON_AddItemToObject(out, "files", files); return out;
fail: cJSON_Delete(out); cJSON_Delete(files); return NULL;
}

/* Ponto de entrada comum ao terminal e ao HTTP. Confirma alterações só após serializar a resposta. */
char *app_request(Workspace *workspace, const char *method, const char *path, const char *body, int *status) {
    json_memory_begin();
    /* A sessão original continua disponível até a resposta inteira ser serializada. */
    Workspace staged = *workspace;
    Workspace *w = &staged;
    LfaError error = {0}; cJSON *request = NULL, *result = NULL;
    bool ok = false;
    *status = 200;
    bool known = !strcmp(path, "/api/state") || !strcmp(path, "/api/import") || !strcmp(path, "/api/operation") || !strcmp(path, "/api/word-test") || !strcmp(path, "/api/file-test") || !strcmp(path, "/api/export") || !strcmp(path, "/api/promote") || !strcmp(path, "/api/restore");
    if (!known) { *status = 404; lfa_error(&error, "NOT_FOUND", "", "Rota não encontrada."); goto respond; }
    if (strcmp(method, !strcmp(path, "/api/state") ? "GET" : "POST")) { *status = 405; lfa_error(&error, "METHOD", "", "Método HTTP incompatível com a rota."); goto respond; }
    if (!strcmp(path, "/api/state")) { ok = true; goto respond; }
    if (!body) { lfa_error(&error, "INVALID_JSON", "", "Envie um objeto JSON no corpo da requisição."); goto respond; }
    if (strlen(body) > LFA_MAX_BODY) { *status = 413; lfa_error(&error, "BODY_LIMIT", "", "Requisição excede 2 MiB."); goto respond; }
    request = json_parse(body, &error);
    if (!request) goto respond;
    if (!cJSON_IsObject(request)) { lfa_error(&error, "FIELD_TYPE", "", "O corpo deve ser um objeto JSON."); goto respond; }
    if (!strcmp(path, "/api/import")) ok = import_request(w, request, &error);
    else if (!strcmp(path, "/api/operation")) ok = operation_request(w, request, &error);
    else if (!strcmp(path, "/api/word-test")) { result = word_request(w, request, &error); ok = result != NULL; }
    else if (!strcmp(path, "/api/file-test")) { result = file_request(w, request, &error); ok = result != NULL; }
    else if (!strcmp(path, "/api/export")) { result = export_request(w, request, &error); ok = result != NULL; }
    else {
        const char *target = string_field(request, "target", &error); int index = slot_index(target);
        if (!target) goto respond;
        if (index < 0 || index > 1) { lfa_error(&error, "INVALID_TARGET", "target", "O destino deve ser AF1 ou AF2."); goto respond; }
        const Automaton *source = !strcmp(path, "/api/promote") ? w->slots[2] : w->originals[index];
        if (!source) { lfa_error(&error, "MISSING_SOURCE", "target", "Não há resultado ou original disponível."); goto respond; }
        /* A cópia evita que dois espaços passem a possuir o mesmo ponteiro. */
        Automaton *copy = automaton_clone(source, &error); if (!copy) goto respond;
        w->slots[index] = copy; ++w->revision; ok = true;
        fprintf(stderr, "[SESSAO] %s: %s atualizado; originais preservados.\n", path, target);
    }
respond:
    if (!ok && *status == 200) {
        if (!strcmp(error.code, "MEMORY")) *status = 500;
        else if (!strcmp(error.code, "PRECONDITION")) *status = 422;
        else if (!strcmp(error.code, "BODY_LIMIT")) *status = 413;
        else *status = 400;
    }
    cJSON *response = cJSON_CreateObject(); cJSON_AddBoolToObject(response, "ok", ok);
    if (ok) {
        cJSON_AddItemToObject(response, "state", state_json(w));
        cJSON_AddItemToObject(response, "trace", w->last_trace ? cJSON_Duplicate(w->last_trace, 1) : cJSON_CreateNull());
        if (result) { cJSON_AddItemToObject(response, "result", result); result = NULL; }
    } else cJSON_AddItemToObject(response, "error", json_error(&error));
    /* Uma falha ao montar ou serializar JSON também cancela a alteração da sessão. */
    char *text = cJSON_PrintUnformatted(response);
    bool memory_failed = json_memory_failed() || !text;
    if (memory_failed) { ok = false; cJSON_free(text); text = NULL; *status = 500; }
    /* Confirma apenas os objetos novos ou descarta-os sem alterar a sessão original. */
    if (ok) { release_changed(workspace, &staged); *workspace = staged; }
    else release_changed(&staged, workspace);
    cJSON_Delete(request); cJSON_Delete(response); cJSON_Delete(result);
    if (memory_failed) return lfa_strdup("{\"ok\":false,\"error\":{\"code\":\"MEMORY\",\"message\":\"Memória insuficiente\",\"path\":\"\"}}");
    return text;
}
