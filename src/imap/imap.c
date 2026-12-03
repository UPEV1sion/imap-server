#include <stdbool.h>

#include "helper/da.h"
#include "helper/helper.h"
#include "imap.h"

#define IMAP_NUMBER_MAX ((uint64_t)UINT32_MAX)

struct {
    char *name;
    ImapVerb keyword;
} keywords[] = {
    {"login", IMAP_LOGIN},   {"logout", IMAP_LOGOUT},         {"create", IMAP_CREATE}, {"list", IMAP_LIST},
    {"store", IMAP_STORE},   {"expunge", IMAP_EXPUNGE},       {"select", IMAP_SELECT}, {"fetch", IMAP_FETCH},
    {"search", IMAP_SEARCH}, {"capability", IMAP_CAPABILITY},
};

typedef struct {
    StringView source;
    size_t cur;
    size_t start_tok;
} Lexer;

typedef enum {
    TOK_EOF,
    TOK_ERR,
    TOK_SP,
    TOK_CRLF,
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACKET,
    TOK_RBRACKET,
    TOK_LANGLE,
    TOK_RANGLE,
    TOK_COLON,
    TOK_COMMA,
    TOK_DOT,
    TOK_STAR,
    TOK_PERCENT,
    TOK_NUM,
    TOK_ATOM,
    TOK_FLAG,
    TOK_QUOTED,
    TOK_LITERAL,
    TOK_LITERAL_PENDING,
} TokenType;

typedef struct {
    TokenType type;
    StringView lexeme;
    size_t loc;
    int64_t number;
    bool nonsync;
    bool escaped;
} Token;

static bool is_atom_char(unsigned char c)
{
    if (c <= 0x20 || c >= 0x7F) return false;
    switch (c)
    {
    case '(':
    case ')':
    case '{':
    case '%':
    case '*':
    case '"':
    case '\\':
    case ']':  return false;
    default:   return true;
    }
}

static bool is_astring_char(unsigned char c)
{
    return is_atom_char(c) || c == ']';
}
static bool is_tag_char(unsigned char c)
{
    return is_astring_char(c) && c != '+';
}
static bool is_list_char(unsigned char c)
{
    return is_astring_char(c) || c == '%' || c == '*';
}

static bool is_word_char(unsigned char c)
{
    if (!is_atom_char(c)) return false;
    switch (c)
    {
    case '[':
    case '<':
    case '>':
    case ',':
    case ':': return false;
    default:  return true;
    }
}

bool lexer_is_at_end(Lexer *lexer)
{
    return lexer->cur >= lexer->source.len;
}

char lexer_advance(Lexer *lexer)
{
    return lexer->source.str[lexer->cur++];
}

char lexer_peek(Lexer *lexer)
{
    return lexer_is_at_end(lexer) ? 0 : lexer->source.str[lexer->cur];
}

Token lexer_generic_tok(TokenType type, StringView lexeme, size_t loc)
{
    return (Token){.type = type, .lexeme = lexeme, .loc = loc};
}

Token lexer_token(Lexer *lexer, TokenType type)
{
    StringView lexeme = {
        .str = lexer->source.str + lexer->start_tok,
        .len = lexer->cur - lexer->start_tok,
    };
    return lexer_generic_tok(type, lexeme, lexer->start_tok);
}

static Token lexer_error(Lexer *lexer, const char *msg)
{
    return lexer_generic_tok(TOK_ERR, sv_from_cstr(msg), lexer->start_tok);
}

bool lexer_accept_sp(Lexer *lexer)
{
    if (lexer_peek(lexer) != ' ') return false;
    lexer_advance(lexer);
    return true;
}

static bool sv_eq_nocase(StringView a, StringView b)
{
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i)
        if (tolower((unsigned char)a.str[i]) != tolower((unsigned char)b.str[i])) return false;
    return true;
}

bool imap_verb_lookup(StringView lexeme, ImapVerb *verb)
{
    for (size_t i = 0; i < ARRAY_LEN(keywords); ++i)
    {
        if (sv_eq_nocase(sv_from_cstr(keywords[i].name), lexeme))
        {
            *verb = keywords[i].keyword;
            return true;
        }
    }
    return false;
}

