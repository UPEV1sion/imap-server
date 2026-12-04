#ifndef EMAIL_H_
#define EMAIL_H_

#include "helper/hash_table.h"

typedef enum {
    FLAG_ANSWERED = (1 << 0),
    FLAG_FLAGGED = (1 << 1),
    FLAG_SEEN = (1 << 2),
    FLAG_DELETE = (1 << 3),
} EmailFlags;

static const struct {
    char short_flag;
    char *long_store_flag;
    char *long_search_flag;
} MAIL_FLAGS[] = {
    [FLAG_ANSWERED] = {'A', "\\Answered", "ANSWERED"},
    [FLAG_FLAGGED] = {'F', "\\Flagged", "FLAGGED"},
    [FLAG_SEEN] = {'S', "\\Seen", "SEEN"},
    [FLAG_DELETE] = {'T', "\\Deleted", "DELETED"},
};

typedef struct {
    StringView dir;
    StringView id;
    time_t timestamp;
    EmailFlags flags;
    HashTable headers;
    StringView body;
    StringView whole_email;
} Email;

int parse_email(Arena *arena, const char *path, Email *email);

#endif // EMAI_H_
