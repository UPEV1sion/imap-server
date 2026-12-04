#ifndef DA_H_
#define DA_H_

#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arena.h"

// #################### DYNAMIC ARRAYS ####################

#define DA_INIT_CAP 1024
#define DA_GROW_RATE 1.5

#define DA(T)            \
    struct {             \
        size_t count;    \
        size_t capacity; \
        T *items;        \
    }

#define da_free(da)        \
    do                     \
    {                      \
        free((da)->items); \
    } while (0)

#define da_reserve(arena, da, expected)                                              \
    do                                                                               \
    {                                                                                \
        if ((expected) > (da)->capacity)                                             \
        {                                                                            \
            if ((da)->capacity == 0) (da)->capacity = DA_INIT_CAP;                   \
            while ((expected) > (da)->capacity)                                      \
                (da)->capacity *= DA_GROW_RATE;                                      \
            (da)->items = arena_alloc(arena, sizeof(*(da)->items) * (da)->capacity); \
            assert((da)->items);                                                     \
        }                                                                            \
    } while (0)

#define da_append(arena, da, item)              \
    do                                          \
    {                                           \
        da_reserve(arena, da, (da)->count + 1); \
        (da)->items[(da)->count++] = (item);    \
    } while (0)

#define da_append_many(arena, da, arr, n)                                   \
    do                                                                      \
    {                                                                       \
        da_reserve(arena, da, (da)->count + (n));                           \
        memcpy((da)->items + (da)->count, arr, sizeof(*(da)->items) * (n)); \
        (da)->count += n;                                                   \
    } while (0)

#define da_insert(arena, da, item, i)                                                                  \
    do                                                                                                 \
    {                                                                                                  \
        assert((i) < (da)->count);                                                                     \
        da_reserve(arena, da, (da)->count + 1);                                                        \
        memmove((da)->items + (i) + 1, (da)->items + (i), sizeof(*(da)->items) * ((da)->count - (i))); \
        (da)->items[i] = (item);                                                                       \
        (da)->count++;                                                                                 \
    } while (0)

#define da_first(da) (assert((da)->count > 0), (da)->items[0])

#define da_last(da) (assert((da)->count > 0), (da)->items[(da)->count - 1])

#define da_pop(da) (assert((da)->count > 0), (da)->items[--(da)->count])

#define da_get(da, i) (assert((i) < (da)->count), (da)->items[i])

#define da_swap(da, i, j)                          \
    do                                             \
    {                                              \
        typeof(*(da)->items) tmp = (da)->items[i]; \
        (da)->items[i] = (da)->items[j];           \
        (da)->items[j] = tmp;                      \
    } while (0)

#define da_remove_swap(da, i)        \
    do                               \
    {                                \
        assert((i) < (da)->count);   \
        (da)->count--;               \
        da_swap(da, i, (da)->count); \
    } while (0)

#define da_remove_del(da, i)                       \
    do                                             \
    {                                              \
        assert((i) < (da)->count);                 \
        (da)->count--;                             \
        (da)->items[i] = (da)->items[(da)->count]; \
    } while (0)

#define da_sort(da, cmp) qsort((da)->items, (da)->count, sizeof(*(da)->items), cmp)

#define da_foreach(type, name, da) for (type *name = (da)->items; name < (da)->items + (da)->count; ++name)

#define da_foreach_reverse(type, name, da) \
    for (type *name = (da)->count ? ((da)->items + (da)->count - 1) : NULL; (da)->count && name >= (da)->items; --name)

// #################### STRING BUILDERS ####################

typedef struct {
    size_t count;
    size_t capacity;
    char *items;
} StringBuilder;

typedef struct {
    const char *str;
    size_t len;
} StringView;

#define SV_FMT "%.*s"
#define SV_ARG(sv) (int)sv.len, sv.str

