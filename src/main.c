#include <mqueue.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli/cli.h"
#include "maildir/maildir.h"

#include "server/server.h"

//
// Created by escha on 30.12.2024.
//


static void cleanup(void)
{
    cleanup_server();
    cleanup_maildir();
}

int main(const int argc, char *argv[])
{

    atexit(cleanup);
    start_server(parse_arguments(argc, argv));

    return 0;
}
