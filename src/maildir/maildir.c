#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <pthread.h>
#include <regex.h>
#include <limits.h>

#include "maildir.h"
#include "maildirdef.h"
#include "../helper/helper.h"
#include "../helper/maildir_helper.h"

const char *MAILDIR_FOLDERS[3] = {"new", "cur", "tmp"};
const char *RELEVANT_MAILDIR_FOLDERS[2] = {"new", "cur"};

//TODO unique error codes

//
// Created by escha on 30.12.2024.
//

/*
 * Error scheme:
 * 0: Success
 * -99 - 0: Failure (IMAP Syntax error or internal error)
 * <= -100: Failure (IMAP unsuccessful completion)
 */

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

#define open_folder(dir, path, retval) do {     \
if ((dir = opendir(path)) == NULL) {            \
    fprintf(stderr, "Couldn't open Maildir\n"); \
    return retval;                              \
}}while(0)

#define close_folder(dir, retval) do {           \
if (closedir(dir) < 0){                          \
    fprintf(stderr, "Couldn't close Maildir\n"); \
    return retval;                               \
}}while(0)


static int iterate_message_set(
    const Session *session,
    EmailContext *context,
    int (*function_ptr)(const Session *, Email *, size_t, void *),
    void *function_param)
{
    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        Email *current_email     = context->emails + email_index;
        if (function_ptr(session, current_email, email_index, function_param) < 0) return -1;
    }

    return 0;
}


static void list_build_attributes_string(const string_t *buffer, const enum FolderAttributes folder_attr)
{
    if (folder_attr & TRAVERSAL_HAS_CHILDREN)
    {
        snprintf(buffer->str, BUFFER_SIZE, "%s", LIST_HAS_CHILDREN_STR);
    }
    else
    {
        snprintf(buffer->str, BUFFER_SIZE, "%s", LIST_HAS_NO_CHILDREN_STR);
    }
}

static int maildir_list_notify_client(const Session *session, const enum FolderAttributes folder_attr, const char *path)
{
    char attributes_buffer[BUFFER_SIZE];
    const string_t attributes_string = {
        .str = attributes_buffer,
        .len = BUFFER_SIZE - 1
    };

    list_build_attributes_string(&attributes_string, folder_attr);
    char *subfolder_name = strstr(path, MAILDIR_ROOT);
    if (!subfolder_name) return -1;
    subfolder_name += sizeof MAILDIR_ROOT - 1;

    char response_buffer[RESPONSE_BUFFER_SIZE];
    snprintf(response_buffer, RESPONSE_BUFFER_SIZE, LIST_RESPONSE_STRING, attributes_buffer, subfolder_name);
    send_response(session, response_buffer);

    return 0;
}

static void maildir_list_convert_user_pattern_to_regex(const string_t buffer, const char *user_pattern)
{
    size_t offset = 0;
    buffer.str[0] = '^';
    offset++;

    for (size_t i = 0; i < buffer.len && user_pattern[i]; ++i)
    {
        if (user_pattern[i] == '*')
        {
            offset += snprintf(buffer.str + offset, buffer.len - offset, LIST_REGEX_STAR_CONVERTION);
        }
        else if (user_pattern[i] == '%')
        {
            offset += snprintf(buffer.str + offset, buffer.len - offset, LIST_REGEX_PERCENT_CONVERTION);
        }
        else if(is_regex_special_char(user_pattern[i]))
        {
            offset += snprintf(buffer.str + offset, buffer.len - offset, "\\%c", user_pattern[i]);
        }
        else
        {
            offset += snprintf(buffer.str + offset, buffer.len - offset, "%c", user_pattern[i]); //bound checking
        }
    }

    snprintf(buffer.str + offset, buffer.len - offset, "%c", '$');
}

static int maildir_list_build_regex_pattern(regex_t *regex, const char *user_pattern)
{
    char regex_pattern_buffer[BUFFER_SIZE] = {0};
    const string_t regex_pattern_string = {
        .str = regex_pattern_buffer,
        .len = BUFFER_SIZE - 1
    };

    maildir_list_convert_user_pattern_to_regex(regex_pattern_string, user_pattern);

    if (regcomp(regex, regex_pattern_buffer, REG_EXTENDED) != 0)
    {
        perror("Couldn't compile regex pattern");
        return -1;
    }

    return 0;
}

static bool maildir_list_matches_pattern(const regex_t *pattern, const char *path)
{
//    const char *maildir_subfolder = strstr(path, MAILDIR_ROOT);
//    if (!maildir_subfolder) return false;
//    maildir_subfolder += sizeof MAILDIR_ROOT - 1;
//    if (*maildir_subfolder == 0) return true;
//    maildir_subfolder++; // excluding "/"

    regmatch_t matches;
    if (regexec(pattern, path, 1, &matches, 0) == 0)
    {
        return true;
    }

    return false;
}

