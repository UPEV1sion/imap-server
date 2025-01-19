#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <pthread.h>
#include <regex.h>

#include "maildir.h"
#include "maildirdef.h"
#include "../helper/helper.h"

//
// Created by escha on 30.12.2024.
//

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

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

static void iterate_message_set(
    EmailContext *context,
    int (*function_ptr)(Email *, void *),
    void *function_param)
{
    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        Email *current_email       = context->emails + email_index;
        function_ptr(current_email, function_param);
    }
}


static void list_build_attributes_string(char *buffer, const enum TraversalAttributes folder_attr)
{
    if (~folder_attr & (TRAVERSAL_HAS_CHILDREN | TRAVERSAL_HAS_NO_CHILDREN) == 0) // both bits are active
    {
        *buffer = 0;
    }
    if (folder_attr & TRAVERSAL_HAS_CHILDREN)
    {
        snprintf(buffer, BUFFER_SIZE, "%s", LIST_HAS_CHILDREN_STR);
    }
    else
    {
        snprintf(buffer, BUFFER_SIZE, "%s", LIST_HAS_NO_CHILDREN_STR);
    }
}

static int list_notify_client(const Session *session, const enum TraversalAttributes folder_attr, const char *path)
{
    char response_buffer[BUFFER_SIZE];
    char attributes_buffer[BUFFER_SIZE];
    list_build_attributes_string(attributes_buffer, folder_attr);
    char *subfolder_name = strstr(path, MAILDIR_ROOT);
    if (!subfolder_name) return -1;
    subfolder_name += sizeof MAILDIR_ROOT - 1;

    snprintf(response_buffer, BUFFER_SIZE, LIST_RESPONSE_STRING, attributes_buffer, subfolder_name);
    send_response(session, response_buffer);

    return 0;
}

static void list_rec_traverse_maildir(const Session *session, const char *path) //TODO max depth
{
    DIR *dir;
    struct dirent *user_entry;
    if ((dir = opendir(path)) == NULL)
    {
        fprintf(stderr, "Couldn't open Maildir\n");
        goto END;
    }

    enum TraversalAttributes folder_attr = TRAVERSAL_HAS_NO_CHILDREN;
    while ((user_entry = readdir(dir)))
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;
        for (int i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
        {
            if (strncmp(user_entry->d_name, MAILDIR_FOLDERS[i], sizeof MAILDIR_FOLDERS[i] - 1) == 0)
                goto SKIP;
        }
        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, user_entry->d_name);
        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1)
        {
            perror("stat");
            continue;
        }

        if (S_ISDIR(file_stat.st_mode))
        {
            folder_attr = TRAVERSAL_HAS_CHILDREN;
            list_rec_traverse_maildir(session, full_path);
        }
        SKIP:
    }
    list_notify_client(session, folder_attr, path);

    END:
    if (closedir(dir) < 0)
    {
        fprintf(stderr, "Couldn't close Maildir\n");
    }
}


static int list_traverse_maildir(const Session *session, const char *path, const char *pattern)
{
    lock_mutex(-1);
    if (strchr(pattern, '*')) //Recursively match everything
    {
        list_rec_traverse_maildir(session, path);
    }
    else if (strchr(pattern, '%')) //Stay on the same level
    {
        //TODO
    }
    unlock_mutex(-2);

    return 0;
}

int maildir_list(const Session *session, const char *reference, const char *pattern)
{
    if (!reference || !pattern)
    {
        fprintf(stderr, "Invalid parameters!");
        return -1;
    }

    char path[BUFFER_SIZE];
    snprintf(path, BUFFER_SIZE, "%s/%s/Maildir", FILE_PATH_MAILDIR, session->username);

    if (list_traverse_maildir(session, path, pattern) != 0) return -2;
    if (complete_command(session, "", "LIST") < 0) return -3;

    return 0;
}

