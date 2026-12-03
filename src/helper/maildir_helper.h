#pragma once

//
// Created by escha on 21.01.25.
//

#include "maildir/maildirdef.h"
#include "helper.h"
#include "da.h"

int read_email_headers(Arena *arena, const Email *email, StringView path, StringView *content);
int read_email_body(Arena *arena, const Email *email, StringView path, StringView *content);
int read_whole_email(Arena *arena, const Email *email, StringView path, StringView *content);
int construct_mail_path(Arena *arena, StringBuilder *buffer, const Email *email, StringView path);
