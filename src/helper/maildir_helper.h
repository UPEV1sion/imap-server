#pragma once

//
// Created by escha on 21.01.25.
//

#include "helper.h"
#include "../maildir/maildirdef.h"

string_t read_email_headers(const Email *email, const char *username);
string_t read_email_body(const Email *email, const char *username);
string_t read_whole_email(const Email *email, const char *username);
int construct_mail_path(string_t buffer, const Email *email, const char *username);