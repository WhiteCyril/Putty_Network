/*
 * Putty_Network regex syntax highlighting engine (PCRE2).
 *
 * Profile file syntax (.conf):
 *   # Comment line
 *   include <profile_name>
 *   color <name> <#RRGGBB> [bold]
 *   rule <color_name> [[i,bold,nobold,g=<0..9>]] <pcre2_regex>
 *
 * Rules are applied in declaration order; later matching rules override
 * earlier styles on overlapping spans.
 */

#ifndef PCRE2_CODE_UNIT_WIDTH
#define PCRE2_CODE_UNIT_WIDTH 8
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pcre2.h>

#include "putty.h"
#include "terminal/terminal.h"
#include "highlight.h"

#ifdef _WIN32
#include <wchar.h>
#else
#include <dirent.h>
#include <unistd.h>
#endif

#ifndef PUTTY_NETWORK_PROFILES_DIR
#define PUTTY_NETWORK_PROFILES_DIR "/usr/share/putty-network/profiles"
#endif

#define HL_MAX_INCLUDE_DEPTH 8
#define HL_MAX_LINE_LEN 4096
#define HL_MAX_SEARCH_DIRS 6
#define HL_MAX_PATH_LEN 1024
#define HL_DEFAULT_PROFILE "auto"

typedef struct HlColor {
    char *name;
    unsigned char r;
    unsigned char g;
    unsigned char b;
    bool bold;
} HlColor;

typedef struct HlRule {
    pcre2_code *re;
    unsigned char r;
    unsigned char g;
    unsigned char b;
    bool bold;
    unsigned int group;
} HlRule;

struct HighlightCtx {
    bool enabled;
    bool loaded;
    char *profile_name;

    HlColor *colors;
    size_t ncolors;
    size_t colors_cap;

    HlRule *rules;
    size_t nrules;
    size_t rules_cap;

    pcre2_match_data *match_data;
    HlCellStyle *scratch;
    char *line_buf;
    size_t buf_cap;
};

static char *hl_strdup(const char *s)
{
    size_t len;
    char *copy;

    if (!s)
        s = "";
    len = strlen(s);
    copy = (char *)malloc(len + 1);
    if (!copy)
        return NULL;
    memcpy(copy, s, len + 1);
    return copy;
}

static bool hl_is_safe_profile_name(const char *name)
{
    const char *p;

    if (!name || !*name)
        return false;
    if (strstr(name, "..") != NULL)
        return false;
    for (p = name; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (!(isalnum(ch) || ch == '_' || ch == '-' || ch == '.'))
            return false;
    }
    return true;
}

static char *hl_trim_inplace(char *s)
{
    size_t len;

    while (*s && isspace((unsigned char)*s))
        s++;
    len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1]))
        s[--len] = '\0';
    return s;
}

static bool hl_parse_hex_color(const char *s, unsigned char *r,
                               unsigned char *g, unsigned char *b)
{
    unsigned int val = 0;
    size_t i;

    if (!s)
        return false;
    if (*s == '#')
        s++;
    if (strlen(s) != 6)
        return false;
    for (i = 0; i < 6; i++) {
        unsigned char ch = (unsigned char)s[i];
        unsigned int digit;
        if (ch >= '0' && ch <= '9')
            digit = ch - '0';
        else if (ch >= 'a' && ch <= 'f')
            digit = 10 + (ch - 'a');
        else if (ch >= 'A' && ch <= 'F')
            digit = 10 + (ch - 'A');
        else
            return false;
        val = (val << 4) | digit;
    }
    *r = (unsigned char)((val >> 16) & 0xFF);
    *g = (unsigned char)((val >> 8) & 0xFF);
    *b = (unsigned char)(val & 0xFF);
    return true;
}

static void hl_clear_rules(HighlightCtx *ctx)
{
    size_t i;

    for (i = 0; i < ctx->ncolors; i++)
        free(ctx->colors[i].name);
    free(ctx->colors);
    ctx->colors = NULL;
    ctx->ncolors = 0;
    ctx->colors_cap = 0;

    for (i = 0; i < ctx->nrules; i++) {
        if (ctx->rules[i].re)
            pcre2_code_free(ctx->rules[i].re);
    }
    free(ctx->rules);
    ctx->rules = NULL;
    ctx->nrules = 0;
    ctx->rules_cap = 0;
    ctx->loaded = false;
}

