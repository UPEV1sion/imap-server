#pragma once

#include <netinet/in.h>
#include <stdbool.h>

#include "../helper/helper.h"

//
// Created by escha on 30.12.2024.
//

enum
{
    MAX_USER_LEN = 256,
};

union IPv4Address
{
    uint32_t ip_address;
    uint8_t blocks[4];
};

typedef struct
{
    union IPv4Address address;
    in_port_t port;
} ServerConfig;

typedef struct
{
    int sock;
    pthread_t thread_id;
    char username[MAX_USER_LEN];
    char current_path[BUFFER_SIZE];
    time_t timestamp;
    bool logged_in;
} Session;

void start_server(ServerConfig config);