int maildir_create(const Session *session, const char *name)
{
    lock_mutex(-1);
    int ret = 0;

    char user_root[BUFFER_SIZE], user_maildir[BUFFER_SIZE];
    char cur_buf[BUFFER_SIZE], new_buf[BUFFER_SIZE], tmp_buf[BUFFER_SIZE];
    snprintf(user_root, BUFFER_SIZE, "%s/%s", FILE_PATH_MAILDIR, name); //TODO check
    snprintf(user_maildir, BUFFER_SIZE, "%s/%s/Maildir", FILE_PATH_MAILDIR, name);
    snprintf(cur_buf, BUFFER_SIZE, "%s/%s/Maildir/cur", FILE_PATH_MAILDIR, name); //TODO use MAILDIR_FOLDERS
    snprintf(new_buf, BUFFER_SIZE, "%s/%s/Maildir/new", FILE_PATH_MAILDIR, name);
    snprintf(tmp_buf, BUFFER_SIZE, "%s/%s/Maildir/tmp", FILE_PATH_MAILDIR, name);

    DIR *dir;
    if ((dir = opendir(FILE_PATH_MAILDIR)) == NULL) // Maildir root
    {
        ret |= mkdir(FILE_PATH_MAILDIR, 0700);
    }
    if (closedir(dir) < 0)
    {
        fprintf(stderr, "Couldn't close dir");
        ret = -2;
        goto END;
    }

    ret |= mkdir(user_root, 0700);
    ret |= mkdir(user_maildir, 0700);
    ret |= mkdir(cur_buf, 0700);
    ret |= mkdir(new_buf, 0700);
    ret |= mkdir(tmp_buf, 0700);

    if (complete_command(session, "", "CREATE") < 0) ret = -3;

    END:
    unlock_mutex(-4);

    return ret;
}

int maildir_search(const Session *session, char *tok[MAX_TOK])
{
    return 0;
}

static int email_comp(const void *this, const void *that)
{
    const Email *first_email  = this;
    const Email *second_email = that;

    if (first_email->timestamp < second_email->timestamp) return -1;
    if (first_email->timestamp == second_email->timestamp) return 0;
    return 1;
}

static int retrieve_flags_from_filename(enum Flags *flags, const char *file_name)
{
    //TODO lock
    char *flag_start = strstr(file_name, ";");
    if (!flag_start) return -1;
    flag_start++;

    for (int i = 0; i < sizeof STORE_FLAGS / sizeof STORE_FLAGS[0]; ++i)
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
    dir_buffer[DIR_NAME_LEN] = 0;

    return 0;
}

static int process_mailbox(const char *current_mailbox, Email emails[MAX_EMAILS_PER_DIR], int *mail_count)
{
    DIR *dir;
    int retval = 0;
    if ((dir = opendir(current_mailbox)) == NULL)
    {
        fprintf(stderr, "Couldn't open dir");
        retval  = -1;
        goto END;
    }
    struct dirent *user_entry;
    for (int j = 0; j < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++j)
    {
        Email *current_email = emails + *mail_count;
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
            if (retrieve_email_id(current_email->id, user_entry->d_name) != 0)
            {
                retval = -2;
                goto END;
            }

            if (retrieve_flags_from_filename(&current_email->flags, user_entry->d_name) != 0)
            {
                fprintf(stderr, "Couldn't retrieve flags from %s", user_entry->d_name);
                retval = -3;
                goto END;
            }

            if (retrieve_dir(current_email->dir, current_mailbox) != 0)
            {
                fprintf(stderr, "Couldn't retrieve dir from %s", current_mailbox);
                retval = -4;
                goto END;
            }
            (*mail_count)++;
        }
    }
    END:
    if (closedir(dir) < 0)
    {
        fprintf(stderr, "Couldn't open dir");
        retval = -5;
    }

    return retval;
}


static int retrieve_mails(const char *path, Email emails[MAX_EMAILS_PER_DIR])
{
    int mail_count = 0; //TODO should be a size_t or ssize_t
    for (int i = 0; i < 2; ++i)
    {
        char current_mailbox[BUFFER_SIZE];
        snprintf(current_mailbox, BUFFER_SIZE, "%s/%s", path, MAILDIR_FOLDERS[i]);

        if (process_mailbox(current_mailbox, emails, &mail_count) < 0) return -1;
    }
    return mail_count;
}


