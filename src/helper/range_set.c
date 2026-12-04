#include "range_set.h"
#include "da.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

int range_set_install(RangeSet *rs, size_t lo, size_t hi)
{
    if (lo > hi) return -1;

    size_t write_idx = 0;
    da_foreach(RangeEntry, re, rs)
    {
        if (lo <= re->hi && re->lo <= hi)
        {
            lo = MIN(lo, re->lo);
            hi = MAX(hi, re->hi);
        }
        else
        {
            rs->items[write_idx++] = *re;
        }
    }

    rs->items[write_idx++] = (RangeEntry){.lo = lo, .hi = hi};
    rs->count = write_idx;
    return 0;
}
