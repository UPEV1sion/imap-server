#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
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

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER; //TODO cleanup

#define lock_mutex(retval) do{         \
if (pthread_mutex_lock(&mutex) != 0) { \
    perror("Couldn't lock mutex");     \
    return (retval);                   \
}}while(0)

#define unlock_mutex(retval) do{         \
if (pthread_mutex_unlock(&mutex) != 0) { \
    perror("Couldn't lock mutex");       \
    return (retval);                     \
}}while(0)

#define FORMAT_STR_MAILDIR "%s/%s/Maildir/%s/%s;%s"

static void iterate_message_set(
    EmailContext *context,
    int (*function_ptr)(Email *, void *),
    void *function_param)
{
    for (size_t i = 0; i < context->message_count; ++i)
    {
        const uint32_t email_index = context->message_nums[i] - 1;
        Email *current_email       = context->emails + email_index;
        function_ptr(current_email, function_param);
    }
}

// static int stat_folder(const char *path, enum TraversalAttributes *folder_attr)
// {
//     DIR *dir;
//     struct dirent *user_entry;
//     if ((dir = opendir(path)) == NULL)
//     {
//         fprintf(stderr, "Couldn't open Maildir\n");
//         return -1;
//     }
//     while ((user_entry = readdir(dir)))
//     {
//
//     }
//
//     closedir(dir);
// }

static void rec_traverse_maildir(const char *path, const enum TraversalAttributes user_attr)
{
    //TODO rewrite...
    DIR *dir;
    struct dirent *user_entry;
    if ((dir = opendir(path)) == NULL)
    {
        fprintf(stderr, "Couldn't open Maildir\n");
        return;
    }

    enum TraversalAttributes folder_attr = T_HAS_NO_CHILDREN;
    while ((user_entry = readdir(dir)))
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;
        char full_path[BUFFER_SIZE * 2];
        snprintf(full_path, BUFFER_SIZE * 2, "%s/%s", path, user_entry->d_name);
        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1)
        {
            perror("stat");
            continue;
        }

        if (S_ISDIR(file_stat.st_mode))
        {
            folder_attr = T_HAS_CHILDREN;
            rec_traverse_maildir(full_path, user_attr);
        }
    }
    if (folder_attr & user_attr)
    {
        puts(path);
    }
    closedir(dir);
}


static int traverse_maildir(const char *path, const enum TraversalAttributes attr)
{
    lock_mutex(-1);
    if (attr & T_REC)
    {
        rec_traverse_maildir(path, attr);
    }
    else if (attr & T_SAME_LEVEL)
    {
        //TODO
    }
    unlock_mutex(-2);

    return 0;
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
    if (strchr(pattern, '*'))
    {
        attr |= T_REC;
    }
    else if (strchr(pattern, '%'))
    {
        attr |= T_SAME_LEVEL;
    }


    return attr;
}

int maildir_list(const Session *session, const char *reference, const char *pattern, const char *attribute)
{
    if (!reference || !pattern)
    {
        fprintf(stderr, "Invalid parameters!");
        return -1;
    }

    char path[BUFFER_SIZE];
    snprintf(path, BUFFER_SIZE, "%s/%s/Maildir", FILE_PATH_MAILDIR, session->username);
    const enum TraversalAttributes attr = parse_attributes(pattern, attribute);
    // printf("%d\n", parse_attributes(pattern, attribute));

    if (traverse_maildir(path, attr) != 0) return -2;

    return 0;
}

