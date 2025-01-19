#include <netinet/in.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli.h"

#include <stdint.h>

#include "../helper/helper.h"

//
// Created by escha on 03.01.2025.
//

enum
{
    ERR_INVALID_ARG = -1,
    ERR_INVALID_OPT = -2,
};

static int parse_ip_address(union IPv4Address *address)
{
    if (optarg == NULL) return ERR_NULL_STR;
    char *save_ptr;
    char *arg_copy = strdup(optarg);


    const char *token = strtok_r(arg_copy, ".", &save_ptr);
    for (int i = 3; i >= 0 && token != NULL; --i)
    {
        const long long ret = parse_unsigned_number(token, UINT8_MAX);
        if (ret < 0) return -1;
        address->blocks[i] = (uint8_t) ret;
        token              = strtok_r(NULL, ".", &save_ptr);
    }

    free(arg_copy);

    return 0;
}

ServerConfig parse_arguments(const int argc, char *argv[])
{
    ServerConfig conf =
    {
        .address.ip_address = INADDR_ANY,
        .port = 8081
    };

    int c;
    const struct option long_options[] =
    {
        {"port", required_argument, NULL, 'p'},
        {"ip-address", required_argument, NULL, 'i'},
        {"help", required_argument, NULL, 'h'},
        {NULL, 0, NULL, 0}
    };

    while ((c = getopt_long(argc, argv, ":p:i:h", (const struct option *) &long_options, NULL)) != -1)
    {
        switch (c)
        {
            case 'p':
            {
                const long long ret = parse_unsigned_number(optarg, UINT16_MAX);
                if (ret < 0) exit(1);
                conf.port = (in_port_t) ret;
                break;
            }
            case 'i':
            {
                const int ret = parse_ip_address(&conf.address);
                if (ret < 0) exit(2);
                break;
            }
            case 'h':
                printf("%-10s | %-15s : %-s\n", "short flag", "long flag", "description");
                for (int i = 0; i < 70; ++i) printf("-");
                printf("\n%-10c | %-15s : %-s\n", 'p', "port", "specify the port of the imap-server");
                printf("%-10c | %-15s : %-s\n", 'i', "ip-address", "specify the ip of the imap-server");
                break;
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
