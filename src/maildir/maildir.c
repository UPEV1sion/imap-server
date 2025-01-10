#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <pthread.h>

#include "maildir.h"


//
// Created by escha on 30.12.2024.
//

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

#define MAX_EMAILS_PER_DIR 1024

enum
{
    BUFFER_SIZE    = 256,
    FULL_PATH_SIZE = 512
};

typedef struct
{
    char path[FULL_PATH_SIZE];
    time_t timestamp;
} Email;

/*--------LIST--------*/
enum TraversalAttributes
{
    T_REC             = (1 << 0),
    T_HAS_NO_CHILDREN = (1 << 1),
    T_HAS_CHILDREN    = (1 << 2),
    T_SAME_LEVEL      = (1 << 3)
};

#define L_HAS_CHILDREN_STR "\\HasChildren"
#define L_NO_CHILDREN_STR "\\HasNoChildren"


/*--------STORE--------*/
#define S_ADD_FLAGS "+FLAGS"
#define S_REMOVE_FLAGS "-FLAGS"
#define S_REPLACE_FLAGS "=FLAGS"

/*--------STORE:Flags--------*/
#define S_SEEN "\\Seen"
#define S_FLAGGED "\\Flagged"
#define S_DELETE "\\Deleted"
#define S_REPLIED "\\Flagged"

/*--------STORE:Internal Flags--------*/
#define S_SEEN_FLAG 'S'
#define S_FLAGGED_FLAG 'F'
#define S_DELETE_FLAG 'D'
#define S_REPLIED_FLAG 'R'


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
    bool has_subdirs  = false;

    while ((user_entry = readdir(dir)))
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;
        char full_path[FULL_PATH_SIZE];
        snprintf(full_path, FULL_PATH_SIZE, "%s/%s", path, user_entry->d_name);
        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1)
        {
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

static int traverse_folder(const char *path, enum TraversalAttributes)
{
}

static enum TraversalAttributes parse_attributes(const char *pattern, const char *attribute)
{
    enum TraversalAttributes attr = T_HAS_CHILDREN | T_HAS_NO_CHILDREN;
    if (attribute != NULL)
    {
        if (strncmp(attribute, L_HAS_CHILDREN_STR, sizeof (L_HAS_CHILDREN_STR) - 1) == 0)
            attr &= ~T_HAS_NO_CHILDREN;
        else if (strncmp(attribute, L_NO_CHILDREN_STR, sizeof (L_NO_CHILDREN_STR) - 1) == 0)
            attr &= ~T_HAS_CHILDREN;
    }
    if (*pattern == '*')
    {
        attr |= T_REC;
    }


    return attr;
}

char* maildir_list(const char *reference, const char *pattern, const char *attribute)
{
    if (!reference || !pattern)
    {
        fprintf(stderr, "Invalid parameters!");
        return NULL;
    }

    char path[BUFFER_SIZE];
    snprintf(path, BUFFER_SIZE, "%s/%s", FILE_PATH_MAILDIR, reference);
    printf("%d\n", parse_attributes(pattern, attribute));

    //TODO
    // rec_traverse_maildir(path);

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

static int email_comp(const void *this, const void *that)
{

    const Email *first_email = this;
    const Email *second_email = that;

    return (int) ((first_email->timestamp - second_email->timestamp) % INT_MAX);
}

static int order_mails(const char *path, Email emails[MAX_EMAILS_PER_DIR])
{
    DIR *dir;
    if ((dir = opendir(path)) == NULL)
    {
        fprintf(stderr, "Couldn't open dir");
    }
    struct dirent *user_entry;

    int mail_count = 0;
    for (int i = 0; i < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++i)
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;
        char full_path[FULL_PATH_SIZE];
        snprintf(full_path, FULL_PATH_SIZE, "%s/%s", path, user_entry->d_name);
        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1)
        {
            perror("stat");
            continue;
        }

        if (S_ISREG(file_stat.st_mode))
        {
            strncpy(emails[mail_count].path, full_path, FULL_PATH_SIZE);
            emails[mail_count++].timestamp = file_stat.st_mtim.tv_sec;
        }
    }
    if (pthread_mutex_lock(&mutex) != 0)
    {
        fprintf(stderr, "Couldn't lock mutex");
        return -1;
    }
    qsort(emails, mail_count, sizeof(Email), email_comp);
    if (pthread_mutex_unlock(&mutex) != 0)
    {
        fprintf(stderr, "Couldn't lock mutex");
        return -2;
    }
    closedir(dir);

    return mail_count;
}

static int move_new_to_cur(Email emails[MAX_EMAILS_PER_DIR], const uint32_t message_nums[MAX_EMAILS_PER_DIR], const uint32_t num_messages)
{
    for (int mail_num = 0; mail_num < num_messages; ++mail_num)
    {
        const Email current_email = emails[mail_num];
        char old_path[FULL_PATH_SIZE];
        strncpy(old_path, current_email.path, FULL_PATH_SIZE);
        char *new_start = strstr(current_email.path, "/new");
        if (new_start == NULL) return -1;

        memcpy(new_start, "/cur", 4);
        rename(old_path, current_email.path);
    }

    return 0;
}

static int maildir_store_flags(const char *path, const uint32_t message_nums[MAX_EMAILS_PER_DIR], const char *flags)
{
    Email emails[MAX_EMAILS_PER_DIR] = {0};

    int mail_count;
    if ((mail_count = order_mails(path, emails)) < 0) return mail_count;

    if (strstr(flags, S_SEEN) || strstr(flags, S_FLAGGED)) // new to cur
    {
        move_new_to_cur(emails, message_nums, mail_count);
    }

    return 0;
}

int maildir_store(const char *path, char *message_set, const char *flag_action, const char *flags)
{
    uint32_t message_nums[MAX_EMAILS_PER_DIR] = {0};
    char *save_ptr;
    const char *tok = strtok_r(message_set, ",", &save_ptr);
    for (int i = 0; i < MAX_EMAILS_PER_DIR && tok; ++i)
    {
        message_nums[i] = *tok - '0';
        tok             = strtok_r(NULL, ",", &save_ptr);
    }

    if (strncmp(flag_action, S_ADD_FLAGS, sizeof(S_ADD_FLAGS) - 1) == 0)
    {
        maildir_store_flags(path, message_nums, flags);
    }
    else if (strncmp(flag_action, S_REMOVE_FLAGS, sizeof(S_REMOVE_FLAGS) - 1) == 0)
    {
    }
    else if (strncmp(flag_action, S_REPLACE_FLAGS, sizeof(S_REPLACE_FLAGS) - 1) == 0)
    {
    }


    return 0;
}
