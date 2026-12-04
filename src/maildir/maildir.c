#include <dirent.h>
#include <limits.h>
#include <pthread.h>
#include <regex.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "helper/arena.h"
#include "helper/helper.h"
#include "helper/maildir_helper.h"
#include "maildir.h"
#include "maildirdef.h"

const char *MAILDIR_FOLDERS[3] = {"new", "cur", "tmp"};
const char *RELEVANT_MAILDIR_FOLDERS[2] = {"new", "cur"};

// TODO unique error codes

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

// TODO bad design, remove...

#define lock_mutex(retval)                   \
    do                                       \
    {                                        \
        if (pthread_mutex_lock(&mutex) != 0) \
        {                                    \
            perror("Couldn't lock mutex");   \
            return (retval);                 \
        }                                    \
    } while (0)

#define unlock_mutex(retval)                   \
    do                                         \
    {                                          \
        if (pthread_mutex_unlock(&mutex) != 0) \
        {                                      \
            perror("Couldn't lock mutex");     \
            return (retval);                   \
        }                                      \
    } while (0)

#define open_folder(dir, path, retval)                  \
    do                                                  \
    {                                                   \
        if ((dir = opendir(path)) == NULL)              \
        {                                               \
            fprintf(stderr, "Couldn't open Maildir\n"); \
            return retval;                              \
        }                                               \
    } while (0)

#define close_folder(dir, retval)                        \
    do                                                   \
    {                                                    \
        if (closedir(dir) < 0)                           \
        {                                                \
            fprintf(stderr, "Couldn't close Maildir\n"); \
            return retval;                               \
        }                                                \
    } while (0)

static int iterate_message_set(const Session *session, EmailContext *context,
                               int (*function_ptr)(const Session *, Email *, size_t, void *), void *function_param)
{
    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        Email *current_email = context->emails + email_index;
        if (function_ptr(session, current_email, email_index, function_param) < 0) return -1;
    }

    return 0;
}

static void list_build_attributes_string(Arena *arena, StringBuilder *sb, const enum FolderAttributes folder_attr)
{
    (void)arena;
    (void)sb;
    (void)folder_attr;
    /* TODO
    if (folder_attr & TRAVERSAL_HAS_CHILDREN)
    {
        snprintf(buffer->str, BUFFER_SIZE, "%s", LIST_HAS_CHILDREN_STR);
    }
    else
    {
        snprintf(buffer->str, BUFFER_SIZE, "%s", LIST_HAS_NO_CHILDREN_STR);
    }
    */
}

static int maildir_list_notify_client(const Session *session, const enum FolderAttributes folder_attr, StringView path)
{
    (void)path;
    StringBuilder sb = {0};

    list_build_attributes_string(session->arena, &sb, folder_attr);
    /*
    char *subfolder_name = strstr(path, MAILDIR_ROOT);
    if (!subfolder_name) return -1;
    subfolder_name += sizeof MAILDIR_ROOT - 1;

    // TODO
    sb_appendf(session->arena, &sb, LIST_RESPONSE_STRING, "", "");
    send_response(session, sv_from_sb(sb));
    */

    /*
        char attributes_buffer[BUFFER_SIZE];
        const string_t attributes_string = {.str = attributes_buffer, .len = BUFFER_SIZE - 1};

        list_build_attributes_string(&attributes_string, folder_attr);
        char *subfolder_name = strstr(path, MAILDIR_ROOT);
        if (!subfolder_name) return -1;
        subfolder_name += sizeof MAILDIR_ROOT - 1;

        char response_buffer[RESPONSE_BUFFER_SIZE];
        snprintf(response_buffer, RESPONSE_BUFFER_SIZE, LIST_RESPONSE_STRING, attributes_buffer, subfolder_name);
        send_response(session, response_buffer);
    */

    return 0;
}

static void maildir_list_convert_user_pattern_to_regex(Arena *arena, StringBuilder *sb, StringView user_pattern)
{
    (void)arena;
    (void)sb;
    (void)user_pattern;
    /* TODO sounds like a bad idea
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
        else if (is_regex_special_char(user_pattern[i]))
        {
            offset += snprintf(buffer.str + offset, buffer.len - offset, "\\%c", user_pattern[i]);
        }
        else
        {
            offset += snprintf(buffer.str + offset, buffer.len - offset, "%c", user_pattern[i]); // bound checking
        }
    }

    snprintf(buffer.str + offset, buffer.len - offset, "%c", '$');
    */
}

