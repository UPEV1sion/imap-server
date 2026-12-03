//
// Created by escha on 09.01.25.
//

#include "helper.h"

#include <ctype.h>
#include <errno.h>
#include <regex.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

long long parse_unsigned_number(const char *str, const size_t upper_bound)
{
    char *end_ptr;

    const long long temp = strtoll(str, &end_ptr, 10);

    if (str == end_ptr)
    {
        perror("strtol");
        return ERR_NULL_STR;
    }

    if (errno == ERANGE || temp < 0 || (size_t)temp > upper_bound)
    {
        errno = ERANGE;
        perror("strtol");
        return ERR_RANGE;
    }

    if (*end_ptr != 0)
    {
        fprintf(stderr, "Invalid String (Partial convertion): %s", str);
        return ERR_PARTIAL_CONV;
    }

    return temp;
}

int tokenize_string(, char *input)
{

    return 0;
}

string_t read_whole_file(const char *filepath)
{
    FILE *f;
    if ((f = fopen(filepath, "r")) == NULL)
    {
        perror("fopen");
        return STRING_T_ERROR_DUMMY;
    }

    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buffer = malloc(size + 1);
    if (buffer == NULL)
    {
        perror("malloc");
        return STRING_T_ERROR_DUMMY;
    }
    if (fread(buffer, sizeof(char), size, f) != (size_t)size)
    {
        fprintf(stderr, "fread failed");
        free(buffer);
        fclose(f);
        return STRING_T_ERROR_DUMMY;
    }
    buffer[size] = 0;

    fclose(f);

    const string_t ret = {.str = buffer, .len = size};

    return ret;
}

/**
 * @brief The new standard C function :)
 * @param haystack
 * @param needle
 * @return
 */
char *strcasestr(const char *restrict haystack, const char *restrict needle)
{
    if (*needle == 0) return (char *)haystack;

    for (; *haystack; ++haystack)
    {
        const char *h = haystack;
        const char *n = needle;

        while (*h && *n && (tolower(*h) == tolower(*n)))
        {
            h++;
            n++;
        }

        if (*n == 0) return (char *)haystack;
    }

    return NULL;
}

bool is_regex_special_char(const char c)
{
    const char special_chars[] = {'.', '[', ']', '^', '$', '*', '+', '?', '{', '}', '(', ')', '|', '\\'};
    for (size_t i = 0; i < sizeof special_chars / sizeof special_chars[0]; ++i)
    {
        if (c == special_chars[i]) return true;
    }

    return false;
}
