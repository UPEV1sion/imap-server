#include <stdlib.h>
#include <string.h>

#include "maildir_helper.h"

//
// Created by escha on 21.01.25.
//

int read_email_headers(Arena *arena, const Email *email, StringView path, Stringview *content)
{
    char filepath[BUFFER_SIZE];
    const string_t filepath_str = {.str = filepath, .len = BUFFER_SIZE - 1};
    if (construct_mail_path(filepath_str, email, path) < 0) return STRING_T_ERROR_DUMMY;

    string_t email_content;
    if ((email_content = read_whole_file(filepath)).str == NULL) return STRING_T_ERROR_DUMMY;

    char *header_end = strstr(email_content.str, "\r\n\r\n");
    if (!header_end)
    {
        fprintf(stderr, "Invalid line endings!");
        free(email_content.str);
        return STRING_T_ERROR_DUMMY;
    }
    header_end += 2;
    *header_end = 0;
    email_content.len = header_end - email_content.str;

    return email_content;
}

int read_email_body(Arena *arena, const Email *email, StringView path, Stringview *content)
{
    char filepath[BUFFER_SIZE];
    const string_t filepath_str = {.str = filepath, .len = BUFFER_SIZE - 1};
    if (construct_mail_path(filepath_str, email, path) < 0) return STRING_T_ERROR_DUMMY;

    string_t email_content;
    if ((email_content = read_whole_file(filepath)).str == NULL) return STRING_T_ERROR_DUMMY;

    char *header_end = strstr(email_content.str, "\r\n\r\n");
    if (!header_end)
    {
        free(email_content.str);
        return STRING_T_ERROR_DUMMY;
    }

    const size_t body_len = strlen(header_end);

    char *body_ptr = malloc(body_len + 1);
    if (!body_ptr)
    {
        free(email_content.str);
        return STRING_T_ERROR_DUMMY;
    }

    memcpy(body_ptr, header_end, body_len);
    free(email_content.str);

    body_ptr[body_len] = 0;

    const string_t ret = {.str = body_ptr, body_len};

    return ret;
}

int read_whole_email(Arena *arena, const Email *email, StringView path, StringView *content)
{
    char filepath[BUFFER_SIZE];
    const string_t filepath_str = {.str = filepath, .len = BUFFER_SIZE - 1};
    if (construct_mail_path(filepath_str, email, path) < 0) return STRING_T_ERROR_DUMMY;

    string_t email_content;
    if ((email_content = read_whole_file(filepath)).str == NULL) return STRING_T_ERROR_DUMMY;

    return email_content;
}

void construct_mail_path(Arena *arena, StringBuilder *sb, const Email *email, StringView path)
{
    construct_flag_str(email, flag_buffer);
    sb_appendf(arena, sb, FORMAT_STR_MAILDIR, path, email->dir, email->id, flag_buffer);
    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const enum EmailFlags flag = (1 << i);
        if (email->flags & flag)
        {
            da_append(arena, sb, MAIL_FLAGS[flag].short_flag);
        }
        else
        {
            da_append(arena, sb, '_');
        }
    }
}
