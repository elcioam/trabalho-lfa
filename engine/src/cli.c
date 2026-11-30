#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lê exatamente uma linha. Mesmo inválida, ela não consome o próximo comando.
 * Não usamos strlen na entrada bruta: um byte NUL ocultaria o restante da linha. */
static bool input(const char *prompt, char *out, size_t cap) {
    printf("%s", prompt);
    fflush(stdout);
    size_t length = 0;
    bool nul = false, too_long = false;
    int ch;
    while ((ch = getchar()) != EOF && ch != '\n') {
        if (ch == 0) nul = true;
        else if (length + 1 < cap) out[length++] = (char)ch;
        else too_long = true;
    }
    if (nul || too_long) {
        out[0] = 0;
        puts(nul ? "Entrada inválida: byte NUL não permitido." : "Entrada longa demais; tente novamente.");
        return false;
    }
    if (ferror(stdin) || (ch == EOF && length == 0)) return false;
    if (length && out[length - 1] == '\r') --length;
    out[length] = 0;
    return true;
}
/* Mantém diagnósticos em uma linha mesmo quando o arquivo contém controles. */
static void diagnostic_text(const char *text) {
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        if (*p < 32 || *p == 127) fprintf(stderr, "\\u%04x", (unsigned)*p);
        else fputc(*p, stderr);
    }
}

static void report_error(const char *message, const char *field) {
    fputs("ERRO: ", stderr);
    diagnostic_text(message);
    if (*field) {
        fputs(" [", stderr);
        diagnostic_text(field);
        fputc(']', stderr);
    }
    fputc('\n', stderr);
}

/* Chama a mesma aplicação da web e consome o objeto de entrada recebido. */
static cJSON *call(Workspace *w, const char *path, cJSON *body) {
    int status; char *request = body ? cJSON_PrintUnformatted(body) : NULL;
    char *response = app_request(w, !strcmp(path, "/api/state") ? "GET" : "POST", path, request, &status);
    cJSON_free(request); cJSON_Delete(body);
    cJSON *parsed = response ? cJSON_Parse(response) : NULL; cJSON_free(response);
    if (!parsed || !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(parsed, "ok"))) {
        const cJSON *error = cJSON_GetObjectItemCaseSensitive(parsed, "error");
        const cJSON *message = cJSON_GetObjectItemCaseSensitive(error, "message"), *field = cJSON_GetObjectItemCaseSensitive(error, "path");
        report_error(cJSON_IsString(message) ? message->valuestring : "Memória insuficiente", cJSON_IsString(field) ? field->valuestring : "");
        cJSON_Delete(parsed); return NULL;
    }
    return parsed;
}
/* Lê um arquivo local e o envia à mesma rota de importação usada pela web. */
static bool load(Workspace *w, const char *path) {
    LfaError error = {0}; char *text = app_read_file(path, &error);
    if (!text) { report_error(error.message, error.path); return false; }
    cJSON *body = json_parse(text, &error); free(text);
    if (!body) { report_error(error.message, error.path); return false; }
    cJSON *response = call(w, "/api/import", body); bool ok = response != NULL; cJSON_Delete(response); return ok;
}
/* O modo --script reproduz chamadas consecutivas sobre a mesma sessão. */
static int script(Workspace *w, const char *path) {
    LfaError error = {0}; char *text = app_read_file(path, &error);
    cJSON *steps = text ? json_parse(text, &error) : NULL; free(text);
    if (!cJSON_IsArray(steps)) {
        if (*error.message) report_error(error.message, error.path);
        else fputs("Script deve ser uma lista de {path, body}.\n", stderr);
        cJSON_Delete(steps);
        return 1;
    }
    const cJSON *step; int exit_code = 0;
    cJSON_ArrayForEach(step, steps) {
        const cJSON *route = cJSON_GetObjectItemCaseSensitive(step, "path"), *body = cJSON_GetObjectItemCaseSensitive(step, "body");
        if (!cJSON_IsString(route)) {
            puts("{\"ok\":false,\"error\":{\"code\":\"FIELD_TYPE\",\"path\":\"path\",\"message\":\"Informe a rota em path como string.\"}}");
            exit_code = 1;
            continue;
        }
        char *request = body ? cJSON_PrintUnformatted(body) : NULL; int status;
        char *response = app_request(w, !strcmp(route->valuestring, "/api/state") ? "GET" : "POST", route->valuestring, request, &status);
        if (response) puts(response);
        cJSON_free(request); cJSON_free(response);
        if (status >= 400) exit_code = 1;
    }
    cJSON_Delete(steps); return exit_code;
}
/* A interface do terminal usa somente C padrão e o mesmo contrato da aplicação. */
static const char *slots[] = {"AF1", "AF2", "RESULT"};
static const char *slot_labels[] = {"AF1", "AF2", "Resultado"};
static const char *op_ids[] = {"normalize_initial", "remove_epsilon", "determinize", "complete", "minimize", "union", "intersection", "difference", "complement", "union_epsilon"};
static const char *op_labels[] = {"Unificar estados iniciais", "Remover transições vazias (lambda)", "Converter para AFD", "Completar AFD / adequar alfabeto", "Minimizar AFD", "União de AFDs", "Interseção", "Diferença (primeiro - segundo)", "Complemento", "União via lambda (gera AFN-lambda)"};