static bool is_relevant_entry(const struct dirent *user_entry)
{
    if (strcmp(user_entry->d_name, ".") == 0 || strcmp(user_entry->d_name, "..") == 0)
        return false;

    for (size_t i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
    {
        if (strcmp(user_entry->d_name, MAILDIR_FOLDERS[i]) == 0)
            return false;
    }

    return true;
}

static int maildir_list_traverse_maildir(const Session *session,
                                         const char *path,
                                         const regex_t *pattern,
                                         enum FolderAttributes *attr,
                                         const size_t rec_depth)
{
    if (rec_depth >= MAX_REC_DEPTH) return -1;

    DIR *dir;
    open_folder(dir, path, -2);

    *attr = TRAVERSAL_HAS_NO_CHILDREN;

    bool has_subfolder = false;

    struct dirent *user_entry;
    while ((user_entry = readdir(dir)))
    {
        if(!is_relevant_entry(user_entry)) continue;

        char full_path[BUFFER_SIZE] = {0};
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, user_entry->d_name);

        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1) //get file attributes
        {
            perror("stat");
            continue;
        }

        if(!S_ISDIR(file_stat.st_mode)) continue;

        has_subfolder = true;

        maildir_list_traverse_maildir(session, full_path, pattern, attr, rec_depth + 1);
        if (maildir_list_matches_pattern(pattern, user_entry->d_name) && rec_depth < MAX_REC_DEPTH - 1) // Don't report the last level
        {
            maildir_list_notify_client(session, *attr, full_path);
        }
    }

    if (has_subfolder)
    {
        *attr = TRAVERSAL_HAS_CHILDREN;
    }

    close_folder(dir, -3);

    return 0;
}

static int list_select_traversal_mode(const Session *session, const char *path, const char *pattern)
{
    lock_mutex(-1);
    int retval = 0;

    regex_t regex_pattern;
    if (maildir_list_build_regex_pattern(&regex_pattern, pattern) < 0)
    {
        retval = -2;
        goto end;
    }

    enum FolderAttributes attr;
    if (strchr(pattern, '*')) //Recursively matches everything
    {
        retval = maildir_list_traverse_maildir(session, path, &regex_pattern, &attr, 0);
    }
    else if (strchr(pattern, '%') || *pattern == 0) //Stay on the same level
    {
        retval = maildir_list_traverse_maildir(session, path, &regex_pattern, &attr, MAX_REC_DEPTH - 2);
    }

    regfree(&regex_pattern);

    end:
    unlock_mutex(-3);

    return retval;
}

int maildir_list(const Session *session, const char *reference, const char *pattern)
{
    if (!reference || !pattern) return -1;

    size_t offset = 0;
    char path[BUFFER_SIZE];
    offset += snprintf(path, BUFFER_SIZE, "%s/%s/Maildir", FILE_PATH_MAILDIR, session->username);
    if (strlen(reference) > 0)
    {
        snprintf(path + offset, BUFFER_SIZE - offset, "/%s", reference);
    }

    if (list_select_traversal_mode(session, path, pattern) != 0) return -2;
    if (complete_command(session, "", "LIST") < 0) return -3;

    return 0;
}

int maildir_create(const Session *session, const char *subfolder_name)
{
    if (!subfolder_name) return -1;

    lock_mutex(-2);
    int ret = 0;

    char subfolder_path[BUFFER_SIZE];
    snprintf(subfolder_path, BUFFER_SIZE, "%s/%s/Maildir/%s", FILE_PATH_MAILDIR, session->username, subfolder_name); // avoid buffer truncation

    DIR *dir;
    if ((dir = opendir(FILE_PATH_MAILDIR)) == NULL) // Maildir root
    {
        ret |= mkdir(FILE_PATH_MAILDIR, 0700);
    }
    if (closedir(dir) < 0)
    {
        fprintf(stderr, "Couldn't close dir");
        ret = -3;
        goto END;
    }

    ret |= mkdir(subfolder_path,0700);

    for (size_t i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
    {
        char maildir_folder[BUFFER_SIZE * 2];
        snprintf(maildir_folder, BUFFER_SIZE * 2, "%s/%s", subfolder_path, MAILDIR_FOLDERS[i]);
        ret |= mkdir(maildir_folder, 0700); // track if any of the mkdir calls fails
    }

    if (ret != 0) return -100;
    if (complete_command(session, "", "CREATE") < 0) ret = -4;

END:
    unlock_mutex(-5);

    return ret;
}

static int email_comp(const void *this, const void *that)
{
    const Email *first_email  = this;
    const Email *second_email = that;

    if (first_email->timestamp < second_email->timestamp) return -1;
    if (first_email->timestamp == second_email->timestamp) return 0;
    return 1;
}

static int retrieve_flags_from_filename(enum EmailFlags *flags, const char *file_name)
{
    char *flag_start = strstr(file_name, ";");
    if (!flag_start) return -1;
    flag_start++;

    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const enum EmailFlags flag = (1 << i);
        if (*flag_start == MAIL_FLAGS[flag].short_flag)
        {
            *flags |= flag;
        }
        flag_start++;
    }

    return 0;
}

