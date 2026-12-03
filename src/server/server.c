#include "server.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#include "maildir/maildir.h"

//
// Created by escha on 30.12.2024.
//

/*---------Server---------*/
#define SERVER_CAPABILITIES "CAPABILITY IMAP4rev1"
#define SERVER_GREET_MESSAGE "* OK [%s] IMAP/POP3 ready - server1"
#define SERVER_USERNAME "+ VXNlcm5hbWU6"
#define SERVER_PASSWORD "+ UGFzc3dvcmQ6"
#define SERVER_LOGIN_OK SV_FMT" OK [%s] logged in"
#define SERVER_COMMAND_COMPLETED SV_FMT" OK %s%s completed"
#define SERVER_LOGOUT "* BYE IMAP4rev1 server terminating connection\r\n%s OK LOGOUT completed"

/*---------Server:Error-Codes---------*/
#define SERVER_COMMAND_ERROR SV_FMT" BAD [%s] not allowed in current state"
#define SERVER_SYNTAX_ERROR SV_FMT" BAD Syntax error in [%s] command"
#define SERVER_NOT_IMPLEMENTED_ERROR SV_FMT" BAD %s not implemented"
#define SERVER_UNSUCCESSFUL_ERROR SV_FMT" NO %s failed"

/*---------Client---------*/
#define CLIENT_LOGIN "LOGIN"
#define CLIENT_AUTH_LOGIN "AUTHENTICATE LOGIN"
#define CLIENT_LOGOUT "LOGOUT"
#define CLIENT_CAPABILITY "CAPABILITY"
#define CLIENT_LIST "LIST"
#define CLIENT_STORE "STORE"
#define CLIENT_FIND "FIND"
#define CLIENT_SEARCH "SEARCH"
#define CLIENT_FETCH "FETCH"
#define CLIENT_SELECT "SELECT"
#define CLIENT_EXPUNGE "EXPUNGE"
#define CLIENT_CREATE "CREATE"

/*---------Server:Internal---------*/
static pthread_t server_thread_id;

enum {
    QUEUE_SIZE = 5,
};

static int send_greet(const Session *session)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, SERVER_GREET_MESSAGE, SERVER_CAPABILITIES);
    if (send_response(session, sv_from_cstr(buffer)) < 0) return -1;

    return 0;
}

static int send_capabilities(const Session *session, char *tok[MAX_TOK])
{
    (void) session;
    (void) tok;
    /* TODO
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, "%s %s * %s", tok[0], tok[1], SERVER_CAPABILITIES);
    if (send_response(session, sv_from_cstr(buffer)) < 0) return -1;
    */

    return 0;
}

int send_response(const Session *session, StringView response)
{
    if (send(session->sock, response.str, response.len, 0) < 0)
    {
        perror("send");
        return -1;
    }
    if (send(session->sock, "\r\n", 2, 0) < 0)
    {
        perror("send");
        return -2;
    }
    return 0;
}

// TODO convert to string view formating
static int send_syntax_error(const Session *session, const char *command)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, SERVER_SYNTAX_ERROR, SV_ARG(session->current_tag_), command);
    // if (send_response(session, sv_from_cstr(buffer)) < 0) return -1;

    return 0;
}

static int send_error_not_privileged(const Session *session, const char *command)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, SERVER_COMMAND_ERROR, SV_ARG(session->current_tag_), command);
    // if (send_response(session, sv_from_cstr(buffer)) < 0) return -1;

    return 0;
}

static int send_error_not_implemented(const Session *session, const char *command)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, SERVER_NOT_IMPLEMENTED_ERROR, SV_ARG(session->current_tag_), command);
    // if (send_response(session, sv_from_cstr(buffer)) < 0) return -1;

    return 0;
}

static int send_unsuccessful_error(const Session *session, const char *command)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, SERVER_UNSUCCESSFUL_ERROR, SV_ARG(session->current_tag_), command);
    // if (send_response(session, sv_from_cstr(buffer)) < 0) return -1;

    return 0;
}

int complete_command(const Session *session, const char *opt_args, const char *command)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, SERVER_COMMAND_COMPLETED, SV_ARG(session->current_tag_), opt_args, command);
    // if (send_response(session, sv_from_cstr(buffer)) < 0) return -1;

    return 0;
}