static int maildir_list_build_regex_pattern(Arena *arena, regex_t *regex, StringView user_pattern)
{
    StringBuilder sb = {0};
    maildir_list_convert_user_pattern_to_regex(arena, &sb, user_pattern);
    da_append(arena, &sb, 0);

    if (regcomp(regex, sb.items, REG_EXTENDED) != 0)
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
    if (strcmp(user_entry->d_name, ".") == 0 || strcmp(user_entry->d_name, "..") == 0) return false;

    for (size_t i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
    {
        if (strcmp(user_entry->d_name, MAILDIR_FOLDERS[i]) == 0) return false;
    }

    return true;
}

// TODO this might be StringBuilder *
static int maildir_list_traverse_maildir(const Session *session, StringBuilder path, const regex_t *pattern,
                                         enum FolderAttributes *attr, const size_t rec_depth)
{
    if (rec_depth >= MAX_REC_DEPTH) return -1;

    DIR *dir;
    da_append(session->arena, &path, 0);
    open_folder(dir, path.items, -2);
    path.count--;

    *attr = TRAVERSAL_HAS_NO_CHILDREN;

    bool has_subfolder = false;

    const size_t saved_sb_count = path.count; // we reuse the string build between each items
    struct dirent *user_entry;
    while ((user_entry = readdir(dir)))
    {
        path.count = saved_sb_count;
        if (!is_relevant_entry(user_entry)) continue;

        sb_append(session->arena, &path, user_entry->d_name);
        da_append(session->arena, &path, 0);

        struct stat file_stat;
        if (stat(path.items, &file_stat) == -1) // get file attributes
        {
            perror("stat");
            continue;
        }

        if (!S_ISDIR(file_stat.st_mode)) continue;

        has_subfolder = true;

        maildir_list_traverse_maildir(session, path, pattern, attr, rec_depth + 1);
        if (maildir_list_matches_pattern(pattern, user_entry->d_name) &&
            rec_depth < MAX_REC_DEPTH - 1) // Don't report the last level
        {
            maildir_list_notify_client(session, *attr, sv_from_sb(path));
        }
    }

    if (has_subfolder)
    {
        *attr = TRAVERSAL_HAS_CHILDREN;
    }

    close_folder(dir, -3);

    return 0;
}

static int list_select_traversal_mode(const Session *session, StringBuilder path, StringView pattern)
{
    lock_mutex(-1);
    int retval = 0;

    regex_t regex_pattern;
    if (maildir_list_build_regex_pattern(session->arena, &regex_pattern, pattern) < 0)
    {
        retval = -2;
        goto end;
    }

    enum FolderAttributes attr;
    if (sv_contains_char(pattern, '*')) // Recursively matches everything
    {
        retval = maildir_list_traverse_maildir(session, path, &regex_pattern, &attr, 0);
    }
    else if (pattern.len == 0 || sv_contains_char(pattern, '%')) // Stay on the same level
    {
        retval = maildir_list_traverse_maildir(session, path, &regex_pattern, &attr, MAX_REC_DEPTH - 2);
    }

    regfree(&regex_pattern);

end:
    unlock_mutex(-3);

    return retval;
}

int maildir_list(const Session *session, StringView reference, StringView pattern)
{
    StringBuilder sb = {0};

    sb_appendf(session->arena, &sb, "%s/" SV_FMT "/Maildir", FILE_PATH_MAILDIR, SV_ARG(session->username_));
    if (reference.len > 0)
    {
        sb_appendf(session->arena, &sb, "/" SV_FMT, SV_ARG(reference));
    }

    if (list_select_traversal_mode(session, sb, pattern) != 0) return -2;
    if (complete_command(session, "", "LIST") < 0) return -3;

    return 0;
}

int maildir_create(const Session *session, StringView subfolder_name)
{
    if (subfolder_name.len == 0) return -1;

    lock_mutex(-2);
    int ret = 0;

    StringBuilder sb = {0};
    sb_appendf(session->arena,
               &sb,
               "%s/" SV_FMT "/Maildir/" SV_FMT,
               FILE_PATH_MAILDIR,
               SV_ARG(session->username_),
               SV_ARG(subfolder_name));
    da_append(session->arena, &sb, 0);

    DIR *dir;
    if ((dir = opendir(FILE_PATH_MAILDIR)) == NULL) // Maildir root
    {
        ret |= mkdir(FILE_PATH_MAILDIR, 0700);
    }
    if (closedir(dir) < 0)
    {
        perror("Couldn't close dir");
        ret = -3;
        goto END;
    }

    ret |= mkdir(sb.items, 0700);

    const size_t saved_sb_count = --sb.count;
    for (size_t i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
    {
        sb.count = saved_sb_count;
        sb_append(session->arena, &sb, MAILDIR_FOLDERS[i]);
        da_append(session->arena, &sb, 0);
        ret |= mkdir(sb.items, 0700); // track if any of the mkdir calls fails
    }

    if (ret != 0) return -100;
    if (complete_command(session, "", "CREATE") < 0) ret = -4;

END:
    unlock_mutex(-5);

    return ret;
}

static int email_comp(const void *this, const void *that)
{
    const Email *first_email = this;
    const Email *second_email = that;

    if (first_email->timestamp < second_email->timestamp) return -1;
    if (first_email->timestamp == second_email->timestamp) return 0;
    return 1;
}

static int retrieve_flags_from_filename(EmailFlags *flags, const char *file_name)
{
    char *flag_start = strstr(file_name, ";");
    if (!flag_start) return -1;
    flag_start++;

    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const EmailFlags flag = (1 << i);
        if (*flag_start == MAIL_FLAGS[flag].short_flag)
        {
            *flags |= flag;
        }
        flag_start++;
    }

    return 0;
}

static int retrieve_email_id(StringView *id, StringView file_name)
{
    // TODO inline function, not needed anymore
    *id = sv_chop_by_char(&file_name, ';');
    return 0;
}

static int retrieve_dir(StringView *dir, StringView path)
{
    (void)dir;
    (void)path;
    /* TODO we may already have this information
    const char *dir = strrchr(path, '/'); // The / after the dir name...
    if (!dir) return -1;
    strncpy(dir_buffer, dir + 1, DIR_NAME_LEN);
    dir_buffer[DIR_NAME_LEN] = 0;
    */

    return 0;
}

static int process_mailbox(const char *current_mailbox, Email emails[MAX_EMAILS_PER_DIR],
                           ssize_t *mail_count) // TODO convert to mailcontext
{
    DIR *dir;
    int retval = 0;
    open_folder(dir, current_mailbox, -1);

    struct dirent *user_entry;
    for (int j = 0; j < MAX_EMAILS_PER_DIR && (user_entry = readdir(dir)) != NULL; ++j)
    {
        Email *current_email = emails + *mail_count;
        if (strcmp(user_entry->d_name, ".") == 0 || strcmp(user_entry->d_name, "..") == 0) continue;

        // TODO convert to string builder
        char full_path[BUFFER_SIZE];
        // snprintf(full_path, BUFFER_SIZE, "%s/%s", current_mailbox, user_entry->d_name);

        struct stat file_stat;
        if (stat(full_path, &file_stat) == -1)
        {
            perror("stat");
            continue;
        }

        if (S_ISREG(file_stat.st_mode)) // TODO refactor
        {
            current_email->timestamp = file_stat.st_mtim.tv_sec;
            if (retrieve_email_id(&current_email->id, sv_from_cstr(user_entry->d_name)) != 0)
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

            if (retrieve_dir(&current_email->dir, sv_from_cstr(current_mailbox)) != 0)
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

static ssize_t retrieve_mails(StringView path, Email emails[MAX_EMAILS_PER_DIR])
{
    ssize_t mail_count = 0;
    for (size_t i = 0; i < sizeof RELEVANT_MAILDIR_FOLDERS / sizeof RELEVANT_MAILDIR_FOLDERS[0]; ++i) // cur or tmp
    {
        char current_mailbox[BUFFER_SIZE];
        snprintf(current_mailbox, BUFFER_SIZE, SV_FMT "/%s", SV_ARG(path), RELEVANT_MAILDIR_FOLDERS[i]);

        if (process_mailbox(current_mailbox, emails, &mail_count) < 0) return -1;
    }
    return mail_count;
}

static int transfer_email_context(Arena *arena, const EmailContext *old_context, const EmailContext *new_context)
{
    for (size_t i = 0; i < old_context->message_count; ++i)
    {
        const size_t old_email_index = old_context->message_nums[i] - 1;
        const size_t new_email_index = new_context->message_nums[i] - 1;

        const Email *old_email = old_context->emails + old_email_index;
        const Email *new_email = new_context->emails + new_email_index;

        StringBuilder old_path = {0};
        StringBuilder new_path = {0};

        construct_mail_path(arena, &old_path, old_email, old_context->path);
        if (old_path.count == 0) return -1;
        construct_mail_path(arena, &new_path, new_email, old_context->path);
        if (new_path.count == 0) return -1;
        da_append(arena, &old_path, 0);
        da_append(arena, &new_path, 0);

        rename(old_path.items, new_path.items);
    }

    return 0;
}

static size_t parse_message_set_normal(size_t (*message_nums_ptr)[MAX_EMAILS_PER_DIR], char *message_set)
{
    size_t *message_nums = *message_nums_ptr;
    char *save_ptr;
    const char *tok = strtok_r(message_set, ",", &save_ptr);
    size_t num_messages = 0;
    for (; num_messages < MAX_EMAILS_PER_DIR && tok; ++num_messages)
    {
        long long num = parse_unsigned_number(tok, MAX_EMAILS_PER_DIR);
        if (num < 0) return num_messages;
        message_nums[num_messages] = (size_t)num;
        tok = strtok_r(NULL, ",", &save_ptr);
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
    char *slice = strchr(message_set, ':');
    if (!slice)
    {
        fprintf(stderr, "Invalid slice!");
        return 0;
    }
    *slice = 0;
    const char *start_num_str = message_set;
    const char *stop_num_str = slice + 1;
    long long num1 = parse_unsigned_number(start_num_str, MAX_EMAILS_PER_DIR);
    if (num1 < 0) return 0;
    const size_t start_num = (size_t)num1;
    long long num2 = parse_unsigned_number(stop_num_str, MAX_EMAILS_PER_DIR);
    if (num2 < 0) return 0;
    const size_t stop_num = (size_t)num2;
    size_t message_count = 0;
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
        return mail_count; // TODO this is clunky
    }
    if (strchr(message_set, ':'))
    {
        return parse_message_set_slice(message_nums, message_set);
    }

    return parse_message_set_normal(message_nums, message_set);
}

static int store_add_bit_flags(const Session *session, Email *email, const size_t i, void *arg)
{
    (void)session;
    (void)i;
    const EmailFlags flags = *(EmailFlags *)arg;
    email->flags |= flags;
    return 0;
}

static int store_remove_bit_flags(const Session *session, Email *email, const size_t i, void *arg)
{
    (void)session;
    (void)i;
    const EmailFlags flags = *(EmailFlags *)arg;
    email->flags &= ~flags;
    return 0;
}

static int store_replace_bit_flags(const Session *session, Email *email, const size_t i, void *arg)
{
    (void)session;
    (void)i;
    const EmailFlags flags = *(EmailFlags *)arg;
    email->flags = flags;
    return 0;
}

static void store_parse_user_flags(EmailFlags *flag_buffer, const char *flag_string)
{

    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const EmailFlags flag = (1 << i);
        if (strstr(flag_string, MAIL_FLAGS[flag].long_store_flag))
        {
            *flag_buffer |= flag;
        }
    }
}

static int store_set_mail_directory(const Session *session, Email *email, const size_t i, void *arg)
{
    (void)session;
    (void)arg;
    (void)i;
    if (email->flags & FLAG_SEEN) // Seen/replied messages reside in cur  // TODO: Replied without seen error checking
    {
        email->dir = sv_from_cstr("cur");
    }
    else // If the message is not seen
    {
        email->dir = sv_from_cstr("new");
    }

    return 0;
}

static int store_handle_flag_input(const Session *session, const char *flag_action, EmailContext *email_context,
                                   const char *flag_string)
{
    EmailFlags user_flags = 0;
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
    if ((mail_count = retrieve_mails(session->current_path_, context->emails)) < 0) return mail_count;
    // TODO
    context->message_count = parse_message_set(&context->message_nums, message_set, mail_count);
    // TODO more complex 2:4,7,10:*

    if ((size_t)mail_count < context->message_count)
    {
        fprintf(stderr, "Message quantity too large!");
        return -2;
    }

    context->username = session->username_;
    context->path = session->current_path_;
    // TODO maybe load them in a heap
    qsort(context->emails, mail_count, sizeof(Email), email_comp);

    return mail_count;
}

int maildir_store(const Session *session, char *message_set, const char *flag_action, const char *flags)
{
    if (!message_set || !flag_action || !flags) return -1;

    lock_mutex(-2);

    int retval = 0;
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

    retval = transfer_email_context(session->arena, &old_context, &new_context);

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
        if (strncmp(user_entry->d_name, ".", 1) == 0 || strncmp(user_entry->d_name, "..", 2) == 0) continue;

        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, user_entry->d_name);

        EmailFlags flags = 0;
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

    StringBuilder sb = {0};
    sb_appendf(session->arena, &sb, SV_FMT, SV_ARG(session->current_path_));
    const size_t saved_sb_count = sb.count;

    for (size_t i = 0; i < sizeof MAILDIR_FOLDERS / sizeof MAILDIR_FOLDERS[0]; ++i)
    {
        sb.count = saved_sb_count;
        sb_appendf(session->arena, &sb, "/%s", MAILDIR_FOLDERS[i]);
        da_append(session->arena, &sb, 0);
        if (expunge_expunge_folder(sb.items) < 0)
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
    (void)session;
    if (strncmp(STANDARD_INBOX, dir, sizeof(STANDARD_INBOX) - 1) != 0) return -1;

    /* TODO refactor with to not need allocs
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
    open_folder(directory, session->current_path_, -100);

    session->selected = true;

    close_folder(directory, -1);
    */

    return 0;
}

static int maildir_select_count_unseen_emails(const Session *session, Email *email, size_t mail_index, void *arg)
{
    (void)session;
    (void)email;
    (void)mail_index;

    size_t *unseen_count = arg;

    if ((email->flags & FLAG_SEEN) == 0) (*unseen_count)++;

    return 0;
}

static int maildir_select_get_flags_from_mail_inbox(const Session *session, Email *email, size_t mail_index, void *arg)
{
    (void)session;
    (void)email;
    (void)mail_index;

    EmailFlags *flags = arg;

    *flags |= email->flags;

    return 0;
}

static void email_bitflags_to_string(char *buffer, const EmailFlags flags)
{
    size_t offset = 0;
    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const EmailFlags current_flag = (1 << i);
        if (flags & current_flag)
        {
            offset += snprintf(buffer + offset, BUFFER_SIZE - offset, "%s ", MAIL_FLAGS[current_flag].long_store_flag);
        }
    }
    buffer[offset - 1] = 0;
}

int maildir_select(Session *session, const char *dir)
{
    if (!dir) return -1;

    // TODO refactor

    int ret;
    if ((ret = maildir_select_select_inbox(session, dir)) != 0) return ret;

    EmailContext context = {0};
    if (build_mail_context(&context, "*", session) < 0) return -3;

    size_t unseen_count = 0;
    iterate_message_set(session, &context, maildir_select_count_unseen_emails, &unseen_count);

    EmailFlags flags = 0;
    iterate_message_set(session, &context, maildir_select_get_flags_from_mail_inbox, &flags);

    char flags_response_buffer[BUFFER_SIZE] = {0};
    email_bitflags_to_string(flags_response_buffer, flags);

    char response_buffer[BUFFER_SIZE * 2] = {0};
    snprintf(response_buffer,
             BUFFER_SIZE * 2,
             SELECT_RESPONSE_STRING,
             context.message_count,
             unseen_count,
             flags_response_buffer);

    if (send_response(session, sv_from_cstr(response_buffer)) < 0) return -4;
    if (complete_command(session, "[READ-WRITE] ", "SELECT") < 0) return -5;

    return 0;
}

int fetch_body_handle_all(const Session *session, Email *email, size_t email_index, void *arg)
{
    (void)arg;
    // TODO

    StringView email_content;
    if (read_whole_email(session->arena, email, session->current_path_, &email_content) != 0) return -1;

    char response_buffer[MAX_EMAIL_CONTENT_LEN] = {0};
    snprintf(response_buffer,
             MAX_EMAIL_CONTENT_LEN,
             FETCH_BODY_RESPONSE_STRING,
             email_index,
             "",
             email_content.len,
             email_content.str);

    // send_response(session, response_buffer);

    return 0;
}

int fetch_body_handle_header(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void)arg;

    // TODO
    char response_buffer[MAX_EMAIL_CONTENT_LEN];

    StringView email_headers;
    if (read_email_headers(session->arena, email, session->current_path_, &email_headers) != 0) return -1;

    snprintf(response_buffer,
             MAX_EMAIL_CONTENT_LEN,
             FETCH_BODY_RESPONSE_STRING,
             email_index + 1,
             "HEADER",
             email_headers.len,
             email_headers.str);

    // send_response(session, response_buffer);

    return 0;
}

static int fetch_parse_user_args(char *args, char *tok_buffer[MAX_TOK])
{
    // TODO replace with sv_chop_by_delim
    char *save_ptr;
    char *arg = strtok_r(args, " ", &save_ptr);
    for (int i = 0; i < MAX_TOK && arg; ++i)
    {
        tok_buffer[i] = arg;

        arg = strtok_r(NULL, " ", &save_ptr);
    }
    return 0;
}

static int fetch_process_email_headers(Arena *arena, StringBuilder *sb, StringView header_content,
                                       const char *header_query, const bool exclude_headers)
{
    (void)header_query;
    // TODO convert to string builder
    char header_query_copy[BUFFER_SIZE];
    // strncpy(header_query_copy, header_query, BUFFER_SIZE);
    char *user_arg_tok[MAX_TOK] = {NULL};
    fetch_parse_user_args(header_query_copy, user_arg_tok);

    StringView header_line = sv_chop_by_str(&header_content, "\r\n");
    while (header_line.len > 0)
    {
        if (*header_line.str == '\t') goto SKIP;

        bool found_header = false;
        /* TODO rework
        char current_header_name[BUFFER_SIZE];
        char *header_name_end = memccpy(current_header_name, header_line, ':', BUFFER_SIZE);
        if (header_name_end == NULL) return -1;
        header_name_end[-1] = 0;

        for (int token_index = 0; token_index < MAX_TOK && user_arg_tok[token_index]; ++token_index)
        {
            // TODO this has O^2 which is horrible
            if (strncmp(current_header_name, user_arg_tok[token_index], BUFFER_SIZE) == 0)
            {
                found_header = true;
                break;
            }
        }
        */

        if (exclude_headers ^ found_header)
        {
            sb_appendf(arena, sb, SV_FMT "\r\n", SV_ARG(header_line));
        }
    SKIP:
        header_line = sv_chop_by_str(&header_content, "\r\n");
    }

    return 0;
}

int fetch_body_handle_header_fields(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void)email_index;
    StringView header_content;
    if (read_email_headers(session->arena, email, session->current_path_, &header_content) != 0) return -2;

    StringBuilder headers = {0};
    if (fetch_process_email_headers(session->arena, &headers, header_content, arg, false) < 0)
    {
        return -3;
    }

    /* TODO rework
    char response[MAX_EMAIL_CONTENT_LEN * 2];
    snprintf(response, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_FIELDS_RESPONSE_STRING, email_index + 1, (char *)arg,
             response_buffer_str.len, response_headers);

    send_response(session, response);
    */

    return 0;
}

