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
#define GREET_MESSAGE "* OK [CAPABILITY IMAP4rev1 LITERAL+ SASL-IR LOGIN-" \
"REFERRALS ID ENABLE IDLE AUTH=PLAIN AUTH=LOGIN]" \
"IMAP/POP3 ready – server1"
#define USERNAME "+ VXNlcm5hbWU6"
#define PASSWORD "+ UGFzc3dvcmQ6"
#define LOGIN_OK "%s OK [%s] logged in"

/*---------Client---------*/
#define AUTH_LOGIN "authenticate login"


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

static int handle_login(const int sock)
{
    if (send(sock, USERNAME, sizeof(USERNAME) -1, 0) < 0)
    {
        perror("send");
        return -1;
    }
    char buffer[BUFFER_SIZE];
    if (recv(sock, buffer, sizeof(buffer), 0) < 0)
    {
        perror("recv");
        return -2;
    }
    //TODO validate
    if (send(sock, PASSWORD, sizeof(PASSWORD) -1, 0) < 0)
    {
        perror("send");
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

static int handle_command(const char *command, const int sock)
{
    if (strncmp(command, AUTH_LOGIN, sizeof(AUTH_LOGIN) -1) == 0)
    {

    }

    return 0;
}

static int greet(const int sock)
{
    if (send(sock, GREET_MESSAGE, sizeof(GREET_MESSAGE) -1, 0) < 0)
    {
        perror("send");
        return -1;
    }

    return 0;
}

static void* handle_client(void *arg)
{
    const int sock = *(int *) arg;
    free(arg);

    if (greet(sock) < 0)
    {
        //TODO
    }

    char buffer[BUFFER_SIZE] = {0};
    if (recv(sock, buffer, BUFFER_SIZE, 0) == -1)
    {
        perror("Couldn't read");
        close(sock);
    }
    puts(buffer);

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
