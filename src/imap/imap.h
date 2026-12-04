#ifndef IMAP_H_
#define IMAP_H_

#include "email/email.h"
#include "helper/da.h"
#include "helper/range_set.h"

typedef enum {
    IMAP_LOGIN,
    IMAP_LOGOUT,
    IMAP_CREATE,
    IMAP_LIST,
    IMAP_STORE,
    IMAP_EXPUNGE,
    IMAP_SELECT,
    IMAP_FETCH,
    IMAP_SEARCH,
    IMAP_CAPABILITY,
} ImapVerb;

typedef enum {
    IMAP_STORE_SET,
    IMAP_STORE_ADD,
    IMAP_STORE_REM,
} ImapStoreMode;

// I compile the search criteria into bytecode, because the operations have different precendence
typedef uint16_t OpCode;
enum {
    OP_ALL,
    OP_ANSWERED,
    OP_UNANSWERED,
    OP_FLAGGED,
    OP_UNFLAGGED,
    OP_SEEN,
    OP_UNSEEN,
    OP_DELETED,
    OP_UNDELETED,
    OP_BCC,
    OP_CC,
    OP_FROM,
    OP_TO,
    OP_SUBJECT,
    OP_BODY,
    OP_TEXT,
    OP_NOT,
    OP_OR,
    OP_AND,
};

typedef struct {
    size_t count;
    size_t capacity;
    OpCode *items;
    struct {
        size_t count;
        size_t capacity;
        StringView *items;
    } values;
} ByteCode;

typedef struct {
    StringView tag;
    ImapVerb verb;
    union {
        struct {
            StringView user_name;
            StringView password;
        } login;

        struct {
            StringView mailbox;
        } create;

        struct {
            StringView ref_name;
            StringView mailbox;
        } list;

        struct {
            RangeSet seq_set;
            ImapStoreMode mode;
            EmailFlags flags;
        } store;

        struct {
            StringView mailbox;
        } select;

        struct {
            RangeSet seq_set;
            // TODO
        } fetch;

        struct {
            ByteCode byte_code;
        } search;
    } as;
} ImapMessage;

typedef struct {
    size_t count;
    size_t capacity;
    bool *items;
} VMStack;

int parse_imap_message(Arena *arena, StringView source, ImapMessage *message);
bool email_matches_filter(Arena *arena, Email *email, ByteCode *filter, VMStack *stack);

#endif // IMAP_H_
