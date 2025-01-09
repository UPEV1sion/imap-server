#include "server.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>

#include "../helper/helper.h"

//
// Created by escha on 30.12.2024.
//

/*---------Server---------*/
#define SERVER_CAPABILITIES "CAPABILITY IMAP4rev1 LITERAL+ SASL-IR LOGIN-" \
                    "REFERRALS ID ENABLE IDLE AUTH=PLAIN AUTH=LOGIN"
#define SERVER_GREET_MESSAGE "* OK [%s] IMAP/POP3 ready - server1"
#define SERVER_USERNAME "+ VXNlcm5hbWU6"
#define SERVER_PASSWORD "+ UGFzc3dvcmQ6"
#define SERVER_LOGIN_OK "%s OK [%s] logged in"
#define SERVER_LOGOUT "* BYE IMAP4rev1 server terminating connection\r\n%s OK LOGOUT completed"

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

enum
{
    MAX_TOK = 100,
    QUEUE_SIZE  = 5,
    BUFFER_SIZE = 1024
};

static int send_greet(int);
static int send_capabilities(char *[MAX_TOK], int);
static int send_response(int, const char *);
static int send_logout(int, const char *);

static int send_greet(const int sock)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, SERVER_GREET_MESSAGE, SERVER_CAPABILITIES);
    if (send_response(sock, buffer) < 0) return -1;

    return 0;
}

static int send_capabilities(char *tok[MAX_TOK], const int sock)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, "%s %s * %s", tok[0], tok[1], SERVER_CAPABILITIES);
    if (send_response(sock, buffer) < 0)
    {
        return -1;
    }

    return 0;
}

static int send_response(const int sock, const char *response)
{
    if (send(sock, response, strlen(response), 0) < 0)
    {
        perror("send");
        return -1;
    }
    if (send(sock, "\r\n", 2, 0) < 0)
    {
        perror("send");
        return -2;
    }
    return 0;
}

static int send_logout(const int sock, const char *username)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, SERVER_LOGOUT, username);
    if (send_response(sock, buffer) < 0) return -1;

    return 0;
}
//
// static int handle_auth_login(const int sock, const char *username)
// {
//     if (send_response(sock, SERVER_USERNAME) < 0)
//     {
//         return -1;
//     }
//     char buffer[BUFFER_SIZE];
//     if (recv(sock, buffer, sizeof(buffer), 0) < 0)
//     {
//         perror("recv");
//         return -2;
//     }
//
//     char *term = strstr(buffer, "\r\n");
//     if (term == NULL)
//     {
//         return -3;
//     }
//     *term = 0;
//
//     char decoded_mail[BUFFER_SIZE];
//     int mail_len;
//     if ((mail_len = EVP_DecodeBlock(decoded_mail, buffer, (int) strlen(buffer))) < 0) //TODO OK?
//     {
//         fprintf(stderr, "Base64 decode failed!");
//         return -4;
//     }
//     decoded_mail[mail_len] = 0;
//     puts(decoded_mail);
//
//     //TODO validate
//     if (send_response(sock, SERVER_PASSWORD) < 0)
//     {
//         return -5;
//     }
//     if (recv(sock, buffer, sizeof(buffer), 0) < 0)
//     {
//         perror("recv");
//         return -6;
//     }
//     term = strstr(buffer, "\r\n");
//     if (term == NULL)
//     {
//         return -7;
//     }
//     *term = 0;
//
//     char decoded_pass[BUFFER_SIZE];
//     int pass_len;
//     if ((pass_len = EVP_DecodeBlock(decoded_pass, buffer, (int) strlen(buffer))) < 0)
//     {
//         fprintf(stderr, "Base64 decode failed!");
//         return -4;
//     }
//     decoded_pass[pass_len] = 0;
//     puts(decoded_pass);
//
//     //TODO
//
//
//     char response[BUFFER_SIZE];
//     snprintf(response, BUFFER_SIZE, SERVER_LOGIN_OK, username, SERVER_CAPABILITIES);
//     // if (send_response(sock, response))
//
//     return 0;
// }

static int handle_login(const int sock, char *tok[MAX_TOK])
{
    //TODO validate credentials


    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, SERVER_LOGIN_OK, tok[0], SERVER_CAPABILITIES);
    if (send_response(sock, buffer) < 0) return -1;


    return 0;
}

