#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>

/* 
   TOKEN TYPES
   Each token the lexer can produce gets its own enum value.
   TK_ERROR is returned when the lexer hits something it can't handle.
 */
typedef enum {
    TK_KEYWORD, TK_IDENT, TK_INTCONST, TK_STRCONST,
    TK_ASSIGN,       /* := */
    TK_PLUS, TK_MINUS,
    TK_LPAREN, TK_RPAREN,
    TK_COMMA,
    TK_SEMICOLON,
    TK_EOF, TK_ERROR
} TokenType;

#define MAX_ID      31    /* max characters in an identifier */
#define SVAL_INIT   32    /* starting buffer size for dynamic sval */

/*
   Token — sval is now heap-allocated and grown with realloc as needed.
   Every Token that leaves nextToken() owns its sval and must be freed
   with freeToken() when no longer needed.
*/
typedef struct {
    TokenType  type;
    char      *sval;   /* heap-owned; NULL for non-string tokens */
    unsigned   ival;
} Token;

/*
   TOKEN MEMORY HELPERS
   */

/* Release the sval of a token (safe on tokens with sval==NULL) */
static void freeToken(Token *t) {
    if (t->sval) { free(t->sval); t->sval = NULL; }
}

/*
   Deep-copy a token so the caller gets its own independent sval.
   Used by peekToken() and consume() to avoid aliasing issues.
*/
static Token cloneToken(Token t) {
    if (t.sval) t.sval = strdup(t.sval);
    return t;
}

/* 
   LEXER STATE
   pushedBack / peeked implement a one-token look-ahead.
   peeked.sval is heap-owned; it is freed when the token is consumed.
   */
static FILE  *src;
static int    curLine    = 1;
static int    pushedBack = 0;
static Token  peeked;           /* valid only when pushedBack == 1 */

/* All reserved words in the language */
static const char *keywords[] = {
    "new","int","text","size","subs","locate","insert","override",
    "read","write","from","to","input","prompt","output","asText","asString"
};
static int keywordCount = 17;

/* Returns 1 if the given string matches a keyword, 0 otherwise */
static int isKeyword(const char *s) {
    for (int i = 0; i < keywordCount; i++)
        if (strcmp(s, keywords[i]) == 0) return 1;
    return 0;
}

/* Read one character from the source file; keep the line counter up to date */
static int nextChar(void) {
    int c = fgetc(src);
    if (c == '\n') curLine++;
    return c;
}

/* Push a character back so the next nextChar() call returns it again */
static void pushChar(int c) {
    if (c == '\n') curLine--;
    ungetc(c, src);
}

/* 
   makeSvalToken  —  helper used inside nextToken to build a token
   whose sval was grown dynamically during lexing.
   buf is already heap-allocated; we just hand ownership to the token.
   */
static Token makeSvalToken(TokenType type, char *buf) {
    Token t;
    t.type = type;
    t.sval = buf;   /* transfer ownership — no extra strdup needed */
    t.ival = 0;
    return t;
}

/* 
   nextToken  —  fetch one token from the source file.
   For identifier/keyword and string tokens the sval buffer starts at
   SVAL_INIT bytes and doubles with realloc whenever it fills up.
   */