static Token lexer_quoted(Lexer *lexer)
{
    const size_t content_start = lexer->cur;
    bool escaped = false;

    while (!lexer_is_at_end(lexer))
    {
        unsigned char c = (unsigned char)lexer_peek(lexer);

        if (c == '"')
        {
            Token t = lexer_generic_tok(
                TOK_QUOTED, (StringView){.str = lexer->source.str + content_start, .len = lexer->cur - content_start},
                lexer->start_tok);
            t.escaped = escaped;
            lexer_advance(lexer);
            return t;
        }

        if (c == '\\')
        {
            lexer_advance(lexer);
            if (lexer_is_at_end(lexer)) return lexer_error(lexer, "Unterminated Escape");
            unsigned char esc = (unsigned char)lexer_peek(lexer);
            if (esc != '"' && esc != '\\') return lexer_error(lexer, "Invalid Escape in Quoted String");
            escaped = true;
            lexer_advance(lexer);
            continue;
        }

        if (c == 0 || c == '\r' || c == '\n') return lexer_error(lexer, "Unterminated Quoted String");
        if (c >= 0x80) return lexer_error(lexer, "Non ASCII Char in Quoted String");

        lexer_advance(lexer);
    }

    return lexer_error(lexer, "Unterminated Quoted String");
}

size_t lexer_unescape_quoted(StringView in, char *out)
{
    size_t n = 0;
    for (size_t i = 0; i < in.len; ++i)
    {
        if (in.str[i] == '\\' && i + 1 < in.len) i++;
        out[n++] = in.str[i];
    }
    return n;
}

static Token lexer_literal(Lexer *lexer)
{
    uint64_t size = 0;
    size_t ndigits = 0;

    while (isdigit((unsigned char)lexer_peek(lexer)))
    {
        unsigned d = (unsigned)(lexer_advance(lexer) - '0');
        if (size > (IMAP_NUMBER_MAX - d) / 10) return lexer_error(lexer, "Literal Size Out Of Range");
        size = size * 10 + d;
        ndigits++;
    }
    if (ndigits == 0) return lexer_error(lexer, "Expected Literal Size");

    bool nonsync = false;
    if (lexer_peek(lexer) == '+')
    {
        lexer_advance(lexer);
        nonsync = true;
    }

    if (lexer_peek(lexer) != '}') return lexer_error(lexer, "Expected '}' After Literal Size");
    lexer_advance(lexer);
    if (lexer_peek(lexer) != '\r') return lexer_error(lexer, "Expected CRLF After Literal Header");
    lexer_advance(lexer);
    if (lexer_peek(lexer) != '\n') return lexer_error(lexer, "Expected CRLF After Literal Header");
    lexer_advance(lexer);

    const size_t remaining = lexer->source.len - lexer->cur;
    if (remaining < size)
    {
        Token t = lexer_generic_tok(TOK_LITERAL_PENDING, sv_from_cstr(""), lexer->start_tok);
        t.number = size;
        t.nonsync = nonsync;
        lexer->cur = lexer->source.len;
        return t;
    }

    const char *data = lexer->source.str + lexer->cur;
    if (size > 0 && memchr(data, '\0', (size_t)size) != NULL) return lexer_error(lexer, "NUL In Literal");

    Token t = lexer_generic_tok(TOK_LITERAL, (StringView){.str = data, .len = (size_t)size}, lexer->start_tok);
    t.number = size;
    t.nonsync = nonsync;
    lexer->cur += (size_t)size;
    return t;
}

Token lexer_next_tag(Lexer *lexer)
{
    lexer->start_tok = lexer->cur;
    if (!is_tag_char((unsigned char)lexer_peek(lexer))) return lexer_error(lexer, "Invalid Tag");
    while (is_tag_char((unsigned char)lexer_peek(lexer)))
        lexer_advance(lexer);
    return lexer_token(lexer, TOK_ATOM);
}

static Token lexer_stringlike(Lexer *lexer, bool (*is_char)(unsigned char))
{
    lexer->start_tok = lexer->cur;
    unsigned char c = (unsigned char)lexer_peek(lexer);

    if (c == '"')
    {
        lexer_advance(lexer);
        return lexer_quoted(lexer);
    }
    if (c == '{')
    {
        lexer_advance(lexer);
        return lexer_literal(lexer);
    }
    if (!is_char(c)) return lexer_error(lexer, "Expected String");

    while (is_char((unsigned char)lexer_peek(lexer)))
        lexer_advance(lexer);
    return lexer_token(lexer, TOK_ATOM);
}

Token lexer_next_astring(Lexer *lexer)
{
    return lexer_stringlike(lexer, is_astring_char);
}

Token lexer_next_list_mailbox(Lexer *lexer)
{
    return lexer_stringlike(lexer, is_list_char);
}