static int retrieve_email_id(char *id, const char *file_name)
{
    size_t len = strcspn(file_name, ";");

    if (file_name[len] != ';' || len > MAX_FILE_NAME - 2) {
        return -1;
    }

    memcpy(id, file_name, len);
    id[len] = 0;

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

static int process_mailbox(const char *current_mailbox, Email emails[MAX_EMAILS_PER_DIR], ssize_t *mail_count) //TODO convert to mailcontext
{
    DIR *dir;
    int retval = 0;
    open_folder(dir, current_mailbox, -1);

    struct dirent *user_entry;
    for (int j = 0; j < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++j)
    {
        Email *current_email = emails + *mail_count;
        if (strcmp(user_entry->d_name, ".") == 0 || strcmp(user_entry->d_name, "..") == 0)
            continue;

        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", current_mailbox, user_entry->d_name);

        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1)
        {
            perror("stat");
            continue;
        }

        if (S_ISREG(file_stat.st_mode)) //TODO refactor
        {
            current_email->timestamp = file_stat.st_mtim.tv_sec;
            if (retrieve_email_id(current_email->id, user_entry->d_name) != 0)
            {
                fprintf(stderr, "Couldn't retrieve id from %s", user_entry->d_name);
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
    close_folder(dir, -5);

    return retval;
}


static ssize_t retrieve_mails(const char *path, Email emails[MAX_EMAILS_PER_DIR])
{
    ssize_t mail_count = 0;
    for (size_t i = 0; i < sizeof RELEVANT_MAILDIR_FOLDERS / sizeof RELEVANT_MAILDIR_FOLDERS[0]; ++i) // cur or tmp
    {
        char current_mailbox[BUFFER_SIZE];
        snprintf(current_mailbox, BUFFER_SIZE, "%s/%s", path, RELEVANT_MAILDIR_FOLDERS[i]);

        if (process_mailbox(current_mailbox, emails, &mail_count) < 0) return -1;
    }
    return mail_count;
}

static int transfer_email_context(const EmailContext *old_context, const EmailContext *new_context)
{
    for (size_t i = 0; i < old_context->message_count; ++i)
    {
        const size_t old_email_index = old_context->message_nums[i] - 1;
        const size_t new_email_index = new_context->message_nums[i] - 1;

        const Email *old_email = old_context->emails + old_email_index;
        const Email *new_email = new_context->emails + new_email_index;

        char old_path[BUFFER_SIZE]  = {0};
        const string_t old_path_str = {
            .str = old_path,
            .len = BUFFER_SIZE - 1
        };

        char new_path[BUFFER_SIZE]  = {0};
        const string_t new_path_str = {
            .str = new_path,
            .len = BUFFER_SIZE - 1
        };

        if (construct_mail_path(old_path_str, old_email, old_context->path) < 0) return -1;
        if (construct_mail_path(new_path_str, new_email, old_context->path) < 0) return -1;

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
        long long num = parse_unsigned_number(tok, MAX_EMAILS_PER_DIR);
        if(num < 0) return num_messages;
        message_nums[num_messages] = (size_t) num;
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
    char *slice          = strchr(message_set, ':');
    if (!slice)
    {
        fprintf(stderr, "Invalid slice!");
        return 0;
    }
    *slice                    = 0;
    const char *start_num_str = message_set;
    const char *stop_num_str  = slice + 1;
    long long num1            = parse_unsigned_number(start_num_str, MAX_EMAILS_PER_DIR);
    if(num1 < 0) return 0;
    const size_t start_num    = (size_t) num1;
    long long num2            = parse_unsigned_number(stop_num_str, MAX_EMAILS_PER_DIR);
    if(num2 < 0) return 0;
    const size_t stop_num     = (size_t) num2;
    size_t message_count      = 0;
    for (; message_count <= stop_num - start_num; ++message_count)
    {
        message_nums[message_count] = message_count + start_num;
    }

    return message_count;
}

static size_t parse_message_set(size_t (*message_nums)[MAX_EMAILS_PER_DIR], char *message_set, const ssize_t mail_count)
{
    if (*message_set == '*')
    {
        parse_message_set_all(message_nums);
        return mail_count; //TODO this is clunky
    }
    if (strchr(message_set, ':'))
    {
        return parse_message_set_slice(message_nums, message_set);
    }

    return parse_message_set_normal(message_nums, message_set);
}

static int store_add_bit_flags(const Session *session, Email *email, const size_t i, void *arg)
{
    (void) session;
    (void) i;
    const enum EmailFlags flags = *(enum EmailFlags *) arg;
    email->flags |= flags;
    return 0;
}

static int store_remove_bit_flags(const Session *session, Email *email, const size_t i, void *arg)
{
    (void) session;
    (void) i;
    const enum EmailFlags flags = *(enum EmailFlags *) arg;
    email->flags &= ~flags;
    return 0;
}

static int store_replace_bit_flags(const Session *session, Email *email, const size_t i, void *arg)
{
    (void) session;
    (void) i;
    const enum EmailFlags flags = *(enum EmailFlags *) arg;
    email->flags                = flags;
    return 0;
}

static void store_parse_user_flags(enum EmailFlags *flag_buffer, const char *flag_string)
{

    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const enum EmailFlags flag = (1 << i);
        if (strstr(flag_string, MAIL_FLAGS[flag].long_store_flag))
        {
            *flag_buffer |= flag;
        }
    }
}

static int store_set_mail_directory(const Session *session, Email *email, const size_t i, void *arg)
{
    (void) session;
    (void) arg;
    (void) i;
    if (email->flags & FLAG_SEEN) // Seen/replied messages reside in cur  // TODO: Replied without seen error checking
    {
        memcpy(email->dir, "cur", 3);
    }
    else //If the message is not seen
    {
        memcpy(email->dir, "new", 3);
    }

    return 0;
}

static int store_handle_flag_input(const Session *session, const char *flag_action, EmailContext *email_context,
                                   const char *flag_string)
{
    enum EmailFlags user_flags = 0;
    store_parse_user_flags(&user_flags, flag_string);

    if (strncmp(flag_action, STORE_ADD_FLAGS, sizeof(STORE_ADD_FLAGS) - 1) == 0)
    {
        if (iterate_message_set(session, email_context, store_add_bit_flags, &user_flags) < 0) return -1;
    }
    else if (strncmp(flag_action, STORE_REMOVE_FLAGS, sizeof(STORE_REMOVE_FLAGS) - 1) == 0)
    {
        if (iterate_message_set(session, email_context, store_remove_bit_flags, &user_flags) < 0) return -2;
    }
    else if (strncmp(flag_action, STORE_REPLACE_FLAGS, sizeof(STORE_REPLACE_FLAGS) - 1) == 0)
    {
        if (iterate_message_set(session, email_context, store_replace_bit_flags, &user_flags) < 0) return -3;
    }

    if (iterate_message_set(session, email_context, store_set_mail_directory, NULL) < 0) return -4;

    return 0;
}

static ssize_t build_mail_context(EmailContext *context, char *message_set, const Session *session)
{
    ssize_t mail_count;
    if ((mail_count = retrieve_mails(session->current_path, context->emails)) < 0) return mail_count;
    // TODO
    context->message_count = parse_message_set(&context->message_nums, message_set, mail_count);
    //TODO more complex 2:4,7,10:*

    if ((size_t) mail_count < context->message_count)
    {
        fprintf(stderr, "Message quantity too large!");
        return -2;
    }

    strncpy(context->username, session->username, MAX_USER_LEN);
    context->username[MAX_USER_LEN - 1] = 0;

    strncpy(context->path, session->current_path, BUFFER_SIZE);
    context->path[BUFFER_SIZE - 1] = 0;

    qsort(context->emails, mail_count, sizeof(Email), email_comp);

    return mail_count;
}

int maildir_store(const Session *session, char *message_set, const char *flag_action, const char *flags)
{
    if (!message_set || !flag_action || !flags) return -1;

    lock_mutex(-2);

    int retval               = 0;
    EmailContext old_context = {0};
    EmailContext new_context = {0};

    if (build_mail_context(&old_context, message_set, session) < 0)
    {
        retval = -3;
        goto END;
    }

    // sort by timestamp (last edited)
    memcpy(&new_context, &old_context, sizeof(EmailContext));

    if (store_handle_flag_input(session, flag_action, &new_context, flags) < 0)
    {
        retval = -4;
        goto END;
    }

    retval = transfer_email_context(&old_context, &new_context);

    if (complete_command(session, "", "STORE") < 0) retval = -5;

END:
    unlock_mutex(-6);


    return retval;
}

static int expunge_expunge_folder(const char *path)
{
    int retval = 0;
    DIR *dir;
    open_folder(dir, path, -1);


    struct dirent *user_entry;
    for (int i = 0; i < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++i)
    {
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0)
            continue;

        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, user_entry->d_name);

        enum EmailFlags flags = 0;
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
    close_folder(dir, -3);

    return retval;
}

int maildir_expunge(const Session *session)
{
    lock_mutex(-1);
    int retval = 0;

    for (size_t i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
    {
        char buffer[BUFFER_SIZE * 2];
        snprintf(buffer, BUFFER_SIZE * 2, "%s/%s", session->current_path, MAILDIR_FOLDERS[i]);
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

static int maildir_select_select_inbox(Session *session, const char *dir)
{
    if (strncmp(STANDARD_INBOX, dir, sizeof(STANDARD_INBOX) - 1) != 0) return -1;

    char *subfolder_start = strchr(dir, '/');
    if (!subfolder_start)
    {
        snprintf(session->current_path, BUFFER_SIZE, "%s/%s/Maildir", FILE_PATH_MAILDIR, session->username);
    }
    else
    {
        snprintf(session->current_path, BUFFER_SIZE, "%s/%s/Maildir%s", FILE_PATH_MAILDIR, session->username,
                 subfolder_start);
    }

    DIR *directory;
    open_folder(directory, session->current_path, -100);

    session->selected_state = true;

    close_folder(directory, -1);

    return 0;
}

static int maildir_select_count_unseen_emails(const Session *session, Email *email, size_t mail_index, void *arg)
{
    (void) session;
    (void) email;
    (void) mail_index;

    size_t *unseen_count = arg;

    if ((email->flags & FLAG_SEEN) == 0) (*unseen_count)++;

    return 0;
}

static int maildir_select_get_flags_from_mail_inbox(const Session *session, Email *email, size_t mail_index, void *arg)
{
    (void) session;
    (void) email;
    (void) mail_index;

    enum EmailFlags *flags = arg;

    *flags |= email->flags;

    return 0;
}

static void email_bitflags_to_string(char *buffer, const enum EmailFlags flags)
{
    size_t offset = 0;
    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const enum EmailFlags current_flag = (1 << i);
        if (flags & current_flag)
        {
            offset += snprintf(
                buffer + offset,
                BUFFER_SIZE - offset,
                "%s ",
                MAIL_FLAGS[current_flag].long_store_flag);
        }
    }
    buffer[offset - 1] = 0;
}

int maildir_select(Session *session, const char *dir)
{
    if (!dir) return -1;

    int ret;
    if ((ret = maildir_select_select_inbox(session, dir)) != 0) return ret;

    EmailContext context = {0};
    if (build_mail_context(&context, "*", session) < 0) return -3;

    size_t unseen_count = 0;
    iterate_message_set(session, &context, maildir_select_count_unseen_emails, &unseen_count);

    enum EmailFlags flags = 0;
    iterate_message_set(session, &context, maildir_select_get_flags_from_mail_inbox, &flags);

    char flags_response_buffer[BUFFER_SIZE] = {0};
    email_bitflags_to_string(flags_response_buffer, flags);

    char response_buffer[BUFFER_SIZE * 2] = {0};
    snprintf(response_buffer, BUFFER_SIZE * 2, SELECT_RESPONSE_STRING,
             context.message_count,
             unseen_count,
             flags_response_buffer);

    if (send_response(session, response_buffer) < 0) return -4;
    if (complete_command(session, "[READ-WRITE] ", "SELECT") < 0) return -5;

    return 0;
}

int fetch_body_handle_all(const Session *session, Email *email, size_t email_index, void *arg)
{
    (void) arg;

    string_t email_content;
    if ((email_content = read_whole_email(email, session->current_path)).str == NULL) return -1;

    char response_buffer[MAX_EMAIL_CONTENT_LEN] = {0};
    snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN, FETCH_BODY_RESPONSE_STRING,
             email_index,
             "",
             email_content.len,
             email_content.str);

    send_response(session, response_buffer);


    free(email_content.str);

    return 0;
}

int fetch_body_handle_header(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void) arg;

    char response_buffer[MAX_EMAIL_CONTENT_LEN];

    string_t email_content;
    if ((email_content = read_email_headers(email, session->current_path)).str == NULL) return -1;

    snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN, FETCH_BODY_RESPONSE_STRING,
             email_index + 1,
             "HEADER",
             email_content.len,
             email_content.str);

    send_response(session, response_buffer);

    free(email_content.str);

    return 0;
}

static int fetch_parse_user_args(char *args, char *tok_buffer[MAX_TOK])
{
    char *save_ptr;
    char *arg = strtok_r(args, " ", &save_ptr);
    for (int i = 0; i < MAX_TOK && arg; ++i)
    {
        tok_buffer[i] = arg;

        arg = strtok_r(NULL, " ", &save_ptr);
    }
    return 0;
}

static int fetch_process_email_headers(
    char *header_content,
    const char *header_query,
    const bool exclude_headers,
    string_t *response_headers_buffer)
{
    char header_query_copy[BUFFER_SIZE];
    strncpy(header_query_copy, header_query, BUFFER_SIZE);
    char *user_arg_tok[MAX_TOK] = {NULL};
    fetch_parse_user_args(header_query_copy, user_arg_tok);

    size_t offset = 0;
    char *save_ptr;
    const char *header_line = strtok_r(header_content, "\r\n", &save_ptr);
    while (header_line)
    {
        if (*header_line == '\t') goto SKIP;

        char current_header_name[BUFFER_SIZE];
        char *header_name_end = memccpy(current_header_name, header_line, ':', BUFFER_SIZE);
        if (header_name_end == NULL) return -1;
        header_name_end[-1] = 0;

        bool found_header = false;
        for (int token_index = 0; token_index < MAX_TOK && user_arg_tok[token_index]; ++token_index)
        {
            //TODO this has O^2 which is horrible
            if (strncmp(current_header_name, user_arg_tok[token_index], BUFFER_SIZE) == 0)
            {
                found_header = true;
                break;
            }
        }

        if ((found_header && !exclude_headers) || (!found_header && exclude_headers))
        {
            offset += snprintf(response_headers_buffer->str + offset, response_headers_buffer->len - offset, "%s\r\n",
                               header_line);
        }

    SKIP:
        header_line = strtok_r(NULL, "\r\n", &save_ptr);
    }

    response_headers_buffer->len = offset;
    return 0;
}


int fetch_body_handle_header_fields(const Session *session, Email *email, const size_t email_index, void *arg)
{
    string_t header_content;
    if ((header_content = read_email_headers(email, session->current_path)).str == NULL) return -2;

    char response_headers[MAX_EMAIL_CONTENT_LEN];
    string_t response_buffer_str = {
        .str = response_headers,
        .len = MAX_EMAIL_CONTENT_LEN - 1
    };

    if (fetch_process_email_headers(header_content.str, arg, false, &response_buffer_str) < 0)
    {
        free(header_content.str);
        return -3;
    }


    char response[MAX_EMAIL_CONTENT_LEN * 2];
    snprintf(response, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_FIELDS_RESPONSE_STRING,
             email_index + 1,
             (char *) arg,
             response_buffer_str.len,
             response_headers);

    send_response(session, response);

    free(header_content.str);

    return 0;
}

int fetch_body_handle_header_fields_not(const Session *session, Email *email, const size_t email_index, void *arg)
{
    char arg_copy[BUFFER_SIZE];
    strncpy(arg_copy, arg, BUFFER_SIZE);
    char *user_arg_tok[MAX_TOK] = {NULL};
    fetch_parse_user_args(arg_copy, user_arg_tok);

    string_t header_content;
    if ((header_content = read_email_headers(email, session->current_path)).str == NULL) return -2;

    char response_headers[MAX_EMAIL_CONTENT_LEN];
    string_t response_headers_str = {
        .str = response_headers,
        .len = MAX_EMAIL_CONTENT_LEN - 1
    };

    if (fetch_process_email_headers(header_content.str, arg, true, &response_headers_str) < 0)
    {
        free(header_content.str);
        return -3;
    }

    char response[MAX_EMAIL_CONTENT_LEN * 2];
    snprintf(response, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_FIELDS_NOT_RESPONSE_STRING,
             email_index + 1,
             (char *) arg,
             response_headers_str.len,
             response_headers_str.str);

    send_response(session, response);

    free(header_content.str);

    return 0;
}

static int fetch_body_mime_retrieve_boundary(const char *email_content, string_t *buffer)
{
    // regex_t regex;
    // regmatch_t matches[2];
    //
    // if (regcomp(&regex, FETCH_BODY_REGEX_MIME_PART, REG_EXTENDED))
    // {
    //     fprintf(stderr, "Couldn't compile regex");
    //     return -1;
    // }
    // if (regexec(&regex, email_content, 2, matches, 0) == 0)
    // {
    //     if (matches[1].rm_so >= 0)
    //     {
    //         const regoff_t boundary_size = matches[1].rm_eo - matches[1].rm_so;
    //         if (boundary_size >= buffer_size) return -2;
    //         strncpy(buffer, email_content + matches[1].rm_so, boundary_size);
    //         buffer[boundary_size] = 0;
    //     }
    //     else
    //     {
    //         return -3;
    //     }
    // }

    const char *boundary_start = strstr(email_content, "boundary=\"");
    if (!boundary_start) return -1;

    char format[64];
    snprintf(format, 64, "boundary=\"%%%zu[^\"]\"", buffer->len - 1);
    if (sscanf(boundary_start, format, buffer->str) == 0) return -2;

    buffer->len = strlen(buffer->str);

    return 0;
}

static int fetch_body_mime_extract_mime_part(const string_t boundary, char **mime_part_end, const string_t buffer)
{
    const char *mime_part_start = strstr(*mime_part_end, boundary.str);
    if (!mime_part_start) return -1;
    mime_part_start = strstr(mime_part_start, "\r\n");
    if (!mime_part_start) return -2;
    mime_part_start += 2;
    *mime_part_end = strstr(mime_part_start, boundary.str);
    if (!*mime_part_end) return -3;

    const ptrdiff_t mime_part_len = *mime_part_end - mime_part_start;
    if ((size_t) mime_part_len >= buffer.len) return -4;
    memcpy(buffer.str, mime_part_start, mime_part_len - 1);

    return 0;
}

// Somehow strtok_r and REGEX fails with this task. So manual it is...
// PS: I hate this too...
// Refactoring is left as an exercise for the reader :)
static int fetch_body_mime_rec_retrieve_mime_part(const Session *session,
                                                  const char *email_content,
                                                  const size_t mime_part,
                                                  const string_t *mime_part_buffer,
                                                  const size_t current_rec_depth,
                                                  size_t *mime_part_counter)
{
    if (current_rec_depth >= MAX_REC_DEPTH || mime_part == 0) return -1;

    char boundary[BUFFER_SIZE + 2] = "--"; //I think those are always leading...
    string_t boundary_str          = {
        .str = boundary + 2,
        .len = BUFFER_SIZE + 1
    };

    if (fetch_body_mime_retrieve_boundary(email_content, &boundary_str) < 0)
    {
        if (*mime_part_counter == mime_part) // Found the mime part
        {
            char *last_line_end = strrchr(email_content, '\n');
            if (!last_line_end) return -2;
            *last_line_end = 0;
            strncpy(mime_part_buffer->str, email_content, mime_part_buffer->len);
            return 0;
        }
        (*mime_part_counter)++; // Bottom level. No more nested mime parts.
        return -3;
    }

    char *header_end = strstr(email_content, "\r\n\r\n");
    if (!header_end) return -4;
    char *mime_part_end = header_end;

    for (size_t mime_num = 1; mime_num <= mime_part; ++mime_num)
    {
        char mime_content[MAX_EMAIL_CONTENT_LEN] = {0};
        const string_t mime_content_str          = {
            .str = mime_content,
            .len = MAX_EMAIL_CONTENT_LEN - 1
        };

        if (fetch_body_mime_extract_mime_part(boundary_str, &mime_part_end, mime_content_str) < 0) return -5;

        const int ret = fetch_body_mime_rec_retrieve_mime_part(session, mime_content, mime_part, mime_part_buffer,
                                                               current_rec_depth + 1, mime_part_counter);
        if (ret == 0) return 0;
    }

    return -6;
}

int fetch_body_handle_mime(const Session *session, Email *email, const size_t email_index, void *arg)
{
    string_t email_content;
    if ((email_content = read_whole_email(email, session->current_path)).str == NULL) return -2;

    char mime_part_buffer[MAX_EMAIL_CONTENT_LEN] = {0};
    const string_t mime_part_str                 = {
        .str = mime_part_buffer,
        .len = MAX_EMAIL_CONTENT_LEN - 1
    };

    // const size_t mime_part = *(size_t *) arg;
    ssize_t mime_part;
    if ((mime_part = parse_unsigned_number(arg, SSIZE_MAX)) < 0) return -3;
    size_t mime_counter = 1;
    if (fetch_body_mime_rec_retrieve_mime_part(session,
                                               email_content.str,
                                               (size_t) mime_part,
                                               &mime_part_str,
                                               0,
                                               &mime_counter) < 0)
        return -4;


    char response_buffer[MAX_EMAIL_CONTENT_LEN * 2];
    snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_RESPONSE_STRING,
             email_index + 1,
             (char *) arg,
             strlen(mime_part_buffer),
             mime_part_buffer);

    if (send_response(session, response_buffer) < 0) return -4;


    free(email_content.str);


    return 0;
}

