#include <stdlib.h>
#include <string.h>

#include "maildir_helper.h"

//
// Created by escha on 21.01.25.
//

string_t read_email_headers(const Email *email, const char *username)
{
    char filepath[BUFFER_SIZE];
    const string_t filepath_str = {
        .str = filepath,
        .len = BUFFER_SIZE - 1
    };
    if (construct_mail_path(filepath_str, email, username) < 0) return STRING_T_ERROR_DUMMY;

    string_t email_content;
    if ((email_content = read_whole_file(filepath)).str == NULL) return STRING_T_ERROR_DUMMY;

    char *header_end = strstr(email_content.str, "\r\n\r\n");
    if (!header_end)
    {
        free(email_content.str);
        return STRING_T_ERROR_DUMMY;
    }
    header_end += 2;
    *header_end       = 0;
    email_content.len = header_end - email_content.str;

    return email_content;
}

string_t read_email_body(const Email *email, const char *username)
{
    char filepath[BUFFER_SIZE];
    const string_t filepath_str = {
        .str = filepath,
        .len = BUFFER_SIZE - 1
    };
    if (construct_mail_path(filepath_str, email, username) < 0) return STRING_T_ERROR_DUMMY;

    string_t email_content;
    if ((email_content = read_whole_file(filepath)).str == NULL) return STRING_T_ERROR_DUMMY;

    char *header_end = strstr(email_content.str, "\r\n\r\n");
    if (!header_end)
    {
        free(email_content.str);
        return STRING_T_ERROR_DUMMY;
    }

    const size_t body_len = strlen(email_content.str);

    char *body_ptr = malloc(body_len + 1);
    if (!body_ptr)
    {
        free(email_content.str);
        return STRING_T_ERROR_DUMMY;
    }

    memcpy(body_ptr, email_content.str, body_len);
    free(email_content.str);

    body_ptr[body_len] = 0;

    const string_t ret = {
        .str = body_ptr,
        body_len
    };

    return ret;
}

string_t read_whole_email(const Email *email, const char *username)
{
    char filepath[BUFFER_SIZE];
    const string_t filepath_str = {
        .str = filepath,
        .len = BUFFER_SIZE - 1
    };
    if (construct_mail_path(filepath_str, email, username) < 0) return STRING_T_ERROR_DUMMY;

    string_t email_content;
    if ((email_content = read_whole_file(filepath)).str == NULL) return STRING_T_ERROR_DUMMY;

    return email_content;
}

static void construct_flag_str(const Email *email, char *buffer)
{
    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const enum EmailFlags flag = (1 << i);
        if (email->flags & flag)
        {
            buffer[i] = MAIL_FLAGS[flag].short_flag;
        }
        else
        {
            buffer[i] = '_';
        }
    }
}

int construct_mail_path(const string_t buffer, const Email *email, const char *username)
{
    char flag_buffer[FLAG_COUNT + 1] = {0};
    construct_flag_str(email, flag_buffer);
    return snprintf(buffer.str, buffer.len, FORMAT_STR_MAILDIR,
                    FILE_PATH_MAILDIR,
                    username,
                    email->dir,
                    email->id,
                    flag_buffer);
}
