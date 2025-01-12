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
    // maildir_list("Emanuel", "*", NULL);

    char buffer[1024];
    snprintf(buffer, 1024, "%s/Emanuel/Maildir/new", FILE_PATH_MAILDIR);
    char msg_set[] = "1,2,3,4";
    char flag[] = "+FLAGS";
    char flags[] = "(\\Seen \\Flagged \\Replied)";
    maildir_store(buffer, msg_set, flag, flags);

    // start_server(parse_arguments(argc, argv));
    return 0;
}
