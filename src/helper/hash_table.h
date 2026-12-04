#ifndef HASHTABLE_H_
#define HASHTABLE_H_

#include <stddef.h>

#include "arena.h"
#include "da.h"

enum HashBucketState {
    HBS_DEAD,
    HBS_ALIVE,
    HBS_TOMB,
};

struct HashBucket {
    enum HashBucketState state;
    StringView key, val;
};

typedef struct {
    size_t count;
    size_t capacity;
    struct HashBucket *items;
} HashTable;

int hashtable_install_case(Arena *arena, HashTable *ht, StringView key, StringView val);
int hashtable_lookup_case(HashTable *ht, StringView key, StringView *val);

#endif // HASHTABLE_H_