int fetch_body_handle_text(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void) arg;

    string_t email_content;
    if ((email_content = read_whole_email(email, session->current_path)).str == NULL) return -1;

    char buffer[MAX_EMAIL_CONTENT_LEN] = {0};
    string_t buffer_str = {
        .str = buffer,
        .len = MAX_EMAIL_CONTENT_LEN -1
    };

    size_t mime_counter = 1;
    if (fetch_body_mime_rec_retrieve_mime_part(session, email_content.str, 1, &buffer_str, 0, &mime_counter) < 0 ) return -2;

    if (strstr(buffer_str.str, "Content-Type: text/plain;"))
    {
        char *mime_header_end = strstr(buffer_str.str, "\r\n\r\n");
        if (!mime_header_end) return -3;
        mime_header_end += 4;

        char response_buffer[MAX_EMAIL_CONTENT_LEN * 2];
        snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_RESPONSE_STRING,
            email_index,
            "TEXT",
            strlen(buffer_str.str),
            mime_header_end);
        if (send_response(session, response_buffer) < 0) return -4;
    }

    free(email_content.str);

    return -5;
}

int fetch_handle_flags(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void) arg;

    int retval = 0;
    char response_buffer[RESPONSE_BUFFER_SIZE];
    char flag_buffer[BUFFER_SIZE];
    email_bitflags_to_string(flag_buffer, email->flags);
    snprintf(response_buffer, RESPONSE_BUFFER_SIZE, FETCH_FLAGS_RESPONSE_STRING, email_index + 1, flag_buffer);
    retval |= send_response(session, response_buffer);

    return retval;
}