static bool hl_ensure_buffers(HighlightCtx *ctx, size_t need)
{
    size_t cap;
    HlCellStyle *new_scratch;
    char *new_line;

    if (need + 1 <= ctx->buf_cap)
        return true;

    cap = ctx->buf_cap ? ctx->buf_cap : 256;
    while (cap < need + 1)
        cap *= 2;

    new_scratch = (HlCellStyle *)realloc(ctx->scratch,
                                         cap * sizeof(HlCellStyle));
    if (!new_scratch)
        return false;
    ctx->scratch = new_scratch;

    new_line = (char *)realloc(ctx->line_buf, cap);
    if (!new_line)
        return false;
    ctx->line_buf = new_line;
    ctx->buf_cap = cap;
    return true;
}

static void hl_set_color(HighlightCtx *ctx, const char *name,
                         unsigned char r, unsigned char g, unsigned char b,
                         bool bold)
{
    size_t i;

    for (i = 0; i < ctx->ncolors; i++) {
        if (strcmp(ctx->colors[i].name, name) == 0) {
            ctx->colors[i].r = r;
            ctx->colors[i].g = g;
            ctx->colors[i].b = b;
            ctx->colors[i].bold = bold;
            return;
        }
    }

    if (ctx->ncolors == ctx->colors_cap) {
        size_t new_cap = ctx->colors_cap ? ctx->colors_cap * 2 : 32;
        HlColor *arr = (HlColor *)realloc(ctx->colors,
                                          new_cap * sizeof(HlColor));
        if (!arr)
            return;
        ctx->colors = arr;
        ctx->colors_cap = new_cap;
    }

    ctx->colors[ctx->ncolors].name = hl_strdup(name);
    if (!ctx->colors[ctx->ncolors].name)
        return;
    ctx->colors[ctx->ncolors].r = r;
    ctx->colors[ctx->ncolors].g = g;
    ctx->colors[ctx->ncolors].b = b;
    ctx->colors[ctx->ncolors].bold = bold;
    ctx->ncolors++;
}

static const HlColor *hl_find_color(const HighlightCtx *ctx, const char *name)
{
    size_t i;

    for (i = 0; i < ctx->ncolors; i++) {
        if (strcmp(ctx->colors[i].name, name) == 0)
            return &ctx->colors[i];
    }
    return NULL;
}

#ifdef _WIN32
static bool hl_wcopy(wchar_t *dst, size_t dst_cap, const wchar_t *src)
{
    size_t len;

    if (!dst || dst_cap == 0 || !src)
        return false;
    len = wcslen(src);
    if (len >= dst_cap)
        return false;
    memcpy(dst, src, (len + 1) * sizeof(wchar_t));
    return true;
}

static bool hl_wjoin(wchar_t *dst, size_t dst_cap,
                     const wchar_t *dir, const wchar_t *leaf)
{
    size_t dlen, llen;
    bool need_sep;

    if (!dst || dst_cap == 0 || !dir || !leaf)
        return false;
    dlen = wcslen(dir);
    llen = wcslen(leaf);
    if (dlen == 0)
        return hl_wcopy(dst, dst_cap, leaf);
    need_sep = (dir[dlen - 1] != L'\\' && dir[dlen - 1] != L'/');
    if (dlen + (need_sep ? 1 : 0) + llen >= dst_cap)
        return false;
    memcpy(dst, dir, dlen * sizeof(wchar_t));
    if (need_sep)
        dst[dlen++] = L'\\';
    memcpy(dst + dlen, leaf, (llen + 1) * sizeof(wchar_t));
    return true;
}

static bool hl_get_exe_dir_w(wchar_t *out, size_t out_cap)
{
    wchar_t *sep;
    DWORD len = GetModuleFileNameW(NULL, out, (DWORD)out_cap);

    if (len == 0 || len >= out_cap)
        return false;
    sep = wcsrchr(out, L'\\');
    if (!sep)
        sep = wcsrchr(out, L'/');
    if (!sep)
        return false;
    *sep = L'\0';
    return true;
}