static Token nextToken(void) {
    Token t;
    t.type = TK_ERROR;
    t.sval = NULL;
    t.ival = 0;

    int c = nextChar();

    /* skip whitespace */
    while (c != EOF && isspace(c)) c = nextChar();

    if (c == EOF) { t.type = TK_EOF; return t; }

    /*  identifier or keyword */
    if (isalpha(c)) {
        int   cap = SVAL_INIT;
        int   i   = 0;
        char *buf = malloc(cap);

        buf[i++] = (char)c;
        while ((c = nextChar()) != EOF && (isalnum(c) || c == '_')) {
            if (i >= cap - 1) {
                cap *= 2;
                buf  = realloc(buf, cap);
            }
            buf[i++] = (char)c;
        }
        buf[i] = '\0';
        if (c != EOF) pushChar(c);   /* put back the char that ended the name */

        /* identifiers are capped at MAX_ID characters */
        if (i > MAX_ID - 1) {
            fprintf(stderr, "Error at line %d: identifier too long\n", curLine);
            free(buf);
            t.type = TK_ERROR; return t;
        }

        TokenType tt = isKeyword(buf) ? TK_KEYWORD : TK_IDENT;
        return makeSvalToken(tt, buf);
    }

    /*  integer literal (no sval needed) */
    if (isdigit(c)) {
        unsigned val = 0;
        while (c != EOF && isdigit(c)) {
            int d = c - '0';
            /* check for overflow before multiplying */
            if (val > (UINT_MAX - d) / 10) {
                fprintf(stderr, "Error at line %d: integer overflow\n", curLine);
                t.type = TK_ERROR; return t;
            }
            val = val * 10 + d;
            c = nextChar();
        }
        if (c != EOF) pushChar(c);
        t.type = TK_INTCONST;
        t.ival = val;
        return t;
    }

    /* string literal (double-quoted)  */
    if (c == '"') {
        int   cap = SVAL_INIT;
        int   i   = 0;
        char *buf = malloc(cap);

        /* read characters until closing quote; realloc as needed */
        while ((c = nextChar()) != EOF && c != '"') {
            if (i >= cap - 1) {
                cap *= 2;
                buf  = realloc(buf, cap);
            }
            buf[i++] = (char)c;
        }
        if (c == EOF) {
            fprintf(stderr, "Error at line %d: unterminated string\n", curLine);
            free(buf);
            t.type = TK_ERROR; return t;
        }
        buf[i] = '\0';
        return makeSvalToken(TK_STRCONST, buf);
    }

    /*  block comment: slash-star ... star-slash  */
    if (c == '/') {
        int nx = nextChar();
        if (nx == '*') {
            int prev = 0;
            /* scan forward until the closing star-slash sequence */
            while ((c = nextChar()) != EOF) {
                if (prev == '*' && c == '/') return nextToken();
                prev = c;
            }
            fprintf(stderr, "Error at line %d: unterminated comment\n", curLine);
            t.type = TK_ERROR; return t;
        }
        pushChar(nx);
        fprintf(stderr, "Error at line %d: unexpected '/'\n", curLine);
        t.type = TK_ERROR; return t;
    }

    /*  assignment operator :=  */
    if (c == ':') {
        int nx = nextChar();
        if (nx == '=') { t.type = TK_ASSIGN; return t; }
        pushChar(nx);
        fprintf(stderr, "Error at line %d: expected '=' after ':'\n", curLine);
        t.type = TK_ERROR; return t;
    }

    /* single-character tokens (no sval) */
    if (c == '+') { t.type = TK_PLUS;      return t; }
    if (c == '-') { t.type = TK_MINUS;     return t; }
    if (c == '(') { t.type = TK_LPAREN;    return t; }
    if (c == ')') { t.type = TK_RPAREN;    return t; }
    if (c == ',') { t.type = TK_COMMA;     return t; }
    if (c == ';') { t.type = TK_SEMICOLON; return t; }

    fprintf(stderr, "Error at line %d: unknown character '%c'\n", curLine, c);
    t.type = TK_ERROR;
    return t;
}

/* 
   peek / consume helpers
   Both return a DEEP COPY so the caller owns its sval independently.
   The stored peeked token's sval is freed when it is consumed.
    */

/* Look at the next token without consuming it (one-token lookahead).
   Returns a clone; caller must call freeToken() on the result. */
static Token peekToken(void) {
    if (!pushedBack) {
        peeked     = nextToken();
        pushedBack = 1;
    }
    return cloneToken(peeked);   /* give caller its own copy */
}

/* Consume and return the next token.
   The returned token is owned by the caller; free with freeToken(). */
static Token consume(void) {
    if (pushedBack) {
        pushedBack = 0;
        return peeked;   /* hand ownership directly — no clone needed */
    }
    return nextToken();
}

/* 
   expect* helpers — consume a specific token or abort.
   They call freeToken() on what they consume so callers don't have to.
    */

