#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stddef.h>
#include <pthread.h>

#include "maildir.h"
#include "maildirdef.h"
#include "../helper/helper.h"

//
// Created by escha on 30.12.2024.
//

#define FORMAT_STR_MAILDIR "%s/%s/Maildir/%s/%s;%s"

static void iterate_message_set(
    const Email (*emails_ptr)[MAX_EMAILS_PER_DIR],
    const uint32_t message_nums[MAX_EMAILS_PER_DIR],
    const size_t message_count,
    int (*function_ptr)(Email *, void *),
    void *function_param)
{
    Email *emails = *emails_ptr;

    for (int i = 0; i < message_count; ++i)
    {
        const uint32_t email_index = message_nums[i] - 1;
        Email *current_email = emails + email_index;
        function_ptr(current_email, function_param);
    }
}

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
        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, user_entry->d_name);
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

    if (first_email->timestamp < second_email->timestamp) return -1;
    if (first_email->timestamp == second_email->timestamp) return 0;
    return 1;
}

static int retrieve_flags(Email *email)
{
    char *flag_start = strstr(email->id, ";");
    if (!flag_start) return -1;
    flag_start++;

    for (int i = 0; i < NUM_FLAGS; ++i)
    {
        const enum Flags flag = (1 << i);
        if (*flag_start == STORE_FLAGS[flag].short_flag)
        {
            email->flags |= flag;
        }
        flag_start++;
    }

    return 0;
}

static int parse_email_path(Email *email, const char *path)
{
    const char *dir = strrchr(path, '/'); // The / after the dir name...
    if (!dir) return -1;
    memcpy(email->dir, dir - DIR_NAME_LEN, DIR_NAME_LEN);

    const char *id_start = dir + 1;
    const char *flag_start = strchr(id_start, ';');
    if (!flag_start) return -2;
    const ptrdiff_t id_len = flag_start - id_start;
    memcpy(email->id, id_start, id_len);

    return 0;
}

static int retrieve_mails(const char *path, Email emails[MAX_EMAILS_PER_DIR])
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
        Email *current_email = emails + mail_count;
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;
        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, user_entry->d_name);
        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1)
        {
            perror("stat");
            continue;
        }

        if (S_ISREG(file_stat.st_mode))
        {
            parse_email_path(current_email, full_path);
            current_email->timestamp = file_stat.st_mtim.tv_sec;
            mail_count++;
        }
        retrieve_flags(current_email);
    }
    closedir(dir);

    return mail_count;
}

static void construct_flag_str(const Email *email, char *buffer)
{
    for (int i = 0; i < NUM_FLAGS; ++i)
    {
        const enum Flags flag = (1 << i);
        if (email->flags & flag)
        {
            buffer[i] = STORE_FLAGS[flag].short_flag;
        }
    }
}

static int construct_mail_path(Email *email, char *buffer)
{
    char flag_buffer[NUM_FLAGS + 1] = {0};
    construct_flag_str(email, flag_buffer);
    return snprintf(buffer, BUFFER_SIZE, FORMAT_STR_MAILDIR,
        FILE_PATH_MAILDIR,
        email->username,
        email->dir,
        email->id,
        flag_buffer);
}

static int rename_email(Email *old_email, void *arg)
{
    Email *new_email = arg;
    char old_path[BUFFER_SIZE] = {0};
    char new_path[BUFFER_SIZE] = {0};
    if (construct_mail_path(old_email, old_path) < 0) return -1;
    if (construct_mail_path(new_email, new_path) < 0) return -1;
    rename(old_path, new_path);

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

static int add_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags*) arg;
    email->flags |= flags;
    return 0;
}

static int remove_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags*) arg;
    email->flags &= ~flags;
    return 0;
}

static int replace_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags*) arg;
    email->flags = flags;
    return 0;
}

static void parse_user_flags(enum Flags *flag_buffer, const char *flag_string)
{
    for (int i = 0; i < NUM_FLAGS; ++i)
    {
        const enum Flags flag = (1 << i);
        const char *flag_ptr = strstr(flag_string, STORE_FLAGS[flag].long_flag);
        if (flag_ptr)
        {
            *flag_buffer |= flag;
        }
    }
}

static int set_mail_directory(Email *email, const void *arg)
{
    (void) arg;

    if (email->flags & (S_SEEN | S_REPLIED)) //Seen/replied messages reside in cur
    {
        memcpy(email->dir, "cur", 3);
    }
    else if (!(email->flags & S_SEEN)) //If the message is not seen  //TODO PAUL: REPLIED without seen?
    {
        memcpy(email->dir, "new", 3);
    }

    return 0;
}

static void handle_flag_input(
    const char *flag_action,
    const Email (*emails)[MAX_EMAILS_PER_DIR],
    uint32_t message_nums[MAX_EMAILS_PER_DIR],
    const size_t message_count,
    const char *flag_string)
{

    enum Flags user_flags = 0;
    parse_user_flags(&user_flags, flag_string);

    if (strncmp(flag_action, S_ADD_FLAGS, sizeof(S_ADD_FLAGS) - 1) == 0)
    {
        iterate_message_set(emails, message_nums, message_count, add_bit_flags, &user_flags);
    }
    else if (strncmp(flag_action, S_REMOVE_FLAGS, sizeof(S_REMOVE_FLAGS) - 1) == 0)
    {
        iterate_message_set(emails, message_nums, message_count, remove_bit_flags, &user_flags);
    }
    else if (strncmp(flag_action, S_REPLACE_FLAGS, sizeof(S_REPLACE_FLAGS) - 1) == 0)
    {
        iterate_message_set(emails, message_nums, message_count, replace_bit_flags, &user_flags);
    }

    iterate_message_set(emails, message_nums, message_count, set_mail_directory, NULL);

}

int maildir_store(const Session *session, char *message_set, const char *flag_action, const char *flags)
{
    uint32_t message_nums[MAX_EMAILS_PER_DIR] = {0};
    const size_t message_count                = parse_message_set(&message_nums, message_set);

    Email old_emails[MAX_EMAILS_PER_DIR] = {0};
    Email new_emails[MAX_EMAILS_PER_DIR] = {0};
    int mail_count;
    if ((mail_count = retrieve_mails(session->current_path, old_emails)) < 0) return mail_count;
    if (mail_count < message_count)
    {
        fprintf(stderr, "Message quantity too large!");
        return -1;
    }
    qsort(old_emails, mail_count, sizeof(Email), email_comp); // sort by timestamp (last edited)
    memcpy(new_emails, old_emails, sizeof new_emails);

    handle_flag_input(flag_action, &new_emails, message_nums, message_count, flags); //TODO proper locking...
    iterate_message_set(&old_emails, message_nums, message_count, rename_email, ) //TODO

    return 0;
}
