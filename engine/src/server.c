#include "app.h"
#include "civetweb.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t running = 1;
typedef struct { Workspace workspace; char host[64], localhost[64]; } HttpState;
static void stop_server(int sig) { (void)sig; running = 0; }
static int handler(struct mg_connection *connection, void *data) {
    HttpState *state = data;
    Workspace *workspace = &state->workspace;
    const struct mg_request_info *request = mg_get_request_info(connection);
    const char *origin = mg_get_header(connection, "Origin");
    /* A interface usa mesma origem (ou proxy Vite). Rejeita comandos de páginas externas. */
    const char *host = mg_get_header(connection, "Host");
    if (!host || (strcmp(host, state->host) && strcmp(host, state->localhost))) { mg_send_http_error(connection, 403, "Host deve ser o endereço local do laboratório."); return 403; }
    char expected[256]; snprintf(expected, sizeof expected, "http://%s", host ? host : "");
    if (origin && strcmp(origin, expected)) { mg_send_http_error(connection, 403, "Origem não permitida."); return 403; }
    if (request->content_length < 0 && strcmp(request->request_method, "GET") && strcmp(request->request_method, "HEAD")) { mg_send_http_error(connection, 411, "Informe Content-Length."); return 411; }
    if (request->content_length > LFA_MAX_BODY) { mg_send_http_error(connection, 413, "Limite: 2 MiB."); return 413; }
    size_t length = request->content_length > 0 ? (size_t)request->content_length : 0;
    char *body = malloc(length + 1);
    if (!body) { mg_send_http_error(connection, 500, "Memória insuficiente."); return 500; }
    size_t received = 0;
    while (received < length) {
        int read = mg_read(connection, body + received, length - received);
        if (read <= 0) { free(body); mg_send_http_error(connection, 400, "Corpo incompleto."); return 400; }
        received += (size_t)read;
    }
    body[length] = 0;
    if (memchr(body, 0, length)) { free(body); mg_send_http_error(connection, 400, "Byte NUL não permitido."); return 400; }
    fprintf(stderr, "[HTTP] %s %s | %u bytes\n", request->request_method, request->local_uri, (unsigned)length);
    int status;
    char *response = app_request(workspace, request->request_method, request->local_uri, body, &status); free(body);
    if (!response) { mg_send_http_error(connection, 500, "Memória insuficiente."); return 500; }
    mg_printf(connection, "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %lu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", status, status < 400 ? "OK" : "Error", (unsigned long)strlen(response));
    mg_write(connection, response, strlen(response)); cJSON_free(response); return status;
}
int main(int argc, char **argv) {
    const char *port = "8080", *web = "frontend/dist";
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--server")) continue;
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = argv[++i];
        else if (!strcmp(argv[i], "--web") && i + 1 < argc) web = argv[++i];
        else { fprintf(stderr, "Uso: automatos-web [--server] [--port 8080] [--web frontend/dist]\n"); return 1; }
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
    mg_set_request_handler(context, "/api", handler, &state);
    signal(SIGINT, stop_server); signal(SIGTERM, stop_server);
    printf("Laboratório LFA: http://%s\nInterface: %s\nEnter ou Ctrl+C para encerrar. Mantenha stdin aberto ao iniciar em segundo plano.\n", binding, web); fflush(stdout);
    /* Espera bloqueante da biblioteca padrão; sem Sleep, pthread ou laço ocupado. */
    while (running) { int c = getchar(); if (c == '\n' || c == EOF) break; }
    mg_stop(context); workspace_free(&state.workspace); mg_exit_library(); return 0;
}
