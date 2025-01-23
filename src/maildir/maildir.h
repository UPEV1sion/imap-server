#pragma once

#include "../server/server.h"

//
// Created by escha on 30.12.2024.
//

int maildir_create(const Session *session, const char *subfolder_name);
int maildir_list(const Session *session, const char *reference, const char *pattern);
int maildir_store(const Session *session, char *message_set, const char *flag_action, const char *flags);
int maildir_expunge(const Session *session);
int maildir_select(Session *session, const char *dir);
int maildir_fetch(const Session *session, char *message_set, const char *data_item);
int maildir_search(const Session *session, char **search_tokens);
void cleanup_maildir(void);
