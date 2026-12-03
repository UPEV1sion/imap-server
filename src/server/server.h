#pragma once

#include <netinet/in.h>
#include <pthread.h>
#include <stdbool.h>

#include "helper/helper.h"
#include "helper/arena.h"
#include "helper/da.h"

//
// Created by escha on 30.12.2024.
//

enum {
    MAX_TAG_SIZE = 128,
    MAX_USER_LEN = 256,
};

union IPv4Address {
    uint32_t ip_address;
    uint8_t blocks[4];
};

typedef struct {
    union IPv4Address address;
    in_port_t port;
} ServerConfig;

typedef struct {
    int sock;
    pthread_t thread_id;
    StringView username_;
    StringView current_path_;
    StringView current_tag_;
    time_t timestamp;
    bool logged_in;
    bool selected;
    Arena *arena;
} Session;

void start_server(ServerConfig config);
int send_response(const Session *session, StringView response);
int complete_command(const Session *session, const char *opt_args, const char *command);
void cleanup_server(void);
