//
// Created by escha on 09.01.25.
//

#include "helper.h"

#include <assert.h>
#include <errno.h>
#include <regex.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>

long long parse_signed_number(const char *str, const ssize_t upper_bound)
{

    char *end_ptr;

    const long long temp = strtoll(str, &end_ptr, 10);

    if (str == end_ptr)
    {
        perror("strtol");
        return ERR_NULL_STR;
    }

    if (errno == ERANGE || temp < 0 || temp > upper_bound)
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

char* parse_email_id(char *email)
{
    char *save_ptr;

    const char *tok = strtok_r(email, "\r\n", &save_ptr);
    while (tok)
    {
        if (strncmp(tok , "Message-ID", 10) == 0)
        {
            const char *start_id = strstr(tok, "<") + 1;
            const char *end_id = strstr(tok, "@");
            const ptrdiff_t id_len = end_id - start_id;
            char *ret = strndup(start_id, id_len);
            if (!ret) return NULL;

            return ret;
        }

        tok = strtok_r(NULL, "\r\n", &save_ptr);
    }

    return NULL;
}

int tokenize_string(char *tok[MAX_TOK], char *input)
{
    char *endline;
    if ((endline = strstr(input, "\r\n")) == NULL)
    {
        return -1;
    }
    *endline = 0;

    char *save_ptr;

    // char *input_tok = strtok_r(input, " ", &save_ptr);
    // for (int i = 0; i < MAX_TOK && input_tok; ++i)
    // {
    //     tok[i] = input_tok;
    //     input_tok = strtok_r(NULL, " ", &save_ptr);
    // }

    regex_t regex;
    regmatch_t matches[1];

    if (regcomp(&regex, "\\(.*?\\)|\\S+", REG_EXTENDED))
    {
        fprintf(stderr, "Regex compilation failed!");
        return -2;
    }
    char *cursor = input;
    uint32_t i = 0;
    while (regexec(&regex, cursor, 1, matches, 0) == 0) {
        const regoff_t size = matches[0].rm_eo - matches[0].rm_so;
        printf("Token: %.*s\n", size, cursor + matches[0].rm_so);
        tok[i++] = strndup(cursor + matches[0].rm_so, size);
        if (i >= MAX_TOK) break;
        cursor += matches[0].rm_eo;
    }
    regfree(&regex);

    return 0;
}

void free_toks(char *tok[MAX_TOK])
{
    for (size_t i = 0; i < MAX_TOK && tok[i]; ++i)
    {
        free(tok[i]);
    }
}