static void construct_flag_str(const Email *email, char *buffer)
{
    for (int i = 0; i < FLAG_COUNT; ++i)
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

static int construct_mail_path(char *buffer, const Email *email, const char *username)
{
    char flag_buffer[FLAG_COUNT + 1] = {0};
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
        const size_t old_email_index = old_context->message_nums[i] - 1;
        const size_t new_email_index = new_context->message_nums[i] - 1;

        const Email *old_email = old_context->emails + old_email_index;
        const Email *new_email = new_context->emails + new_email_index;

        char old_path[BUFFER_SIZE] = {0};
        char new_path[BUFFER_SIZE] = {0};
        if (construct_mail_path(old_path, old_email, username) < 0) return -1;
        if (construct_mail_path(new_path, new_email, username) < 0) return -1;

        rename(old_path, new_path);
    }

    return 0;
}

static size_t parse_message_set_normal(size_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR], char *message_set)
{
    size_t *message_nums = *message_nums_ptr;
    char *save_ptr;
    const char *tok     = strtok_r(message_set, ",", &save_ptr);
    size_t num_messages = 0;
    for (; num_messages < MAX_EMAILS_PER_DIR && tok; ++num_messages)
    {
        message_nums[num_messages] = (size_t) parse_signed_number(tok, MAX_EMAILS_PER_DIR);
        tok                        = strtok_r(NULL, ",", &save_ptr);
    }

    return num_messages;
}

static void parse_message_set_all(size_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR])
{
    size_t *message_nums = *message_nums_ptr;
    for (size_t i = 0; i < MAX_EMAILS_PER_DIR; ++i)
    {
        message_nums[i] = i + 1;
    }
}

static size_t parse_message_set_slice(size_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR], const char *message_set)
{
    size_t *message_nums = *message_nums_ptr;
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

static size_t parse_message_set(size_t (*message_nums)[MAX_EMAILS_PER_DIR], char *message_set, const int mail_count)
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

static int store_add_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags *) arg;
    email->flags |= flags;
    return 0;
}

static int store_remove_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags *) arg;
    email->flags &= ~flags;
    return 0;
}

static int store_replace_bit_flags(Email *email, void *arg)
{
    const enum Flags flags = *(enum Flags *) arg;
    email->flags           = flags;
    return 0;
}

static void store_parse_user_flags(enum Flags *flag_buffer, const char *flag_string)
{
    for (int i = 0; i < sizeof STORE_FLAGS / sizeof STORE_FLAGS[0]; ++i)
    {
        const enum Flags flag = (1 << i);
        if (strstr(flag_string, STORE_FLAGS[flag].long_flag))
        {
            *flag_buffer |= flag;
        }
    }
}

static int store_set_mail_directory(Email *email, void *arg)
{
    (void) arg;
    if (email->flags & FLAG_SEEN) // Seen/replied messages reside in cur  // TODO: Replied without seen error checking
    {
        memcpy(email->dir, "cur", 3);
    }
    else //If the message is not seen  //TODO PAUL: REPLIED without seen?
    {
        memcpy(email->dir, "new", 3);
    }

    return 0;
}

static void store_handle_flag_input(const char *flag_action, EmailContext *email_context, const char *flag_string)
{
    enum Flags user_flags = 0;
    store_parse_user_flags(&user_flags, flag_string);

    if (strncmp(flag_action, STORE_ADD_FLAGS, sizeof(STORE_ADD_FLAGS) - 1) == 0)
    {
        iterate_message_set(email_context, store_add_bit_flags, &user_flags);
    }
    else if (strncmp(flag_action, STORE_REMOVE_FLAGS, sizeof(STORE_REMOVE_FLAGS) - 1) == 0)
    {
        iterate_message_set(email_context, store_remove_bit_flags, &user_flags);
    }
    else if (strncmp(flag_action, STORE_REPLACE_FLAGS, sizeof(STORE_REPLACE_FLAGS) - 1) == 0)
    {
        iterate_message_set(email_context, store_replace_bit_flags, &user_flags);
    }
    iterate_message_set(email_context, store_set_mail_directory, NULL);
}

