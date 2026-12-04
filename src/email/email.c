#include <string.h>

#include "email.h"

int parse_email(Arena *arena, const char *path, Email *email)
{
    if(strlen(path) == 0) return 1;
    memset(email, 0, sizeof(*email));

    StringBuilder sb = sb_from_file(path);
    email->whole_email = sv_from_sb(sb);

    StringView dir = path;
    StringView id = path;

    for(size_t i = path.len - 1; i-- > 0; )
    {
        if(path.str[i] == '/')
        {


        }
    }


    return 0;
}