static void expectKw(const char *kw) {
    Token t = consume();
    if (t.type != TK_KEYWORD || strcmp(t.sval, kw) != 0) {
        fprintf(stderr, "Error at line %d: expected keyword '%s'\n", curLine, kw);
        freeToken(&t); exit(1);
    }
    freeToken(&t);
}

static void expectSemicolon(void) {
    Token t = consume();
    if (t.type != TK_SEMICOLON) {
        fprintf(stderr, "Error at line %d: expected ';'\n", curLine);
        freeToken(&t); exit(1);
    }
    /* no sval on semicolon, freeToken is a no-op but keeps style consistent */
    freeToken(&t);
}

/* Returns the token; caller must freeToken() after use */
static Token expectIdent(void) {
    Token t = consume();
    if (t.type != TK_IDENT) {
        fprintf(stderr, "Error at line %d: expected identifier\n", curLine);
        freeToken(&t); exit(1);
    }
    return t;   /* caller owns sval */
}

static void expectLParen(void) {
    Token t = consume();
    if (t.type != TK_LPAREN) {
        fprintf(stderr, "Error at line %d: expected '('\n", curLine);
        freeToken(&t); exit(1);
    }
    freeToken(&t);
}

static void expectRParen(void) {
    Token t = consume();
    if (t.type != TK_RPAREN) {
        fprintf(stderr, "Error at line %d: expected ')'\n", curLine);
        freeToken(&t); exit(1);
    }
    freeToken(&t);
}

/* 
   SYMBOL TABLE
   A flat array of all declared variables (linear search is fine for
   small programs).
    */
typedef enum { VAR_INT, VAR_TEXT } VarType;

typedef struct {
    char     name[MAX_ID];
    VarType  type;
    unsigned ival;
    char    *sval;   /* heap-allocated; always a valid string for VAR_TEXT */
} Variable;

#define MAX_VARS 512
static Variable vars[MAX_VARS];
static int      varCount = 0;

/* Find a variable by name; returns NULL if not declared */
static Variable *findVar(const char *name) {
    for (int i = 0; i < varCount; i++)
        if (strcmp(vars[i].name, name) == 0) return &vars[i];
    return NULL;
}

/* Add a new variable; aborts on duplicate name or full table */
static Variable *declareVar(const char *name, VarType type) {
    if (findVar(name)) {
        fprintf(stderr, "Error: variable '%s' already declared\n", name);
        exit(1);
    }
    if (varCount >= MAX_VARS) {
        fprintf(stderr, "Error: too many variables\n");
        exit(1);
    }
    Variable *v = &vars[varCount++];
    strncpy(v->name, name, MAX_ID - 1);
    v->name[MAX_ID - 1] = '\0';
    v->type = type;
    v->ival = 0;
    v->sval = strdup("");   /* sval is never NULL for text variables */
    return v;
}

/* Replace a text variable's value (frees the old heap string first) */
static void setTextVar(Variable *v, const char *s) {
    free(v->sval);
    v->sval = strdup(s);
}

/* 

   VALUE  —  runtime result passed between evaluator functions.
   The caller is responsible for calling freeVal() when done.
    */
typedef struct {
    VarType  type;
    unsigned ival;
    char    *sval;   /* heap-owned; NULL for integer values */
} Value;

static Value makeInt(unsigned v) {
    Value r; r.type = VAR_INT; r.ival = v; r.sval = NULL; return r;
}
static Value makeText(const char *s) {
    Value r; r.type = VAR_TEXT; r.ival = 0; r.sval = strdup(s); return r;
}
/* Release heap string inside a Value (safe on integer Values too) */
static void freeVal(Value *v) {
    if (v->sval) { free(v->sval); v->sval = NULL; }
}
/* Deep-copy a Value so each copy can be freed independently */
static Value cloneVal(Value v) {
    if (v.type == VAR_TEXT) return makeText(v.sval);
    return makeInt(v.ival);
}

/* forward declaration */
static Value evalExpr(void);

