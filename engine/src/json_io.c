#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Registra qualquer falha do alocador da cJSON durante a requisição. */
static bool json_failed = false, json_initialized = false;
static void *json_allocate(size_t bytes) { void *p = malloc(bytes); if (!p) json_failed = true; return p; }
/* Instala uma única vez o alocador que permite detectar falhas ocorridas dentro da cJSON. */
static void json_initialize(void) {
    if (!json_initialized) { cJSON_Hooks hooks = {json_allocate, free}; cJSON_InitHooks(&hooks); json_initialized = true; }
}
void json_memory_begin(void) { json_initialize(); json_failed = false; }
bool json_memory_failed(void) { return json_failed; }
/* Insere um filho em um objeto. Se a inserção falhar, libera o filho e sinaliza a falha. */
bool json_add_object(cJSON *parent, const char *key, cJSON *item) {
    if ((cJSON_AddItemToObject)(parent, key, item)) return true;
    cJSON_Delete(item); return false;
}
/* Aplica a mesma regra de propriedade para os filhos de arrays. */
bool json_add_array(cJSON *parent, cJSON *item) {
    if ((cJSON_AddItemToArray)(parent, item)) return true;
    cJSON_Delete(item); return false;
}

/* Uma chave ambígua é erro mesmo se as duas cópias tiverem o mesmo valor. */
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
/* strtod também aceita grafias que não pertencem à gramática numérica do JSON. */
static const char *json_number_end(const char *p) {
    const char *digits = "0123456789";
    if (*p == '-') ++p;
    if (*p == '0') ++p;
    else {
        if (*p < '1' || *p > '9') return NULL;
        p += strspn(p, digits);
    }
    if (*p == '.') {
        size_t count = strspn(++p, digits);
        if (!count) return NULL;
        p += count;
    }
    if (*p == 'e' || *p == 'E') {
        ++p;
        if (*p == '-' || *p == '+') ++p;
        size_t count = strspn(p, digits);
        if (!count) return NULL;
        p += count;
    }
    return strchr(" \t\n\r,]}", *p) ? p : NULL;
}

/* cJSON valida a estrutura. Aqui verificamos a codificação e as formas
 * lexicais que a biblioteca aceita além do formato JSON. */
static bool json_text_valid(const char *text, LfaError *e) {
    bool in_string = false, escaped = false;
    const char *p = text;
    while (*p) {
        unsigned char byte = (unsigned char)*p;
        size_t width = byte < 128 ? 1 : lfa_utf8_read(p, NULL);
        bool whitespace = !in_string && (byte == '\t' || byte == '\n' || byte == '\r');
        if (!width || (byte < 32 && !whitespace)) {
            lfa_error(e, "INVALID_JSON", "", "%s na posição de byte %u.",
                width ? "Caractere de controle não permitido no JSON" : "Codificação UTF-8 inválida",
                (unsigned)(p - text) + 1);
            return false;
        }
        if (!in_string && (byte == '-' || (byte >= '0' && byte <= '9'))) {
            const char *end = json_number_end(p);
            if (!end) {
                lfa_error(e, "INVALID_JSON", "", "Número inválido no JSON na posição de byte %u.", (unsigned)(p - text) + 1);
                return false;
            }
            p = end;
            continue;
        }
        if (escaped) {
            if (byte == 'u' && strspn(p + 1, "0123456789abcdefABCDEF") < 4) {
                lfa_error(e, "INVALID_JSON", "", "Escape Unicode inválido na posição de byte %u.", (unsigned)(p - text));
                return false;
            }
            if (!strncmp(p, "u0000", 5)) {
                lfa_error(e, "INVALID_JSON", "", "Strings com NUL (\\u0000) não são permitidas.");
                return false;
            }
            escaped = false;
        } else if (in_string && byte == '\\') {
            escaped = true;
        } else if (byte == '"') {
            in_string = !in_string;
        }
        p += width;
    }
    return true;
}

cJSON *json_parse(const char *text, LfaError *e) {
    json_initialize();
    if (!json_text_valid(text, e)) return NULL;
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(text, strlen(text) + 1, &end, 1);
    if (!root) { lfa_error(e, "INVALID_JSON", "", "JSON inválido próximo ao byte %u.", end ? (unsigned)(end - text) : 0); return NULL; }
    if (!unique_keys(root, e)) { cJSON_Delete(root); return NULL; }
    return root;
}
static bool strings_array(const cJSON *node, const char *path, LfaError *e) {
    /* Verifica tipos antes de acessar valuestring nos passos seguintes. */
    if (!cJSON_IsArray(node)) { lfa_error(e, "FIELD_TYPE", path, "O campo deve ser uma lista de strings."); return false; }
    const cJSON *item;
    cJSON_ArrayForEach(item, node) if (!cJSON_IsString(item)) { lfa_error(e, "FIELD_TYPE", path, "Todos os elementos devem ser strings."); return false; }
    return true;
}