int fetch_body_handle_header_fields_not(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void)email_index;
    char arg_copy[BUFFER_SIZE];
    // TODO convert to string builder
    // strncpy(arg_copy, arg, BUFFER_SIZE);
    char *user_arg_tok[MAX_TOK] = {NULL};
    fetch_parse_user_args(arg_copy, user_arg_tok);

    StringView header_content;
    if (read_email_headers(session->arena, email, session->current_path_, &header_content) != 0) return -2;

    StringBuilder response_headers;
    if (fetch_process_email_headers(session->arena, &response_headers, header_content, arg, true) < 0) return -3;

    /* TODO rework
    char response[MAX_EMAIL_CONTENT_LEN * 2];
    snprintf(response, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_FIELDS_NOT_RESPONSE_STRING, email_index + 1, (char *)arg,
             response_headers_str.len, response_headers_str.str);

    send_response(session, response);

    */

    return 0;
}

static int fetch_body_mime_retrieve_boundary(StringView email_content, StringBuilder *boundary)
{
    (void)email_content;
    (void)boundary;

    /* TODO rework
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
    */
    return 0;
}

static int fetch_body_mime_extract_mime_part(const StringView boundary, char **mime_part_end, StringBuilder *mime_part)
{
    (void)boundary;
    (void)mime_part_end;
    (void)mime_part;
    /* TODO rework
    const char *mime_part_start = strstr(*mime_part_end, boundary.str);
    if (!mime_part_start) return -1;
    mime_part_start = strstr(mime_part_start, "\r\n");
    if (!mime_part_start) return -2;
    mime_part_start += 2;
    *mime_part_end = strstr(mime_part_start, boundary.str);
    if (!*mime_part_end) return -3;

    const ptrdiff_t mime_part_len = *mime_part_end - mime_part_start;
    if ((size_t)mime_part_len >= buffer.len) return -4;
    memcpy(buffer.str, mime_part_start, mime_part_len - 1);
    */

    return 0;
}