static int fetch_select_fetch_mode(const Session *session, EmailContext *context, const char *data_item)
{
    for (size_t i = 0; i < sizeof FETCH_DATA_ITEMS / sizeof FETCH_DATA_ITEMS[0]; ++i)
    {
        regex_t regex;
        regmatch_t matches[2];
        if (regcomp(&regex, FETCH_DATA_ITEMS[i].regex_arg, REG_EXTENDED))
        {
            fprintf(stderr, "Invalid Regular Expression: %s\n", FETCH_DATA_ITEMS[i].regex_arg);
            return -1;
        }
        if (regexec(&regex, data_item, 2, matches, 0) == 0)
        {
            char user_args[BUFFER_SIZE] = {0}; //capture the arg in ()
            if (matches[1].rm_so >= 0)
            {
                const regoff_t match_len = matches[1].rm_eo - matches[1].rm_so;
                if (match_len < BUFFER_SIZE)
                {
                    strncpy(user_args, data_item + matches[1].rm_so, match_len);
                }
            }

            iterate_message_set(session, context, FETCH_DATA_ITEMS[i].callback, user_args);
            regfree(&regex);

            return 0;
        }
        regfree(&regex);
    }

    return -2;
}

int maildir_fetch(const Session *session, char *message_set, const char *data_item)
{
    if (!message_set || !data_item) return -1;

    lock_mutex(-2);
    int retval           = 0;
    EmailContext context = {0};
    if (build_mail_context(&context, message_set, session) < 0)
    {
        retval = -3;
        goto END;
    }

    if (fetch_select_fetch_mode(session, &context, data_item) < 0)
    {
        retval = -4;
        goto END;
    }

    if (complete_command(session, "", "FETCH") < 0) retval = -5;

END:
    unlock_mutex(-6);

    return retval;
}

