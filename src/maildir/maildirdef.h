#pragma once

//
// Created by escha on 13.01.25.
//

enum
{
    DIR_NAME_LEN       = 3,
    NUM_FLAGS          = 4,
    MAX_FILE_NAME      = 256,
    MAX_EMAILS_PER_DIR = 1024,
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

/*--------STORE:Flags--------*/
#define S_DELETE_STR "\\Deleted"
#define S_FLAGGED_STR "\\Flagged"
#define S_REPLIED_STR "\\Replied"
#define S_SEEN_STR "\\Seen"

enum Flags
{
    S_DELETE  = (1 << 0),
    S_FLAGGED = (1 << 1),
    S_REPLIED = (1 << 2),
    S_SEEN    = (1 << 3),
};

static const struct Flag STORE_FLAGS[] = {
    [S_DELETE] = {'D', S_DELETE_STR},
    [S_FLAGGED] = {'F', S_FLAGGED_STR},
    [S_REPLIED] = {'R', S_REPLIED_STR},
    [S_SEEN] = {'S', S_SEEN_STR}
};

typedef struct
{
    // char path[BUFFER_SIZE]; // TODO complete overhaul... separate ID, Flags...
    char username[MAX_USER_LEN];
    char id[MAX_FILE_NAME];
    char dir[DIR_NAME_LEN + 1];
    time_t timestamp;
    enum Flags flags;
} Email;