// Somehow strtok_r and REGEX fails with this task. So manual it is...
// PS: I hate this too...
// Refactoring is left as an exercise for the reader :)
static int fetch_body_mime_rec_retrieve_mime_part(const Session *session, StringView email_slice,
                                                  const size_t mime_part_num, StringView *mime_part,
                                                  const size_t current_rec_depth, size_t *mime_part_counter)
{
    if (current_rec_depth >= MAX_REC_DEPTH || mime_part_num == 0) return -1;

    // TODO rethink this
    StringBuilder boundary = {0};
    sb_append(session->arena, &boundary, "--"); // those are always leading
    if (fetch_body_mime_retrieve_boundary(email_slice, &boundary) < 0)
    {
        if (*mime_part_counter == mime_part_num) // Found the mime part
        {
            size_t len = email_slice.len;
            while (len > 0)
            {
                if (email_slice.str[len - 1] == '\n') break;
                len--;
            }
            if (len == 0) return -2;
            *mime_part = sv_from_parts(email_slice.str, len);
            return 0;
        }
        (*mime_part_counter)++; // Bottom level. No more nested mime parts.
        return -3;
    }

    StringView header_end = sv_chop_by_str(&email_slice, "\r\n\r\n");
    if (header_end.len == 0) return -4;
    StringView mime_part_end = header_end;

    for (size_t mime_num = 1; mime_num <= mime_part_num; ++mime_num)
    {
        // TODO is this function really needed?
        // if (fetch_body_mime_extract_mime_part(boundary_str, &mime_part_end, mime_content_str) < 0) return -5;

        // TODO validate mime_part_end
        const int ret = fetch_body_mime_rec_retrieve_mime_part(
            session, mime_part_end, mime_part_num, mime_part, current_rec_depth + 1, mime_part_counter);
        if (ret == 0) return 0;
    }

    return -6;
}

