#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include <unistd.h>

#include "server.h"

#include <string.h>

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
#define CLIENT_AUTH_LOGIN "AUTHENTICATE LOGIN"
#define CLIENT_LOGOUT "LOGOUT"
#define CLIENT_CAPABILITY "CAPABILITY"

enum
{
    QUEUE_SIZE  = 5,
    BUFFER_SIZE = 1024
};

#define assertmsg(cond, msg) do{ \
    if(!(cond)) {                \
        fprintf(stderr, msg);    \
        exit(1);                 \
    }                            \
} while(0)

static int send_greet(int);
static int send_capabilities(const char *, int);
static int send_response(int, const char *);
static int send_logout(int, const char *);

static int send_greet(const int sock)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, SERVER_GREET_MESSAGE, SERVER_CAPABILITIES);
    if (send_response(sock, buffer) < 0) return -1;

    return 0;
}

static int send_capabilities(const char *input, const int sock)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, "%s * %s", input, SERVER_CAPABILITIES);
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

static int send_logout(const int sock, const char *input)
{
    char *input_copy = strdup(input);
    *strstr(input_copy, " ") = 0;
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof buffer, SERVER_LOGOUT, input_copy);
    if (send_response(sock, buffer) < 0) return -1;
    free(input_copy);
    return 0;
}

static int handle_login(const int sock)
{
    if (send_response(sock, SERVER_USERNAME) < 0)
    {
        return -1;
    }
    char buffer[BUFFER_SIZE];
    if (recv(sock, buffer, sizeof(buffer), 0) < 0)
    {
        perror("recv");
        return -2;
    }
    //TODO validate
    if (send_response(sock, SERVER_PASSWORD) < 0)
    {
        return -3;
    }
    if (recv(sock, buffer, sizeof(buffer), 0) < 0)
    {
        perror("recv");
        return -4;
    }
    // snprintf(buffer, sizeof(buffer), LOGIN_OK, );
    return 0;
}

static int handle_input(const char *input, const int sock)
{
    const char *command = strstr(input, " ") + 1;
    *strstr(input, "\r\n") = 0;
    if (strncmp(command, CLIENT_CAPABILITY, sizeof(CLIENT_CAPABILITY) - 1) == 0)
    {
        send_capabilities(input, sock);
    }
    else if (strncmp(command, CLIENT_LOGOUT, sizeof(CLIENT_LOGOUT) - 1) == 0)
    {
        send_logout(sock, input);
    }
    else if (strncmp(command, CLIENT_AUTH_LOGIN, sizeof(CLIENT_AUTH_LOGIN) -1) == 0)
    {
        handle_login(sock);
    }

    return 0;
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
            return NULL;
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
        pthread_t thread_id;
        if (pthread_create(&thread_id, NULL, handle_client, user_sock) != 0)
        {
            perror("Error creating thread");
            close(*user_sock);
            free(user_sock);
        }
        pthread_detach(thread_id);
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