static enum EmailFlags get_bitflag_from_search_token(const char *search_token, bool *negated)
{
    *negated = false;

    if (strncmp(search_token, "UN", 2) == 0)
    {
        search_token += 2;
        *negated = true;
    }

    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const enum EmailFlags flag = (1 << i);
        if (strcmp(search_token, MAIL_FLAGS[flag].long_search_flag) == 0) return flag;
    }

    return 0;
}

static int maildir_search_transform_context_flags(EmailContext *context, const char *flag)
{
    if (!flag) return -1;

    size_t new_message_nums[MAX_EMAILS_PER_DIR];
    size_t new_message_count = 0;

    bool negated = false;
    const enum EmailFlags user_flag = get_bitflag_from_search_token(flag, &negated);
    if (user_flag == 0) return -2;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index   = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;
        if (!negated && ((current_email->flags & user_flag) || (negated && !(current_email->flags & user_flag)))) // If it's not negated the email flags and the user one should have both one bit at same postion. If negated not.
        {
            new_message_nums[new_message_count] = email_index + 1;
            new_message_count++;
        }
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;

    return 0;
}

static int maildir_search_transform_context_headers(EmailContext *context, const char *header, const char *value)
{
    if (!header || !value) return -1;

    size_t new_message_nums[MAX_EMAILS_PER_DIR];
    size_t new_message_count = 0;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index   = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;

        string_t email_header;
        if ((email_header = read_email_headers(current_email, context->path)).str == NULL) return -3;

        const char *user_header_start = strcasestr(email_header.str, header);
        if (!user_header_start) goto SKIP;

        char *save_ptr;
        const char *line = strtok_r(email_header.str, "\r\n", &save_ptr);
        while (line)
        {
            if (strcasestr(user_header_start, value))
            {
                new_message_nums[new_message_count] = email_index + 1;
                new_message_count++;
                goto SKIP;
            }

            line = strtok_r(NULL, "\r\n", &save_ptr);
        }

    SKIP:
        free(email_header.str);
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;


    return 0;
}