static size_t hl_get_search_dirs_w(wchar_t dirs[HL_MAX_SEARCH_DIRS][HL_MAX_PATH_LEN])
{
    size_t count = 0;
    const wchar_t *env;
    wchar_t exe_dir[HL_MAX_PATH_LEN];

    env = _wgetenv(L"PUTTY_NETWORK_PROFILES");
    if (env && *env && count < HL_MAX_SEARCH_DIRS &&
        hl_wcopy(dirs[count], HL_MAX_PATH_LEN, env)) {
        count++;
    }

    env = _wgetenv(L"APPDATA");
    if (env && *env && count < HL_MAX_SEARCH_DIRS &&
        hl_wjoin(dirs[count], HL_MAX_PATH_LEN, env, L"PuttyNetwork\\profiles")) {
        count++;
    }

    if (hl_get_exe_dir_w(exe_dir, HL_MAX_PATH_LEN) &&
        count < HL_MAX_SEARCH_DIRS &&
        hl_wjoin(dirs[count], HL_MAX_PATH_LEN, exe_dir, L"profiles")) {
        count++;
    }

    return count;
}

static FILE *hl_open_profile(const char *profile_name)
{
    wchar_t dirs[HL_MAX_SEARCH_DIRS][HL_MAX_PATH_LEN];
    wchar_t leaf[HL_MAX_PATH_LEN];
    wchar_t path[HL_MAX_PATH_LEN];
    size_t ndirs, i, plen;
    const char *ext = ".conf";

    if (!hl_is_safe_profile_name(profile_name))
        return NULL;

    plen = strlen(profile_name);
    if (plen + 6 > HL_MAX_PATH_LEN)
        return NULL;
    for (i = 0; i < plen; i++)
        leaf[i] = (wchar_t)(unsigned char)profile_name[i];
    for (i = 0; i < 6; i++)
        leaf[plen + i] = (wchar_t)(unsigned char)ext[i];

    ndirs = hl_get_search_dirs_w(dirs);
    for (i = 0; i < ndirs; i++) {
        if (hl_wjoin(path, HL_MAX_PATH_LEN, dirs[i], leaf)) {
            FILE *fp = _wfopen(path, L"r");
            if (fp)
                return fp;
        }
    }
    return NULL;
}
#else
static bool hl_get_exe_dir(char *out, size_t out_size)
{
    char *sep;
    ssize_t len = readlink("/proc/self/exe", out, out_size - 1);

    if (len <= 0)
        return false;
    out[len] = '\0';
    sep = strrchr(out, '/');
    if (!sep)
        return false;
    if (sep == out)
        out[1] = '\0';
    else
        *sep = '\0';
    return true;
}

static size_t hl_get_search_dirs(char dirs[HL_MAX_SEARCH_DIRS][HL_MAX_PATH_LEN])
{
    size_t count = 0;
    const char *env;
    char exe_dir[HL_MAX_PATH_LEN];

    env = getenv("PUTTY_NETWORK_PROFILES");
    if (env && *env && count < HL_MAX_SEARCH_DIRS) {
        snprintf(dirs[count++], HL_MAX_PATH_LEN, "%s", env);
    }

    env = getenv("XDG_CONFIG_HOME");
    if (env && *env && count < HL_MAX_SEARCH_DIRS) {
        snprintf(dirs[count++], HL_MAX_PATH_LEN,
                 "%s/putty-network/profiles", env);
    } else {
        env = getenv("HOME");
        if (env && *env && count < HL_MAX_SEARCH_DIRS) {
            snprintf(dirs[count++], HL_MAX_PATH_LEN,
                     "%s/.config/putty-network/profiles", env);
        }
    }
    if (hl_get_exe_dir(exe_dir, sizeof(exe_dir))) {
        if (count < HL_MAX_SEARCH_DIRS) {
            int n = snprintf(dirs[count], HL_MAX_PATH_LEN,
                             "%s/profiles", exe_dir);
            if (n > 0 && (size_t)n < HL_MAX_PATH_LEN)
                count++;
        }
        if (count < HL_MAX_SEARCH_DIRS) {
            int n = snprintf(dirs[count], HL_MAX_PATH_LEN,
                             "%s/../share/putty-network/profiles", exe_dir);
            if (n > 0 && (size_t)n < HL_MAX_PATH_LEN)
                count++;
        }
    }
    if (count < HL_MAX_SEARCH_DIRS) {
        snprintf(dirs[count++], HL_MAX_PATH_LEN,
                 "%s", PUTTY_NETWORK_PROFILES_DIR);
    }

    return count;
}

