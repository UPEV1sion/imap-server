#pragma once

//
// Created by escha on 13.01.25.
//

enum
{
    DIR_NAME_LEN       = 3,
    NUM_FLAGS          = 4,
    MAX_FILE_NAME      = 256,
    MAX_EMAILS_PER_DIR = 512,
};

/*--------LIST--------*/
enum TraversalAttributes
{
    T_REC             = (1 << 0),
    T_HAS_NO_CHILDREN = (1 << 1),
    T_HAS_CHILDREN    = (1 << 2),
    T_SAME_LEVEL      = (1 << 3)
};

#define L_HAS_CHILDREN_STR "\\HasChildren"
#define L_NO_CHILDREN_STR "\\HasNoChildren"


/*--------STORE--------*/

struct Flag
{
    char short_flag;
    char *long_flag;
};

#define S_ADD_FLAGS "+FLAGS"
#define S_REMOVE_FLAGS "-FLAGS"
#define S_REPLACE_FLAGS "=FLAGS"

/*--------STORE/FETCH:Flags--------*/
#define F_DELETE_STR "\\Deleted"
#define F_FLAGGED_STR "\\Flagged"
#define F_REPLIED_STR "\\Replied"
#define F_SEEN_STR "\\Seen"

enum Flags
{
    F_DELETE  = (1 << 0),
    F_FLAGGED = (1 << 1),
    F_REPLIED = (1 << 2),
    F_SEEN    = (1 << 3),
};

static const struct Flag STORE_FLAGS[] = {
    [F_DELETE] = {'D', F_DELETE_STR},
    [F_FLAGGED] = {'F', F_FLAGGED_STR},
    [F_REPLIED] = {'R', F_REPLIED_STR},
    [F_SEEN] = {'S', F_SEEN_STR}
};

typedef struct
{
    char id[MAX_FILE_NAME];
    char dir[DIR_NAME_LEN + 1];
    time_t timestamp;
    enum Flags flags;
} Email;

typedef struct
{
    Email emails[MAX_EMAILS_PER_DIR];
    uint32_t message_nums[MAX_EMAILS_PER_DIR];
    size_t message_count;
} EmailContext;