/* Os nomes já foram declarados. Cada posição do conjunto guarda 0 ou 1. */
static bool parse_state_set(const Automaton *a, StateSet *set, const cJSON *list,
                            const char *prefix, const char *field, LfaError *e) {
    const cJSON *item;
    int index = 0;
    cJSON_ArrayForEach(item, list) {
        int state = automaton_find_state(a, item->valuestring);
        if (state < 0 || set->member[state]) {
            char path[192];
            snprintf(path, sizeof path, "%s.%s[%d]", prefix, field, index);
            lfa_error(e, "INVALID_REFERENCE", path, "Estado não declarado ou repetido: %s.", item->valuestring);
            return false;
        }
        set->member[state] = 1;
        ++index;
    }
    return true;
}

/* Traduz a tripla de nomes e símbolo para uma aresta indexada e valida suas referências. */
static bool parse_transition(Automaton *a, const cJSON *tuple, const char *path, LfaError *e) {
    if (!strings_array(tuple, path, e) || cJSON_GetArraySize(tuple) != 3) {
        lfa_error(e, "INVALID_TRANSITION", path, "Use exatamente [origem, destino, símbolo].");
        return false;
    }
    const char *from = cJSON_GetArrayItem(tuple, 0)->valuestring;
    const char *to = cJSON_GetArrayItem(tuple, 1)->valuestring;
    const char *symbol = cJSON_GetArrayItem(tuple, 2)->valuestring;
    if (strlen(symbol) != 1) {
        lfa_error(e, "INVALID_SYMBOL", path, "A transição deve conter um único símbolo.");
        return false;
    }
    int origin = automaton_find_state(a, from);
    if (origin < 0) {
        lfa_error(e, "INVALID_TRANSITION", path, "Estado de origem não declarado: %s.", from);
        return false;
    }
    int destination = automaton_find_state(a, to);
    if (destination < 0) {
        lfa_error(e, "INVALID_TRANSITION", path, "Estado de destino não declarado: %s.", to);
        return false;
    }
    /* O motor deduplica arestas em operações. Na importação, repetição é erro. */
    int old_count = a->edge_count;
    if (!automaton_add_edge(a, origin, destination, symbol[0], e)) {
        snprintf(e->path, sizeof e->path, "%s", path);
        return false;
    }
    if (old_count == a->edge_count) {
        lfa_error(e, "DUPLICATE_TRANSITION", path, "Transição duplicada.");
        return false;
    }
    return true;
}