static FILE *hl_open_profile(const char *profile_name)
{
    char dirs[HL_MAX_SEARCH_DIRS][HL_MAX_PATH_LEN];
    char path[HL_MAX_PATH_LEN];
    size_t ndirs, i;

    if (!hl_is_safe_profile_name(profile_name))
        return NULL;

    ndirs = hl_get_search_dirs(dirs);
    for (i = 0; i < ndirs; i++) {
        int n = snprintf(path, sizeof(path), "%s/%s.conf",
                         dirs[i], profile_name);
        if (n > 0 && (size_t)n < sizeof(path)) {
            FILE *fp = fopen(path, "r");
            if (fp)
                return fp;
        }
    }
    return NULL;
}
#endif

static void hl_add_rule(HighlightCtx *ctx, const HlColor *col,
                        const char *pattern, uint32_t options,
                        bool bold, unsigned int group)
{
    int errcode = 0;
    PCRE2_SIZE erroffset = 0;
    pcre2_code *re;
    uint32_t capcount = 0;

    if (!col || !pattern || !*pattern)
        return;

    re = pcre2_compile((PCRE2_SPTR)pattern, PCRE2_ZERO_TERMINATED,
                       options, &errcode, &erroffset, NULL);
    if (!re)
        return;

    if (pcre2_pattern_info(re, PCRE2_INFO_CAPTURECOUNT, &capcount) != 0 ||
        group > capcount) {
        pcre2_code_free(re);
        return;
    }

    /* Best-effort JIT compilation for fast per-row evaluation. */
    (void)pcre2_jit_compile(re, PCRE2_JIT_COMPLETE);

    if (ctx->nrules == ctx->rules_cap) {
        size_t new_cap = ctx->rules_cap ? ctx->rules_cap * 2 : 64;
        HlRule *arr = (HlRule *)realloc(ctx->rules, new_cap * sizeof(HlRule));
        if (!arr) {
            pcre2_code_free(re);
            return;
        }
        ctx->rules = arr;
        ctx->rules_cap = new_cap;
    }

    ctx->rules[ctx->nrules].re = re;
    ctx->rules[ctx->nrules].r = col->r;
    ctx->rules[ctx->nrules].g = col->g;
    ctx->rules[ctx->nrules].b = col->b;
    ctx->rules[ctx->nrules].bold = bold;
    ctx->rules[ctx->nrules].group = group;
    ctx->nrules++;
}

static void hl_parse_flags(const char *flags_str, uint32_t *options,
                           bool *bold, unsigned int *group)
{
    const char *p = flags_str;

    while (*p) {
        const char *start = p;
        size_t len;

        while (*p && *p != ',')
            p++;
        len = (size_t)(p - start);

        if (len == 1 && *start == 'i') {
            *options |= PCRE2_CASELESS;
        } else if (len == 4 && strncmp(start, "bold", 4) == 0) {
            *bold = true;
        } else if (len == 6 && strncmp(start, "nobold", 6) == 0) {
            *bold = false;
        } else if (len >= 3 && strncmp(start, "g=", 2) == 0 &&
                   isdigit((unsigned char)start[2])) {
            unsigned int g = (unsigned int)atoi(start + 2);
            if (g <= 15)
                *group = g;
        }

        if (*p == ',')
            p++;
    }
}

static char *hl_next_token(char **cursor)
{
    char *s = *cursor;
    char *tok;

    while (*s && isspace((unsigned char)*s))
        s++;
    if (!*s) {
        *cursor = s;
        return NULL;
    }
    tok = s;
    while (*s && !isspace((unsigned char)*s))
        s++;
    if (*s) {
        *s = '\0';
        s++;
    }
    *cursor = s;
    return tok;
}

