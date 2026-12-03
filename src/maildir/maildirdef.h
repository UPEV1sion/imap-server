#pragma once

//
// Created by escha on 13.01.25.
//

#include "maildir.h"

enum {
    DIR_NAME_LEN = 3,
    FLAG_COUNT = 4,
    MAX_REC_DEPTH = 5,
    MAX_FILE_NAME = 256,
    MAX_EMAILS_PER_DIR = 512,
    RESPONSE_BUFFER_SIZE = 2048,
    MAX_EMAIL_CONTENT_LEN = 16384
};

#define MAILDIR_ROOT "Maildir"
#define FORMAT_STR_MAILDIR "%s/%s/%s;%s"

extern const char *MAILDIR_FOLDERS[3];
extern const char *RELEVANT_MAILDIR_FOLDERS[2];

/*----------------SELECT----------------*/
#define STANDARD_INBOX "INBOX"
#define SELECT_RESPONSE_STRING "* %zu EXISTS\r\n* OK[UNSEEN %zu]\r\n* FLAGS (%s)"

/*----------------LIST----------------*/
enum FolderAttributes {
    TRAVERSAL_HAS_NO_CHILDREN = (1 << 0), // TODO maybe simpler bool value ?
    TRAVERSAL_HAS_CHILDREN = (1 << 1),
};

#define LIST_HAS_CHILDREN_STR "\\HasChildren"
#define LIST_HAS_NO_CHILDREN_STR "\\HasNoChildren"

#define LIST_RESPONSE_STRING "* LIST (%s) \"/\" INBOX%s"

#define LIST_REGEX_STAR_CONVERTION ".*"
#define LIST_REGEX_PERCENT_CONVERTION "[^\\/]*"

/*----------------STORE/SEARCH----------------*/
struct Flag {
    char short_flag;
    char *long_store_flag;
    char *long_search_flag;
};

#define STORE_ADD_FLAGS "+FLAGS"
#define STORE_REMOVE_FLAGS "-FLAGS"
#define STORE_REPLACE_FLAGS "=FLAGS"

/*----------------STORE/FETCH:Flags----------------*/

enum EmailFlags {
    FLAG_ANSWERED = (1 << 0),
    FLAG_FLAGGED = (1 << 1),
    FLAG_SEEN = (1 << 2),
    FLAG_DELETE = (1 << 3),
};

static const struct Flag MAIL_FLAGS[] = {[FLAG_ANSWERED] = {'A', "\\Answered", "ANSWERED"},
                                         [FLAG_FLAGGED] = {'F', "\\Flagged", "FLAGGED"},
                                         [FLAG_SEEN] = {'S', "\\Seen", "SEEN"},
                                         [FLAG_DELETE] = {'T', "\\Deleted", "DELETED"}};

typedef struct {
    char dir[DIR_NAME_LEN + 1];
    char id[MAX_FILE_NAME];
    time_t timestamp;
    enum EmailFlags flags;
} Email;

typedef struct {
    Email emails[MAX_EMAILS_PER_DIR];
    size_t message_nums[MAX_EMAILS_PER_DIR];
    size_t message_count;
    char username[MAX_USER_LEN];
    char path[BUFFER_SIZE];
} EmailContext;

/*----------------FETCH----------------*/
#define FETCH_FLAGS_RESPONSE_STRING "* %zu FETCH (FLAGS (%s))"
#define FETCH_BODY_RESPONSE_STRING "* %zu FETCH (BODY[%s] {%zu}\r\n%s)"
#define FETCH_BODY_FIELDS_RESPONSE_STRING "* %zu FETCH (BODY[HEADER.FIELDS (%s)] {%zu}\r\n%s)"
#define FETCH_BODY_FIELDS_NOT_RESPONSE_STRING "* %zu FETCH (BODY[HEADER.FIELDS.NOT (%s)] {%zu}\r\n%s)"
// #define FETCH_ALL_RESPONSE_STRING "* %zu FETCH (FLAGS (%s)\r\nINTERNALDATE \"%s\"\r\nRFC822.SIZE
// %u\r\nENVELOPE()"//TODO ?

struct FetchMode {
    char *regex_arg;
    int (*callback)(const Session *session, Email *email, size_t email_index, void *arg);
};

// int fetch_handle_all(const Session *session, Email *email, size_t email_index, void *arg);
// int fetch_handle_envelope(const Session *session, Email *email, size_t email_index, void *arg); //TODO ?
int fetch_handle_flags(const Session *session, Email *email, size_t email_index, void *arg);

/*----------------FETCH:REGEX BODY ARG----------------*/
int fetch_body_handle_all(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_header(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_header_fields(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_header_fields_not(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_text(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_mime(const Session *session, Email *email, size_t email_index, void *arg);

static const struct FetchMode FETCH_DATA_ITEMS[] = {
    // {"ALL", fetch_handle_all}, //TODO
    {"BODY\\[\\]", fetch_body_handle_all},
    {"BODY\\[HEADER\\]", fetch_body_handle_header},
    {"BODY\\[HEADER\\.FIELDS \\(([^()]*)\\)\\]", fetch_body_handle_header_fields},
    {"BODY\\[HEADER\\.FIELDS\\.NOT \\(([^()]*)\\)\\]", fetch_body_handle_header_fields_not},
    {"BODY\\[TEXT\\]", fetch_body_handle_text},
    {"BODY\\[([0-9]+)\\]", fetch_body_handle_mime}, // POSIX doesn't support \\d ?!?!
                                                    // {"ENVELOPE", fetch_handle_envelope},
    {"FLAGS", fetch_handle_flags},
};

/*----------------SEARCH:Criteria----------------*/

#define SEARCH_RESPONSE_STRING "* SEARCH"

enum TokenClass {
    NEGATION = 0,
    ALL = 1, // All Messages regardless of flag and content
    EMAIL_FLAG = 2,
    EMAIL_HEADER = 3,
    EMAIL_BODY = 4,
    EMAIL_COMPLETE = 5,
};

struct SearchToken {
    enum TokenClass class;
    char *token;
    int num_arguments;
};

static const struct SearchToken SEARCH_TOKENS[] = {
    // {NEGATION, "NOT", 0}, // Look ahead... TODO
    {ALL, "ALL", 0},
    {EMAIL_FLAG, "ANSWERED", 0}, // I know regex (...|...) but that would escalate I think...
    {EMAIL_FLAG, "UNANSWERED", 0},
    {EMAIL_FLAG, "DELETED", 0},
    {EMAIL_FLAG, "UNDELETED", 0},
    {EMAIL_FLAG, "FLAGGED", 0},
    {EMAIL_FLAG, "UNFLAGGED", 0},
    {EMAIL_FLAG, "SEEN", 0},
    {EMAIL_FLAG, "UNSEEN", 0},
    {EMAIL_HEADER, "BCC", 1},
    {EMAIL_HEADER, "CC", 1},
    {EMAIL_HEADER, "FROM", 1},
    {EMAIL_HEADER, "TO", 1},
    {EMAIL_HEADER, "SUBJECT", 1},
    {EMAIL_BODY, "BODY", 1},
    {EMAIL_COMPLETE, "TEXT", 1},
};
