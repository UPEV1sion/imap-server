#pragma once

//
// Created by escha on 13.01.25.
//

enum
{
    DIR_NAME_LEN          = 3,
    FLAG_COUNT            = 4,
    MAX_FILE_NAME         = 256,
    MAX_EMAILS_PER_DIR    = 512,
    RESPONSE_BUFFER_SIZE  = 2048,
    MAX_EMAIL_CONTENT_LEN = 16384
};

#define MAILDIR_ROOT "Maildir"
#define FORMAT_STR_MAILDIR "%s/%s/"MAILDIR_ROOT"/%s/%s;%s"

const static char *MAILDIR_FOLDERS[] = {"new", "cur", "tmp"};


/*----------------SELECT----------------*/
#define STANDARD_INBOX "INBOX"
#define SELECT_RESPONSE_STRING "* %zu EXISTS\r\n* OK[UNSEEN %zu]\r\n* FLAGS (%s)"


/*----------------LIST----------------*/
enum TraversalAttributes
{
    TRAVERSAL_HAS_NO_CHILDREN = (1 << 0), //TODO maybe simpler bool value ?
    TRAVERSAL_HAS_CHILDREN    = (1 << 1),
};

#define LIST_HAS_CHILDREN_STR "\\HasChildren"
#define LIST_HAS_NO_CHILDREN_STR "\\HasNoChildren"

#define LIST_RESPONSE_STRING "* LIST (%s) \"/\" INBOX%s"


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
#define FLAG_ANSWERED_STR "\\Answered"
#define FLAG_DELETE_STR "\\Deleted"
#define FLAG_FLAGGED_STR "\\Flagged"
#define FLAG_SEEN_STR "\\Seen"

enum Flags
{
    FLAG_ANSWERED = (1 << 0),
    FLAG_FLAGGED  = (1 << 1),
    FLAG_SEEN     = (1 << 2),
    FLAG_DELETE   = (1 << 3),
};

static const struct Flag STORE_FLAGS[] = {
    [FLAG_ANSWERED] = {'A', FLAG_ANSWERED_STR},
    [FLAG_FLAGGED] = {'F', FLAG_FLAGGED_STR},
    [FLAG_SEEN] = {'S', FLAG_SEEN_STR},
    [FLAG_DELETE] = {'T', FLAG_DELETE_STR}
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
    size_t message_nums[MAX_EMAILS_PER_DIR]; //TODO maybe 0 offset...
    size_t message_count;
} EmailContext;


/*----------------SEARCH:Criteria----------------*/
//TODO Paul: ALL, ANSWERED, DELETED, FLAGGED, SEEN


/*----------------FETCH----------------*/
#define FETCH_FLAGS_RESPONSE_STRING "* %zu FETCH (FLAGS (%s))"
#define FETCH_BODY_RESPONSE_STRING "* %zu FETCH (BODY[%s] {%zu}\r\n%s)"
#define FETCH_BODY_FIELDS_RESPONSE_STRING "* %zu FETCH (BODY[HEADER.FIELDS (%s)] {%zu}\r\n%s)"
#define FETCH_BODY_FIELDS_NOT_RESPONSE_STRING "* %zu FETCH (BODY[HEADER.FIELDS.NOT (%s)] {%zu}\r\n%s)"
#define FETCH_UID_RESPONSE_STRING "* %zu FETCH (UID %s" //TODO ?
#define FETCH_ALL_RESPONSE_STRING "* %zu FETCH (FLAGS (%s)\r\nINTERNALDATE \"%s\"\r\nRFC822.SIZE %u\r\nENVELOPE()"//TODO ?



struct FetchMode
{
    char *regex_arg;
    int (*callback)(const Session *session, Email *email, size_t email_index, void *arg);
};

int fetch_handle_all(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_handle_envelope(const Session *session, Email *email, size_t email_index, void *arg); //TODO ?
int fetch_handle_flags(const Session *session, Email *email, size_t email_index, void *arg);
// int fetch_handle_uid(const Session *session, Email *email, size_t email_index, void *arg); //TODO Paul ?

/*----------------FETCH:REGEX BODY ARG----------------*/
int fetch_body_handle_all(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_header(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_header_fields(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_handle_header_fields_not(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_text(const Session *session, Email *email, size_t email_index, void *arg);
int fetch_body_mime(const Session *session, Email *email, size_t email_index, void *arg);

const static struct FetchMode FETCH_DATA_ITEMS[] =
{
    {"ALL", fetch_handle_all}, //TODO
    {"BODY\\[\\]", fetch_body_handle_all},
    {"BODY\\[HEADER[^.]\\]", fetch_body_handle_header},
    {"BODY\\[HEADER\\.FIELDS \\(([^()]*)\\)\\]", fetch_body_handle_header_fields},
    {"BODY\\[HEADER\\.FIELDS\\.NOT \\(([^()]*)\\)\\]", fetch_body_handle_header_fields_not},
    {"BODY\\[TEXT\\]", fetch_body_text},
    {"BODY\\[([0-9]+)\\]", fetch_body_mime}, // POSIX doesn't support \\d ?!?!
    {"ENVELOPE", fetch_handle_envelope},
    {"FLAGS", fetch_handle_flags},
    // {"UID", fetch_handle_uid}
};

#define FETCH_BODY_REGEX_MIME_PART "boundary=\"([^\"]+)\""
