#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool json_failed = false, json_initialized = false;
static void *json_allocate(size_t bytes) { void *p = malloc(bytes); if (!p) json_failed = true; return p; }
static void json_initialize(void) {
    if (!json_initialized) { cJSON_Hooks hooks = {json_allocate, free}; cJSON_InitHooks(&hooks); json_initialized = true; }
}
void json_memory_begin(void) { json_initialize(); json_failed = false; }
bool json_memory_failed(void) { return json_failed; }
bool json_add_object(cJSON *parent, const char *key, cJSON *item) {
    if ((cJSON_AddItemToObject)(parent, key, item)) return true;
    cJSON_Delete(item); return false;
}
bool json_add_array(cJSON *parent, cJSON *item) {
    if ((cJSON_AddItemToArray)(parent, item)) return true;
    cJSON_Delete(item); return false;
}

static bool unique_keys(const cJSON *node, LfaError *e) {
    if (cJSON_IsObject(node)) {
        if (cJSON_GetArraySize(node) > 32) { lfa_error(e, "FIELD_LIMIT", "", "Um objeto JSON não pode conter mais de 32 campos."); return false; }
        const cJSON *a, *b;
        cJSON_ArrayForEach(a, node) {
            for (b = a->next; b; b = b->next) if (!strcmp(a->string, b->string)) {
                lfa_error(e, "DUPLICATE_KEY", a->string, "Chave JSON duplicada: %s.", a->string); return false;
            }
        }
    }
    if (cJSON_IsArray(node) || cJSON_IsObject(node)) {
        const cJSON *child;
        cJSON_ArrayForEach(child, node) if (!unique_keys(child, e)) return false;
    }
    return true;
}
cJSON *json_parse(const char *text, LfaError *e) {
    json_initialize();
    /* cJSON não representa NUL dentro de strings C. Rejeita esse escape antes do parse. */
    for (const char *p = text; *p; ++p) if (*p == '\\' && p[1]) {
        if (!strncmp(p + 1, "u0000", 5)) { lfa_error(e, "INVALID_JSON", "", "Strings com NUL (\\u0000) não são permitidas."); return NULL; }
        ++p;
    }
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(text, strlen(text) + 1, &end, 1);
    if (!root) { lfa_error(e, "INVALID_JSON", "", "JSON inválido próximo ao byte %u.", end ? (unsigned)(end - text) : 0); return NULL; }
    if (!unique_keys(root, e)) { cJSON_Delete(root); return NULL; }
    return root;
}
static bool strings_array(const cJSON *node, const char *path, LfaError *e) {
    if (!cJSON_IsArray(node)) { lfa_error(e, "FIELD_TYPE", path, "O campo deve ser uma lista de strings."); return false; }
    const cJSON *item;
    cJSON_ArrayForEach(item, node) if (!cJSON_IsString(item)) { lfa_error(e, "FIELD_TYPE", path, "Todos os elementos devem ser strings."); return false; }
    return true;
}
static Automaton *parse_automaton(const cJSON *node, const char *prefix, LfaError *e) {
    if (!cJSON_IsObject(node)) { lfa_error(e, "FIELD_TYPE", prefix, "O autômato deve ser um objeto."); return NULL; }
    const char *fields[] = {"alfabeto", "estados", "estados-iniciais", "estados-finais", "transicoes"};
    const cJSON *parts[5]; char path[192];
    for (int i = 0; i < 5; ++i) {
        parts[i] = cJSON_GetObjectItemCaseSensitive(node, fields[i]);
        snprintf(path, sizeof path, "%s.%s", prefix, fields[i]);
        if (!parts[i]) { lfa_error(e, "MISSING_FIELD", path, "Campo obrigatório ausente."); return NULL; }
        if (i < 4 && !strings_array(parts[i], path, e)) return NULL;
        if (i == 4 && !cJSON_IsArray(parts[i])) { lfa_error(e, "FIELD_TYPE", path, "Transições devem ser uma lista."); return NULL; }
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, node) {
        bool known = false;
        for (int i = 0; i < 5; ++i) if (!strcmp(item->string, fields[i])) known = true;
        if (!known) { lfa_error(e, "UNKNOWN_FIELD", prefix, "Campo desconhecido: %s.", item->string); return NULL; }
    }
    if (!cJSON_GetArraySize(parts[1]) || !cJSON_GetArraySize(parts[2])) { lfa_error(e, "EMPTY_SET", prefix, "É necessário ao menos um estado e um estado inicial."); return NULL; }
    Automaton *a = automaton_new(e);
    if (!a) return NULL;
    int index = 0;
    cJSON_ArrayForEach(item, parts[0]) {
        snprintf(path, sizeof path, "%s.alfabeto[%d]", prefix, index++);
        if (strlen(item->valuestring) != 1 || automaton_symbol_index(a, item->valuestring[0]) >= 0) { lfa_error(e, "INVALID_SYMBOL", path, "Informe um caractere por símbolo, sem duplicatas."); goto fail; }
        if (!automaton_add_symbol(a, item->valuestring[0], e)) { snprintf(e->path, sizeof e->path, "%s", path); goto fail; }
    }
    index = 0;
    cJSON_ArrayForEach(item, parts[1]) {
        snprintf(path, sizeof path, "%s.estados[%d]", prefix, index++);
        for (const unsigned char *p = (const unsigned char *)item->valuestring; *p; ++p) if (*p < 32 || *p == 127) { lfa_error(e, "INVALID_STATE", path, "Nomes de estados não podem conter caracteres de controle."); goto fail; }
        if (automaton_add_state(a, item->valuestring, NULL, e) < 0) { snprintf(e->path, sizeof e->path, "%s", path); goto fail; }
    }
    for (int which = 2; which <= 3; ++which) {
        StateSet *set = which == 2 ? &a->initial : &a->final; index = 0;
        cJSON_ArrayForEach(item, parts[which]) {
            snprintf(path, sizeof path, "%s.%s[%d]", prefix, fields[which], index++);
            int q = automaton_find_state(a, item->valuestring);
            if (q < 0 || set->member[q]) { lfa_error(e, "INVALID_REFERENCE", path, "Estado não declarado ou repetido: %s.", item->valuestring); goto fail; }
            set->member[q] = 1;
        }
    }
    index = 0;
    cJSON_ArrayForEach(item, parts[4]) {
        snprintf(path, sizeof path, "%s.transicoes[%d]", prefix, index++);
        if (!strings_array(item, path, e) || cJSON_GetArraySize(item) != 3) { lfa_error(e, "INVALID_TRANSITION", path, "Use exatamente [origem, destino, símbolo]."); goto fail; }
        const char *from = cJSON_GetArrayItem(item, 0)->valuestring, *to = cJSON_GetArrayItem(item, 1)->valuestring, *symbol = cJSON_GetArrayItem(item, 2)->valuestring;
        if (strlen(symbol) != 1) { lfa_error(e, "INVALID_SYMBOL", path, "A transição deve conter um único símbolo."); goto fail; }
        int old_count = a->edge_count;
        if (!automaton_add_edge(a, automaton_find_state(a, from), automaton_find_state(a, to), symbol[0], e)) { snprintf(e->path, sizeof e->path, "%s", path); goto fail; }
        if (old_count == a->edge_count) { lfa_error(e, "DUPLICATE_TRANSITION", path, "Transição duplicada."); goto fail; }
    }
    return a;
fail: automaton_free(a); return NULL;
}
bool json_import(const cJSON *root, Automaton **a, Automaton **b, LfaError *e) {
    *a = NULL; *b = NULL;
    if (!cJSON_IsObject(root) || !cJSON_HasObjectItem(root, "automato1")) { lfa_error(e, "MISSING_AUTOMATON", "automato1", "O objeto raiz deve conter automato1 e, opcionalmente, automato2."); return false; }
    const cJSON *child;
    cJSON_ArrayForEach(child, root) if (strcmp(child->string, "automato1") && strcmp(child->string, "automato2")) { lfa_error(e, "UNKNOWN_FIELD", child->string, "Somente automato1 e automato2 são permitidos na raiz."); return false; }
    *a = parse_automaton(cJSON_GetObjectItemCaseSensitive(root, "automato1"), "automato1", e);
    if (!*a) return false;
    const cJSON *second = cJSON_GetObjectItemCaseSensitive(root, "automato2");
    if (second) {
        *b = parse_automaton(second, "automato2", e);
        if (!*b) { automaton_free(*a); *a = NULL; return false; }
    }
    return true;
}
static cJSON *set_json(const StateSet *set) {
    cJSON *array = cJSON_CreateArray();
    for (int q = 0; q < LFA_MAX_STATES; ++q) if (set->member[q]) cJSON_AddItemToArray(array, cJSON_CreateNumber(q));
    return array;
}
cJSON *json_definition(const Automaton *a) {
    cJSON *root = cJSON_CreateObject(), *alphabet = cJSON_CreateArray(), *states = cJSON_CreateArray(), *initial = cJSON_CreateArray(), *final = cJSON_CreateArray(), *edges = cJSON_CreateArray();
    for (int i = 0; i < a->alphabet_count; ++i) { char c[2] = {a->alphabet[i], 0}; cJSON_AddItemToArray(alphabet, cJSON_CreateString(c)); }
    for (int q = 0; q < a->count; ++q) {
        cJSON_AddItemToArray(states, cJSON_CreateString(a->names[q]));
        if (a->initial.member[q]) cJSON_AddItemToArray(initial, cJSON_CreateString(a->names[q]));
        if (a->final.member[q]) cJSON_AddItemToArray(final, cJSON_CreateString(a->names[q]));
    }
    for (int i = 0; i < a->edge_count; ++i) {
        Transition edge = a->edges[i]; char c[2] = {edge.symbol, 0};
        cJSON *triple = cJSON_CreateArray(); cJSON_AddItemToArray(triple, cJSON_CreateString(a->names[edge.from])); cJSON_AddItemToArray(triple, cJSON_CreateString(a->names[edge.to])); cJSON_AddItemToArray(triple, cJSON_CreateString(c)); cJSON_AddItemToArray(edges, triple);
    }
    cJSON_AddItemToObject(root, "alfabeto", alphabet); cJSON_AddItemToObject(root, "estados", states); cJSON_AddItemToObject(root, "estados-iniciais", initial); cJSON_AddItemToObject(root, "estados-finais", final); cJSON_AddItemToObject(root, "transicoes", edges);
    return root;
}
cJSON *json_view(const Automaton *a) {
    if (!a) return cJSON_CreateNull();
    cJSON *root = cJSON_CreateObject(), *nodes = cJSON_CreateArray(), *edges = cJSON_CreateArray();
    cJSON_AddStringToObject(root, "type", automaton_type(a)); cJSON_AddBoolToObject(root, "complete", automaton_is_complete(a));
    cJSON_AddItemToObject(root, "definition", json_definition(a));
    for (int q = 0; q < a->count; ++q) {
        cJSON *node = cJSON_CreateObject(); cJSON_AddNumberToObject(node, "id", q); cJSON_AddStringToObject(node, "label", a->names[q]); cJSON_AddStringToObject(node, "origin", a->origins[q]); cJSON_AddBoolToObject(node, "initial", a->initial.member[q]); cJSON_AddBoolToObject(node, "final", a->final.member[q]); cJSON_AddItemToArray(nodes, node);
    }
    for (int j = 0; j < a->edge_count; ++j) {
        cJSON *edge = cJSON_CreateObject(); char c[2] = {a->edges[j].symbol, 0};
        cJSON_AddNumberToObject(edge, "id", j); cJSON_AddNumberToObject(edge, "from", a->edges[j].from); cJSON_AddNumberToObject(edge, "to", a->edges[j].to); cJSON_AddStringToObject(edge, "symbol", c); cJSON_AddItemToArray(edges, edge);
    }
    cJSON_AddItemToObject(root, "nodes", nodes); cJSON_AddItemToObject(root, "edges", edges); return root;
}
cJSON *json_trace(const Trace *t, const Automaton *a, const Automaton *b, const Automaton *r, const char *operation) {
    cJSON *root = cJSON_CreateObject(), *events = cJSON_CreateArray();
    cJSON_AddStringToObject(root, "operation", operation);
    cJSON_AddItemToObject(root, "source1", json_view(a)); cJSON_AddItemToObject(root, "source2", json_view(b)); cJSON_AddItemToObject(root, "result", json_view(r));
    for (size_t i = 0; i < t->count; ++i) {
        const TraceEvent *event = &t->events[i]; cJSON *row = cJSON_CreateObject();
        cJSON_AddStringToObject(row, "kind", event->kind); cJSON_AddStringToObject(row, "message", event->message);
        cJSON_AddItemToObject(row, "before", set_json(&event->before)); cJSON_AddItemToObject(row, "after", set_json(&event->after));
        cJSON_AddItemToObject(row, "edges", event->edge_count ? cJSON_CreateIntArray(event->edges, event->edge_count) : cJSON_CreateArray());
        char c[2] = {event->symbol < 0 ? 0 : (char)event->symbol, 0}; cJSON_AddStringToObject(row, "symbol", c);
        cJSON_AddNumberToObject(row, "state", event->state); cJSON_AddNumberToObject(row, "left", event->left); cJSON_AddNumberToObject(row, "right", event->right); cJSON_AddNumberToObject(row, "position", event->position); cJSON_AddBoolToObject(row, "marked", event->marked);
        cJSON_AddItemToArray(events, row);
    }
    cJSON_AddItemToObject(root, "events", events); return root;
}
cJSON *json_error(const LfaError *e) {
    cJSON *root = cJSON_CreateObject(); cJSON_AddStringToObject(root, "code", e->code); cJSON_AddStringToObject(root, "message", e->message); cJSON_AddStringToObject(root, "path", e->path); return root;
}
char *app_read_file(const char *path, LfaError *e) {
    FILE *file = fopen(path, "rb");
    if (!file) { lfa_error(e, "FILE_READ", path, "Não foi possível abrir o arquivo."); return NULL; }
    if (fseek(file, 0, SEEK_END) || ftell(file) < 0) { fclose(file); lfa_error(e, "FILE_READ", path, "Não foi possível obter o tamanho."); return NULL; }
    long len = ftell(file);
    if ((unsigned long)len > LFA_MAX_BODY) { fclose(file); lfa_error(e, "BODY_LIMIT", path, "Arquivo excede 2 MiB."); return NULL; }
    rewind(file);
    char *data = malloc((size_t)len + 1);
    if (!data) { fclose(file); lfa_error(e, "MEMORY", "", "Memória insuficiente."); return NULL; }
    size_t read = fread(data, 1, (size_t)len, file); bool failed = ferror(file) != 0; fclose(file);
    if (failed || read != (size_t)len || memchr(data, 0, read)) { free(data); lfa_error(e, "FILE_READ", path, "Arquivo incompleto ou contém byte NUL."); return NULL; }
    data[len] = 0;
    if (len >= 3 && (unsigned char)data[0] == 0xef && (unsigned char)data[1] == 0xbb && (unsigned char)data[2] == 0xbf) memmove(data, data + 3, (size_t)len - 2);
    return data;
}
bool app_write_file(const char *path, const char *data, LfaError *e) {
    FILE *file = fopen(path, "wb");
    if (!file) { lfa_error(e, "FILE_WRITE", path, "Não foi possível criar o arquivo."); return false; }
    size_t len = strlen(data), written = fwrite(data, 1, len, file); int closed = fclose(file);
    if (written != len || closed) { lfa_error(e, "FILE_WRITE", path, "Falha ao gravar o arquivo."); return false; }
    return true;
}
