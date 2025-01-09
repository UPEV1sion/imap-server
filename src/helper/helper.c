//
// Created by escha on 09.01.25.
//

#include "helper.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

int parse_signed_number(const char *str, const ssize_t upper_bound)
{

    char *end_ptr;

    const long temp = strtol(str, &end_ptr, 10);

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
        fprintf(stderr, "Invalid IP Block (Partial convertion): %s", str);
        return ERR_PARTIAL_CONV;
    }

    return (int) temp;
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
            char *ret = malloc(id_len);
            assertmsg(ret, "malloc failed");
            memcpy(ret, start_id, id_len);

            return ret;
        }

        tok = strtok_r(NULL, "\r\n", &save_ptr);
    }

    return NULL;
}

