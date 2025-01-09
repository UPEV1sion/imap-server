#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string.h>

#include "maildir.h"

#include <stdbool.h>


//
// Created by escha on 30.12.2024.
//

enum
{
    BUFFER_SIZE = 256,
    FULL_PATH_SIZE = 512
};

static void rec_traverse_maildir(const char *path)
{
    DIR *dir;
    struct dirent *user_entry;
    if ((dir = opendir(path)) == NULL)
    {
        fprintf(stderr, "Couldn't open Maildir\n");
        return;
    }

    size_t file_count = 0;
    bool has_subdirs = false;

    while ((user_entry = readdir(dir)) != NULL)
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;
        char full_path[FULL_PATH_SIZE];
        snprintf(full_path, FULL_PATH_SIZE, "%s/%s", path, user_entry->d_name);
        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1) {
            perror("stat");
            continue;
        }

        if (S_ISREG(file_stat.st_mode))
        {
            file_count++;
        }
        else if (S_ISDIR(file_stat.st_mode))
        {
            has_subdirs = true;
            rec_traverse_maildir(full_path);
        }
    }
    if (!has_subdirs)
    {
        printf("Files on: %s: %zu\n", path, file_count);
    }
    closedir(dir);
}

char* maildir_list(const char *name)
{
    char path[BUFFER_SIZE];
    snprintf(path, BUFFER_SIZE, "%s/%s", FILE_PATH_MAILDIR, name);
    rec_traverse_maildir(path);

    return NULL;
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

    DIR *dir;
    if ((dir = opendir(FILE_PATH_MAILDIR)) == NULL) // Maildir root
    {
        ret |= mkdir(FILE_PATH_MAILDIR, 0700);
    }
    closedir(dir);

    ret |= mkdir(user_root, 0700);
    ret |= mkdir(user_maildir, 0700);
    ret |= mkdir(cur_buf, 0700);
    ret |= mkdir(new_buf, 0700);
    ret |= mkdir(tmp_buf, 0700);

    return ret;
}

char* maildir_search(const char *name)
{


    return NULL;
}