int maildir_create(const char *name)
{
    lock_mutex(-1);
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
    unlock_mutex(-2);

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

static int retrieve_flags(enum Flags *flags, const char *file_name)
{
    //TODO lock
    char *flag_start = strstr(file_name, ";");
    if (!flag_start) return -1;
    flag_start++;

    for (int i = 0; i < NUM_FLAGS; ++i)
    {
        const enum Flags flag = (1 << i);
        if (*flag_start == STORE_FLAGS[flag].short_flag)
        {
            *flags |= flag;
        }
        flag_start++;
    }

    return 0;
}

static int retrieve_email_id(char *id, const char *file_name)
{
    id[MAX_FILE_NAME - 1] = 0;
    char *after_id        = memccpy(id, file_name, ';', MAX_FILE_NAME - 2);
    if (after_id == NULL) return -1;
    after_id[-1] = 0;

    return 0;
}

static int retrieve_dir(char *dir_buffer, const char *path)
{
    const char *dir = strrchr(path, '/'); // The / after the dir name...
    if (!dir) return -1;
    strncpy(dir_buffer, dir + 1, DIR_NAME_LEN);

    return 0;
}

static int retrieve_mails(const char *path, Email emails[MAX_EMAILS_PER_DIR])
{
    static char *dirs[2] = {"cur", "new"};
    int mail_count       = 0;

    for (int i = 0; i < 2; ++i)
    {
        char current_mailbox[BUFFER_SIZE];
        snprintf(current_mailbox, BUFFER_SIZE, "%s/%s", path, dirs[i]);
        DIR *dir; //TODO refactor
        if ((dir = opendir(current_mailbox)) == NULL)
        {
            fprintf(stderr, "Couldn't open dir");
            return -1;
        }
        struct dirent *user_entry;
        for (int j = 0; j < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++j)
        {
            Email *current_email = emails + mail_count;
            if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
                continue;

            char full_path[BUFFER_SIZE];
            snprintf(full_path, BUFFER_SIZE, "%s/%s", current_mailbox, user_entry->d_name);

            struct stat file_stat;
            if (stat(full_path, &file_stat) == -1)
            {
                perror("stat");
                continue;
            }

            if (S_ISREG(file_stat.st_mode))
            {
                current_email->timestamp = file_stat.st_mtim.tv_sec;
                if (retrieve_email_id(current_email->id, user_entry->d_name) != 0) return -2;
                if (retrieve_flags(&current_email->flags, user_entry->d_name) != 0) return -3;
                if (retrieve_dir(current_email->dir, current_mailbox) != 0) return -4;
                mail_count++;
            }
        }
        closedir(dir);
    }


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
        else
        {
            buffer[i] = '_';
        }
    }
}

static int construct_mail_path(char *buffer, Email *email, const char *username)
{
    char flag_buffer[NUM_FLAGS + 1] = {0};
    construct_flag_str(email, flag_buffer);
    return snprintf(buffer, BUFFER_SIZE, FORMAT_STR_MAILDIR,
                    FILE_PATH_MAILDIR,
                    username,
                    email->dir,
                    email->id,
                    flag_buffer);
}

static int transfer_email_context(EmailContext *old_context, EmailContext *new_context, const char *username)
{
    for (size_t i = 0; i < old_context->message_count; ++i)
    {
        const uint32_t old_email_index = old_context->message_nums[i] - 1;
        const uint32_t new_email_index = new_context->message_nums[i] - 1;

        Email *old_email = old_context->emails + old_email_index;
        Email *new_email = new_context->emails + new_email_index;

        char old_path[BUFFER_SIZE] = {0};
        char new_path[BUFFER_SIZE] = {0};
        if (construct_mail_path(old_path, old_email, username) < 0) return -1;
        if (construct_mail_path(new_path, new_email, username) < 0) return -1;

        rename(old_path, new_path);
    }

    return 0;
}

static size_t parse_message_set_normal(uint32_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR], char *message_set)
{
    uint32_t *message_nums = *message_nums_ptr;
    char *save_ptr;
    const char *tok     = strtok_r(message_set, ",", &save_ptr);
    size_t num_messages = 0;
    for (; num_messages < MAX_EMAILS_PER_DIR && tok; ++num_messages)
    {
        message_nums[num_messages] = (uint32_t) parse_signed_number(tok, MAX_EMAILS_PER_DIR);
        tok                        = strtok_r(NULL, ",", &save_ptr);
    }

    return num_messages;
}

static void parse_message_set_all(uint32_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR])
{
    uint32_t *message_nums = *message_nums_ptr;
    for (size_t i = 0; i < MAX_EMAILS_PER_DIR; ++i)
    {
        message_nums[i] = i + 1;
    }
}

static size_t parse_message_set_slice(uint32_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR], const char *message_set)
{
    uint32_t *message_nums = *message_nums_ptr;
    char *slice            = strchr(message_set, ':');
    if (!slice)
    {
        fprintf(stderr, "Invalid slice!");
        return 0;
    }
    *slice                    = 0;
    const char *start_num_str = message_set;
    const char *stop_num_str  = slice + 1;
    const size_t start_num    = (size_t) parse_signed_number(start_num_str, MAX_EMAILS_PER_DIR);
    const size_t stop_num     = (size_t) parse_signed_number(stop_num_str, MAX_EMAILS_PER_DIR);
    size_t message_count      = 0;
    for (; message_count <= stop_num - start_num; ++message_count)
    {
        message_nums[message_count] = message_count + start_num;
    }

    return message_count;
}