/* Consume the comma between function arguments */
static void consumeComma(void) {
    Token t = consume();
    if (t.type != TK_COMMA) {
        fprintf(stderr, "Error at line %d: expected ',' in function args\n", curLine);
        freeToken(&t); exit(1);
    }
    freeToken(&t);
}

/* 
   BUILT-IN FUNCTIONS
   Each callXxx() parses its own argument list from the token stream,
   computes the result, and returns a Value.
    */

/* size(text) -> int   Returns the number of characters in the string */
static Value callSize(void) {
    expectLParen();
    Value v = evalExpr();
    expectRParen();
    if (v.type != VAR_TEXT) {
        fprintf(stderr, "Error: size() requires a text argument\n");
        freeVal(&v); exit(1);
    }
    unsigned len = (unsigned)strlen(v.sval);
    freeVal(&v);
    return makeInt(len);
}

/* subs(text, begin, end) -> text   Extracts the substring [begin, end) */
static Value callSubs(void) {
    expectLParen();
    Value vt = evalExpr(); consumeComma();
    Value vb = evalExpr(); consumeComma();
    Value ve = evalExpr();
    expectRParen();

    if (vt.type != VAR_TEXT || vb.type != VAR_INT || ve.type != VAR_INT) {
        fprintf(stderr, "Error: subs(text, int, int) type mismatch\n");
        freeVal(&vt); freeVal(&vb); freeVal(&ve); exit(1);
    }
    int len = (int)strlen(vt.sval);
    int beg = (int)vb.ival;
    int end = (int)ve.ival;

    /* clamp to valid range so we never go out of bounds */
    if (beg < 0) beg = len;
    if (end < 0 || end > len) end = len;
    if (beg > end) beg = end;

    int   sz  = end - beg;
    char *buf = malloc(sz + 1);
    memcpy(buf, vt.sval + beg, sz);
    buf[sz] = '\0';
    freeVal(&vt);
    Value r = makeText(buf);
    free(buf);
    return r;
}

/*
 * locate(haystack, needle, start) -> int
 * Searches for needle in haystack starting at index start.
 * Returns the position of the match. If there is no match, prints a
 * warning and returns the length of haystack.
 * strstr() does the heavy lifting.
 */
static Value callLocate(void) {
    expectLParen();
    Value vbig   = evalExpr(); consumeComma();
    Value vsmall = evalExpr(); consumeComma();
    Value vstart = evalExpr();
    expectRParen();

    if (vbig.type != VAR_TEXT || vsmall.type != VAR_TEXT || vstart.type != VAR_INT) {
        fprintf(stderr, "Error: locate(text, text, int) type mismatch\n");
        freeVal(&vbig); freeVal(&vsmall); freeVal(&vstart); exit(1);
    }
    int start  = (int)vstart.ival;
    int bigLen = (int)strlen(vbig.sval);
    if (start < 0 || start > bigLen) start = bigLen;

    char *found = strstr(vbig.sval + start, vsmall.sval);
    if (!found)
        fprintf(stderr, "Warning at line %d: locate() could not find \"%s\"\n",
                curLine, vsmall.sval);
    unsigned pos = found ? (unsigned)(found - vbig.sval) : (unsigned)bigLen;
    freeVal(&vbig); freeVal(&vsmall);
    return makeInt(pos);
}

/*
 * insert(text, loc, insertion) -> text
 * Returns a new string with insertion placed at index loc.
 * Buffer is sized for both strings combined.
 */
