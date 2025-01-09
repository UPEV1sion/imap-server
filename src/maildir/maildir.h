#pragma once

//
// Created by escha on 30.12.2024.
//

int maildir_create(const char *name);
char* maildir_list(const char *name);
char* maildir_search(const char *name);
