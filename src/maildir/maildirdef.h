#pragma once

//
// Created by escha on 13.01.25.
//

enum
{
    DIR_NAME_LEN       = 3,
    MAX_FILE_NAME      = 256,
    MAX_EMAILS_PER_DIR = 512,
};

#define MAILDIR_ROOT "Maildir"
#define FORMAT_STR_MAILDIR "%s/%s/"MAILDIR_ROOT"/%s/%s;%s"

const static char *MAILDIR_FOLDERS[] = {"new", "cur", "tmp"};





/*--------SELECT--------*/
#define S_INBOX "INBOX"





/*--------LIST--------*/
enum TraversalAttributes //TODO rewrite as STORE remove T_REC and T_SAME_LEVEL
{
    // T_REC             = (1 << 0),
    T_HAS_NO_CHILDREN = (1 << 0),
    T_HAS_CHILDREN    = (1 << 1),
    // T_SAME_LEVEL      = (1 << 3)
};

#define L_HAS_CHILDREN_STR "\\HasChildren"
#define L_HAS_NO_CHILDREN_STR "\\HasNoChildren"

#define L_RESPONSE_STRING "* LIST (%s) \"/\" INBOX%s"





/*--------STORE--------*/
struct Flag
{
    char short_flag;
    char *long_flag;
};

#define STORE_ADD_FLAGS "+FLAGS"
#define STORE_REMOVE_FLAGS "-FLAGS"
#define STORE_REPLACE_FLAGS "=FLAGS"





/*--------STORE/FETCH:Flags--------*/
#define F_ANSWERED_STR "\\Answered"
#define F_DELETE_STR "\\Deleted"
#define F_FLAGGED_STR "\\Flagged"
#define F_SEEN_STR "\\Seen"

enum Flags
{
    F_ANSWERED = (1 << 0),
    F_FLAGGED = (1 << 1),
    F_SEEN    = (1 << 2),
    F_DELETE  = (1 << 3),
};

static const struct Flag STORE_FLAGS[] = {
    [F_ANSWERED] = {'A', F_ANSWERED_STR},
    [F_FLAGGED] = {'F', F_FLAGGED_STR},
    [F_SEEN]    = {'S', F_SEEN_STR},
    [F_DELETE]  = {'T', F_DELETE_STR}
};

typedef struct
{
    char dir[DIR_NAME_LEN + 1];
    char id[MAX_FILE_NAME];
    time_t timestamp;
    enum Flags flags;
} Email;

typedef struct
{
    Email emails[MAX_EMAILS_PER_DIR];
    uint32_t message_nums[MAX_EMAILS_PER_DIR];
    size_t message_count;
} EmailContext;





/*--------SEARCH:Criteria--------*/
//TODO Paul: ALL, ANSWERED, DELETED, FLAGGED, SEEN





/*--------FETCH--------*/
const static char *FETCH_DATA_ITEMS[] = {
    "ALL",
    "BODY[%s]<%s>",
    "ENVELOPE",
    "FLAGS",
    "HEADER",
    "UID"
};

/*--------FETCH:REGEX BODY ARG--------*/
struct BodyArg
{
    char *regex_arg;
    int (*function)(const char *, const EmailContext *);
};

int F_handle_flag(const char *, const EmailContext *);
int F_handle_header(const char *, const EmailContext *);
int F_handle_header_field(const char *, const EmailContext *);
int F_handle_header_fields_not(const char *, const EmailContext *);
int F_text(const char *, const EmailContext *);
int F_MIME(const char *, const EmailContext *);

const static struct BodyArg BODY_ARGS[]
{
    {"FLAGS", F_handle_flag},
    {"HEADER", F_handle_header},
    {"HEADER\\.FIELDS", F_handle_header_field},
    {"HEADER\\.FIELD\\.NOT", F_handle_header_fields_not},
    {"TEXT", F_text},
    {"\\d+", F_MIME}
};