static Value callInsert(void) {
    expectLParen();
    Value vt   = evalExpr(); consumeComma();
    Value vloc = evalExpr(); consumeComma();
    Value vins = evalExpr();
    expectRParen();

    if (vt.type != VAR_TEXT || vloc.type != VAR_INT || vins.type != VAR_TEXT) {
        fprintf(stderr, "Error: insert(text, int, text) type mismatch\n");
        freeVal(&vt); freeVal(&vloc); freeVal(&vins); exit(1);
    }
    int loc  = (int)vloc.ival;
    int tlen = (int)strlen(vt.sval);
    int ilen = (int)strlen(vins.sval);
    if (loc < 0 || loc > tlen) loc = tlen;

    /* build: [0..loc) + insertion + [loc..end) */
    char *buf = malloc(tlen + ilen + 1);
    memcpy(buf,              vt.sval,       loc);
    memcpy(buf + loc,        vins.sval,     ilen);
    memcpy(buf + loc + ilen, vt.sval + loc, tlen - loc);
    buf[tlen + ilen] = '\0';

    freeVal(&vt); freeVal(&vins);
    Value r = makeText(buf);
    free(buf);
    return r;
}

/*
 * override(text, loc, replacement) -> text
 * Overwrites characters starting at loc with replacement.
 * The string does not grow — characters beyond the end are ignored.
 */
static Value callOverride(void) {
    expectLParen();
    Value vt   = evalExpr(); consumeComma();
    Value vloc = evalExpr(); consumeComma();
    Value vovr = evalExpr();
    expectRParen();

    if (vt.type != VAR_TEXT || vloc.type != VAR_INT || vovr.type != VAR_TEXT) {
        fprintf(stderr, "Error: override(text, int, text) type mismatch\n");
        freeVal(&vt); freeVal(&vloc); freeVal(&vovr); exit(1);
    }
    int loc  = (int)vloc.ival;
    int tlen = (int)strlen(vt.sval);
    int olen = (int)strlen(vovr.sval);
    if (loc < 0) loc = tlen;

    char *buf = strdup(vt.sval);   /* copy original, then patch in-place */
    for (int i = 0; i < olen && loc + i < tlen; i++)
        buf[loc + i] = vovr.sval[i];

    freeVal(&vt); freeVal(&vovr);
    Value r = makeText(buf);
    free(buf);
    return r;
}

/* asString(int) -> text   Converts an integer to its decimal string */
static Value callAsString(void) {
    expectLParen();
    Value v = evalExpr();
    expectRParen();
    if (v.type != VAR_INT) {
        fprintf(stderr, "Error: asString() requires an int argument\n");
        freeVal(&v); exit(1);
    }
    char buf[32];
    sprintf(buf, "%u", v.ival);
    return makeText(buf);
}

/* asText(text) -> int   Parses a decimal string into an integer */
static Value callAsText(void) {
    expectLParen();
    Value v = evalExpr();
    expectRParen();
    if (v.type != VAR_TEXT) {
        fprintf(stderr, "Error: asText() requires a text argument\n");
        freeVal(&v); exit(1);
    }
    unsigned val = (unsigned)atoi(v.sval);   /* atoi stops at first non-digit */
    freeVal(&v);
    return makeInt(val);
}

/* 
   EXPRESSION EVALUATOR
    Evaluates an expression and returns its Value.
    + and - can be chained and are evaluated left to right.
    */

/* Evaluate the leftmost unit: a literal, variable reference, or function call */
static Value evalPrimary(void) {
    Token t = peekToken();   /* clone — we own t.sval */

    if (t.type == TK_INTCONST) {
        freeToken(&t);
        Token ct = consume(); unsigned v = ct.ival; freeToken(&ct);
        return makeInt(v);
    }

    if (t.type == TK_STRCONST) {
        freeToken(&t);
        Token ct = consume();
        Value r = makeText(ct.sval);
        freeToken(&ct);
        return r;
    }

    if (t.type == TK_IDENT || t.type == TK_KEYWORD) {
        freeToken(&t);
        Token ct = consume();   /* ct.sval is ours to keep until done */

        /* dispatch to built-in function handlers */
        if (strcmp(ct.sval, "size")     == 0) { freeToken(&ct); return callSize();     }
        if (strcmp(ct.sval, "subs")     == 0) { freeToken(&ct); return callSubs();     }
        if (strcmp(ct.sval, "locate")   == 0) { freeToken(&ct); return callLocate();   }
        if (strcmp(ct.sval, "insert")   == 0) { freeToken(&ct); return callInsert();   }
        if (strcmp(ct.sval, "override") == 0) { freeToken(&ct); return callOverride(); }
        if (strcmp(ct.sval, "asString") == 0) { freeToken(&ct); return callAsString(); }
        if (strcmp(ct.sval, "asText")   == 0) { freeToken(&ct); return callAsText();   }

        /* otherwise it must be a declared variable */
        Variable *v = findVar(ct.sval);
        if (!v) {
            fprintf(stderr, "Error at line %d: undeclared variable '%s'\n",
                    curLine, ct.sval);
            freeToken(&ct); exit(1);
        }
        Value r = (v->type == VAR_INT) ? makeInt(v->ival) : makeText(v->sval);
        freeToken(&ct);
        return r;
    }

    fprintf(stderr, "Error at line %d: unexpected token in expression\n", curLine);
    freeToken(&t); exit(1);
}