static int tokenize_command(char *tok[MAX_TOK], char *input)
{
    char *endline;
    if ((endline = strstr(input, "\r\n")) == NULL)
    {
        return -1;
    }
    *endline = 0;

    char *save_ptr;

    char *input_tok = strtok_r(input, " ", &save_ptr);
    for (int i = 0; i < MAX_TOK && input_tok; ++i)
    {
        tok[i] = input_tok;
        input_tok = strtok_r(NULL, " ", &save_ptr);
    }


    return 0;
}

static int handle_search(const int sock, char *tok[MAX_TOK])
{


    return 0;
}

static int handle_input(char *input, const int sock)
{
    int retval = 0;
    char *tok[MAX_TOK] = { NULL };
    if (tokenize_command(tok, input) != 0)
    {
        return -1;
    }

    const char *username = tok[0];
    const char *command = tok[1];

    puts(command);
    fflush(stdout);
    if (strncasecmp(command, CLIENT_CAPABILITY, sizeof(CLIENT_CAPABILITY) - 1) == 0)
    {
        retval = send_capabilities(tok, sock);
    }
    else if (strncasecmp(command, CLIENT_LOGOUT, sizeof(CLIENT_LOGOUT) - 1) == 0)
    {
        retval = send_logout(sock, username);
    }
    else if (strncasecmp(command, CLIENT_LOGIN, sizeof(CLIENT_LOGIN) - 1) == 0)
    {
        retval = handle_login(sock, tok);
    }
    else if (strncasecmp(command, CLIENT_LIST, sizeof(CLIENT_LIST) - 1) == 0)
    {
        retval = handle_search(sock, tok);
    }
    else if (strncasecmp(command, CLIENT_FETCH, sizeof(CLIENT_FETCH) - 1) == 0)
    {

    }
    else if (strncasecmp(command, CLIENT_SEARCH, sizeof(CLIENT_SEARCH) - 1) == 0)
    {

    }
    // else if (strncasecmp(command, CLIENT_AUTH_LOGIN, sizeof(CLIENT_AUTH_LOGIN) - 1) == 0)
    // {
    //     retval = handle_auth_login(sock, username);
    // }
    else if (strncasecmp(command, CLIENT_LIST, sizeof(CLIENT_LIST) - 1) == 0)
    {
    }



    return retval;
}

static void* handle_client(void *arg)
{
    const int sock = *(int *) arg;
    free(arg);

    if (send_greet(sock) < 0)
    {
        close(sock);
        return NULL;
        //TODO
    }

    for (;;)
    {
        char buffer[BUFFER_SIZE] = {0};
        if (recv(sock, buffer, BUFFER_SIZE, 0) == -1)
        {
            perror("Couldn't read");
            close(sock);
            break;
        }
        handle_input(buffer, sock);
    }


    return NULL;
}

static void accept_incoming(const int sock)
{
    for (;;)
    {
        int *user_sock = malloc(sizeof(int));
        if (user_sock == NULL)
        {
            perror("Couldn't allocate sock");
            continue;
        }
        if ((*user_sock = accept(sock, NULL, NULL)) == -1)
        {
            perror("Couldn't accept connection");
            free(user_sock);
            continue;
        }
        // pthread_t thread_id;
        // if (pthread_create(&thread_id, NULL, handle_client, user_sock) != 0)
        // {
        //     perror("Error creating thread");
        //     close(*user_sock);
        //     free(user_sock);
        // }
        // pthread_detach(thread_id);
        pid_t pid;
        if ((pid = fork()) < 0)
        {
            perror("Couldn't fork");
            free(user_sock);
            continue;
        }


    }
}

void start_server(const ServerConfig config)
{
    int sock;
    assertmsg((sock = socket(AF_INET, SOCK_STREAM, 0)) != -1, "Couldn't create socket");
    int optval = 1;
    assertmsg(setsockopt(sock,SOL_SOCKET,SO_REUSEADDR, &optval, sizeof (int)) != -1, "Couldn't set options");
    struct sockaddr_in server_addr =
    {
        .sin_family = AF_INET,
        .sin_port = htons(config.port),
        .sin_addr.s_addr = htons(config.address.ip_address)
    };
    assertmsg(bind(sock, (struct sockaddr*) &server_addr, sizeof (struct sockaddr)) != -1, "Couldn't bind socket");
    assertmsg(listen(sock, QUEUE_SIZE) != -1, "Couldn't set queue");
    accept_incoming(sock);
}
