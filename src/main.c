#include <netinet/in.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>

#include "server/server.h"

//
// Created by escha on 30.12.2024.
//

enum
{
    ERR_NULL_STR = 1,
    ERR_PARTIAL_CONV,
    ERR_RANGE
};

static int parse_ip_block(uint8_t *block, const char *str)
{
    if(optarg == NULL) return ERR_NULL_STR;

    char *end_ptr;

    const long temp = strtol(str, &end_ptr, 10);

    if(str == end_ptr)
    {
        perror("strtol");
        return ERR_NULL_STR;
    }

    if(errno == ERANGE || temp < 0 || temp > UINT8_MAX)
    {
        errno = ERANGE;
        perror("strtol");
        return ERR_RANGE;
    }

    if(*end_ptr != 0)
    {
        fprintf(stderr, "Invalid IP Block (Partial convertion)");
        return ERR_PARTIAL_CONV;
    }

    *block = (uint8_t) temp;

    return 0;
}

static int parse_ip_address(union IPv4Address *address)
{
    if(optarg == NULL) return ERR_NULL_STR;
    char *save_ptr;
    char *arg = optarg;

    const char *val = strtok_r(arg, ".", &save_ptr);
    for(int i = 0; i < 4 && val != NULL; ++i)
    {
        int ret = parse_ip_block(address->blocks + i, val);
        if(ret != 0) return ret;
        val = strtok_r(NULL, ".", &save_ptr);
    }

    return 0;
}

static int parse_port(in_port_t *port)
{
    if(optarg == NULL) return ERR_NULL_STR;

    char *end_ptr;
    char *arg = optarg;

    const long temp = strtol(arg, &end_ptr, 10);

    if(arg == end_ptr)
    {
        return ERR_NULL_STR;
    }

    if(errno == ERANGE || temp < 0 || temp > UINT16_MAX)
    {
        return ERR_RANGE;
    }

    if(*end_ptr != 0)
    {
        return ERR_PARTIAL_CONV;
    }

    *port = (in_port_t) temp;

    return 0;
}

static ServerConfig parse_arguments(int argc, char *argv[])
{
    ServerConfig conf =
    {
            .address.ip_address = INADDR_ANY,
            .port = 143
    };

    int c;
    struct option long_options[] =
    {
            {"port", required_argument, NULL, 'p'},
            {"ip-adress", required_argument, NULL, 'i'},
            {NULL, 0, NULL, 0}
    };

    while((c = getopt_long(argc, argv, ":p:i:", (const struct option *) &long_options, NULL)) != -1)
    {
        switch (c)
        {
            case 'p':
            {
                int ret = parse_port(&conf.port);
                if(ret != 0) exit(ret);
                break;
            }
            case 'i':
            {
                int ret = parse_ip_address(&conf.address);
                if(ret != 0) exit(ret);
                break;
            }
            default: // Also ?
                fprintf(stderr, "Invalid option: %s", optarg);
                break;
        }
    }


    return conf;
}

int main(int argc, char *argv[])
{
//    start_server(parse_arguments(argc, argv));
    ServerConfig conf = parse_arguments(argc, argv);
    printf("%d\n", conf.address.ip_address);
    return 0;
}
