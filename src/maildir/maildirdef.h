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





/*----------------SELECT----------------*/
#define S_INBOX "INBOX"





/*----------------LIST----------------*/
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





/*----------------STORE----------------*/
struct Flag
{
    char short_flag;
    char *long_flag;
};

#define STORE_ADD_FLAGS "+FLAGS"
#define STORE_REMOVE_FLAGS "-FLAGS"
#define STORE_REPLACE_FLAGS "=FLAGS"





/*----------------STORE/FETCH:Flags----------------*/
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





/*----------------SEARCH:Criteria----------------*/
//TODO Paul: ALL, ANSWERED, DELETED, FLAGGED, SEEN





/*----------------FETCH----------------*/
struct FETCH_mode
{
    char *regex_arg;
    int (*function)(const Session *, const char *, const EmailContext *);
};

int FETCH_handle_ALL(const Session *, const char *, const EmailContext *);
int FETCH_handle_BODY(const Session *, const char *, const EmailContext *);
int FETCH_handle_ENVELOPE(const Session *, const char *, const EmailContext *);
int FETCH_handle_FLAGS(const Session *, const char *, const EmailContext *);
int FETCH_handle_UID(const Session *, const char *, const EmailContext *);


const static struct FETCH_mode FETCH_DATA_ITEMS[]
{
    {"ALL", FETCH_handle_ALL},
    {"BODY[.*?](?:<.*?>)?", FETCH_handle_BODY}, // ?: 0,1 times, (?:) non capturing group (to group the expression and not separate it), *?: 0 to infinity non greedy
    {"ENVELOPE", FETCH_handle_ENVELOPE},
    {"FLAGS", FETCH_handle_FLAGS},
    {"UID", FETCH_handle_UID}
};


/*----------------FETCH:REGEX BODY ARG----------------*/

int FETCH_BODY_handle_FLAGS(const Session *, const char *, const EmailContext *);
int FETCH_BODY_handle_HEADER(const Session *, const char *, const EmailContext *);
int FETCH_BODY_handle_header_FIELDS(const Session *, const char *, const EmailContext *);
int FETCH_BODY_handle_HEADER_FIELDS_NOT(const Session *, const char *, const EmailContext *);
int FETCH_BODY_TEXT(const Session *, const char *, const EmailContext *);
int FETCH_BODY_MIME(const Session *, const char *, const EmailContext *);

const static struct FETCH_mode BODY_ARGS[]
{
    {"FLAGS", FETCH_BODY_handle_FLAGS},
    {"HEADER", FETCH_BODY_handle_HEADER},
    {"HEADER\\.FIELDS", FETCH_BODY_handle_header_FIELDS},
    {"HEADER\\.FIELD\\.NOT", FETCH_BODY_handle_HEADER_FIELDS_NOT},
    {"TEXT", FETCH_BODY_TEXT},
    {"\\d+", FETCH_BODY_MIME}
};