static void hl_load_file(HighlightCtx *ctx, const char *profile_name, int depth)
{
    FILE *fp;
    char line[HL_MAX_LINE_LEN];

    if (depth > HL_MAX_INCLUDE_DEPTH)
        return;

    fp = hl_open_profile(profile_name);
    if (!fp)
        return;

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p = hl_trim_inplace(line);
        char *directive;

        if (!*p || *p == '#')
            continue;

        directive = hl_next_token(&p);
        if (!directive)
            continue;

        if (strcmp(directive, "include") == 0) {
            char *inc = hl_next_token(&p);
            if (inc)
                hl_load_file(ctx, inc, depth + 1);
        } else if (strcmp(directive, "color") == 0) {
            char *name = hl_next_token(&p);
            char *hex = hl_next_token(&p);
            char *mod = hl_next_token(&p);
            unsigned char r, g, b;
            bool bold = false;

            if (name && hex && hl_parse_hex_color(hex, &r, &g, &b)) {
                if (mod && strcmp(mod, "bold") == 0)
                    bold = true;
                hl_set_color(ctx, name, r, g, b, bold);
            }
        } else if (strcmp(directive, "rule") == 0) {
            char *color_name = hl_next_token(&p);
            const HlColor *col;
            uint32_t options = 0;
            bool bold = false;
            unsigned int group = 0;

            if (!color_name)
                continue;
            col = hl_find_color(ctx, color_name);
            if (!col)
                continue;
            bold = col->bold;

            while (*p && isspace((unsigned char)*p))
                p++;

            /* Optional unambiguous [flags] block before the regex pattern. */
            if (*p == '[') {
                char *close = strchr(p + 1, ']');
                if (close && (close[1] == '\0' ||
                              isspace((unsigned char)close[1]))) {
                    *close = '\0';
                    hl_parse_flags(p + 1, &options, &bold, &group);
                    p = close + 1;
                    while (*p && isspace((unsigned char)*p))
                        p++;
                }
            }

            if (*p)
                hl_add_rule(ctx, col, p, options, bold, group);
        }
    }

    fclose(fp);
}

static void hl_load_profile(HighlightCtx *ctx)
{
    hl_clear_rules(ctx);
    ctx->loaded = true;
    if (ctx->profile_name && *ctx->profile_name)
        hl_load_file(ctx, ctx->profile_name, 0);
}

HighlightCtx *hl_create(bool enabled, const char *profile_name)
{
    HighlightCtx *ctx = (HighlightCtx *)calloc(1, sizeof(HighlightCtx));
    if (!ctx)
        return NULL;

    ctx->enabled = enabled;
    ctx->profile_name = hl_strdup((profile_name && *profile_name)
                                  ? profile_name : HL_DEFAULT_PROFILE);
    ctx->match_data = pcre2_match_data_create(16, NULL);

    if (ctx->enabled)
        hl_load_profile(ctx);

    return ctx;
}

void hl_reconfigure(HighlightCtx *ctx, bool enabled, const char *profile_name)
{
    const char *new_name;
    bool name_changed;

    if (!ctx)
        return;

    new_name = (profile_name && *profile_name)
               ? profile_name : HL_DEFAULT_PROFILE;
    name_changed = (!ctx->profile_name ||
                    strcmp(ctx->profile_name, new_name) != 0);

    if (name_changed) {
        free(ctx->profile_name);
        ctx->profile_name = hl_strdup(new_name);
    }

    ctx->enabled = enabled;
    if (ctx->enabled && (!ctx->loaded || name_changed))
        hl_load_profile(ctx);
}

bool hl_is_enabled(const HighlightCtx *ctx)
{
    return ctx ? ctx->enabled : false;
}

const char *hl_profile_name(const HighlightCtx *ctx)
{
    return (ctx && ctx->profile_name) ? ctx->profile_name : HL_DEFAULT_PROFILE;
}

size_t hl_rule_count(const HighlightCtx *ctx)
{
    return ctx ? ctx->nrules : 0;
}

