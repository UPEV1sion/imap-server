#include <stdlib.h>
#include <string.h>

#include "da.h"
#include "maildir_helper.h"

//
// Created by escha on 21.01.25.
//

int read_email_headers(Arena *arena, const Email *email, StringView path, StringView *content)
{
    if (read_whole_email(arena, email, path, content) != 0) return 1;
    if ((*content = sv_chop_by_str(content, "\r\n\r\n")).len == 0) return 1;

    return 0;
}

int read_email_body(Arena *arena, const Email *email, StringView path, StringView *content)
{
    if (read_whole_email(arena, email, path, content) != 0) return 1;
    if (sv_chop_by_str(content, "\r\n\r\n").len == 0) return 1;

    return 0;
}

int read_whole_email(Arena *arena, const Email *email, StringView path, StringView *content)
{
    StringBuilder sb = {0};
    construct_mail_path(arena, &sb, email, path);
    if (sb.count == 0) return 1;
    da_append(arena, &sb, 0);

    StringBuilder email_content = sb_from_file(arena, sb.items);
    if (email_content.count == 0) return 1;
    *content = sv_from_sb(email_content);

    return 0;
}

void construct_mail_path(Arena *arena, StringBuilder *sb, const Email *email, StringView path)
{
    sb_appendf(arena, sb, FORMAT_STR_MAILDIR, SV_ARG(path), SV_ARG(email->dir), SV_ARG(email->id));
    for (int i = 0; i < FLAG_COUNT; ++i)
    {
        const EmailFlags flag = (1 << i);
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