static int build_mail_context(EmailContext *context, char *message_set, const char *path)
{
    int mail_count;
    if ((mail_count = retrieve_mails(path, context->emails)) < 0) return mail_count;
    context->message_count = parse_message_set(&context->message_nums, message_set, mail_count);
    //TODO more complex 2:4,7,10:*

    if (mail_count < context->message_count)
    {
        fprintf(stderr, "Message quantity too large!");
        return -2;

    }

    qsort(context->emails, mail_count, sizeof(Email), email_comp);

    return mail_count;
}

int maildir_store(const Session *session, char *message_set, const char *flag_action, const char *flags)
{
    lock_mutex(-1);

    int retval = 0;
    EmailContext old_context = {0};
    EmailContext new_context = {0};

    if (build_mail_context(&old_context, message_set, session->current_path) < 0)
    {
        retval = -2;
        goto END;
    }

     // sort by timestamp (last edited)
    memcpy(&new_context, &old_context, sizeof(EmailContext));

    store_handle_flag_input(flag_action, &new_context, flags);
    retval = transfer_email_context(&old_context, &new_context, session->username);

    if (complete_command(session, "", "STORE") < 0) retval = -3;

    END:
    unlock_mutex(-2);


    return retval;
}

static int expunge_expunge_folder(const char *path)
{
    int retval = 0;
    DIR *dir;
    if ((dir = opendir(path)) == NULL)
    {
        fprintf(stderr, "Couldn't open dir");
        retval = -1;
        goto END;
    }

    struct dirent *user_entry;
    for (int i = 0; i < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++i)
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;

        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, user_entry->d_name);

        enum Flags flags = 0;
        if (retrieve_flags_from_filename(&flags, user_entry->d_name) < 0)
        {
            fprintf(stderr, "Couldn't retrieve flags from %s", user_entry->d_name);
            retval = -2;
            goto END;
        }

        if (flags & FLAG_DELETE)
        {
            if (remove(full_path) != 0)
            {
                fprintf(stderr, "Couldn't remove file: %s", full_path);
                retval = -3;
                goto END;
            }
        }
    }

    END:
    if (closedir(dir) < 0)
    {
        fprintf(stderr, "Couldn't close dir");
        retval = -3;
    }

    return retval;
}

int maildir_expunge(const Session *session)
{
    lock_mutex(-1);
    int retval = 0;

    for (int i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
    {
        char buffer[BUFFER_SIZE];
        snprintf(buffer, BUFFER_SIZE, "%s/%s", session->current_path, MAILDIR_FOLDERS[i]);
        if (expunge_expunge_folder(buffer) < 0)
        {
            retval = -2;
            goto END;
        }
    }

    if (complete_command(session, "", "EXPUNGE") < 0) retval = -3;

    END:
    unlock_mutex(-2);

    return retval;
}

//
// static char* translate_dir(const char *dir)
// {
// }

int maildir_select(const Session *session, const char *dir)
{
    return 0;
}

static int read_email(char *buffer, const Email *email, const char *username)
{
    int retval = 0;

    char filepath[BUFFER_SIZE];

    construct_mail_path(filepath, email, username);

    FILE *file = fopen(filepath, "r");
    if (!file) return -1;

    if (!fread(buffer, sizeof(char), MAX_EMAIL_CONTENT_LEN, file)) retval = -2;

    fclose(file);

    return retval;
}

static int read_email_header(char *buffer, size_t *header_len, const Email *email, const char *username)
{
    if (read_email(buffer, email, username) < 0) return -1;

    char *header_end = strstr(buffer, "\r\n\r\n");
    if (!header_end) return -2;
    header_end += 2;
    *header_end = 0;
    *header_len = header_end - buffer;

    return 0;
}

static void fetch_body_construct_flag_response(char *buffer, const enum Flags flags)
{
    size_t offset = 0;
    for (int i = 0; i < sizeof STORE_FLAGS / sizeof STORE_FLAGS[0]; ++i)
    {
        const enum Flags current_flag = (1 << i);
        if (flags & current_flag)
        {
            offset += snprintf(
                buffer + offset,
                BUFFER_SIZE - offset,
                "%s ",
                STORE_FLAGS[current_flag].long_flag);
        }
    }
    buffer[offset - 1] = 0;
}

int fetch_body_handle_header(const Session *session, const char *header, const EmailContext *context)
{
    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;
        char email_content_buffer[MAX_EMAIL_CONTENT_LEN] = {0};
        char response_buffer[MAX_EMAIL_CONTENT_LEN];

        size_t header_len;

        if (read_email_header(email_content_buffer, &header_len, current_email, session->username) < 0) return -1;

        snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN, FETCH_BODY_RESPONSE_STRING,
            email_index + 1,
            "HEADER",
            "",
            header_len,
            email_content_buffer);

        send_response(session, response_buffer);
    }

    return 0;
}

