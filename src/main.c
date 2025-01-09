#include <stdio.h>
#include <stdlib.h>

#include "cli/cli.h"
#include "helper/helper.h"
#include "maildir/maildir.h"

#include "server/server.h"

//
// Created by escha on 30.12.2024.
//


int main(const int argc, char *argv[])
{

    // maildir_create("Emanuel");
    // maildir_list("Emanuel");

    start_server(parse_arguments(argc, argv));
    return 0;
}
