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

    char buffer[1024] = {0};
    snprintf(buffer, 1024, "%s/Emanuel/Maildir/new", FILE_PATH_MAILDIR);
    char msg_set[] = "1:3";
    char flag[] = "+FLAGS";
    char flags[] = "\\Deleted";
    Session session;
    memccpy(session.current_path, buffer, 0, 1024);
    memccpy(session.username, "Emanuel", 0, 256);
    // maildir_list(&session, "", "*", "");
    maildir_store(&session, msg_set, flag, flags);

    // maildir_expunge(&session);
    // start_server(parse_arguments(argc, argv));
    //TODO atexit...
    return 0;
}
