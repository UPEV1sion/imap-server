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
#define FLAG_COUNT 4
#define S_SEEN "\\Seen"
#define S_FLAGGED "\\Flagged"
#define S_DELETE "\\Deleted"
#define S_REPLIED "\\Replied"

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
    const Email *first_email  = this;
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

static int add_flags_to_name(const Email *email, const char *flags)
{
    char *old_flag_start = strstr(email->path, ";");
    if (!old_flag_start) return 1;

    old_flag_start++; //Actual start of the flags

    char old_file_name[BUFFER_SIZE + 1];
    strncpy(old_file_name, email->path, BUFFER_SIZE);
    old_file_name[BUFFER_SIZE] = 0;

    for (int i = 0; i < FLAG_COUNT; ++i) //write all new flags to name
    {
        const char current_new_flag = flags[i];
        if (current_new_flag != '_') old_flag_start[i] = current_new_flag;
    }

    rename(old_file_name, email->path);

    return 0;
}

static int change_path_and_flags(
    const Email (*emails)[MAX_EMAILS_PER_DIR],
    const uint32_t message_nums[MAX_EMAILS_PER_DIR],
    const uint32_t num_messages,
    const char *new_maildir_dir,
    const char *flags)
{
    const Email *email_array = *emails;
    for (int mail_num = 0; mail_num < num_messages; ++mail_num)
    {
        const size_t mail_index    = message_nums[mail_num] - 1; //0 indexing...
        const Email *current_email = email_array + mail_index;
        char old_path[FULL_PATH_SIZE];
        strncpy(old_path, current_email->path, FULL_PATH_SIZE);
        old_path[FULL_PATH_SIZE - 1] = 0;
        char *current_dir = strstr(current_email->path, ":") - 5; //dir name starts 4 chars before the file name
        if (current_dir == NULL) return -1;

        if (new_maildir_dir)
        {
            memcpy(current_dir, new_maildir_dir, 4);
        }
        add_flags_to_name(current_email->path, flags);
        rename(old_path, current_email->path);
    }

    return 0;
}

static int maildir_store_flags( //TODO rename
    const Email (*emails_ptr)[MAX_EMAILS_PER_DIR],
    const uint32_t message_nums[MAX_EMAILS_PER_DIR],
    const size_t message_count,
    const char *user_flags)
{
    int retval = 0;

    const char deleted_flag = user_flags[0];
    const char flagged_flag = user_flags[1];
    const char replied_flag = user_flags[2];
    const char seen_flag    = user_flags[3];

    if (seen_flag != '_' || replied_flag != '_')
    {
        retval |= change_path_and_flags(emails_ptr, message_nums, message_count, "/cur", user_flags);
    }
    if (flagged_flag != '_' || deleted_flag != '_')
    {
        retval |= change_path_and_flags(emails_ptr, message_nums, message_count, NULL, user_flags);
    }

    return retval;
}

static int maildir_remove_flags(
    const Email (*emails)[MAX_EMAILS_PER_DIR],
    const uint32_t message_nums[MAX_EMAILS_PER_DIR],
    const size_t message_count,
    const char *user_flags)
{
    const char deleted_flag = user_flags[0];
    const char flagged_flag = user_flags[1];
    const char replied_flag = user_flags[2];
    const char seen_flag    = user_flags[3];


    return 0;
}

static size_t parse_message_set(uint32_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR], char *message_set)
{
    char *save_ptr;
    const char *tok        = strtok_r(message_set, ",", &save_ptr);
    uint32_t *message_nums = *message_nums_ptr;
    size_t num_messages    = 0;
    for (int i = 0; i < MAX_EMAILS_PER_DIR && tok; ++i)
    {
        message_nums[i] = *tok - '0';
        tok             = strtok_r(NULL, ",", &save_ptr);
        num_messages++;
    }

    return num_messages;
}

static int handle_flag_input(
    const char *flag_action,
    const Email (*emails)[MAX_EMAILS_PER_DIR],
    uint32_t message_nums[MAX_EMAILS_PER_DIR],
    const size_t message_count,
    const char *internal_flags)
{
    if (strncmp(flag_action, S_ADD_FLAGS, sizeof(S_ADD_FLAGS) - 1) == 0)
    {
        return maildir_store_flags(emails, message_nums, message_count, internal_flags);
    }
    if (strncmp(flag_action, S_REMOVE_FLAGS, sizeof(S_REMOVE_FLAGS) - 1) == 0)
    {
        return maildir_remove_flags(emails, message_nums, message_count, internal_flags);
    }
    if (strncmp(flag_action, S_REPLACE_FLAGS, sizeof(S_REPLACE_FLAGS) - 1) == 0)
    {
    }

    return -1;
}

int maildir_store(const char *path, char *message_set, const char *flag_action, const char *flags)
{
    uint32_t message_nums[MAX_EMAILS_PER_DIR] = {0};
    const size_t message_count                = parse_message_set(&message_nums, message_set);

    const char *seen_start    = strstr(flags, S_SEEN);
    const char *flagged_start = strstr(flags, S_FLAGGED);
    const char *replied_start = strstr(flags, S_REPLIED);
    const char *delete_start  = strstr(flags, S_DELETE);

    const char internal_flags[FLAG_COUNT + 1] = {
        // flag format
        delete_start ? 'D' : '_',
        flagged_start ? 'F' : '_',
        replied_start ? 'R' : '_',
        seen_start ? 'S' : '_',
        0
    };

    Email emails[MAX_EMAILS_PER_DIR] = {0};
    int mail_count;
    if ((mail_count = order_mails(path, emails)) < 0) return mail_count;
    if (mail_count < message_count)
    {
        fprintf(stderr, "Message quantity too large!");
        return -1;
    }

    return handle_flag_input(flag_action, &emails, message_nums, message_count, internal_flags);
}