int fetch_body_handle_mime(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void)email_index;
    StringView email_content;
    if (read_whole_email(session->arena, email, session->current_path_, &email_content) != 0) return -2;

    // const size_t mime_part = *(size_t *) arg;
    ssize_t mime_part_num;
    if ((mime_part_num = parse_unsigned_number(arg, SSIZE_MAX)) < 0) return -3;
    size_t mime_counter = 1;
    StringView mime_part;
    if (fetch_body_mime_rec_retrieve_mime_part(
            session, email_content, (size_t)mime_part_num, &mime_part, 0, &mime_counter) < 0)
        return -4;

    /* TODO rework
    char response_buffer[MAX_EMAIL_CONTENT_LEN * 2];
    snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_RESPONSE_STRING, email_index + 1, (char *)arg,
             strlen(mime_part_buffer), mime_part_buffer);

    if (send_response(session, response_buffer) < 0) return -4;
    */

    return 0;
}

int fetch_body_handle_text(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void)arg;
    (void)email_index;

    StringView email_content;
    if (read_whole_email(session->arena, email, session->current_path_, &email_content) != 0) return -1;

    StringView mime_part;
    size_t mime_counter = 1;
    if (fetch_body_mime_rec_retrieve_mime_part(session, email_content, 1, &mime_part, 0, &mime_counter) < 0) return -2;

    if (sv_contains_str(mime_part, "Content-Type: text/plain;"))
    {
        /* TODO rework
        char *mime_header_end = strstr(buffer_str.str, "\r\n\r\n");
        if (!mime_header_end) return -3;
        mime_header_end += 4;

        char response_buffer[MAX_EMAIL_CONTENT_LEN * 2];
        snprintf(response_buffer, MAX_EMAIL_CONTENT_LEN * 2, FETCH_BODY_RESPONSE_STRING, email_index, "TEXT",
                 strlen(buffer_str.str), mime_header_end);
        if (send_response(session, response_buffer) < 0) return -4;
        */
    }

    return -5;
}