static int handle_login(Session *session, char *tok[MAX_TOK])
{
    (void) session;
    (void) tok;
    /* TODO
    const char *start_username = tok[2];
    char *end_username = strstr(start_username, "@");
    if (end_username == NULL) return -1;
    *end_username = 0;
    strncpy(session->username, start_username, MAX_USER_LEN);
    session->username[MAX_USER_LEN - 1] = 0;
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, SERVER_LOGIN_OK, tok[0], SERVER_CAPABILITIES);
    if (send_response(session, sv_from_cstr(buffer)) < 0) return -2;
    */

    session->logged_in = true;

    return 0;
}

static int handle_not_logged_in_state(const char *command, Session *session, char *tok[MAX_TOK])
{
    int ret = 1;

    if (strncasecmp(command, CLIENT_CAPABILITY, sizeof(CLIENT_CAPABILITY) - 1) == 0)
    {
        ret = send_capabilities(session, tok);
    }
    else if (strncasecmp(command, CLIENT_LOGIN, sizeof(CLIENT_LOGIN) - 1) == 0)
    {
        ret = handle_login(session, tok);
    }
    else if (!session->logged_in)
    {
        // return send_error_not_privileged(session, command);
        return 0;
    }

    if (ret == 0) return 0;
    if (ret < 0)
    {
        // return send_syntax_error(session, command);
        return 0;
    }

    return ret;
}

static int handle_not_selected_state(const char *command, Session *session, char *tok[MAX_TOK])
{
    int ret = 1;

    if (strncasecmp(command, CLIENT_LOGOUT, sizeof(CLIENT_LOGOUT) - 1) == 0)
    {
        complete_command(session, "", "LOGOUT");
        shutdown(session->sock, SHUT_RDWR);
        return INT_MIN;
    }
    if (strncasecmp(command, CLIENT_SELECT, sizeof(CLIENT_SELECT) - 1) == 0)
    {
        ret = maildir_select(session, tok[2]);
    }
    else if (!session->selected)
    {
        // return send_error_not_privileged(session, command);
        return 0;
    }

    if (ret == 0) return 0;
    if (ret <= -100)
    {
        // return send_unsuccessful_error(session, command);
        return 0;
    }
    if (ret < 0)
    {
        // return send_syntax_error(session, command);
        return 0;
    }

    return ret;
}

static int handle_full_privileged_state(const char *command, const Session *session, char *tok[MAX_TOK])
{
    (void) command;
    (void) session;
    (void) tok;

    /* TODO convert to the propper tokens and better error handling

    if (strncasecmp(command, CLIENT_LIST, sizeof(CLIENT_LIST) - 1) == 0)
    {
        ret = maildir_list(session, tok[2], tok[3]);
    }
    else if (strncasecmp(command, CLIENT_FETCH, sizeof(CLIENT_FETCH) - 1) == 0)
    {
        ret = maildir_fetch(session, tok[2], tok[3]);
    }
    else if (strncasecmp(command, CLIENT_SEARCH, sizeof(CLIENT_SEARCH) - 1) == 0)
    {
        ret = maildir_search(session, tok + 2);
    }
    else if (strncasecmp(command, CLIENT_STORE, sizeof(CLIENT_STORE) - 1) == 0)
    {
        ret = maildir_store(session, tok[2], tok[3], tok[4]);
    }
    else if (strncasecmp(command, CLIENT_EXPUNGE, sizeof(CLIENT_EXPUNGE) - 1) == 0)
    {
        ret = maildir_expunge(session);
    }
    else if (strncasecmp(command, CLIENT_CREATE, sizeof(CLIENT_CREATE) - 1) == 0)
    {
        ret = maildir_create(session, tok[2]);
    }
    else
    {
        if (!send_error_not_implemented(session, command)) return -2;
    }

    if (ret == 0) return 0;
    if (ret <= -100)
    {
        return send_unsuccessful_error(session, command);
    }
    if (ret < 0)
    {
        return send_syntax_error(session, command);
    }

    return ret;
    */

    return 1;
}