static size_t parse_message_set(uint32_t (*message_nums)[MAX_EMAILS_PER_DIR], char *message_set, const int mail_count)
{
    if (*message_set == '*')
    {
        parse_message_set_all(message_nums);
        return mail_count;
    }
    if (strchr(message_set, ':'))
    {
        return parse_message_set_slice(message_nums, message_set);
    }

    return parse_message_set_normal(message_nums, message_set);
}

static int add_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags *) arg;
    email->flags |= flags;
    return 0;
}

static int remove_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags *) arg;
    email->flags &= ~flags;
    return 0;
}

static int replace_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags *) arg;
    email->flags           = flags;
    return 0;
}

static void parse_user_flags(enum Flags *flag_buffer, const char *flag_string)
{
    for (int i = 0; i < NUM_FLAGS; ++i)
    {
        const enum Flags flag = (1 << i);
        const char *flag_ptr  = strstr(flag_string, STORE_FLAGS[flag].long_flag);
        if (flag_ptr)
        {
            *flag_buffer |= flag;
        }
    }
}

static int set_mail_directory(Email *email, void *arg)
{
    (void) arg;
    if (email->flags & F_SEEN) // Seen/replied messages reside in cur  // TODO: Replied without seen error checking
    {
        memcpy(email->dir, "cur", 3);
    }
    else //If the message is not seen  //TODO PAUL: REPLIED without seen?
    {
        memcpy(email->dir, "new", 3);
    }

    return 0;
}

static void handle_flag_input(const char *flag_action, EmailContext *email_context, const char *flag_string)
{
    enum Flags user_flags = 0;
    parse_user_flags(&user_flags, flag_string);

    if (strncmp(flag_action, STORE_ADD_FLAGS, sizeof(STORE_ADD_FLAGS) - 1) == 0)
    {
        iterate_message_set(email_context, add_bit_flags, &user_flags);
        // if (user_flags & F_SEEN) memcpy(email_context->dir, "cur", 3); // Message is seen or replied to
    }
    else if (strncmp(flag_action, STORE_REMOVE_FLAGS, sizeof(STORE_REMOVE_FLAGS) - 1) == 0)
    {
        iterate_message_set(email_context, remove_bit_flags, &user_flags);
        // if (user_flags & F_SEEN) memcpy(email_context->dir, "new", 3); // Message seen flag removed
    }
    else if (strncmp(flag_action, STORE_REPLACE_FLAGS, sizeof(STORE_REPLACE_FLAGS) - 1) == 0)
    {
        iterate_message_set(email_context, replace_bit_flags, &user_flags);
        // if (user_flags & F_SEEN) memcpy(email_context->dir, "cur", 3); // Message is seen or replied to
        // else memcpy(email_context->dir, "new", 3);
    }
    iterate_message_set(email_context, set_mail_directory, NULL);
}

int maildir_store(const Session *session, char *message_set, const char *flag_action, const char *flags)
{
    lock_mutex(-1);

    EmailContext old_context = {0};
    EmailContext new_context = {0};

    int mail_count;
    if ((mail_count = retrieve_mails(session->current_path, old_context.emails)) < 0) return mail_count;
    old_context.message_count = parse_message_set(&old_context.message_nums, message_set, mail_count);

    if (mail_count < old_context.message_count)
    {
        fprintf(stderr, "Message quantity too large!");
        return -1;
    }

    qsort(old_context.emails, mail_count, sizeof(Email), email_comp); // sort by timestamp (last edited)
    memcpy(&new_context, &old_context, sizeof(EmailContext));

    handle_flag_input(flag_action, &new_context, flags);
    const int retval = transfer_email_context(&old_context, &new_context, session->username);

    unlock_mutex(-2);

    return retval;
}

int maildir_expunge(const Session *session)
{
    DIR *dir;
    if ((dir = opendir(session->current_path)) == NULL)
    {
        fprintf(stderr, "Couldn't open dir");
        return -1;
    }

    struct dirent *user_entry;
    for (int i = 0; i < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++i)
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;

        char full_path[BUFFER_SIZE * 2];
        snprintf(full_path, BUFFER_SIZE * 2, "%s/%s", session->current_path, user_entry->d_name);

        enum Flags flags = 0;
        retrieve_flags(&flags, user_entry->d_name);

        if (flags & F_DELETE)
        {
            if (remove(full_path) != 0)
            {
                fprintf(stderr, "Couldn't remove file: %s", full_path);
                return -2;
            }
        }
    }

    closedir(dir);

    return 0;
}

//
// static char* translate_dir(const char *dir)
// {
// }

int maildir_select(Session *session, const char *dir)
{
    return 0;
}
