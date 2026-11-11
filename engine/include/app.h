#ifndef LFA_APP_H
#define LFA_APP_H
#include "lfa.h"
#include "cJSON.h"

void json_memory_begin(void);
bool json_memory_failed(void);
bool json_add_object(cJSON *, const char *, cJSON *);
bool json_add_array(cJSON *, cJSON *);
/* Ao falhar a inserção, o filho também é descartado; nenhuma árvore órfã. */
#define cJSON_AddItemToObject(parent, key, item) json_add_object(parent, key, item)
#define cJSON_AddItemToArray(parent, item) json_add_array(parent, item)

typedef struct {
    Automaton *slots[3];
    Automaton *originals[2];
    cJSON *last_trace;
    unsigned revision;
} Workspace;

bool json_import(const cJSON *, Automaton **, Automaton **, LfaError *);
cJSON *json_definition(const Automaton *);
cJSON *json_view(const Automaton *);
cJSON *json_trace(const Trace *, const Automaton *, const Automaton *, const Automaton *, const char *);
cJSON *json_error(const LfaError *);
cJSON *json_parse(const char *, LfaError *);
void workspace_free(Workspace *);
char *app_request(Workspace *, const char *method, const char *path, const char *body, int *status);
char *app_read_file(const char *, LfaError *);
bool app_write_file(const char *, const char *, LfaError *);
#endif