static void section(const char *title) {
    printf("\n  ------------------------------------------------------------\n  %s\n  ------------------------------------------------------------\n", title);
}
/* Mostra se um espaço está vazio e resume o autômato que ele contém. */
static void slot_line(const Workspace *w, int id, bool numbered) {
    const Automaton *a = w->slots[id];
    if (numbered) printf("  [%d] %-10s", id + 1, slot_labels[id]);
    else printf("  %-14s", slot_labels[id]);
    if (a) printf("%s%s | %d estados | %d transições\n", automaton_type(a), automaton_is_complete(a) ? " completo" : "", a->count, a->edge_count);
    else puts("não carregado");
}
/* Pede o espaço de origem ou destino. Algumas ações admitem omitir o segundo espaço. */
static int select_slot(const Workspace *w, const char *title, bool destination, bool optional) {
    /* -1 cancela o comando. -2 significa que o segundo alfabeto foi omitido. */
    char value[64];
    if (!destination && !w->slots[0] && !w->slots[1] && !w->slots[2]) {
        puts("\n  Carregue um arquivo [8] ou escolha um exemplo [11] primeiro."); return -1;
    }
    section(title);
    for (int id = 0; id < (destination ? 2 : 3); ++id) slot_line(w, id, true);
    puts("  [0] Voltar");
    if (optional) puts("  [Enter] Manter o alfabeto atual");
    for (;;) {
        if (!input("\n  Escolha: ", value, sizeof value)) { if (feof(stdin) || ferror(stdin)) return -1; continue; }
        if (!*value && optional) return -2;
        if (!strcmp(value, "0")) return -1;
        int id = -1;
        for (int i = 0; i < 3; ++i) if ((!value[1] && value[0] == '1' + i) || !strcmp(value, slots[i])) id = i;
        if (id >= 0 && id < (destination ? 2 : 3) && (destination || w->slots[id])) return id;
        puts("  Escolha um autômato disponível na lista, ou 0 para voltar.");
    }
}
/* Lê um caminho digitado para operações com arquivos do terminal. */
static bool file_path(const char *prompt, char *path, size_t size) {
    if (!input(prompt, path, size)) return false;
    size_t n = strlen(path);
    if (n >= 2 && ((path[0] == '"' && path[n-1] == '"') || (path[0] == '\'' && path[n-1] == '\''))) {
        memmove(path, path + 1, n - 2); path[n - 2] = 0;
    }
    return *path != 0;
}
/* Exibe tipo, alfabeto, estados e transições do espaço selecionado. */
static void show_automaton(const Workspace *w) {
    int id = select_slot(w, "VER AUTÔMATO", false, false); if (id < 0) return;
    const Automaton *a = w->slots[id];
    char alphabet[LFA_ALPHABET_TEXT];
    automaton_alphabet_format(a, alphabet);
    printf("\n  %s | %s%s | alfabeto = %s\n", slot_labels[id], automaton_type(a), automaton_is_complete(a) ? " completo" : "", alphabet);
    if (a->description) {
        /* Aspas e escapes mantêm quebras de linha e controles visíveis no terminal. */
        cJSON *value = cJSON_CreateString(a->description);
        char *escaped = cJSON_PrintUnformatted(value);
        if (escaped) printf("  Descrição: %s\n", escaped);
        cJSON_free(escaped);
        cJSON_Delete(value);
    }
    puts("\n  ESTADOS (* = final, -> = inicial)");
    for (int q = 0; q < a->count; ++q) printf("  %s %-16s %s  %s\n", a->initial.member[q] ? "->" : "  ", a->names[q], a->final.member[q] ? "*" : " ", a->origins[q]);
    puts("\n  TRANSIÇÕES (origem --símbolo--> destino)");
    for (int j = 0; j < a->edge_count; ++j) printf("  %-16s --%c--> %s\n", a->names[a->edges[j].from], a->edges[j].symbol, a->names[a->edges[j].to]);
    if (!a->edge_count) puts("  Nenhuma transição.");
}
/* Mostra as mensagens registradas na última execução que gerou rastro. */
static void show_trace(const Workspace *w) {
    const cJSON *events = cJSON_GetObjectItemCaseSensitive(w->last_trace, "events"), *row;
    if (!cJSON_IsArray(events) || !cJSON_GetArraySize(events)) { puts("\n  Ainda não há execução. Faça uma operação ou teste uma palavra."); return; }
    section("PASSO A PASSO DA ÚLTIMA EXECUÇÃO"); int i = 0;
    cJSON_ArrayForEach(row, events) {
        const cJSON *message = cJSON_GetObjectItemCaseSensitive(row, "message");
        if (cJSON_IsString(message)) printf("  %3d. %s\n", ++i, message->valuestring);
    }
}
/* Apresenta as opções do motor e traduz o número do menu para a operação escolhida. */
static int select_operation(void) {
    section("OPERAÇÕES");
    puts("  PREPARAR E CONVERTER");
    for (int i = 0; i < 4; ++i) printf("  [%d] %s\n", i + 1, op_labels[i]);
    puts("\n  SIMPLIFICAR E COMBINAR");
    for (int i = 4; i < 9; ++i) printf("  [%d] %s\n", i + 1, op_labels[i]);
    printf("\n  OUTRAS CONSTRUÇÕES\n  [10] %s\n", op_labels[9]);
    puts("  [0] Voltar"); char choice[64];
    for (;;) {
        if (!input("\n  Operação: ", choice, sizeof choice)) { if (feof(stdin) || ferror(stdin)) return -1; continue; }
        if (!strcmp(choice, "0")) return -1;
        for (int i = 0; i < 10; ++i) {
            char number[4];
            snprintf(number, sizeof number, "%d", i + 1);
            if (!strcmp(choice, number) || !strcmp(choice, op_ids[i])) return i;
        }
        puts("  Opção inválida. Escolha de 1 a 10, ou 0 para voltar.");
    }
}
/* Pede os operandos e envia o comando para gerar um novo Resultado. */
static void execute_operation(Workspace *w) {
    if (!w->slots[0]) { puts("\n  Importe um JSON [8] ou carregue um exemplo [11]."); return; }
    int op = select_operation(); if (op < 0) return;
    int a = select_slot(w, "AUTÔMATO DE ENTRADA", false, false); if (a < 0) return;
    int b = -2;
    /* As operações binárias pedem a segunda entrada. Completar permite omiti-la. */
    if ((op >= 5 && op <= 7) || op == 9) b = select_slot(w, "SEGUNDO OPERANDO", false, false);
    else if (op == 3) b = select_slot(w, "ALFABETO ADICIONAL (OPCIONAL)", false, true);
    if (b == -1) return;
    if (op == 7) printf("\n  Ordem: %s - %s\n", slot_labels[a], slot_labels[b]);
    cJSON *body = cJSON_CreateObject(); cJSON_AddStringToObject(body, "operation", op_ids[op]); cJSON_AddStringToObject(body, "source1", slots[a]);
    if (b >= 0) cJSON_AddStringToObject(body, "source2", slots[b]);
    cJSON *response = call(w, "/api/operation", body);
    if (response) {
        printf("\n  CONCLUÍDO: %s\n  Resultado: %d estados, %d transições.\n", op_labels[op], w->slots[2]->count, w->slots[2]->edge_count);
        puts("  [3] Testar palavra  [6] Usar resultado em AF1/AF2  [9] Ver passos");
    }
    cJSON_Delete(response);
}
/* Usa o mesmo autômato selecionado para simular uma palavra digitada ou um TXT. */
static void test_words(Workspace *w, bool from_file) {
    /* A diferença entre os dois modos está no corpo. A decisão é feita pela aplicação. */
    int id = select_slot(w, from_file ? "TESTAR ARQUIVO DE PALAVRAS" : "TESTAR PALAVRA", false, false); if (id < 0) return;
    char word[LFA_MAX_WORD + 3], path[1024];
    cJSON *body = cJSON_CreateObject(); cJSON_AddStringToObject(body, "source", slots[id]);
    if (from_file) {
        if (!file_path("  Arquivo .txt (vazio = voltar): ", path, sizeof path)) { cJSON_Delete(body); return; }
        LfaError error = {0}; char *content = app_read_file(path, &error);
        if (!content) { report_error(error.message, error.path); cJSON_Delete(body); return; }
        cJSON_AddStringToObject(body, "content", content); free(content);
    } else {
        char alphabet[LFA_ALPHABET_TEXT];
        automaton_alphabet_format(w->slots[id], alphabet);
        printf("\n  Alfabeto: %s. Enter testa a palavra vazia.\n", alphabet);
        if (!input("  Palavra: ", word, sizeof word)) { cJSON_Delete(body); return; }
        cJSON_AddStringToObject(body, "word", word);
    }
    cJSON *response = call(w, from_file ? "/api/file-test" : "/api/word-test", body);
    if (response) {
        const cJSON *result = cJSON_GetObjectItemCaseSensitive(response, "result");
        if (!from_file) {
            bool accepted = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(result, "accepted"));
            section(accepted ? "RESULTADO: ACEITA" : "RESULTADO: REJEITADA");
            printf("  Palavra: %s\n  Autômato: %s\n  %s\n", *word ? word : "(palavra vazia)", slot_labels[id], accepted ? "Pertence à linguagem." : "Não pertence à linguagem.");
            puts("  Use [9] no menu para acompanhar o passo a passo.");
        } else {
            section("RESULTADOS DO ARQUIVO");
            const cJSON *rows = cJSON_GetObjectItemCaseSensitive(result, "rows"), *row;
            cJSON_ArrayForEach(row, rows) {
                const cJSON *text = cJSON_GetObjectItemCaseSensitive(row, "word");
                bool valid = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(row, "valid"));
                bool accepted = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(row, "accepted"));
                const char *outcome = valid ? (accepted ? "ACEITA" : "REJEITADA") : "INVÁLIDA";
                /* Escapa controles de linhas inválidas para não alterar a saída do console. */
                char *escaped = valid ? NULL : cJSON_PrintUnformatted(text);
                const char *display = valid ? (*text->valuestring ? text->valuestring : "(palavra vazia)")
                                            : (escaped ? escaped : "(palavra não exibida)");
                printf("  Linha %-4d %-12s %s\n", cJSON_GetObjectItemCaseSensitive(row, "line")->valueint, outcome, display);
                cJSON_free(escaped);
                const cJSON *error = cJSON_GetObjectItemCaseSensitive(row, "error"), *message = cJSON_GetObjectItemCaseSensitive(error, "message");
                if (cJSON_IsString(message)) printf("             %s\n", message->valuestring);
            }
            printf("\n  Total: %d | Aceitas: %d | Rejeitadas: %d | Inválidas: %d\n", cJSON_GetObjectItemCaseSensitive(result, "total")->valueint, cJSON_GetObjectItemCaseSensitive(result, "accepted")->valueint, cJSON_GetObjectItemCaseSensitive(result, "rejected")->valueint, cJSON_GetObjectItemCaseSensitive(result, "invalid")->valueint);
        }
    }
    cJSON_Delete(response);
}
/* Recebe os JSONs preparados pela aplicação e grava cada arquivo no caminho escolhido. */
static void export_automaton(Workspace *w) {
    /* A aplicação devolve o JSON pronto. Aqui só escolhemos e escrevemos no caminho local. */
    int id = select_slot(w, "EXPORTAR JSON", false, false); if (id < 0) return;
    char path[1024]; if (!file_path("  Salvar em (vazio = voltar): ", path, sizeof path)) return;
    cJSON *body = cJSON_CreateObject(), *sources = cJSON_CreateArray();
    cJSON_AddItemToArray(sources, cJSON_CreateString(slots[id])); cJSON_AddItemToObject(body, "sources", sources);
    cJSON *response = call(w, "/api/export", body);
    if (response) {
        const cJSON *files = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(response, "result"), "files");
        const cJSON *content = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(files, 0), "content"); LfaError error = {0};
        if (cJSON_IsString(content) && app_write_file(path, content->valuestring, &error)) printf("\n  Exportação concluída: %s\n", path);
        else report_error(error.message, error.path);
    }
    cJSON_Delete(response);
}
/* Importa um exemplo incluído no projeto com o mesmo fluxo dos demais arquivos. */
static void example(Workspace *w) {
    const char *files[] = {"cadeia.json", "minimizavel.json", "pares.json", "alfabetos_diferentes.json"};
    section("EXEMPLOS PRONTOS");
    puts("  [1] Conversões: AFN-lambda com múltiplos iniciais\n  [2] Minimização: estados equivalentes\n  [3] Dois AFDs: paridade e termina em b\n  [4] Alfabetos diferentes: a* e b*\n  [0] Voltar");
    char choice[16]; if (!input("\n  Exemplo: ", choice, sizeof choice)) return;
    if (!strcmp(choice, "0")) return;
    if (strlen(choice) != 1 || choice[0] < '1' || choice[0] > '4') { puts("  Opção inválida."); return; }
    const char *prefixes[] = {"examples", "../examples", "../../examples"}; char path[1024];
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof path, "%s/%s", prefixes[i], files[choice[0]-'1']); FILE *file = fopen(path, "rb");
        if (file) { fclose(file); if (load(w, path)) puts("\n  Exemplo carregado. Use [2] para operar ou [3] para testar."); return; }
    }
    puts("  Pasta de exemplos não encontrada. Use [8] para informar o caminho do JSON.");
}
/* Resume a sessão e mostra os atalhos disponíveis no terminal. */
static void main_menu(const Workspace *w, bool verbose) {
    section("AUTÔMATOS FINITOS  /  MENU PRINCIPAL");
    for (int i = 0; i < 3; ++i) slot_line(w, i, false);
    puts("\n  EXPLORAR                         ARQUIVOS E SESSÃO\n  [1] Ver autômato                 [5] Exportar JSON\n  [2] Fazer operação               [6] Usar resultado em AF1/AF2\n  [3] Testar palavra               [7] Restaurar original\n  [4] Testar arquivo .txt          [8] Importar JSON\n  [9] Ver passo a passo            [11] Carregar exemplo");
    printf("\n  [10] Logs detalhados: %s\n  [0] Sair\n", verbose ? "LIGADOS" : "DESLIGADOS");
}
/* Inicia a sessão local, escolhe entre menu e roteiro e libera a sessão ao encerrar. */
int main(int argc, char **argv) {
    Workspace w = {0}; const char *initial = NULL, *script_path = NULL; bool verbose = false;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--verbose")) verbose = true;
        else if (!strcmp(argv[i], "--cli")) { if (i + 1 < argc && strncmp(argv[i+1], "--", 2)) initial = argv[++i]; }
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) script_path = argv[++i];
        else if (!strcmp(argv[i], "--max-states")) {
            LfaError error = {0};
            if (!lfa_configure_state_limit(i + 1 < argc ? argv[++i] : NULL, &error)) { fprintf(stderr, "%s\n", error.message); return 1; }
        } else {
            bool help = !strcmp(argv[i], "--help") || !strcmp(argv[i], "-h");
            fprintf(help ? stdout : stderr, "Uso: automatos-cli [--cli [entrada.json]] [--verbose] [--max-states N]\n"
                    "     automatos-cli --script roteiro.json [--max-states N]\n"
                    "N: 1 a %d (padrão: %d).\n", LFA_MAX_STATES, LFA_DEFAULT_STATES);
            return help ? 0 : 1;
        }
    }
    if (initial && script_path) { fputs("Escolha --cli ou --script.\n", stderr); return 1; }
    lfa_logging(verbose);
    if (script_path) { int code = script(&w, script_path); workspace_free(&w); return code; }
    if (initial && !load(&w, initial)) { workspace_free(&w); return 1; }
    printf("\n  Bem-vindo ao simulador de autômatos.\n  Escolha pelo número. Os algoritmos são executados em C.\n  Limite por autômato: %d estados.\n", lfa_state_limit());
    if (!initial) puts("  Para começar: [11] exemplo pronto ou [8] importar JSON.");
    char option[32], path[1024];
    for (;;) {
        main_menu(&w, verbose);
        if (!input("\n  Escolha uma opção: ", option, sizeof option)) { if (feof(stdin) || ferror(stdin)) break; continue; }
        if (!strcmp(option, "0")) break;
        if (!strcmp(option, "1")) show_automaton(&w);
        else if (!strcmp(option, "2")) execute_operation(&w);
        else if (!strcmp(option, "3") || !strcmp(option, "4")) test_words(&w, !strcmp(option, "4"));
        else if (!strcmp(option, "5")) export_automaton(&w);
        else if (!strcmp(option, "6") || !strcmp(option, "7")) {
            if (!strcmp(option, "6") && !w.slots[2]) { puts("\n  Faça uma operação para criar um resultado primeiro."); continue; }
            int target = select_slot(&w, !strcmp(option, "6") ? "COPIAR RESULTADO PARA" : "RESTAURAR ORIGINAL", true, false); if (target < 0) continue;
            cJSON *body = cJSON_CreateObject(); cJSON_AddStringToObject(body, "target", slots[target]);
            cJSON *response = call(&w, !strcmp(option, "6") ? "/api/promote" : "/api/restore", body);
            if (response) printf("\n  %s atualizado.\n", slot_labels[target]);
            cJSON_Delete(response);
        }
        else if (!strcmp(option, "8")) { if (file_path("  Arquivo JSON (vazio = voltar): ", path, sizeof path) && load(&w, path)) puts("\n  Importação concluída."); }
        else if (!strcmp(option, "9")) show_trace(&w);
        else if (!strcmp(option, "10")) { verbose = !verbose; lfa_logging(verbose); }
        else if (!strcmp(option, "11")) example(&w);
        else puts("\n  Opção inválida. Escolha um dos números do menu.");
    }
    workspace_free(&w); puts("\n  Sessão encerrada. Até a próxima.\n"); return 0;
}
