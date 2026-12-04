#ifndef RANGE_SET_H_
#define RANGE_SET_H_

#include <stddef.h>

typedef struct {
    size_t hi, lo;
} RangeEntry;

typedef struct {
    size_t count;
    size_t capacity;
    RangeEntry *items;
} RangeSet;

// TODO operations

int range_set_install(RangeSet *rs, size_t lo, size_t hi);

#endif // RANGE_SET_H_
