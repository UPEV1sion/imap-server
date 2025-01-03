#include <stdio.h>
#include "CLI/cli.h"

#include "server/server.h"

//
// Created by escha on 30.12.2024.
//



int main(const int argc, char *argv[])
{
    start_server(parse_arguments(argc, argv));
    return 0;
}
