#include "expr/expr_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int is_digit(int c) { return c >= '0' && c <= '9'; }
static int is_id_start(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int is_id_char(int c) { return is_id_start(c) || is_digit(c); }

static int utf8_len(unsigned char c)
{
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

Token lex_at(const char *s, int n, int i)
{
    Token t;
    const unsigned char *u = (const unsigned char *)s;
    memset(&t, 0, sizeof t);
    for (;;) { /* пробелы, включая неразрывные */
        if (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n' || s[i] == '\v' || s[i] == '\f')) {
            i++;
            continue;
        }
        if (i + 1 < n && u[i] == 0xC2 && u[i + 1] == 0xA0) {
            i += 2;
            continue;
        }
        if (i + 2 < n && u[i] == 0xE2 && u[i + 1] == 0x80 && (u[i + 2] == 0x89 || u[i + 2] == 0xAF || u[i + 2] == 0x8A)) {
            i += 3;
            continue;
        }
        break;
    }
    t.pos = i;
    if (i >= n) {
        t.kind = T_END;
        return t;
    }
    {
        int c = u[i];
        if (is_digit(c) || (c == '.' && i + 1 < n && is_digit(u[i + 1]))) {
            char buf[512];
            int j = i, len;
            while (j < n && is_digit(u[j])) j++;
            if (j < n && s[j] == '.') {
                j++;
                while (j < n && is_digit(u[j])) j++;
            }
            if (j < n && (s[j] == 'e' || s[j] == 'E')) {
                int k = j + 1;
                if (k < n && (s[k] == '+' || s[k] == '-')) k++;
                if (k < n && is_digit(u[k])) {
                    while (k < n && is_digit(u[k])) k++;
                    j = k;
                }
            }
            len = j - i;
            t.len = len;
            if (len >= (int)sizeof buf) {
                t.kind = T_BAD;
                t.bad_reason = 2;
                return t;
            }
            memcpy(buf, s + i, (size_t)len);
            buf[len] = 0;
            t.num = strtod(buf, NULL);
            if (isinf(t.num)) {
                t.kind = T_BAD;
                t.bad_reason = 1;
                return t;
            }
            t.kind = T_NUM;
            return t;
        }
        if (is_id_start(c)) {
            int j = i + 1;
            while (j < n && is_id_char(u[j])) j++;
            t.kind = T_IDENT;
            t.len = j - i;
            return t;
        }
        t.len = 1;
        switch (c) {
        case '+': t.kind = T_PLUS; return t;
        case '-': t.kind = T_MINUS; return t;
        case '*':
            if (i + 1 < n && s[i + 1] == '*') {
                t.kind = T_CARET;
                t.len = 2;
                return t;
            }
            t.kind = T_STAR;
            return t;
        case '/': t.kind = T_SLASH; return t;
        case '^': t.kind = T_CARET; return t;
        case '(': case '[': case '{': t.kind = T_LPAR; return t;
        case ')': case ']': case '}': t.kind = T_RPAR; return t;
        case ',': case ';': t.kind = T_COMMA; return t;
        case '|': t.kind = T_BAR; return t;
        case '!': t.kind = T_BANG; return t;
        case '=': t.kind = T_EQ; return t;
        default: break;
        }
        /* многобайтовые символы UTF-8 */
        if (i + 1 < n) {
            int c1 = u[i + 1];
            if (c == 0xCF && c1 == 0x80) { t.kind = T_PI; t.len = 2; return t; }          /* π */
            if (c == 0xC3 && c1 == 0x97) { t.kind = T_STAR; t.len = 2; return t; }        /* × */
            if (c == 0xC2 && c1 == 0xB7) { t.kind = T_STAR; t.len = 2; return t; }        /* · */
            if (c == 0xC3 && c1 == 0xB7) { t.kind = T_SLASH; t.len = 2; return t; }       /* ÷ */
            if (c == 0xC2 && c1 == 0xB2) { t.kind = T_SUP2; t.len = 2; return t; }        /* ² */
            if (c == 0xC2 && c1 == 0xB3) { t.kind = T_SUP3; t.len = 2; return t; }        /* ³ */
        }
        if (i + 2 < n && c == 0xE2) {
            int c1 = u[i + 1], c2 = u[i + 2];
            t.len = 3;
            if (c1 == 0x88 && c2 == 0x92) { t.kind = T_MINUS; return t; }                 /* − */
            if (c1 == 0x80 && (c2 == 0x93 || c2 == 0x94)) { t.kind = T_MINUS; return t; } /* – — */
            if (c1 == 0x88 && c2 == 0x99) { t.kind = T_STAR; return t; }                  /* ∙ */
            if (c1 == 0x8B && c2 == 0x85) { t.kind = T_STAR; return t; }                  /* ⋅ */
            if (c1 == 0x88 && c2 == 0x9A) { t.kind = T_SQRT; return t; }                  /* √ */
        }
        t.kind = T_BAD;
        t.len = utf8_len((unsigned char)c);
        if (i + t.len > n) t.len = n - i;
        return t;
    }
}