StringBuilder sb_from_cstr(Arena *arena, const char *str);
StringBuilder sb_from_sv(Arena *arena, const StringView sv);
StringBuilder sb_from_file(Arena *arena, const char *path);
int sb_appendf(Arena *arena, StringBuilder *sb, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
int sb_append_file(Arena *arena, StringBuilder *sb, const char *path);
void sb_append(Arena *arena, StringBuilder *sb, const char *str);
#define sb_free da_free

StringView sv_from_cstr(const char *s);
StringView sv_from_parts(const char *s, size_t len);
char *cstr_from_sv(Arena *arena, StringView sv);
StringView sv_from_sb(const StringBuilder sb);
StringView sv_chop_by_char(StringView *sv, const char delim);
StringView sv_chop_by_set(StringView *sv, const char *set);
StringView sv_chop_by_str(StringView *sv, const char *str);
StringView sv_trim(StringView sv);
StringView sv_take_while(StringView *sv, int (*p)(int));
StringView sv_drop_while(StringView *sv, int (*p)(int));
bool sv_eq(StringView a, StringView b);
bool sv_case_eq(StringView a, StringView b);
bool sv_contains_char(StringView sv, char c);
bool sv_contains_str(StringView sv, const char *str);
bool sv_contains_case(StringView a, StringView b);

#endif // DA_H_

#ifdef DA_IMPLEMENTATION

#define DA__ALPH_SIZE 256

StringBuilder sb_from_cstr(Arena *arena, const char *str)
{
    const size_t len = strlen(str);
    StringBuilder sb = {0};
    da_append_many(arena, &sb, str, len);
    return sb;
}

char *cstr_from_sv(Arena *arena, StringView sv)
{
    char *ret = arena_alloc(arena, sv.len + 1);
    if (!ret) return NULL;
    memcpy(ret, sv.str, sv.len);
    ret[sv.len] = 0;
    return ret;
}

StringBuilder sb_from_sv(Arena *arena, const StringView sv)
{
    StringBuilder sb = {0};
    da_append_many(arena, &sb, sv.str, sv.len);
    return sb;
}

StringBuilder sb_from_file(Arena *arena, const char *path)
{
    StringBuilder sb = {0};
    if (sb_append_file(arena, &sb, path) < 0)
    {
        sb_free(&sb);
        memset(&sb, 0, sizeof(StringBuilder));
        return sb;
    }
    return sb;
}

int sb_append_file(Arena *arena, StringBuilder *sb, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    if (fseek(f, 0, SEEK_END) != 0) goto err;
    off_t n;
    if ((n = ftello(f)) < 0) goto err;
    if (fseek(f, 0, SEEK_SET) != 0) goto err;

    da_reserve(arena, sb, sb->count + (size_t)n);
    if (fread(sb->items + sb->count, 1, n, f) != (size_t)n) goto err;
    sb->count += (size_t)n;

    if (ferror(f)) goto err;

    fclose(f);
    return 0;

err:
    fclose(f);
    return -1;
}

void sb_append(Arena *arena, StringBuilder *sb, const char *str)
{
    const size_t len = strlen(str);
    da_append_many(arena, sb, str, len);
}

int sb_appendf(Arena *arena, StringBuilder *sb, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    const int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) return 1;
    da_reserve(arena, sb, sb->count + (size_t)n + 1);
    vsnprintf(sb->items + sb->count, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    sb->count += (size_t)n;

    return 0;
}

StringView sv_from_cstr(const char *s)
{
    return (StringView){
        .len = strlen(s),
        .str = s,
    };
}

StringView sv_from_parts(const char *s, size_t len)
{
    return (StringView){
        .len = len,
        .str = s,
    };
}

StringView sv_from_sb(const StringBuilder sb)
{
    return (StringView){
        .len = sb.count,
        .str = sb.items,
    };
}

StringView sv_chop_by_char(StringView *sv, const char delim)
{
    size_t offset = 0;
    while (offset < sv->len && sv->str[offset] != delim)
    {
        offset++;
    }

    const StringView ret = {sv->str, offset};

    if (offset < sv->len)
    {
        sv->str += offset + 1;
        sv->len -= offset + 1;
    }
    else
    {
        sv->str += offset;
        sv->len -= offset;
    }

    return ret;
}

StringView sv_chop_by_set(StringView *sv, const char *set)
{
    bool lookup[DA__ALPH_SIZE] = {0};
    while (*set)
        lookup[assert(*set < DA__ALPH_SIZE), (unsigned char)*set++] = true;

    size_t offset = 0;
    while (offset < sv->len && !lookup[(unsigned char)sv->str[offset]])
    {
        offset++;
    }

    const StringView ret = {sv->str, offset};

    if (offset < sv->len)
    {
        sv->str += offset + 1;
        sv->len -= offset + 1;
    }
    else
    {
        sv->str += offset;
        sv->len -= offset;
    }

    return ret;
}

StringView sv_chop_by_str(StringView *sv, const char *str)
{
    const size_t str_len = strlen(str);

    if (str_len == 0)
    {
        const StringView ret = {sv->str, sv->len};
        sv->str += sv->len;
        sv->len = 0;
        return ret;
    }

    size_t offset = 0;
    while (offset + str_len <= sv->len && memcmp(sv->str + offset, str, str_len) != 0)
    {
        offset++;
    }

    if (offset + str_len <= sv->len)
    {
        const StringView ret = {sv->str, offset};
        sv->str += offset + str_len;
        sv->len -= offset + str_len;
        return ret;
    }

    const StringView ret = {sv->str, sv->len};
    sv->str += sv->len;
    sv->len = 0;
    return ret;
}

StringView sv_trim(StringView sv)
{
    size_t left = 0;
    size_t right = sv.len;

    while (left < right && isspace((unsigned char)sv.str[left]))
    {
        left++;
    }

    while (right > left && isspace((unsigned char)sv.str[right - 1]))
    {
        right--;
    }

    return (StringView){.str = sv.str + left, .len = right - left};
}

StringView sv_take_while(StringView *sv, int (*p)(int))
{
    size_t offset = 0;
    while (offset < sv->len && p((unsigned char)sv->str[offset]))
    {
        offset++;
    }

    const StringView ret = {sv->str, offset};

    sv->str += offset;
    sv->len -= offset;

    return ret;
}

StringView sv_drop_while(StringView *sv, int (*p)(int))
{
    size_t offset = 0;
    while (offset < sv->len && p((unsigned char)sv->str[offset]))
    {
        offset++;
    }

    const StringView ret = {sv->str + offset, sv->len - offset};

    sv->str += offset;
    sv->len -= offset;

    return ret;
}

bool sv_eq(StringView a, StringView b)
{
    return a.len == b.len && memcmp(a.str, b.str, a.len) == 0;
}

bool sv_case_eq(StringView a, StringView b)
{
    return a.len == b.len && strncasecmp(a.str, b.str, a.len) == 0;
}

bool sv_contains_char(StringView sv, char c)
{
    return memmem(sv.str, sv.len, &c, sizeof(c)) != NULL;
}

bool sv_contains_str(StringView sv, const char *str)
{
    return memmem(sv.str, sv.len, str, strlen(str)) != NULL;
}

bool sv_contains_case(StringView haystack, StringView needle)
{
    if (needle.len == 0)
    {
        return true;
    }

    if (haystack.len < needle.len || haystack.str == NULL || needle.str == NULL)
    {
        return false;
    }

    const size_t max_start = haystack.len - needle.len;
    for (size_t i = 0; i <= max_start; ++i)
    {
        bool matched = true;
        for (size_t j = 0; j < needle.len; ++j)
        {
            char h = tolower((unsigned char)haystack.str[i + j]);
            char n = tolower((unsigned char)needle.str[j]);
            if (h != n)
            {
                matched = false;
                break;
            }
        }

        if (matched)
        {
            return true;
        }
    }

    return false;
}

#endif // DA_IMPLEMENTATION

/*
    Revision history:

        1.0.0 (2026-05-1) First release
*/

/*

MIT License

Copyright (c) 2026 Emanuel Schäffer

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

*/
