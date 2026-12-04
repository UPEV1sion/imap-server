#include <stdbool.h>

#include "helper/da.h"
#include "helper/helper.h"
#include "imap.h"

#define IMAP_NUMBER_MAX ((uint64_t)UINT32_MAX)
#define SEQ_STAR UINT32_MAX
#define SEARCH_MAX_DEPTH 32

static struct {
    char *name;
    ImapVerb keyword;
} keywords[] = {
    {"login", IMAP_LOGIN},
    {"logout", IMAP_LOGOUT},
    {"create", IMAP_CREATE},
    {"list", IMAP_LIST},
    {"store", IMAP_STORE},
    {"expunge", IMAP_EXPUNGE},
    {"select", IMAP_SELECT},
    {"fetch", IMAP_FETCH},
    {"search", IMAP_SEARCH},
    {"capability", IMAP_CAPABILITY},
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

static bool lexer_is_at_end(Lexer *lexer)
{
    return lexer->cur >= lexer->source.len;
}

static char lexer_advance(Lexer *lexer)
{
    return lexer->source.str[lexer->cur++];
}

static char lexer_peek(Lexer *lexer)
{
    return lexer_is_at_end(lexer) ? 0 : lexer->source.str[lexer->cur];
}

static Token lexer_generic_tok(TokenType type, StringView lexeme, size_t loc)
{
    return (Token){.type = type, .lexeme = lexeme, .loc = loc};
}

static Token lexer_token(Lexer *lexer, TokenType type)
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

static bool lexer_accept_sp(Lexer *lexer)
{
    if (lexer_peek(lexer) != ' ') return false;
    lexer_advance(lexer);
    return true;
}

static bool imap_verb_lookup(const StringView lexeme, ImapVerb *verb)
{
    for (size_t i = 0; i < ARRAY_LEN(keywords); ++i)
    {
        if (sv_case_eq(sv_from_cstr(keywords[i].name), lexeme))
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
                TOK_QUOTED,
                (StringView){.str = lexer->source.str + content_start, .len = lexer->cur - content_start},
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

static size_t lexer_unescape_quoted(StringView in, char *out)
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
        t.number = (int64_t)size;
        t.nonsync = nonsync;
        lexer->cur = lexer->source.len;
        return t;
    }

    const char *data = lexer->source.str + lexer->cur;
    if (size > 0 && memchr(data, '\0', (size_t)size) != NULL) return lexer_error(lexer, "NUL In Literal");

    Token t = lexer_generic_tok(TOK_LITERAL, (StringView){.str = data, .len = (size_t)size}, lexer->start_tok);
    t.number = (int64_t)size;
    t.nonsync = nonsync;
    lexer->cur += (size_t)size;
    return t;
}

static Token lexer_next_tag(Lexer *lexer)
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

static Token lexer_next_astring(Lexer *lexer)
{
    return lexer_stringlike(lexer, is_astring_char);
}

static Token lexer_next_list_mailbox(Lexer *lexer)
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
    t.number = (int64_t)value;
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

static Token lexer_next_tok(Lexer *lexer)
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

static int parse_end(Lexer *lexer)
{
    if (lexer_next_tok(lexer).type != TOK_CRLF) return 1;
    if (lexer_next_tok(lexer).type != TOK_EOF) return 1;
    return 0;
}

static bool token_is_string(Token t)
{
    return t.type == TOK_ATOM || t.type == TOK_QUOTED || t.type == TOK_LITERAL;
}

static int parse_login(Lexer *lexer, ImapMessage *message)
{
    if (!lexer_accept_sp(lexer)) return 1;
    Token user = lexer_next_astring(lexer);
    if (user.type == TOK_LITERAL_PENDING) return 2;
    if (!token_is_string(user)) return 1;

    if (!lexer_accept_sp(lexer)) return 1;
    Token pass = lexer_next_astring(lexer);
    if (pass.type == TOK_LITERAL_PENDING) return 2;
    if (!token_is_string(pass)) return 1;

    int r = parse_end(lexer);
    if (r) return r;

    message->as.login.user_name = user.lexeme;
    message->as.login.password = pass.lexeme;

    return 0;
}

static int parse_select(Lexer *lexer, ImapMessage *message)
{
    if (!lexer_accept_sp(lexer)) return 1;
    Token mailbox = lexer_next_astring(lexer);
    if (mailbox.type == TOK_LITERAL_PENDING) return 2;
    if (!token_is_string(mailbox)) return 1;

    int r = parse_end(lexer);
    if (r) return r;

    message->as.select.mailbox = mailbox.lexeme;

    return 0;
}

static int parse_create(Lexer *lexer, ImapMessage *message)
{
    if (!lexer_accept_sp(lexer)) return 1;
    Token mailbox = lexer_next_astring(lexer);
    if (mailbox.type == TOK_LITERAL_PENDING) return 2;
    if (!token_is_string(mailbox)) return 1;

    int r = parse_end(lexer);
    if (r) return r;

    message->as.create.mailbox = mailbox.lexeme;

    return 0;
}

static int parse_list(Lexer *lexer, ImapMessage *message)
{
    if (!lexer_accept_sp(lexer)) return 1;
    Token ref_name = lexer_next_astring(lexer);
    if (ref_name.type == TOK_LITERAL_PENDING) return 2;
    if (!token_is_string(ref_name)) return 1;

    if (!lexer_accept_sp(lexer)) return 1;
    Token mailbox = lexer_next_astring(lexer);
    if (mailbox.type == TOK_LITERAL_PENDING) return 2;
    if (!token_is_string(mailbox)) return 1;

    int r = parse_end(lexer);
    if (r) return r;

    message->as.list.ref_name = ref_name.lexeme;
    message->as.list.mailbox = mailbox.lexeme;

    return 0;
}

static bool seq_number(Token t)
{
    return t.type == TOK_STAR || (t.type == TOK_NUM && t.number != 0);
}

static size_t seq_value(Token t)
{
    return t.type == TOK_STAR ? SEQ_STAR : (size_t)t.number;
}

static int parse_seq_set(Lexer *lexer, RangeSet *set)
{
    for (;;)
    {
        Token lo = lexer_next_tok(lexer);
        if (!seq_number(lo)) return 1;

        Token hi = lo;
        if (lexer_peek(lexer) == ':')
        {
            lexer_next_tok(lexer);
            hi = lexer_next_tok(lexer);
            if (!seq_number(hi)) return 1;
        }

        size_t a = seq_value(lo);
        size_t b = seq_value(lo);
        if (a > b)
        {
            uint32_t temp = a;
            a = b;
            b = temp;
        }

        if (!range_set_install(set, a, b)) return 2;
        if (lexer_peek(lexer) != ',') return 0;
        lexer_next_tok(lexer);
    }
}

static int parse_store(Lexer *lexer, ImapMessage *message)
{
    if (!lexer_accept_sp(lexer)) return 1;
    int r = parse_seq_set(lexer, &message->as.store.seq_set);
    if (r) return r;

    // TODO

    return 0;
}

static struct {
    char *name;
    OpCode code;
} search_ops[] = {
    {"all", OP_ALL},
    {"answered", OP_ANSWERED},
    {"unanswered", OP_UNANSWERED},
    {"flagged", OP_FLAGGED},
    {"unflagged", OP_UNFLAGGED},
    {"seen", OP_SEEN},
    {"unseen", OP_UNSEEN},
    {"deleted", OP_DELETED},
    {"undeleted", OP_UNDELETED},
    {"bcc", OP_BCC},
    {"cc", OP_CC},
    {"from", OP_FROM},
    {"to", OP_TO},
    {"subject", OP_SUBJECT},
    {"body", OP_BODY},
    {"text", OP_TEXT},
    {"not", OP_NOT},
    {"or", OP_OR},
};

static bool search_op_lookup(const StringView lexeme, OpCode *code)
{
    for (size_t i = 0; i < ARRAY_LEN(search_ops); ++i)
    {
        if (sv_case_eq(sv_from_cstr(search_ops[i].name), lexeme))
        {
            *code = search_ops[i].code;
            return true;
        }
    }
    return false;
}

static void bc_emit(Arena *arena, ByteCode *bc, OpCode op)
{
    da_append(arena, bc, op);
}

static bool bc_emit_arg(Arena *arena, ByteCode *bc, OpCode op, StringView arg)
{
    if (bc->values.count > UINT16_MAX) return false;
    OpCode offset = (OpCode)bc->values.count;
    da_append(arena, &bc->values, arg);
    da_append(arena, bc, op);
    da_append(arena, bc, offset);
    return true;
}

static int parse_search_list(Arena *arena, Lexer *lexer, ByteCode *bc, int depth);

static int parse_search_primary(Arena *arena, Lexer *lexer, ByteCode *bc, int depth)
{
    if (depth > SEARCH_MAX_DEPTH) return 1;

    int r;
    Token tok = lexer_next_tok(lexer);

    if (tok.type == TOK_LPAREN)
    {
        r = parse_search_list(arena, lexer, bc, depth + 1);
        if (r) return r;
        return lexer_next_tok(lexer).type == TOK_RPAREN ? 0 : 1;
    }

    OpCode code;
    if (tok.type != TOK_ATOM || !search_op_lookup(tok.lexeme, &code)) return 1;

    switch (code)
    {
    case OP_NOT:
        if (!lexer_accept_sp(lexer)) return 1;
        r = parse_search_primary(arena, lexer, bc, depth + 1);
        if (r) return r;
        bc_emit(arena, bc, OP_NOT);
        return 0;

    case OP_OR:
        if (!lexer_accept_sp(lexer)) return 1;
        r = parse_search_primary(arena, lexer, bc, depth + 1);
        if (r) return r;
        if (!lexer_accept_sp(lexer)) return 1;
        r = parse_search_primary(arena, lexer, bc, depth + 1);
        if (r) return r;
        bc_emit(arena, bc, OP_OR);
        return 0;

    default:
        if (code >= OP_BCC && code <= OP_TEXT)
        {
            if (!lexer_accept_sp(lexer)) return 1;
            Token arg = lexer_next_astring(lexer);
            if (arg.type == TOK_LITERAL_PENDING) return 2;
            if (!token_is_string(arg)) return 1;
            if (!bc_emit_arg(arena, bc, code, arg.lexeme)) return 1;
            return 0;
        }
        bc_emit(arena, bc, code);
        return 0;
    }
}

static int parse_search_list(Arena *arena, Lexer *lexer, ByteCode *bc, int depth)
{
    int r = parse_search_primary(arena, lexer, bc, depth);
    if (r) return r;

    while (lexer_accept_sp(lexer))
    {
        r = parse_search_primary(arena, lexer, bc, depth);
        if (r) return r;
        bc_emit(arena, bc, OP_AND);
    }
    return 0;
}

static int parse_search(Arena *arena, Lexer *lexer, ImapMessage *message)
{
    ByteCode *bc = &message->as.search.byte_code;
    bc->count = 0;
    bc->values.count = 0;

    if (!lexer_accept_sp(lexer)) return 1;

    int r = parse_search_list(arena, lexer, bc, 0);
    if (r) return r;

    return parse_end(lexer);
}

int parse_imap_message(Arena *arena, StringView source, ImapMessage *message)
{
    Lexer lexer = {
        .source = source,
        .cur = 0,
    };

    const Token tag = lexer_next_tok(&lexer);
    if (tag.type != TOK_ATOM) return 1;
    message->tag = tag.lexeme;

    if (!lexer_accept_sp(&lexer)) return 1;

    const Token verb = lexer_next_tok(&lexer);
    if (verb.type != TOK_ATOM) return 1;
    if (!imap_verb_lookup(verb.lexeme, &message->verb)) return 1;

    switch (message->verb)
    {
    case IMAP_LOGIN:  parse_login(&lexer, message); break;
    case IMAP_CREATE: parse_create(&lexer, message); break;
    case IMAP_LIST:   parse_list(&lexer, message); break;
    case IMAP_STORE:  parse_store(&lexer, message); break;
    case IMAP_SELECT: parse_select(&lexer, message); break;
    case IMAP_FETCH: // TODO
    case IMAP_SEARCH: parse_search(arena, &lexer, message); break;

    // no args
    case IMAP_LOGOUT:
    case IMAP_CAPABILITY:
    case IMAP_EXPUNGE:    return parse_end(&lexer);
    }

    return 0;
}

static bool match_header_operand(const ByteCode *filter, size_t *pc, Email *email, const char *header_key)
{
    if (*pc + 1 >= filter->count) return false;
    size_t val_idx = filter->items[++(*pc)];
    if (val_idx >= filter->values.count) return false;

    StringView header;
    if (hashtable_lookup_case(&email->headers, sv_from_cstr(header_key), &header) != 0) return false;

    StringView expected = filter->values.items[val_idx];
    return sv_case_eq(header, expected);
}

bool email_matches_filter(Arena *arena, Email *email, ByteCode *filter, VMStack *stack)
{
    stack->count = 0;

#define push(cond) da_append(arena, stack, (cond))
#define pop() da_pop(stack)

    for (size_t i = 0; i < filter->count; ++i)
    {
        OpCode code = filter->items[i];
        switch (code)
        {
        case OP_ALL: push(true); break;

        case OP_ANSWERED:   push((email->flags & FLAG_ANSWERED) != 0); break;
        case OP_UNANSWERED: push((email->flags & FLAG_ANSWERED) == 0); break;
        case OP_FLAGGED:    push((email->flags & FLAG_FLAGGED) != 0); break;
        case OP_UNFLAGGED:  push((email->flags & FLAG_FLAGGED) == 0); break;
        case OP_SEEN:       push((email->flags & FLAG_SEEN) != 0); break;
        case OP_UNSEEN:     push((email->flags & FLAG_SEEN) == 0); break;
        case OP_DELETED:    push((email->flags & FLAG_DELETE) != 0); break;
        case OP_UNDELETED:  push((email->flags & FLAG_DELETE) == 0); break;

        case OP_BCC:     push(match_header_operand(filter, &i, email, "bcc")); break;
        case OP_CC:      push(match_header_operand(filter, &i, email, "cc")); break;
        case OP_FROM:    push(match_header_operand(filter, &i, email, "from")); break;
        case OP_TO:      push(match_header_operand(filter, &i, email, "to")); break;
        case OP_SUBJECT: push(match_header_operand(filter, &i, email, "subject")); break;

        case OP_BODY: {
            if (i + 1 >= filter->count) return false;
            push(sv_contains_case(email->body, filter->values.items[filter->items[i + 1]]));
            i++;
            break;
        }
        case OP_TEXT: {
            if (i + 1 >= filter->count) return false;
            push(sv_contains_case(email->body, filter->values.items[filter->items[i + 1]]));
            i++;
            break;
        }

        case OP_NOT: {
            if (stack->count == 0) return false;
            stack->items[stack->count - 1] = !stack->items[stack->count - 1];
            break;
        }
        case OP_OR: {
            if (stack->count < 2) return false;
            bool b = stack->items[--stack->count];
            bool a = stack->items[--stack->count];
            push(a || b);
            break;
        }
        case OP_AND: {
            if (stack->count < 2) return false;
            bool b = stack->items[--stack->count];
            bool a = stack->items[--stack->count];
            push(a && b);
            break;
        }
        }
    }
#undef push
#undef pop

    if(stack->count != 1) return false;

    return *stack->items;
}
