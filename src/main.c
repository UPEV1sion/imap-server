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
    ERR_NULL_STR     = -1,
    ERR_PARTIAL_CONV = -2,
    ERR_RANGE        = -3,
    ERR_INVALID_ARG  = -4,
    ERR_INVALID_OPT  = -5,
};

static int parse_number(const char *str, const ssize_t lower_bound, const ssize_t upper_bound)
{
    if (optarg == NULL) return ERR_NULL_STR;

    char *end_ptr;

    const long temp = strtol(str, &end_ptr, 10);

    if (str == end_ptr)
    {
        perror("strtol");
        return ERR_NULL_STR;
    }

    if (errno == ERANGE || temp < lower_bound || temp > upper_bound)
    {
        errno = ERANGE;
        perror("strtol");
        return ERR_RANGE;
    }

    if (*end_ptr != 0)
    {
        fprintf(stderr, "Invalid IP Block (Partial convertion): %s", str);
        return ERR_PARTIAL_CONV;
    }

    return temp;
}

static int parse_ip_address(union IPv4Address *address)
{
    if (optarg == NULL) return ERR_NULL_STR;
    char *save_ptr;
    char *arg = optarg;

    const char *token = strtok_r(arg, ".", &save_ptr);
    for (int i = 3; i >= 0 && token != NULL; --i)
    {
        const uint8_t ret = (uint8_t) parse_number(token, 0, UINT8_MAX);
        if (ret < 0) return ret;
        address->blocks[i] = ret;
        token              = strtok_r(NULL, ".", &save_ptr);
    }

    return 0;
}

static ServerConfig parse_arguments(const int argc, char *argv[])
{
    ServerConfig conf =
    {
        .address.ip_address = INADDR_ANY,
        .port = 143
    };

    int c;
    const struct option long_options[] =
    {
        {"port", required_argument, NULL, 'p'},
        {"ip-address", required_argument, NULL, 'i'},
        {NULL, 0, NULL, 0}
    };

    while ((c = getopt_long(argc, argv, ":p:i:", (const struct option *) &long_options, NULL)) != -1)
    {
        switch (c)
        {
            case 'p':
            {
                const in_port_t ret = (in_port_t) parse_number(optarg, 0, UINT16_MAX);
                if (ret < 0) exit(ret);
                conf.port = ret;
                break;
            }
            case 'i':
            {
                const int ret = parse_ip_address(&conf.address);
                if (ret < 0) exit(ret);
                break;
            }
            case ':':
                fprintf(stderr, "Invalid argument: %c\n", optopt);
                exit(ERR_INVALID_ARG);
            default: // Also ?
                fprintf(stderr, "Invalid option: %s\n", optarg);
                exit(ERR_INVALID_OPT);
        }
    }

    return conf;
}

int main(const int argc, char *argv[])
{
    //    start_server(parse_arguments(argc, argv));
    const ServerConfig conf = parse_arguments(argc, argv);
    printf("%x:%d\n", conf.address.ip_address, conf.port);
    return 0;
}