static void hl_match_line(HighlightCtx *ctx, const char *line, size_t len)
{
    size_t i;

    memset(ctx->scratch, 0, len * sizeof(HlCellStyle));

    for (i = 0; i < ctx->nrules; i++) {
        const HlRule *rule = &ctx->rules[i];
        PCRE2_SIZE offset = 0;
        size_t iter;

        for (iter = 0; iter <= len; iter++) {
            uint32_t options = 0;
            int rc;
            PCRE2_SIZE *ovector;
            PCRE2_SIZE start, end;

            rc = pcre2_match(rule->re, (PCRE2_SPTR)line, len,
                             offset, options, ctx->match_data, NULL);
            if (rc < 0)
                break;

            if (rule->group >= (unsigned int)rc)
                break;

            ovector = pcre2_get_ovector_pointer(ctx->match_data);
            start = ovector[2 * rule->group];
            end = ovector[2 * rule->group + 1];

            if (start != PCRE2_UNSET && end != PCRE2_UNSET &&
                start < end && end <= len) {
                size_t pos;
                for (pos = start; pos < end; pos++) {
                    ctx->scratch[pos].set = true;
                    ctx->scratch[pos].bold = rule->bold;
                    ctx->scratch[pos].r = rule->r;
                    ctx->scratch[pos].g = rule->g;
                    ctx->scratch[pos].b = rule->b;
                }
            }

            if (ovector[1] == ovector[0]) {
                if (ovector[1] >= len)
                    break;
                offset = ovector[1] + 1;
            } else {
                offset = ovector[1];
                if (offset >= len)
                    break;
            }
        }
    }
}

void hl_colorize_row(HighlightCtx *ctx, termchar *row, int cols,
                     const struct unicode_data *ucsdata)
{
    int i;
    size_t len;

    if (!ctx || !ctx->enabled || !ctx->match_data ||
        ctx->nrules == 0 || !row || cols <= 0)
        return;

    if (!hl_ensure_buffers(ctx, (size_t)cols))
        return;

    for (i = 0; i < cols; i++) {
        unsigned long chr = row[i].chr;
        if (DIRECT_FONT(chr)) {
            if (ucsdata) {
                if ((chr & CSET_MASK) == CSET_ACP)
                    chr = (unsigned long)ucsdata->unitab_font[chr & 0xFF];
                else if ((chr & CSET_MASK) == CSET_OEMCP)
                    chr = (unsigned long)ucsdata->unitab_oemcp[chr & 0xFF];
            }
            if (DIRECT_FONT(chr))
                chr &= 0xFF;
        } else if ((chr & CSET_MASK) == CSET_ASCII) {
            chr &= 0xFF;
        }
        if (chr >= 0x20 && chr < 0x7f)
            ctx->line_buf[i] = (char)chr;
        else
            ctx->line_buf[i] = ' ';
    }

    len = (size_t)cols;
    while (len > 0 && ctx->line_buf[len - 1] == ' ')
        len--;
    if (len == 0)
        return;
    ctx->line_buf[len] = '\0';

    hl_match_line(ctx, ctx->line_buf, len);

    for (i = 0; i < (int)len; i++) {
        const HlCellStyle *st = &ctx->scratch[i];
        if (!st->set)
            continue;
        /* Preserve explicit colours set by the remote application. */
        if ((row[i].attr & ATTR_FGMASK) != ATTR_DEFFG ||
            row[i].truecolour.fg.enabled)
            continue;

        row[i].truecolour.fg.enabled = true;
        row[i].truecolour.fg.r = st->r;
        row[i].truecolour.fg.g = st->g;
        row[i].truecolour.fg.b = st->b;
        if (st->bold)
            row[i].attr |= ATTR_BOLD;
        else
            row[i].attr &= ~ATTR_BOLD;
    }
}

size_t hl_colorize_text_debug(HighlightCtx *ctx, const char *line,
                              HlCellStyle *out_cells, size_t max_len)
{
    size_t len;

    if (!ctx || !line || !out_cells || max_len == 0)
        return 0;

    len = strlen(line);
    if (len > max_len)
        len = max_len;
    if (len == 0)
        return 0;

    if (!ctx->enabled || !ctx->match_data || ctx->nrules == 0) {
        memset(out_cells, 0, len * sizeof(HlCellStyle));
        return len;
    }

    if (!hl_ensure_buffers(ctx, len)) {
        memset(out_cells, 0, len * sizeof(HlCellStyle));
        return len;
    }

    hl_match_line(ctx, line, len);
    memcpy(out_cells, ctx->scratch, len * sizeof(HlCellStyle));
    return len;
}