/* Monta um Automaton a partir de uma definição JSON, criando estados antes das transições. */
static Automaton *parse_automaton(const cJSON *node, const char *prefix, LfaError *e) {
    if (!cJSON_IsObject(node)) { lfa_error(e, "FIELD_TYPE", prefix, "O autômato deve ser um objeto."); return NULL; }
    enum { ALPHABET, STATES, INITIALS, FINALS, TRANSITIONS, FIELD_COUNT };
    const char *fields[FIELD_COUNT] = {
        [ALPHABET] = "alfabeto", [STATES] = "estados", [INITIALS] = "estados-iniciais",
        [FINALS] = "estados-finais", [TRANSITIONS] = "transicoes"
    };
    const cJSON *parts[FIELD_COUNT];
    char path[192];
    for (int i = 0; i < FIELD_COUNT; ++i) {
        parts[i] = cJSON_GetObjectItemCaseSensitive(node, fields[i]);
        snprintf(path, sizeof path, "%s.%s", prefix, fields[i]);
        if (!parts[i]) { lfa_error(e, "MISSING_FIELD", path, "Campo obrigatório ausente."); return NULL; }
        if (i != TRANSITIONS && !strings_array(parts[i], path, e)) return NULL;
        if (i == TRANSITIONS && !cJSON_IsArray(parts[i])) { lfa_error(e, "FIELD_TYPE", path, "Transições devem ser uma lista."); return NULL; }
    }
    /* Cada campo é buscado pelo nome: a ordem das chaves no objeto é livre. */
    const cJSON *item;
    cJSON_ArrayForEach(item, node) {
        bool known = !strcmp(item->string, "descricao");
        for (int i = 0; i < FIELD_COUNT; ++i) if (!strcmp(item->string, fields[i])) known = true;
        if (!known) { lfa_error(e, "UNKNOWN_FIELD", prefix, "Campo desconhecido: %s.", item->string); return NULL; }
    }
    /* descricao é opcional, mas quando presente precisa ser texto. */
    const cJSON *description = cJSON_GetObjectItemCaseSensitive(node, "descricao");
    if (description && !cJSON_IsString(description)) {
        snprintf(path, sizeof path, "%s.descricao", prefix);
        lfa_error(e, "FIELD_TYPE", path, "A descrição deve ser um texto."); return NULL;
    }
    if (!cJSON_GetArraySize(parts[STATES]) || !cJSON_GetArraySize(parts[INITIALS])) { lfa_error(e, "EMPTY_SET", prefix, "É necessário ao menos um estado e um estado inicial."); return NULL; }
    Automaton *a = automaton_new(e);
    if (!a) return NULL;
    if (description && !automaton_set_description(a, description->valuestring, e)) goto fail;
    /* Registra os símbolos e nomes primeiro. As referências usam os índices já validados. */
    int index = 0;
    cJSON_ArrayForEach(item, parts[ALPHABET]) {
        snprintf(path, sizeof path, "%s.alfabeto[%d]", prefix, index++);
        if (strlen(item->valuestring) != 1 || automaton_symbol_index(a, item->valuestring[0]) >= 0) { lfa_error(e, "INVALID_SYMBOL", path, "Informe um caractere por símbolo, sem duplicatas."); goto fail; }
        if (!automaton_add_symbol(a, item->valuestring[0], e)) { snprintf(e->path, sizeof e->path, "%s", path); goto fail; }
    }
    index = 0;
    cJSON_ArrayForEach(item, parts[STATES]) {
        snprintf(path, sizeof path, "%s.estados[%d]", prefix, index++);
        for (const unsigned char *p = (const unsigned char *)item->valuestring; *p; ++p) if (*p < 32 || *p == 127) { lfa_error(e, "INVALID_STATE", path, "Nomes de estados não podem conter caracteres de controle."); goto fail; }
        if (automaton_add_state(a, item->valuestring, NULL, e) < 0) { snprintf(e->path, sizeof e->path, "%s", path); goto fail; }
    }
    if (!parse_state_set(a, &a->initial, parts[INITIALS], prefix, fields[INITIALS], e)) goto fail;
    if (!parse_state_set(a, &a->final, parts[FINALS], prefix, fields[FINALS], e)) goto fail;

    index = 0;
    cJSON_ArrayForEach(item, parts[TRANSITIONS]) {
        snprintf(path, sizeof path, "%s.transicoes[%d]", prefix, index++);
        if (!parse_transition(a, item, path, e)) goto fail;
    }
    return a;
fail: automaton_free(a); return NULL;
}
bool json_import(const cJSON *root, Automaton **a, Automaton **b, LfaError *e) {
    *a = NULL; *b = NULL;
    if (!cJSON_IsObject(root) || !cJSON_HasObjectItem(root, "automato1")) {
        lfa_error(e, "MISSING_AUTOMATON", "automato1", "O objeto raiz deve conter automato1 e, opcionalmente, automato2.");
        return false;
    }
    const cJSON *child;
    cJSON_ArrayForEach(child, root) {
        if (!strcmp(child->string, "automato1") || !strcmp(child->string, "automato2")) continue;
        if (!strcmp(child->string, "descricao")) {
            lfa_error(e, "UNKNOWN_FIELD", "descricao", "A descricao fica dentro de cada autômato (automato1.descricao, automato2.descricao), não na raiz.");
            return false;
        }
        lfa_error(e, "UNKNOWN_FIELD", child->string, "Campos permitidos na raiz: automato1 e automato2.");
        return false;
    }
    *a = parse_automaton(cJSON_GetObjectItemCaseSensitive(root, "automato1"), "automato1", e);
    if (!*a) return false;
    /* O segundo autômato é opcional, mas se for inválido a importação toda falha. */
    const cJSON *second = cJSON_GetObjectItemCaseSensitive(root, "automato2");
    if (second) {
        *b = parse_automaton(second, "automato2", e);
        if (!*b) { automaton_free(*a); *a = NULL; return false; }
    }
    return true;
}
/* Converte as posições marcadas do conjunto nos IDs enviados no rastro. */
static cJSON *set_json(const StateSet *set) {
    cJSON *array = cJSON_CreateArray();
    for (int q = 0; q < LFA_MAX_STATES; ++q) if (set->member[q]) cJSON_AddItemToArray(array, cJSON_CreateNumber(q));
    return array;
}
cJSON *json_definition(const Automaton *a) {
    /* Exportação volta a usar nomes de estados; os IDs numéricos são internos. */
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
    /* Mesma ordem do enunciado: a descrição vem ao final de cada autômato. */
    if (a->description) cJSON_AddStringToObject(root, "descricao", a->description);
    return root;
}
/* definition é reimportável. Os arrays extras dão índices estáveis para grafo e rastro. */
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
    /* Guarda cópias em JSON, para que os índices sobrevivam à troca de um autômato. */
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
/* Expõe o mesmo código, caminho e mensagem de erro às duas interfaces. */
cJSON *json_error(const LfaError *e) {
    cJSON *root = cJSON_CreateObject(); cJSON_AddStringToObject(root, "code", e->code); cJSON_AddStringToObject(root, "message", e->message); cJSON_AddStringToObject(root, "path", e->path); return root;
}
char *app_read_file(const char *path, LfaError *e) {
    /* Modo binário preserva CR/LF e permite encontrar NUL antes de tratar como texto. */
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
    return data;
}
/* Grava os bytes do JSON e verifica a escrita e o fechamento do arquivo. */
bool app_write_file(const char *path, const char *data, LfaError *e) {
    FILE *file = fopen(path, "wb");
    if (!file) { lfa_error(e, "FILE_WRITE", path, "Não foi possível criar o arquivo."); return false; }
    size_t len = strlen(data), written = fwrite(data, 1, len, file); int closed = fclose(file);
    if (written != len || closed) { lfa_error(e, "FILE_WRITE", path, "Falha ao gravar o arquivo."); return false; }
    return true;
}
