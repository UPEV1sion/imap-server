#pragma once

#include <stdint.h>
#include <stdio.h>

//
// Created by escha on 09.01.25.
//

enum
{
    ERR_NULL_STR     = -1,
    ERR_PARTIAL_CONV = -2,
    ERR_RANGE        = -3,
};

enum
{
    MAX_TOK     = 100,
    BUFFER_SIZE = 512
};

#define assertmsg(cond, msg) do{ \
    if(!(cond)) {                \
        fprintf(stderr, "%s at function %s, file %s, line %d.\n", \
        msg, __func__, __FILE__, __LINE__); \
        exit(1);                 \
    }                            \
} while(0)

long long parse_signed_number(const char *str, ssize_t upper_bound);
char* parse_email_id(char *email);
int tokenize_string(char *tok[MAX_TOK], char *input);
void cleanup_server(); //TODO maybe reposition...
