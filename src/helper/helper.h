#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

//
// Created by escha on 09.01.25.
//

enum {
    ERR_NULL_STR = -1,
    ERR_PARTIAL_CONV = -2,
    ERR_RANGE = -3,
};

enum {
    MAX_TOK = 100,
    BUFFER_SIZE = 1024,
};

#define assertmsg(cond, msg)                                                                              \
    do                                                                                                    \
    {                                                                                                     \
        if (!(cond))                                                                                      \
        {                                                                                                 \
            fprintf(stderr, "%s at function %s, file %s, line %d.\n", msg, __func__, __FILE__, __LINE__); \
            exit(1);                                                                                      \
        }                                                                                                 \
    } while (0)

typedef struct {
    char *str;
    size_t len;
} string_t;

static const string_t STRING_T_ERROR_DUMMY = {.str = NULL, .len = 0};

long long parse_unsigned_number(const char *str, size_t upper_bound);
// char* parse_email_id(char *email);
int tokenize_string(char *tok[MAX_TOK], char *input);
string_t read_whole_file(const char *filepath);
char *strcasestr(const char *restrict haystack, const char *restrict needle);
bool is_regex_special_char(char c);