static int maildir_search_transform_context_body(EmailContext *context, const char *element)
{
    if (!element) return -1;

    size_t new_message_nums[MAX_EMAILS_PER_DIR];
    size_t new_message_count = 0;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index   = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;

        string_t email_body;
        if ((email_body = read_email_body(current_email, context->path)).str == NULL) return -2;

        if (strcasestr(email_body.str, element))
        {
            new_message_nums[new_message_count] = email_index + 1;
            new_message_count++;
        }

        free(email_body.str);
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;

    return 0;
}

static int maildir_search_transform_context_complete_email(EmailContext *context, const char *element)
{
    if (!element) return -1;

    size_t new_message_nums[MAX_EMAILS_PER_DIR];
    size_t new_message_count = 0;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index   = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;

        string_t email_body;
        if ((email_body = read_whole_email(current_email, context->path)).str == NULL) return -2;

        if (strcasestr(email_body.str, element))
        {
            new_message_nums[new_message_count] = email_index + 1;
            new_message_count++;
        }

        free(email_body.str);
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;

    return 0;
}

static int maildir_search_transform_context(EmailContext *context, char **user_tokens)
{
    int retval = 0;
    int command_counter = 0;

    for (int i = 0; i < MAX_TOK - 2 && user_tokens[i]; ++i)
    {
        for (size_t token_num = 0; token_num < sizeof SEARCH_TOKENS / sizeof SEARCH_TOKENS[0]; ++token_num)
        // Jep O^2 here we go again... Might still be faster than Hashing for a Hash Map?
        {
            if (strcmp(user_tokens[i], SEARCH_TOKENS[token_num].token) == 0)
            {
                switch (SEARCH_TOKENS[token_num].class)
                {
                    // case NEGATION:
                    //
                    //     break;
                    case ALL: // all is implicit.
                        break;
                    case EMAIL_FLAG:
                        retval |= maildir_search_transform_context_flags(context, user_tokens[i]);
                        break;
                    case EMAIL_HEADER:
                        retval |= maildir_search_transform_context_headers(context, user_tokens[i], user_tokens[i + 1]);
                        break;
                    case EMAIL_BODY:
                        retval |= maildir_search_transform_context_body(context, user_tokens[i + 1]);
                        break;
                    case EMAIL_COMPLETE:
                        retval |= maildir_search_transform_context_complete_email(context, user_tokens[i + 1]);
                        break;
                    default:
                        fprintf(stderr, "Unknown Argument!");
                        return -1;
                }

                command_counter++;
                i += SEARCH_TOKENS[token_num].num_arguments; //Search after the found one...
                goto SKIP;
            }
        }
        SKIP:
        ;
    }

    if (command_counter == 0) return -1;

    return retval;
}

static int maildir_search_send_response(const Session *session, const EmailContext *answer_context)
{
    char response_buffer[BUFFER_SIZE];
    size_t offset = snprintf(response_buffer, BUFFER_SIZE, SEARCH_RESPONSE_STRING);

    for (size_t i = 0; i < answer_context->message_count; ++i)
    {
        offset += snprintf(response_buffer + offset, BUFFER_SIZE - offset, " %zu", answer_context->message_nums[i]);
    }

    if (send_response(session, response_buffer) < 0) return -1;

    return 0;
}

int maildir_search(const Session *session, char **search_tokens)
{
    lock_mutex(-1);
    int retval = 0;

    EmailContext context = {0};
    if (build_mail_context(&context, "*", session) < 0)
    {
        retval = -1;
        goto END;
    }

    if (maildir_search_transform_context(&context, search_tokens) < 0)
    {
        retval = -2;
        goto END;
    }

    if (maildir_search_send_response(session, &context) < 0)
    {
        retval = 3;
        goto END;
    }

    if (complete_command(session, "", "SEARCH") < 0) retval = -4;

END:
    unlock_mutex(-2);
    return retval;
}

void cleanup_maildir(void)
{
    pthread_mutex_destroy(&mutex);
}
