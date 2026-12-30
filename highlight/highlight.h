/*
 * Putty_Network regex syntax highlighting engine.
 *
 * Loads external PCRE2 highlight profiles (.conf) and applies truecolour
 * foreground colors and optional bold styling to terminal rows without
 * mutating underlying scrollback/screen lines.
 */

#ifndef PUTTY_NETWORK_HIGHLIGHT_H
#define PUTTY_NETWORK_HIGHLIGHT_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HighlightCtx HighlightCtx;
typedef struct termchar termchar;
struct unicode_data;

typedef struct HlCellStyle {
    bool set;
    bool bold;
    unsigned char r;
    unsigned char g;
    unsigned char b;
} HlCellStyle;

/*
 * Create a new highlight context. Never returns NULL on missing profiles;
 * an unfound profile simply leaves highlighting with zero compiled rules.
 */
HighlightCtx *hl_create(bool enabled, const char *profile_name);

/*
 * Update enabled state and/or profile name. Reloads rules only when the
 * profile name actually changes or when enabling for the first time.
 */
void hl_reconfigure(HighlightCtx *ctx, bool enabled, const char *profile_name);

bool hl_is_enabled(const HighlightCtx *ctx);
const char *hl_profile_name(const HighlightCtx *ctx);
size_t hl_rule_count(const HighlightCtx *ctx);

/*
 * Apply loaded rules to a rendered terminal row (newline buffer in do_paint).
 * Cells that already have a non-default ANSI/256/truecolour foreground are
 * left untouched so remote application colors are preserved.
 */
void hl_colorize_row(HighlightCtx *ctx, termchar *row, int cols,
                     const struct unicode_data *ucsdata);

/*
 * Evaluate rules against a plain ASCII/UTF-8 line string and fill out_cells.
 * Intended for unit tests and preview rendering.
 */
size_t hl_colorize_text_debug(HighlightCtx *ctx, const char *line,
                              HlCellStyle *out_cells, size_t max_len);

/*
 * Enumerate available profile names (without .conf extension) across all
 * configured profile directories. "auto" is placed first if present;
 * "common" is omitted because it is a shared base include.
 */
char **hl_list_profiles(size_t *out_count);
void hl_free_profile_list(char **list, size_t count);

void hl_free(HighlightCtx *ctx);

#ifdef __cplusplus
}
#endif

#endif /* PUTTY_NETWORK_HIGHLIGHT_H */