static Token lexer_atom_tail(Lexer *lexer)
{
    while (is_word_char((unsigned char)lexer_peek(lexer)))
        lexer_advance(lexer);
    return lexer_token(lexer, TOK_ATOM);
}

static Token lexer_number_or_atom(Lexer *lexer)
{
    while (isdigit((unsigned char)lexer_peek(lexer)))
    {
        lexer_advance(lexer);
    }

    unsigned char next = (unsigned char)lexer_peek(lexer);
    if (is_word_char(next) && next != '.') return lexer_atom_tail(lexer);

    uint64_t value = 0;
    for (size_t i = lexer->start_tok; i < lexer->cur; ++i)
    {
        unsigned d = (unsigned)(lexer->source.str[i] - '0');
        if (value > (IMAP_NUMBER_MAX - d) / 10) return lexer_error(lexer, "Number Out Of Range");
        value = value * 10 + d;
    }

    Token t = lexer_token(lexer, TOK_NUM);
    t.number = value;
    return t;
}

static Token lexer_flag(Lexer *lexer)
{
    if (lexer_peek(lexer) == '*')
    {
        lexer_advance(lexer);
        return lexer_token(lexer, TOK_FLAG);
    }
    if (!is_word_char((unsigned char)lexer_peek(lexer))) return lexer_error(lexer, "Invalid Flag");
    while (is_word_char((unsigned char)lexer_peek(lexer)))
        lexer_advance(lexer);
    return lexer_token(lexer, TOK_FLAG);
}

Token lexer_next_tok(Lexer *lexer)
{
    lexer->start_tok = lexer->cur;
    if (lexer_is_at_end(lexer)) return lexer_generic_tok(TOK_EOF, sv_from_cstr(""), lexer->cur);

    const unsigned char c = (unsigned char)lexer_advance(lexer);

    if (isdigit(c)) return lexer_number_or_atom(lexer);

    switch (c)
    {
    case ' ': return lexer_token(lexer, TOK_SP);
    case '\r':
        if (lexer_peek(lexer) == '\n')
        {
            lexer_advance(lexer);
            return lexer_token(lexer, TOK_CRLF);
        }
        return lexer_error(lexer, "Bare CR");
    case '\n': return lexer_error(lexer, "Bare LF");
    case '(':  return lexer_token(lexer, TOK_LPAREN);
    case ')':  return lexer_token(lexer, TOK_RPAREN);
    case '[':  return lexer_token(lexer, TOK_LBRACKET);
    case ']':  return lexer_token(lexer, TOK_RBRACKET);
    case '<':  return lexer_token(lexer, TOK_LANGLE);
    case '>':  return lexer_token(lexer, TOK_RANGLE);
    case ':':  return lexer_token(lexer, TOK_COLON);
    case ',':  return lexer_token(lexer, TOK_COMMA);
    case '.':  return lexer_token(lexer, TOK_DOT);
    case '*':  return lexer_token(lexer, TOK_STAR);
    case '%':  return lexer_token(lexer, TOK_PERCENT);
    case '"':  return lexer_quoted(lexer);
    case '{':  return lexer_literal(lexer);
    case '\\': return lexer_flag(lexer);
    default:   break;
    }

    if (is_word_char(c)) return lexer_atom_tail(lexer);

    return lexer_error(lexer, "Invalid Character");
}

int parse_imap_message(StringView source, ImapMessage *message)
{
    Lexer lexer = {
        .source = source,
        .cur = 0,
    };

    Token tag = lexer_next_tok(&lexer);
    if (tag.type != TOK_ATOM) return 1;
    message->tag = tag.lexeme;

    Token verb = lexer_next_tok(&lexer);
    if (verb.type != TOK_ATOM) return 1;
    bool found = false;
    for (size_t i = 0; i < ARRAY_LEN(keywords); ++i)
    {
        StringView keyword = sv_from_cstr(keywords[i].name);
        if (sv_case_eq(verb.lexeme, keyword))
        {
            found = true;
            message->verb = keywords[i].keyword;
            break;
        }
    }
    if (!found) return 1;

    switch (message->verb)
    {
    case IMAP_LOGIN: {

        break;
    }
    case IMAP_LOGOUT:
    case IMAP_CREATE:
    case IMAP_LIST:
    case IMAP_STORE:
    case IMAP_EXPUNGE:
    case IMAP_SELECT:
    case IMAP_FETCH:
    case IMAP_SEARCH: {
        
        break;
    }
    case IMAP_CAPABILITY:
    default:              return -1;
    }

    return 0;
}
