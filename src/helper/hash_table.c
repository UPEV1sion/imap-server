#include <ctype.h>
#include <stdint.h>

#include "hash_table.h"

#define HT_LOAD_FACTOR 0.75
#define HT_GROW_SIZE 2
#define HT_INIT_SIZE 64

static uint64_t hashtable_hash_case(StringView x)
{
    const uint64_t magic_prime = 0x00000100000001b3;
    uint64_t hash = 0xcbf29ce484222325;

    for (size_t i = 0; i < x.len; ++i)
    {
        hash = (hash ^ tolower((unsigned char)x.str[i])) * magic_prime;
    }

    return hash;
}

static int hashtable_rehash(Arena *arena, HashTable *ht, size_t old_cap, struct HashBucket *old_items)
{
    ht->count = 0;

    for (size_t i = 0; i < old_cap; ++i)
    {
        struct HashBucket *cur = old_items + i;
        if (cur->state == HBS_ALIVE)
        {
            if (hashtable_install_case(arena, ht, cur->key, cur->val) != 0) return 1;
        }
    }

    return 0;
}

int hashtable_install_case(Arena *arena, HashTable *ht, StringView key, StringView val)
{
    if (ht->count >= ht->capacity * HT_LOAD_FACTOR)
    {
        size_t old_cap = ht->capacity;
        struct HashBucket *old_items = ht->items;
        ht->capacity = ht->capacity == 0 ? HT_INIT_SIZE : ht->capacity * HT_GROW_SIZE;
        ht->items = arena_calloc(arena, ht->capacity, sizeof(*ht->items));
        if (hashtable_rehash(arena, ht, old_cap, old_items) != 0) return 1;
    }

    const uint64_t base_hash = hashtable_hash_case(key) % ht->capacity;
    for (size_t i = 0;; ++i)
    {
        const uint64_t hash = (base_hash + i * i + i) % ht->capacity;
        struct HashBucket *cur = ht->items + hash;
        if (cur->state == HBS_ALIVE)
        {
            if (!sv_case_eq(cur->key, key)) continue;
            cur->val = val;
            return 0;
        }

        cur->state = HBS_ALIVE;
        cur->key = key;
        cur->val = val;
        ht->count++;
        return 0;
    }

    return 1;
}

int hashtable_lookup_case(HashTable *ht, StringView key, StringView *val)
{
    const uint64_t base_hash = hashtable_hash_case(key) % ht->capacity;
    for (size_t i = 0;; ++i)
    {
        const uint64_t hash = (base_hash + i * i + i) % ht->capacity;
        if (hash == base_hash) return 1;
        struct HashBucket *cur = ht->items + hash;

        if (cur->state != HBS_ALIVE) return 1;

        if (sv_case_eq(cur->key, key))
        {
            *val = cur->val;
            return 0;
        }
    }

    return 1;
}
