#include "app.h"
#include "civetweb.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t running = 1;
typedef struct { Workspace workspace; char host[64], localhost[64]; } HttpState;
static void stop_server(int sig) { (void)sig; running = 0; }
/* Escreve a resposta JSON do motor na conexão usando o status da aplicação. */
static int send_json(struct mg_connection *connection, int status, const char *response) {
    size_t length = strlen(response);
    mg_printf(connection, "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %lu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", status, status < 400 ? "OK" : "Error", (unsigned long)length);
    mg_write(connection, response, length);
    return status;
}
/* Monta a resposta quando a requisição falha na camada HTTP, antes de chegar ao motor. */
static int transport_error(struct mg_connection *connection, int status, const char *code, const char *message) {
    /* Falhas antes de app_request seguem o mesmo formato de erro da aplicação. */
    LfaError error = {0};
    lfa_error(&error, code, "", "%s", message);
    json_memory_begin();
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "ok", false);
    cJSON_AddItemToObject(response, "error", json_error(&error));
    char *text = cJSON_PrintUnformatted(response);
    cJSON_Delete(response);
    if (json_memory_failed() || !text) {
        cJSON_free(text);
        return send_json(connection, 500, "{\"ok\":false,\"error\":{\"code\":\"MEMORY\",\"message\":\"Memória insuficiente.\",\"path\":\"\"}}");
    }
    send_json(connection, status, text);
    cJSON_free(text);
    return status;
}
/* Verifica e lê a requisição HTTP, depois delega a operação para app_request. */
static int handler(struct mg_connection *connection, void *data) {
    HttpState *state = data;
    Workspace *workspace = &state->workspace;
    const struct mg_request_info *request = mg_get_request_info(connection);
    const char *origin = mg_get_header(connection, "Origin");
    /* A interface usa mesma origem (ou proxy Vite). Rejeita comandos de páginas externas. */
    const char *host = mg_get_header(connection, "Host");
    if (!host || (strcmp(host, state->host) && strcmp(host, state->localhost))) return transport_error(connection, 403, "INVALID_HOST", "Host deve ser o endereço local do laboratório.");
    char expected[256]; snprintf(expected, sizeof expected, "http://%s", host ? host : "");
    if (origin && strcmp(origin, expected)) return transport_error(connection, 403, "INVALID_ORIGIN", "Origem não permitida.");
    if (request->content_length < 0 && strcmp(request->request_method, "GET") && strcmp(request->request_method, "HEAD")) return transport_error(connection, 411, "MISSING_LENGTH", "Informe Content-Length.");
    if (request->content_length > LFA_MAX_BODY) return transport_error(connection, 413, "BODY_LIMIT", "Requisição excede 2 MiB.");
    size_t length = request->content_length > 0 ? (size_t)request->content_length : 0;
    char *body = malloc(length + 1);
    if (!body) return transport_error(connection, 500, "MEMORY", "Memória insuficiente.");
    size_t received = 0;
    /* mg_read pode entregar só parte do corpo em cada chamada. */
    while (received < length) {
        int read = mg_read(connection, body + received, length - received);
        if (read <= 0) { free(body); return transport_error(connection, 400, "INCOMPLETE_BODY", "Corpo incompleto."); }
        received += (size_t)read;
    }
    body[length] = 0;
    if (memchr(body, 0, length)) { free(body); return transport_error(connection, 400, "INVALID_JSON", "Byte NUL não permitido no JSON."); }
    fprintf(stderr, "[HTTP] %s %s | %u bytes\n", request->request_method, request->local_uri, (unsigned)length);
    int status;
    /* CivetWeb cuida do transporte. A aplicação recebe método, rota e texto. */
    char *response = app_request(workspace, request->request_method, request->local_uri, body, &status); free(body);
    if (!response) return transport_error(connection, 500, "MEMORY", "Memória insuficiente.");
    send_json(connection, status, response);
    cJSON_free(response);
    return status;
}
/* Configura o servidor local, serve o frontend e mantém a sessão até o encerramento. */
int main(int argc, char **argv) {
    const char *port = "8080", *web = "frontend/dist";
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--server")) continue;
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = argv[++i];
        else if (!strcmp(argv[i], "--web") && i + 1 < argc) web = argv[++i];
        else if (!strcmp(argv[i], "--max-states")) {
            LfaError error = {0};
            if (!lfa_configure_state_limit(i + 1 < argc ? argv[++i] : NULL, &error)) { fprintf(stderr, "%s\n", error.message); return 1; }
        } else {
            bool help = !strcmp(argv[i], "--help") || !strcmp(argv[i], "-h");
            fprintf(help ? stdout : stderr, "Uso: automatos-web [--server] [--port 8080] [--web frontend/dist] [--max-states N]\n"
                    "N: 1 a %d (padrão: %d).\n", LFA_MAX_STATES, LFA_DEFAULT_STATES);
            return help ? 0 : 1;
        }
    }
    char *end; long number = strtol(port, &end, 10);
    if (!*port || *end || number < 1 || number > 65535) { fprintf(stderr, "Porta inválida.\n"); return 1; }
    char binding[64]; snprintf(binding, sizeof binding, "127.0.0.1:%ld", number);
    /* Um worker serializa todos os acessos: nenhum mutex/biblioteca extra no motor. */
    const char *options[] = {"listening_ports", binding, "document_root", web, "num_threads", "1", "enable_directory_listing", "no", "request_timeout_ms", "10000", NULL};
    HttpState state = {0};
    snprintf(state.host, sizeof state.host, "127.0.0.1:%ld", number);
    snprintf(state.localhost, sizeof state.localhost, "localhost:%ld", number);
    mg_init_library(0);
    struct mg_context *context = mg_start(NULL, NULL, options);
    if (!context) { fprintf(stderr, "Não foi possível iniciar o servidor em %s.\n", binding); mg_exit_library(); return 1; }
    /* A API passa pelo handler; os outros arquivos vêm do document_root. */
    mg_set_request_handler(context, "/api", handler, &state);
    signal(SIGINT, stop_server); signal(SIGTERM, stop_server);
    printf("Laboratório LFA: http://%s\nInterface: %s\nLimite por autômato: %d estados.\nEnter ou Ctrl+C para encerrar. Mantenha stdin aberto ao iniciar em segundo plano.\n", binding, web, lfa_state_limit()); fflush(stdout);
    /* Espera bloqueante da biblioteca padrão; sem Sleep, pthread ou laço ocupado. */
    while (running) { int c = getchar(); if (c == '\n' || c == EOF) break; }
    mg_stop(context); workspace_free(&state.workspace); mg_exit_library(); return 0;
}