int fetch_handle_flags(const Session *session, Email *email, const size_t email_index, void *arg)
{
    (void)arg;
    (void)session;

    int retval = 0;
    char response_buffer[RESPONSE_BUFFER_SIZE];
    char flag_buffer[BUFFER_SIZE];
    email_bitflags_to_string(flag_buffer, email->flags);
    snprintf(response_buffer, RESPONSE_BUFFER_SIZE, FETCH_FLAGS_RESPONSE_STRING, email_index + 1, flag_buffer);
    /* TODO rework
    retval |= send_response(session, response_buffer);
    */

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
            char user_args[BUFFER_SIZE] = {0}; // capture the arg in ()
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
    int retval = 0;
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

static EmailFlags get_bitflag_from_search_token(const char *search_token, bool *negated)
{
    *negated = false;

    if (strncmp(search_token, "UN", 2) == 0)
    {
        search_token += 2;
        *negated = true;
    }

    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const EmailFlags flag = (1 << i);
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
    const EmailFlags user_flag = get_bitflag_from_search_token(flag, &negated);
    if (user_flag == 0) return -2;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;
        if (!negated && ((current_email->flags & user_flag) ||
                         (negated && !(current_email->flags &
                                       user_flag)))) // If it's not negated the email flags and the user one should have
                                                     // both one bit at same postion. If negated not.
        {
            new_message_nums[new_message_count] = email_index + 1;
            new_message_count++;
        }
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;

    return 0;
}

static int maildir_search_transform_context_headers(const Session *session, EmailContext *context, const char *header,
                                                    const char *value)
{
    if (!header || !value) return -1;

    size_t new_message_nums[MAX_EMAILS_PER_DIR];
    size_t new_message_count = 0;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;

        StringView email_headers;
        if (read_email_headers(session->arena, current_email, session->current_path_, &email_headers) != 0) return -3;

        /* TODO normalize mail
        const char *user_header_start = strcasestr(email_header.str, header);
        if (!user_header_start) goto SKIP;
        */

        StringView line = sv_chop_by_str(&email_headers, "\r\n");
        while (line.len > 0)
        {
            /* TODO normalize
            if (strcasestr(user_header_start, value))
            {
                new_message_nums[new_message_count] = email_index + 1;
                new_message_count++;
                goto SKIP;
            }
            */

            goto SKIP; // make the compiler happy
            line = sv_chop_by_str(&email_headers, "\r\n");
        }

    SKIP:
        (void)0;
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;

    return 0;
}

static int maildir_search_transform_context_body(const Session *session, EmailContext *context, const char *element)
{
    if (!element) return -1;

    size_t new_message_nums[MAX_EMAILS_PER_DIR];
    size_t new_message_count = 0;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;

        StringView email_body;
        if (read_email_body(session->arena, current_email, session->current_path_, &email_body) != 0) return -1;

        if (strcasestr(email_body.str, element))
        {
            new_message_nums[new_message_count] = email_index + 1;
            new_message_count++;
        }
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;

    return 0;
}

static int maildir_search_transform_context_complete_email(const Session *session, EmailContext *context,
                                                           const char *element)
{
    if (!element) return -1;

    size_t new_message_nums[MAX_EMAILS_PER_DIR];
    size_t new_message_count = 0;

    for (size_t i = 0; i < context->message_count; ++i)
    {
        const size_t email_index = context->message_nums[i] - 1;
        const Email *current_email = context->emails + email_index;

        StringView email_body;
        if (read_whole_email(session->arena, current_email, session->current_path_, &email_body) != 0) return -1;

        if (strcasestr(email_body.str, element))
        {
            new_message_nums[new_message_count] = email_index + 1;
            new_message_count++;
        }
    }

    memcpy(context->message_nums, new_message_nums, sizeof(size_t) * new_message_count);
    context->message_count = new_message_count;

    return 0;
}

static int maildir_search_transform_context(const Session *session, EmailContext *context, char **user_tokens)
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
                case EMAIL_FLAG: retval |= maildir_search_transform_context_flags(context, user_tokens[i]); break;
                case EMAIL_HEADER:
                    retval |=
                        maildir_search_transform_context_headers(session, context, user_tokens[i], user_tokens[i + 1]);
                    break;
                case EMAIL_BODY:
                    retval |= maildir_search_transform_context_body(session, context, user_tokens[i + 1]);
                    break;
                case EMAIL_COMPLETE:
                    retval |= maildir_search_transform_context_complete_email(session, context, user_tokens[i + 1]);
                    break;
                default: fprintf(stderr, "Unknown Argument!"); return -1;
                }

                command_counter++;
                i += SEARCH_TOKENS[token_num].num_arguments; // Search after the found one...
                goto SKIP;
            }
        }
    SKIP:;
    }

    if (command_counter == 0) return -1;

    return retval;
}

static int maildir_search_send_response(const Session *session, const EmailContext *answer_context)
{
    (void)session;
    char response_buffer[BUFFER_SIZE];
    size_t offset = snprintf(response_buffer, BUFFER_SIZE, SEARCH_RESPONSE_STRING);

    for (size_t i = 0; i < answer_context->message_count; ++i)
    {
        offset += snprintf(response_buffer + offset, BUFFER_SIZE - offset, " %zu", answer_context->message_nums[i]);
    }

    /* TODO rework
    if (send_response(session, response_buffer) < 0) return -1;
    */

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

    if (maildir_search_transform_context(session, &context, search_tokens) < 0)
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