static int handle_input(const char *input, Session *session)
{
    (void) input;
    (void) session;

    /* TODO
    char *tok[MAX_TOK] = {NULL};
    if (tokenize_string(tok, input) != 0) return -1;

    const char *tag = tok[0];
    const char *command = tok[1];
    strncpy(session->current_tag, tag, MAX_TAG_SIZE);
    session->current_tag[MAX_TAG_SIZE - 1] = 0;

    int ret; // TODO refactor to make it more concise...
    if ((ret = handle_not_logged_in_state(command, session, tok)) <= 0) return ret;

    if ((ret = handle_not_selected_state(command, session, tok)) <= 0) return ret;

    if ((ret = handle_full_privileged_state(command, session, tok)) <= 0) return ret;
    */

    return 0;
}

static void *handle_client(void *arg)
{
    Session session;
    memcpy(&session, arg, sizeof(Session));
    free(arg);
    session.thread_id = pthread_self(); // the right way to "copy"

    if (send_greet(&session) < 0)
    {
        fprintf(stderr, "Failed to send greet");
        close(session.sock);
        return (void *)1;
    }

    for (;;)
    {
        char buffer[BUFFER_SIZE] = {0};
        if (recv(session.sock, buffer, BUFFER_SIZE, 0) < 0) // TODO timeout?
        {
            perror("Couldn't read");
            break;
        }
        if (handle_input(buffer, &session) == INT_MIN) break;
    }

    return NULL;
}

static void init_session(Session *session)
{
    memset(session, 0, sizeof(Session));
    session->timestamp = time(NULL);
}

static void *accept_incoming(void *arg)
{
    const int sock = *(int *)arg;
    free(arg);

    for (;;)
    {
        int client_sock;
        if ((client_sock = accept(sock, NULL, NULL)) == -1)
        {
            perror("Couldn't accept connection");
            continue;
        }
        Session *session = malloc(sizeof(Session));
        if (session == NULL)
        {
            perror("Couldn't allocate sock");
            continue;
        }
        init_session(session);
        session->sock = client_sock;
        if (pthread_create(&session->thread_id, NULL, handle_client, session) != 0)
        {
            time_t now_sec = time(NULL);
            int64_t unix_ts = (int64_t)now_sec;
            fprintf(stderr, "ERROR [%" PRId64 "]: could not create user thread\n", unix_ts);
            close(session->sock);
            free(session);
            continue;
        }
        pthread_detach(session->thread_id);
    }

    return (void *)-1;
}

static void init_server(const ServerConfig config)
{
    const int sock = socket(AF_INET, SOCK_STREAM, 0);
    assertmsg(sock != -1, strerror(errno));

    const int reuse = 1;
    const int opt_ok = setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    assertmsg(opt_ok != -1, strerror(errno));

    const struct sockaddr_in server_addr = {
        .sin_family = AF_INET, .sin_port = htons(config.port), .sin_addr.s_addr = htonl(config.address.ip_address)};

    const int bind_ok = bind(sock, (const struct sockaddr *)&server_addr, sizeof(server_addr));
    assertmsg(bind_ok != -1, strerror(errno));

    const int listen_ok = listen(sock, QUEUE_SIZE);
    assertmsg(listen_ok != -1, strerror(errno));

    int *sock_ptr = malloc(sizeof(*sock_ptr));
    assertmsg(sock_ptr != NULL, strerror(errno));
    *sock_ptr = sock;

    const int thread_err = pthread_create(&server_thread_id, NULL, accept_incoming, sock_ptr);
    assertmsg(thread_err == 0, strerror(thread_err));
}

void start_server(const ServerConfig config)
{
    init_server(config);

    (void) handle_full_privileged_state;
    (void) handle_not_selected_state;
    (void) handle_not_logged_in_state;

    puts("Press ENTER to exit!");
    getchar();
    exit(0);
}

void cleanup_server(void)
{
    if (!server_thread_id) return;
    if (pthread_cancel(server_thread_id) != 0)
    {
        fprintf(stderr, "Couldn't cancel server thread\n");
        return;
    }
    if (pthread_join(server_thread_id, NULL) != 0)
    {
        fprintf(stderr, "Couldn't join server thread\n");
    }
}
