#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include "maildir.h"

//
// Created by escha on 30.12.2024.
//

enum
{
    BUFFER_SIZE = 256
};

char* maildir_list(const char *name)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, "%s/%s", FILE_PATH_MAILDIR, name);



}

int maildir_create(const char *name)
{
    int ret = 0;

    char user_root[BUFFER_SIZE], user_maildir[BUFFER_SIZE];
    char cur_buf[BUFFER_SIZE], new_buf[BUFFER_SIZE], tmp_buf[BUFFER_SIZE];
    snprintf(user_root, BUFFER_SIZE, "%s/%s", FILE_PATH_MAILDIR, name);
    snprintf(user_maildir, BUFFER_SIZE, "%s/%s/Maildir", FILE_PATH_MAILDIR, name);
    snprintf(cur_buf, BUFFER_SIZE, "%s/%s/Maildir/cur", FILE_PATH_MAILDIR, name);
    snprintf(new_buf, BUFFER_SIZE, "%s/%s/Maildir/new", FILE_PATH_MAILDIR, name);
    snprintf(tmp_buf, BUFFER_SIZE, "%s/%s/Maildir/tmp", FILE_PATH_MAILDIR, name);

    if(!opendir(FILE_PATH_MAILDIR)) // Maildir root
    {
        ret |= mkdir(FILE_PATH_MAILDIR, 0600);
    }

    ret |= mkdir(user_root, 0600);
    ret |= mkdir(user_maildir, 0600);
    ret |= mkdir(cur_buf, 0600);
    ret |= mkdir(new_buf, 0600);
    ret |= mkdir(tmp_buf, 0600);

    return ret;
}
