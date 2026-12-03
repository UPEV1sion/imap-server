#pragma once

//
// Created by escha on 21.01.25.
//

#include "../maildir/maildirdef.h"
#include "helper.h"

string_t read_email_headers(const Email *email, const char *path);
string_t read_email_body(const Email *email, const char *path);
string_t read_whole_email(const Email *email, const char *path);
int construct_mail_path(string_t buffer, const Email *email, const char *path);