static bool hl_list_contains(char **list, size_t count, const char *name)
{
    size_t i;

    for (i = 0; i < count; i++) {
        if (strcmp(list[i], name) == 0)
            return true;
    }
    return false;
}

static void hl_list_add_unique(char ***list, size_t *count, size_t *cap,
                               const char *filename)
{
    size_t len = strlen(filename);
    char *name;

    if (len <= 5 || strcmp(filename + len - 5, ".conf") != 0)
        return;

    name = (char *)malloc(len - 4);
    if (!name)
        return;
    memcpy(name, filename, len - 5);
    name[len - 5] = '\0';

    if (strcmp(name, "common") == 0 || !hl_is_safe_profile_name(name) ||
        hl_list_contains(*list, *count, name)) {
        free(name);
        return;
    }

    if (*count == *cap) {
        size_t new_cap = *cap ? *cap * 2 : 16;
        char **arr = (char **)realloc(*list, new_cap * sizeof(char *));
        if (!arr) {
            free(name);
            return;
        }
        *list = arr;
        *cap = new_cap;
    }

    (*list)[(*count)++] = name;
}

static int hl_cmp_profile_names(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    bool a_auto = (strcmp(sa, HL_DEFAULT_PROFILE) == 0);
    bool b_auto = (strcmp(sb, HL_DEFAULT_PROFILE) == 0);

    if (a_auto && !b_auto)
        return -1;
    if (!a_auto && b_auto)
        return 1;
    return strcmp(sa, sb);
}

char **hl_list_profiles(size_t *out_count)
{
    size_t ndirs, i;
    char **list = NULL;
    size_t count = 0, cap = 0;

#ifdef _WIN32
    wchar_t dirs[HL_MAX_SEARCH_DIRS][HL_MAX_PATH_LEN];

    ndirs = hl_get_search_dirs_w(dirs);
    for (i = 0; i < ndirs; i++) {
        wchar_t pattern[HL_MAX_PATH_LEN];
        WIN32_FIND_DATAW ffd;
        HANDLE hFind;

        if (!hl_wjoin(pattern, HL_MAX_PATH_LEN, dirs[i], L"*.conf"))
            continue;
        hFind = FindFirstFileW(pattern, &ffd);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (!(ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    char fname[HL_MAX_PATH_LEN];
                    size_t k = 0;
                    bool ascii_ok = true;

                    while (ffd.cFileName[k] != L'\0') {
                        if (k + 1 >= HL_MAX_PATH_LEN ||
                            ffd.cFileName[k] >= 0x80) {
                            ascii_ok = false;
                            break;
                        }
                        fname[k] = (char)ffd.cFileName[k];
                        k++;
                    }
                    if (ascii_ok) {
                        fname[k] = '\0';
                        hl_list_add_unique(&list, &count, &cap, fname);
                    }
                }
            } while (FindNextFileW(hFind, &ffd) != 0);
            FindClose(hFind);
        }
    }
#else
    char dirs[HL_MAX_SEARCH_DIRS][HL_MAX_PATH_LEN];

    ndirs = hl_get_search_dirs(dirs);
    for (i = 0; i < ndirs; i++) {
        DIR *dir = opendir(dirs[i]);
        if (dir) {
            struct dirent *ent;
            while ((ent = readdir(dir)) != NULL)
                hl_list_add_unique(&list, &count, &cap, ent->d_name);
            closedir(dir);
        }
    }
#endif

    if (count == 0) {
        hl_list_add_unique(&list, &count, &cap, "auto.conf");
    } else if (count > 1) {
        qsort(list, count, sizeof(char *), hl_cmp_profile_names);
    }

    if (out_count)
        *out_count = count;
    return list;
}

void hl_free_profile_list(char **list, size_t count)
{
    size_t i;

    if (!list)
        return;
    for (i = 0; i < count; i++)
        free(list[i]);
    free(list);
}

void hl_free(HighlightCtx *ctx)
{
    if (!ctx)
        return;

    hl_clear_rules(ctx);
    free(ctx->profile_name);
    if (ctx->match_data)
        pcre2_match_data_free(ctx->match_data);
    free(ctx->scratch);
    free(ctx->line_buf);
    free(ctx);
}
