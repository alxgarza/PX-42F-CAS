/* The line typed and Giac's text (line.h). */
#include "line.h"

#include <string.h>

/* A character a name or number is made of. */
static bool word_char(char c) {
    return c == '_' || (c >= '0' && c <= '9') || ((c | 0x20) >= 'a' && (c | 0x20) <= 'z');
}

/* s, in in, ends a name? Not if what's before it back to the last
 * non-word character is digits: a number's end (8 in 56+8I). */
static bool after_name(const char *in, const char *s) {
    const char *p = s;
    while (p > in && p[-1] >= '0' && p[-1] <= '9')
        p--;
    return p > in && word_char(p[-1]);
}

/* s starts the word ANS, in any case (the HP Prime's Ans; Giac's own Ans
 * and ans read a history of Giac's that nothing fills here: undef). */
static bool ans_at(const char *s) {
    return (s[0] | 0x20) == 'a' && (s[1] | 0x20) == 'n' && (s[2] | 0x20) == 's';
}

bool line_answer_cut(const char *answer) {
    size_t n = strlen(answer);
    return n >= 3 && strcmp(answer + n - 3, "...") == 0;
}

bool line_to_giac(const char *in, const char *ans, bool use_i, char *out, size_t size) {
    size_t n = 0, ans_len = strlen(ans);
    bool ok = true;
    for (const char *s = in; *s != 0 && n + 5 < size; s++) {
        char before = s > in ? s[-1] : 0;
        if (ans_at(s) && (!word_char(before) || (before >= '0' && before <= '9')) && !word_char(s[3])) {
            if (line_answer_cut(ans) || n + ans_len + 5 >= size) {
                ok = false;
                break;
            }
            if (word_char(before) || before == ')' || before == PI[0]) /* 2ANS */
                out[n++] = '*';
            out[n++] = '(';
            memcpy(out + n, ans, ans_len);
            n += ans_len;
            out[n++] = ')';
            if (s[3] == '(') /* a pi after has its own */
                out[n++] = '*';
            s += 2;
            continue;
        }
        /* With Use i, a lone I (ALPHA's capitals) is i: 56+8I (after a
         * number, not a name's end: x2I is a name). */
        if (*s == 'I' && use_i && !after_name(in, s) && !word_char(s[1])) {
            out[n++] = 'i';
            continue;
        }
        if (*s == NE[0]) {
            memcpy(out + n, "!=", 2);
            n += 2;
            continue;
        }
        if (*s != PI[0]) {
            out[n++] = *s;
            continue;
        }
        if (word_char(before) || before == ')' || before == PI[0])
            out[n++] = '*';
        memcpy(out + n, "pi", 2);
        n += 2;
        if (word_char(s[1]) || s[1] == '(')
            out[n++] = '*';
    }
    out[n] = 0;
    return ok;
}

void line_leading_zeros(char *s, size_t size) {
    size_t len = strlen(s);
    bool quoted = false;
    for (size_t i = 0; i < len; i++) {
        if (s[i] == '"')
            quoted = !quoted;
        if (quoted || s[i] != '.' || !(s[i + 1] >= '0' && s[i + 1] <= '9'))
            continue;
        if (i > 0 && (word_char(s[i - 1]) || s[i - 1] == ')' || s[i - 1] == ']' || s[i - 1] == '.'))
            continue;
        if (len + 2 > size)
            return;
        memmove(s + i + 1, s + i, len - i + 1);
        s[i] = '0';
        len++;
        i++;
    }
}

/* Where a sum's + or - (not a sign, not an exponent's: 1e-5), or an
 * equation's or list's =, <, >, !=, comma, is outside every parenthesis
 * and bracket in s[from..] (a minus in front would bind tighter): -1 none. */
static int top_level_op(const char *s, int from) {
    int depth = 0;
    for (int i = from; s[i] != 0; i++) {
        char c = s[i];
        if (c == '(' || c == '[')
            depth++;
        else if (c == ')' || c == ']')
            depth--;
        else if (depth == 0 && i > from && strchr("+-=<>,;" NE, c) != NULL &&
                 !(s[i - 1] == 'e' && i >= 2 && s[i - 2] >= '0' && s[i - 2] <= '9'))
            return i;
    }
    return -1;
}

/* s[from] is "(" and its ")" is s's last character. */
static bool wrapped(const char *s, int from) {
    int len = (int) strlen(s), depth = 0;
    if (s[from] != '(' || len == 0 || s[len - 1] != ')')
        return false;
    for (int i = from; i < len; i++) {
        depth += s[i] == '(' ? 1 : s[i] == ')' ? -1 : 0;
        if (depth == 0 && i < len - 1)
            return false;
    }
    return true;
}

void line_negated(const char *was, char *out, int max) {
    int len = (int) strlen(was);
    if (was[0] == '-' && wrapped(was, 1)) { /* -(...): the parentheses go too */
        memcpy(out, was + 2, (size_t) (len - 3));
        out[len - 3] = 0;
    } else if (was[0] == '-' && top_level_op(was, 1) < 0)
        strcpy(out, was + 1);
    else if (top_level_op(was, 0) < 0 && len < max) {
        out[0] = '-';
        strcpy(out + 1, was);
    } else if (len + 3 <= max) {
        out[0] = '-';
        out[1] = '(';
        memcpy(out + 2, was, (size_t) len);
        strcpy(out + 2 + len, ")");
    } else
        strcpy(out, was);
}
