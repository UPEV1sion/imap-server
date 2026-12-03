#pragma once

//
// Created by escha on 21.01.25.
//

#include "da.h"
#include "helper.h"
#include "maildir/maildirdef.h"

int read_email_headers(Arena *arena, const Email *email, StringView path, StringView *content);
int read_email_body(Arena *arena, const Email *email, StringView path, StringView *content);
int read_whole_email(Arena *arena, const Email *email, StringView path, StringView *content);
void construct_mail_path(Arena *arena, StringBuilder *sb, const Email *email, StringView path);