static int fetch_parse_user_header_fields(char *buffer, size_t *header_len, char **header_fields)
{
    int retval = 0;

    regex_t regex;
    regmatch_t matches[1];

    if (regcomp(&regex, REGEX_USER_FLAGS, REG_EXTENDED))
    {
        fprintf(stderr, "Regex compilation failed!");
        return -2;
    }
    while (regexec(&regex, *header_fields, 1, matches, 0) == 0) //FIXME
    {
        const regoff_t match_size = matches[0].rm_eo - matches[0].rm_so;
        *header_fields += matches[0].rm_eo + 1;
        if (match_size > BUFFER_SIZE)
        {
            retval = -1;
            goto END;
        }
        strncpy(buffer, *header_fields, match_size);
        buffer[match_size - 1] = 0;
        *header_len = match_size;
    }

    END:
    regfree(&regex);

    return retval;
}

static int fetch_header_get_user_header_fields(char *user_header_fields, char *email_headers, char *buffer, size_t *header_len)
{
    char *tok[MAX_TOK];
    tokenize_string(tok, user_header_fields);
    char *save_ptr;
    const char *line = strtok_r(email_headers, "\r\n", &save_ptr);
    size_t offset = 0;
    while (line)
    {
        size_t current_header_len = 0;
        char current_header_buffer[BUFFER_SIZE] = {0};
        if (fetch_parse_user_header_fields(current_header_buffer, &current_header_len, tok + 1)) return -1;
        if (strncmp(current_header_buffer, line, current_header_len) == 0)
        {
            offset += snprintf(buffer + offset, BUFFER_SIZE - offset, "%s\r\n", line);
        }

        line = strtok_r(NULL, "\r\n", &save_ptr);
    }

    *header_len = offset;

    return 0;
}

int fetch_body_handle_header_fields(const Session *session, const char *user_header_fields, const EmailContext *context)
{
    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;
        char email_header_buffer[MAX_EMAIL_CONTENT_LEN] = {0};
        char user_header_buffer[MAX_EMAIL_CONTENT_LEN] = {0};
        size_t header_len = 0;
        if (read_email_header(email_header_buffer, &header_len, current_email, session->username) < 0) return -1;

        size_t total_len = 0;

        if (fetch_header_get_user_header_fields((char *) user_header_fields, email_header_buffer, user_header_buffer, &total_len) < 0) return -2;


        char response_buffer[MAX_EMAIL_CONTENT_LEN] = {0};
        snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN, FETCH_BODY_RESPONSE_STRING,
            email_index + 1,
            "HEADER.FIELDS ",
            user_header_fields,
            total_len,
            user_header_buffer);

        if (send_response(session, response_buffer) < 0) return -3;
    }

    return 0;
}