/*
 * applyOp — apply a single + or - to two values
 *
 * int  + : addition        int  - : subtraction (underflow is an error)
 * text + : concatenation   text - : remove first occurrence of right from left
 */
static Value applyOp(Value left, TokenType opType, Value right) {

    /* integer arithmetic */
    if (left.type == VAR_INT && right.type == VAR_INT) {
        if (opType == TK_PLUS) {
            if (left.ival > UINT_MAX - right.ival) {
                fprintf(stderr, "Error: integer overflow in addition\n");
                freeVal(&left); freeVal(&right); exit(1);
            }
            Value r = makeInt(left.ival + right.ival);
            freeVal(&left); freeVal(&right); return r;
        } else {
            if (right.ival > left.ival) {
                fprintf(stderr, "Error: subtracting larger value from smaller integer\n");
                freeVal(&left); freeVal(&right); exit(1);
            }
            Value r = makeInt(left.ival - right.ival);
            freeVal(&left); freeVal(&right); return r;
        }
    }

    /* text arithmetic */
    if (left.type == VAR_TEXT && right.type == VAR_TEXT) {
        if (opType == TK_PLUS) {
            /* concatenate: allocate a buffer that fits both strings */
            char *buf = malloc(strlen(left.sval) + strlen(right.sval) + 1);
            strcpy(buf, left.sval);
            strcat(buf, right.sval);
            Value r = makeText(buf);
            free(buf); freeVal(&left); freeVal(&right);
            return r;
        } else {
            /* remove the first occurrence of right from left */
            int llen = (int)strlen(left.sval);
            int rlen = (int)strlen(right.sval);
            if (rlen > llen) {
                fprintf(stderr, "Error: subtrahend string is larger than minuend\n");
                freeVal(&left); freeVal(&right); exit(1);
            }
            char *found = strstr(left.sval, right.sval);
            if (!found) {
                /* needle not found — return left unchanged */
                Value r = cloneVal(left);
                freeVal(&left); freeVal(&right);
                return r;
            }
            /* splice out the found section */
            int   pos = (int)(found - left.sval);
            char *buf = malloc(llen - rlen + 1);
            memcpy(buf, left.sval, pos);
            strcpy(buf + pos, left.sval + pos + rlen);
            Value r = makeText(buf);
            free(buf); freeVal(&left); freeVal(&right);
            return r;
        }
    }

    fprintf(stderr, "Error: type mismatch in arithmetic expression\n");
    freeVal(&left); freeVal(&right); exit(1);
}

/* Evaluate a full expression: primaries joined by + or -, left to right */
static Value evalExpr(void) {
    Value left = evalPrimary();

    while (1) {
        Token op = peekToken();
        TokenType opType = op.type;
        freeToken(&op);
        if (opType != TK_PLUS && opType != TK_MINUS) return left;

        Token cop = consume();   /* eat the operator */
        freeToken(&cop);

        Value right = evalPrimary();
        left = applyOp(left, opType, right);
    }
}

/* 
   STATEMENT EXECUTOR
   Reads one statement from the token stream and executes it.
   Called repeatedly by runProgram() until EOF.
   */
