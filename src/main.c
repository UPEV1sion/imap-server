#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli/cli.h"
#include "helper/helper.h"
#include "maildir/maildir.h"
#include "maildir/maildirdef.h"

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
    char msg_set[] = "1,2,3";
    char flag[] = "+FLAGS";
    char flags[] = "(\\Seen \\Flagged \\Replied)";
    Session session;
    memcpy(session.current_path, buffer, 1024);
    maildir_store(&session, msg_set, flag, flags);
    // start_server(parse_arguments(argc, argv));
    return 0;
}