int fetch_body_handle_header_fields_not(const Session *session, const char *neg_header_field, const EmailContext *context)
{

    return 0;
}

int fetch_body_text(const Session *session, const char *text, const EmailContext *context)
{

    return 0;
}

int fetch_body_mime(const Session *session, const char *mime, const EmailContext *context)
{

    return 0;
}

int fetch_handle_all(const Session *session, const char *all, const EmailContext *context)
{

    return 0;
}

int fetch_handle_body(const Session *session, const char *args, const EmailContext *context)
{
    regex_t regex;

    for (int i = 0; i < sizeof BODY_ARGS / sizeof BODY_ARGS[0]; ++i)
    {
        regmatch_t matches[1];
        if (regcomp(&regex, BODY_ARGS[i].regex_arg, REG_EXTENDED))
        {
            fprintf(stderr, "Regex compilation failed!");
            return -1;
        }
        const char *cursor   = args;
        size_t counter = 0;
        while (regexec(&regex, cursor, 1, matches, 0) == 0)
        {
            BODY_ARGS[i].function(session, cursor, context);
            if (counter >= MAX_TOK) break;
            cursor += matches[0].rm_eo + 1;
            counter++;
        }
    }

    regfree(&regex);

    return 0;
}

int fetch_handle_envelope(const Session *session, const char *envelope, const EmailContext *context)
{

    return 0;
}

int fetch_handle_flags(const Session *session, const char *flags, const EmailContext *context)
{
    (void) flags;
    int retval = 0;
    for (int i = 0; i < MAX_EMAILS_PER_DIR; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;
        char response_buffer[BUFFER_SIZE];
        char flag_buffer[BUFFER_SIZE];
        fetch_body_construct_flag_response(flag_buffer, current_email->flags);
        snprintf(response_buffer, BUFFER_SIZE, FETCH_FLAGS_RESPONSE_STRING, email_index + 1, flag_buffer);
        retval |= send_response(session, response_buffer);
    }

    return retval;
}

int fetch_handle_uid(const Session *session, const char *uid, const EmailContext *context)
{
    (void)uid;
    int retval = 0;
    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;
        char buffer[BUFFER_SIZE];
        snprintf(buffer, BUFFER_SIZE, FETCH_UID_RESPONSE_STRING, email_index + 1, current_email->id);
        retval |= send_response(session, buffer);
    }

    return retval;
}


static int fetch_select_fetch_mode(const Session *session, const EmailContext *context, const char *data_item)
{
    regex_t regex;

    for (int i = 0; i < sizeof FETCH_DATA_ITEMS / sizeof FETCH_DATA_ITEMS[0]; ++i)
    {
        regmatch_t matches[1];
        if (regcomp(&regex, FETCH_DATA_ITEMS[i].regex_arg, REG_EXTENDED))
        {
            fprintf(stderr, "Invalid Regular Expression: %s\n", FETCH_DATA_ITEMS[i].regex_arg);
            return -1;
        }
        const char *cursor   = data_item;
        size_t counter = 0;
        while (regexec(&regex, cursor, 1, matches, 0) == 0)
        {
            FETCH_DATA_ITEMS[i].function(session, cursor + matches[0].rm_so, context);
            if (counter >= MAX_TOK) break;
            cursor += matches[0].rm_eo + 1;
            counter++;
        }
    }

    regfree(&regex);

    return 0;
}

int maildir_fetch(const Session *session, char *message_set, const char *data_item)
{
    lock_mutex(-1);
    int retval = 0;
    EmailContext context = {0};
    if (build_mail_context(&context, message_set,session->current_path) < 0)
    {
        retval = -2;
        goto END;
    }

    if (fetch_select_fetch_mode(session, &context, data_item) < 0 )
    {
        retval = -3;
        goto END;
    }

    if (complete_command(session, "", "FETCH") < 0) retval = -4;

    END:
    unlock_mutex(-5);

    return retval;
}

void cleanup_maildir(void)
{
    pthread_mutex_destroy(&mutex);
}
