#pragma once

#include <stdint.h>
#include <netinet/in.h>

//
// Created by escha on 30.12.2024.
//

union IPv4Address {
    uint32_t ip_address;
    uint8_t blocks[4];
};

typedef struct
{
    union IPv4Address address;
    in_port_t port;
}ServerConfig;

void start_server(ServerConfig config);