static void execStatement(void) {
    Token t = peekToken();   /* clone — we must freeToken(&t) in every path */

    if (t.type == TK_EOF) { freeToken(&t); return; }

    /* ── new int/text <name> ;   variable declaration ── */
    if (t.type == TK_KEYWORD && strcmp(t.sval, "new") == 0) {
        freeToken(&t);
        Token eatNew = consume(); freeToken(&eatNew);   /* eat 'new' keyword */
        Token typeT  = consume();
        if (typeT.type != TK_KEYWORD ||
            (strcmp(typeT.sval, "int") != 0 && strcmp(typeT.sval, "text") != 0)) {
            fprintf(stderr, "Error at line %d: expected 'int' or 'text' after 'new'\n", curLine);
            freeToken(&typeT); exit(1);
        }
        VarType vt = strcmp(typeT.sval, "int") == 0 ? VAR_INT : VAR_TEXT;
        freeToken(&typeT);
        Token name = expectIdent();
        declareVar(name.sval, vt);
        freeToken(&name);
        expectSemicolon();
        return;
    }

    /* ── <name> := <expr> ;   assignment ── */
    if (t.type == TK_IDENT) {
        freeToken(&t);
        Token nameTok = consume();
        Variable *v = findVar(nameTok.sval);
        if (!v) {
            fprintf(stderr, "Error at line %d: undeclared variable '%s'\n",
                    curLine, nameTok.sval);
            freeToken(&nameTok); exit(1);
        }
        freeToken(&nameTok);

        Token op = consume();
        if (op.type != TK_ASSIGN) {
            fprintf(stderr, "Error at line %d: expected ':=' after identifier\n", curLine);
            freeToken(&op); exit(1);
        }
        freeToken(&op);

        Value val = evalExpr();
        if (v->type == VAR_INT && val.type != VAR_INT) {
            fprintf(stderr, "Error: assigning text to int variable '%s'\n", v->name);
            freeVal(&val); exit(1);
        }
        if (v->type == VAR_TEXT && val.type != VAR_TEXT) {
            fprintf(stderr, "Error: assigning int to text variable '%s'\n", v->name);
            freeVal(&val); exit(1);
        }
        if (v->type == VAR_INT) v->ival = val.ival;
        else                    setTextVar(v, val.sval);
        freeVal(&val);
        expectSemicolon();
        return;
    }

    /* ── read <var> from <file> ;   load entire file into a text variable ── */
    if (t.type == TK_KEYWORD && strcmp(t.sval, "read") == 0) {
        freeToken(&t);
        Token eatKw = consume(); freeToken(&eatKw);
        Token varTok  = expectIdent();
        expectKw("from");
        Token fileTok = expectIdent();
        expectSemicolon();

        Variable *v = findVar(varTok.sval);
        if (!v || v->type != VAR_TEXT) {
            fprintf(stderr, "Error: 'read' requires a declared text variable\n");
            freeToken(&varTok); freeToken(&fileTok); exit(1);
        }
        /* filename on disk is always <identifier>.txt */
        char fname[300];
        snprintf(fname, sizeof(fname), "%s.txt", fileTok.sval);
        freeToken(&varTok); freeToken(&fileTok);

        FILE *f = fopen(fname, "r");
        if (!f) { fprintf(stderr, "Error: cannot open file '%s'\n", fname); exit(1); }

        /* read whole file: seek to end for size, then rewind and read */
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        rewind(f);
        if (sz < 0 || sz == LONG_MAX) {
            fprintf(stderr, "Error: cannot read file '%s'\n", fname);
            fclose(f); exit(1);
        }
        char *buf = malloc(sz + 1);
        size_t n = fread(buf, 1, sz, f);
        buf[n] = '\0';
        fclose(f);
        setTextVar(v, buf);
        free(buf);
        return;
    }

    /* ── write <var> to <file> ;   save variable contents to a file ── */
    if (t.type == TK_KEYWORD && strcmp(t.sval, "write") == 0) {
        freeToken(&t);
        Token eatKw = consume(); freeToken(&eatKw);
        Token varTok  = expectIdent();
        expectKw("to");
        Token fileTok = expectIdent();
        expectSemicolon();

        Variable *v = findVar(varTok.sval);
        if (!v || v->type != VAR_TEXT) {
            fprintf(stderr, "Error: 'write' requires a declared text variable\n");
            freeToken(&varTok); freeToken(&fileTok); exit(1);
        }
        char fname[300];
        snprintf(fname, sizeof(fname), "%s.txt", fileTok.sval);
        freeToken(&varTok); freeToken(&fileTok);

        FILE *f = fopen(fname, "w");
        if (!f) { fprintf(stderr, "Error: cannot open file '%s'\n", fname); exit(1); }
        fputs(v->sval, f);   /* fputs doesn't add a newline — file matches exactly */
        fclose(f);
        return;
    }

    /* ── input <var> prompt <text> ;   read user input from stdin ── */
    if (t.type == TK_KEYWORD && strcmp(t.sval, "input") == 0) {
        freeToken(&t);
        Token eatKw = consume(); freeToken(&eatKw);
        Token varTok    = expectIdent();
        expectKw("prompt");
        Token promptTok = consume();   /* string literal or variable name */

        Variable *v = findVar(varTok.sval);
        if (!v) {
            fprintf(stderr, "Error: undeclared variable '%s'\n", varTok.sval);
            freeToken(&varTok); freeToken(&promptTok); exit(1);
        }
        freeToken(&varTok);

        /* print the prompt, flush so it appears before fgets blocks */
        if (promptTok.type == TK_STRCONST) {
            printf("%s", promptTok.sval);
        } else if (promptTok.type == TK_IDENT) {
            Variable *pv = findVar(promptTok.sval);
            if (pv && pv->type == VAR_TEXT) printf("%s", pv->sval);
            else                            printf("%s", promptTok.sval);
        }
        freeToken(&promptTok);
        fflush(stdout);

        char buf[101];
        if (!fgets(buf, 100, stdin)) buf[0] = '\0';
        /* strip the trailing newline that fgets leaves in */
        int blen = (int)strlen(buf);
        if (blen > 0 && buf[blen - 1] == '\n') {
            buf[blen - 1] = '\0';
        } else {
            /* line was too long: discard the rest of it */
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF) { }
        }

        if (v->type == VAR_TEXT) setTextVar(v, buf);
        else                     v->ival = (unsigned)atoi(buf);
        expectSemicolon();
        return;
    }

    /* ── output <expr> ;   print value to stdout ── */
    if (t.type == TK_KEYWORD && strcmp(t.sval, "output") == 0) {
        freeToken(&t);
        Token eatKw = consume(); freeToken(&eatKw);
        Value val = evalExpr();
        expectSemicolon();
        if (val.type == VAR_INT) printf("%u\n", val.ival);
        else                     printf("%s\n", val.sval);
        freeVal(&val);
        return;
    }

    fprintf(stderr, "Error at line %d: unexpected token '%s'\n",
            curLine, t.sval ? t.sval : "?");
    freeToken(&t);
    exit(1);
}

/* Keep executing statements until EOF */
static void runProgram(void) {
    while (1) {
        Token t = peekToken();
        if (t.type == TK_EOF)   { freeToken(&t); break; }
        if (t.type == TK_ERROR) { freeToken(&t); fprintf(stderr, "Lexical error – aborting\n"); exit(1); }
        freeToken(&t);
        execStatement();
    }
}

/* 
   ENTRY POINT
   Opens the .tj file, runs the interpreter, then cleans up.
   */
int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: .\\Interpreter <filename>\n");
        return 1;
    }
    char inputFile[300];
    snprintf(inputFile, sizeof(inputFile), "%s.tj", argv[1]);

    src = fopen(inputFile, "r");
    if (!src) {
        fprintf(stderr, "Error: cannot open '%s'\n", inputFile);
        return 1;
    }

    runProgram();
    fclose(src);

    /* free every text variable's heap string before exit */
    for (int i = 0; i < varCount; i++)
        if (vars[i].sval) free(vars[i].sval);

    return 0;
}