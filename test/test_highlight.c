/*
 * Unit tests for Putty_Network's C PCRE2 syntax highlighting engine.
 *
 * Also supports `--dump <profile>` mode, which reads lines from stdin and
 * writes per-line styled spans as:
 *   COL LEN #RRGGBB BOLD
 * separated by tabs on each line (empty line if no highlights matched).
 * Used to render authentic README screenshots directly from the C engine.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "putty.h"
#include "terminal/terminal.h"
#include "highlight.h"

#define MAX_COLS 1024

static int g_failures = 0;

static void check_span(HighlightCtx *ctx, const char *profile,
                       const char *line, const char *substr,
                       const char *expected_hex, bool expected_bold)
{
    HlCellStyle cells[MAX_COLS];
    const char *pos;
    size_t start, slen, i, len;
    unsigned int er = 0, eg = 0, eb = 0;
    bool expect_none = (expected_hex == NULL);

    len = hl_colorize_text_debug(ctx, line, cells, MAX_COLS);
    pos = strstr(line, substr);
    if (!pos) {
        fprintf(stderr, "FAIL [%s]: substring '%s' not found in '%s'\n",
                profile, substr, line);
        g_failures++;
        return;
    }

    start = (size_t)(pos - line);
    slen = strlen(substr);
    if (start + slen > len) {
        fprintf(stderr, "FAIL [%s]: substring '%s' out of bounds\n",
                profile, substr);
        g_failures++;
        return;
    }

    if (!expect_none) {
        if (sscanf(expected_hex, "#%02x%02x%02x", &er, &eg, &eb) != 3) {
            fprintf(stderr, "FAIL [%s]: bad expected hex '%s'\n",
                    profile, expected_hex);
            g_failures++;
            return;
        }
    }

    for (i = start; i < start + slen; i++) {
        if (expect_none) {
            if (cells[i].set) {
                fprintf(stderr,
                        "FAIL [%s]: expected uncolored '%s' in '%s', "
                        "got #%02X%02X%02X at col %zu\n",
                        profile, substr, line,
                        cells[i].r, cells[i].g, cells[i].b, i);
                g_failures++;
                return;
            }
        } else {
            if (!cells[i].set ||
                cells[i].r != (unsigned char)er ||
                cells[i].g != (unsigned char)eg ||
                cells[i].b != (unsigned char)eb ||
                cells[i].bold != expected_bold) {
                fprintf(stderr,
                        "FAIL [%s]: '%s' in '%s' at col %zu: "
                        "expected %s bold=%d, got set=%d #%02X%02X%02X bold=%d\n",
                        profile, substr, line, i,
                        expected_hex, expected_bold ? 1 : 0,
                        cells[i].set ? 1 : 0,
                        cells[i].r, cells[i].g, cells[i].b,
                        cells[i].bold ? 1 : 0);
                g_failures++;
                return;
            }
        }
    }
}

static void check_profile_loaded(HighlightCtx *ctx, const char *name)
{
    if (hl_rule_count(ctx) == 0) {
        fprintf(stderr, "FAIL [%s]: loaded 0 rules\n", name);
        g_failures++;
    }
}

static int run_dump(const char *profile)
{
    HighlightCtx *ctx = hl_create(true, profile);
    char line[MAX_COLS];

    if (hl_rule_count(ctx) == 0) {
        fprintf(stderr, "ERROR: profile '%s' loaded 0 rules\n", profile);
        hl_free(ctx);
        return 1;
    }

    while (fgets(line, sizeof(line), stdin) != NULL) {
        size_t len = strlen(line);
        HlCellStyle cells[MAX_COLS];
        size_t i = 0;
        bool first = true;

        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';

        len = hl_colorize_text_debug(ctx, line, cells, MAX_COLS);
        while (i < len) {
            size_t j;
            if (!cells[i].set) {
                i++;
                continue;
            }
            j = i + 1;
            while (j < len && cells[j].set &&
                   cells[j].r == cells[i].r &&
                   cells[j].g == cells[i].g &&
                   cells[j].b == cells[i].b &&
                   cells[j].bold == cells[i].bold) {
                j++;
            }
            if (!first)
                putchar('\t');
            printf("%zu:%zu:#%02X%02X%02X:%d",
                   i, j - i,
                   cells[i].r, cells[i].g, cells[i].b,
                   cells[i].bold ? 1 : 0);
            first = false;
            i = j;
        }
        putchar('\n');
    }

    hl_free(ctx);
    return 0;
}

static void init_test_ucsdata(struct unicode_data *ucs)
{
    int i;

    memset(ucs, 0, sizeof(*ucs));
    for (i = 0; i < 128; i++) {
        ucs->unitab_font[i] = (wchar_t)i;
        ucs->unitab_oemcp[i] = (wchar_t)i;
    }
    /* Map a non-ASCII font slot (e.g. Cyrillic 'А' U+0410) to verify safety. */
    ucs->unitab_font[0xC0] = 0x0410;
    ucs->unitab_oemcp[0xC0] = 0x0410;
}

static int build_row(termchar *row, const char *text, unsigned long cset)
{
    int i = 0;

    while (text[i] && i < MAX_COLS) {
        row[i].chr = cset | (unsigned char)text[i];
        row[i].attr = ATTR_DEFAULT;
        memset(&row[i].truecolour, 0, sizeof(row[i].truecolour));
        row[i].cc_next = 0;
        i++;
    }
    return i;
}

static void check_row_span(HighlightCtx *ctx, const char *label,
                           const char *line, unsigned long cset,
                           const struct unicode_data *ucs,
                           const char *substr, const char *expected_hex,
                           bool expected_bold)
{
    termchar row[MAX_COLS];
    const char *pos;
    int cols, start, slen, i;
    unsigned int er = 0, eg = 0, eb = 0;
    bool expect_none = (expected_hex == NULL);

    cols = build_row(row, line, cset);
    hl_colorize_row(ctx, row, cols, ucs);

    pos = strstr(line, substr);
    if (!pos) {
        fprintf(stderr, "FAIL [%s]: substring '%s' not found in '%s'\n",
                label, substr, line);
        g_failures++;
        return;
    }

    start = (int)(pos - line);
    slen = (int)strlen(substr);
    if (!expect_none &&
        sscanf(expected_hex, "#%02x%02x%02x", &er, &eg, &eb) != 3) {
        fprintf(stderr, "FAIL [%s]: bad expected hex '%s'\n",
                label, expected_hex);
        g_failures++;
        return;
    }

    for (i = start; i < start + slen; i++) {
        bool bold = (row[i].attr & ATTR_BOLD) != 0;
        if (expect_none) {
            if (row[i].truecolour.fg.enabled) {
                fprintf(stderr,
                        "FAIL [%s]: expected uncolored '%s' in '%s', "
                        "got #%02X%02X%02X at col %d\n",
                        label, substr, line,
                        row[i].truecolour.fg.r,
                        row[i].truecolour.fg.g,
                        row[i].truecolour.fg.b, i);
                g_failures++;
                return;
            }
        } else {
            if (!row[i].truecolour.fg.enabled ||
                row[i].truecolour.fg.r != (unsigned char)er ||
                row[i].truecolour.fg.g != (unsigned char)eg ||
                row[i].truecolour.fg.b != (unsigned char)eb ||
                bold != expected_bold) {
                fprintf(stderr,
                        "FAIL [%s]: '%s' in '%s' at col %d: "
                        "expected %s bold=%d, got en=%d #%02X%02X%02X bold=%d\n",
                        label, substr, line, i,
                        expected_hex, expected_bold ? 1 : 0,
                        row[i].truecolour.fg.enabled ? 1 : 0,
                        row[i].truecolour.fg.r,
                        row[i].truecolour.fg.g,
                        row[i].truecolour.fg.b,
                        bold ? 1 : 0);
                g_failures++;
                return;
            }
        }
    }
}

static void test_colorize_row(void)
{
    struct unicode_data ucs;
    HighlightCtx *ctx;
    termchar row[MAX_COLS];
    int cols, i;
    const char *hw_prompt = "<HUAWEI-CORE-SW01>display interface brief";
    const char *hw_iface = "10GE1/0/2                   down    down         0%    0%          47         19";
    const char *cisco_prompt = "CORE-RTR-01#show ip interface brief";
    const char *cisco_shut = " shutdown";

    init_test_ucsdata(&ucs);

    /* 1. Windows CSET_ACP (0xDD00 | ch) on Huawei and Cisco */
    ctx = hl_create(true, "huawei");
    check_row_span(ctx, "row/CSET_ACP/huawei", hw_prompt, CSET_ACP, &ucs,
                   "<HUAWEI-CORE-SW01>", "#FFF275", true);
    check_row_span(ctx, "row/CSET_ACP/huawei", hw_iface, CSET_ACP, &ucs,
                   "10GE1/0/2", "#6FA8DC", false);
    check_row_span(ctx, "row/CSET_ACP/huawei", hw_iface, CSET_ACP, &ucs,
                   "down", "#E6ECF5", true);
    check_row_span(ctx, "row/CSET_ACP/huawei", hw_iface, CSET_ACP, &ucs,
                   "47", "#E06C75", false);
    check_row_span(ctx, "row/CSET_ACP/huawei", hw_iface, CSET_ACP, &ucs,
                   "19", "#E06C75", false);

    /* 2. Windows CSET_OEMCP (0xDC00 | ch) */
    check_row_span(ctx, "row/CSET_OEMCP/huawei", hw_prompt, CSET_OEMCP, &ucs,
                   "<HUAWEI-CORE-SW01>", "#FFF275", true);

    /* 3. Unix CSET_ASCII (0xD800 | ch) */
    check_row_span(ctx, "row/CSET_ASCII/huawei", hw_prompt, CSET_ASCII, &ucs,
                   "<HUAWEI-CORE-SW01>", "#FFF275", true);

    /* Cisco via CSET_ACP */
    hl_reconfigure(ctx, true, "cisco");
    check_row_span(ctx, "row/CSET_ACP/cisco", cisco_prompt, CSET_ACP, &ucs,
                   "CORE-RTR-01#", "#FFF275", true);
    check_row_span(ctx, "row/CSET_ACP/cisco", cisco_shut, CSET_ACP, &ucs,
                   "shutdown", "#FF3B47", false);

    /* 4. CSET_LINEDRW (0xD900 | ch) must NOT be misdecoded as ASCII */
    cols = build_row(row, "up Vlan100", CSET_ACP);
    row[0].chr = CSET_LINEDRW | 'u';
    hl_colorize_row(ctx, row, cols, &ucs);
    if (row[0].truecolour.fg.enabled || row[1].truecolour.fg.enabled) {
        fprintf(stderr, "FAIL [row/CSET_LINEDRW]: line-drawing char was decoded as ASCII\n");
        g_failures++;
    }
    if (!row[3].truecolour.fg.enabled || row[3].truecolour.fg.r != 0xC7 ||
        row[3].truecolour.fg.g != 0x92 || row[3].truecolour.fg.b != 0xEA) {
        fprintf(stderr, "FAIL [row/CSET_LINEDRW]: Vlan100 after linedraw missed\n");
        g_failures++;
    }

    /* 5. Non-ASCII CSET_ACP slot (U+0410) becomes space without breaking matches */
    cols = build_row(row, "X up", CSET_ACP);
    row[0].chr = CSET_ACP | 0xC0;
    hl_colorize_row(ctx, row, cols, &ucs);
    if (row[0].truecolour.fg.enabled) {
        fprintf(stderr, "FAIL [row/non-ascii]: non-ASCII cell was colored\n");
        g_failures++;
    }
    if (!row[2].truecolour.fg.enabled || row[2].truecolour.fg.r != 0x6B ||
        row[2].truecolour.fg.g != 0xCB || row[2].truecolour.fg.b != 0x77) {
        fprintf(stderr, "FAIL [row/non-ascii]: 'up' after non-ASCII missed\n");
        g_failures++;
    }

    /* 6. Explicit remote ANSI foreground color must be preserved */
    cols = build_row(row, " shutdown", CSET_ACP);
    for (i = 1; i < cols; i++) {
        row[i].attr = (row[i].attr & ~ATTR_FGMASK) | (1U << ATTR_FGSHIFT);
    }
    hl_colorize_row(ctx, row, cols, &ucs);
    for (i = 1; i < cols; i++) {
        if (row[i].truecolour.fg.enabled) {
            fprintf(stderr, "FAIL [row/remote-fg]: explicit ANSI fg overwritten at col %d\n", i);
            g_failures++;
            break;
        }
    }

    hl_free(ctx);
}

int main(int argc, char **argv)
{
    HighlightCtx *ctx;
    size_t nprofiles = 0, i;
    char **profiles;
    bool found_cisco = false, found_huawei = false, found_juniper = false;
    bool found_eltex = false, found_yadro = false, found_snr = false;
    bool found_common = false;

    if (argc == 3 && strcmp(argv[1], "--dump") == 0)
        return run_dump(argv[2]);

    /* Verify profile enumeration. */
    profiles = hl_list_profiles(&nprofiles);
    if (nprofiles < 7 || strcmp(profiles[0], "auto") != 0) {
        fprintf(stderr, "FAIL: expected >=7 profiles with 'auto' first, got %zu\n",
                nprofiles);
        g_failures++;
    }
    for (i = 0; i < nprofiles; i++) {
        if (strcmp(profiles[i], "cisco") == 0) found_cisco = true;
        if (strcmp(profiles[i], "huawei") == 0) found_huawei = true;
        if (strcmp(profiles[i], "eltex") == 0) found_eltex = true;
        if (strcmp(profiles[i], "juniper") == 0) found_juniper = true;
        if (strcmp(profiles[i], "yadro") == 0) found_yadro = true;
        if (strcmp(profiles[i], "snr") == 0) found_snr = true;
        if (strcmp(profiles[i], "common") == 0) found_common = true;
    }
    hl_free_profile_list(profiles, nprofiles);
    if (!found_cisco || !found_huawei || !found_eltex ||
        !found_juniper || !found_yadro || !found_snr || found_common) {
        fprintf(stderr, "FAIL: profile list missing vendors or leaked common\n");
        g_failures++;
    }

    /* Cisco */
    ctx = hl_create(true, "cisco");
    check_profile_loaded(ctx, "cisco");
    check_span(ctx, "cisco", "CORE-RTR-01#show ip interface brief",
               "CORE-RTR-01#", "#FFF275", true);
    check_span(ctx, "cisco", " description UPLINK-TO-SPINE-01",
               "UPLINK-TO-SPINE-01", "#93A4B8", false);
    check_span(ctx, "cisco", " switchport access vlan 100",
               "access", "#56C2A8", false);
    check_span(ctx, "cisco", " switchport access vlan 100",
               "vlan 100", "#C792EA", false);
    check_span(ctx, "cisco", " switchport trunk allowed vlan 100,200,310-320",
               "trunk", "#E5B567", false);
    check_span(ctx, "cisco", " switchport trunk allowed vlan 100,200,310-320",
               "vlan 100,200,310-320", "#C792EA", false);
    check_span(ctx, "cisco", "Vlan100                    172.16.100.1    YES NVRAM  up                    up",
               "Vlan100", "#C792EA", false);
    check_span(ctx, "cisco", " switchport mode trunk",
               "trunk", "#E5B567", false);
    check_span(ctx, "cisco", " shutdown",
               "shutdown", "#FF3B47", false);
    check_span(ctx, "cisco", " no shutdown",
               "no shutdown", "#6BCB77", false);
    check_span(ctx, "cisco", "TenGigabitEthernet1/0/1    192.168.100.1   YES NVRAM  down                  down",
               "down", "#E6ECF5", true);
    check_span(ctx, "cisco", "TenGigabitEthernet1/0/1 is down, line protocol is down (err-disabled)",
               "err-disabled", "#FF3B47", true);
    check_span(ctx, "cisco", "     142 input errors, 38 CRC, 0 frame, 0 overrun, 0 ignored",
               "142 input errors", "#E06C75", false);
    check_span(ctx, "cisco", "     142 input errors, 38 CRC, 0 frame, 0 overrun, 0 ignored",
               "0 frame", NULL, false);
    check_span(ctx, "cisco", "CORE-RTR-01#show access-lists EDGE-IN",
               "access-lists", NULL, false);
    check_span(ctx, "cisco", " 100    f44e.0570.464b    DYNAMIC     Gi0/0/1",
               "100", "#C792EA", false);
    check_span(ctx, "cisco", "Neighbor        V    AS MsgRcvd MsgSent TblVer InQ OutQ Up/Down  State/PfxRcd",
               "Up/Down", "#C6CCD6", false);
    check_span(ctx, "cisco", "*Dec 29 11:42:18.402: %PM-4-ERR_DISABLE: bpduguard error on Te1/0/1, err-disable",
               "*Dec 29 11:42:18.402:", "#6E7785", false);
    check_span(ctx, "cisco", "*Dec 29 11:42:18.402: %PM-4-ERR_DISABLE: bpduguard error on Te1/0/1, err-disable",
               "err-disable", "#FF3B47", true);

    /* Huawei */
    hl_reconfigure(ctx, true, "huawei");
    check_profile_loaded(ctx, "huawei");
    check_span(ctx, "huawei", "<HUAWEI-CORE-SW01>display interface brief",
               "<HUAWEI-CORE-SW01>", "#FFF275", true);
    check_span(ctx, "huawei", " port link-type trunk", "trunk", "#E5B567", false);
    check_span(ctx, "huawei", " port link-type access", "access", "#56C2A8", false);
    check_span(ctx, "huawei", "interface Vlanif100", "Vlanif100", "#C792EA", false);
    check_span(ctx, "huawei", " shutdown", "shutdown", "#FF3B47", false);
    check_span(ctx, "huawei", " undo shutdown", "undo shutdown", "#6BCB77", false);
    check_span(ctx, "huawei", "10GE1/0/2                   down    down         0%    0%          47         19",
               "down", "#E6ECF5", true);
    check_span(ctx, "huawei", "10GE1/0/2                   down    down         0%    0%          47         19",
               "47", "#E06C75", false);
    check_span(ctx, "huawei", "10GE1/0/2                   down    down         0%    0%          47         19",
               "19", "#E06C75", false);
    check_span(ctx, "huawei", "10GE1/0/1                   up      up        12.4%  8.7%           0          0",
               "          0", NULL, false);
    check_span(ctx, "huawei", "f44e-0570-464b   100/-/-       10GE1/0/1          dynamic",
               "100", "#C792EA", false);
    check_span(ctx, "huawei", "10GE1/0/2 current state : ERROR DOWN(bpdu-protection) (ifindex: 53)",
               "ERROR DOWN", "#FF3B47", true);
    check_span(ctx, "huawei", " 10.20.10.5      4       65002        0        0     0 00:04:12      Active       0",
               "00:04:12", NULL, false);

    /* Eltex */
    hl_reconfigure(ctx, true, "eltex");
    check_profile_loaded(ctx, "eltex");
    check_span(ctx, "eltex", "ELTEX-MES#show interfaces status",
               "ELTEX-MES#", "#FFF275", true);
    check_span(ctx, "eltex", "interface tengigabitethernet1/0/1",
               "tengigabitethernet1/0/1", "#6FA8DC", false);
    check_span(ctx, "eltex", " switchport trunk allowed vlan 10,20-30",
               "vlan 10,20-30", "#C792EA", false);
    check_span(ctx, "eltex", " shutdown", "shutdown", "#FF3B47", false);

    /* Juniper */
    hl_reconfigure(ctx, true, "juniper");
    check_profile_loaded(ctx, "juniper");
    check_span(ctx, "juniper", "admin@JNP-CORE-01> show interfaces terse",
               "admin@JNP-CORE-01>", "#FFF275", true);
    check_span(ctx, "juniper", "xe-0/0/0.0              up    up   inet     10.20.10.1/30",
               "xe-0/0/0.0", "#6FA8DC", false);
    check_span(ctx, "juniper", "irb.100                 up    up   inet     172.16.100.1/24",
               "irb.100", "#C792EA", false);
    check_span(ctx, "juniper", "xe-0/0/1.0              up    down",
               "down", "#E6ECF5", true);
    check_span(ctx, "juniper", "    disable;",
               "disable;", "#FF3B47", false);
    check_span(ctx, "juniper", "error: commit failed: syntax error",
               "error:", "#FF3B47", true);

    /* Yadro */
    hl_reconfigure(ctx, true, "yadro");
    check_profile_loaded(ctx, "yadro");
    check_span(ctx, "yadro", "YADRO-LEAF-01# show interface status",
               "YADRO-LEAF-01#", "#FFF275", true);
    check_span(ctx, "yadro", "interface Ethernet0", "Ethernet0", "#6FA8DC", false);
    check_span(ctx, "yadro", "interface Vlan100", "Vlan100", "#C792EA", false);
    check_span(ctx, "yadro", " switchport trunk allowed vlan 100",
               "trunk", "#E5B567", false);
    check_span(ctx, "yadro", " shutdown", "shutdown", "#FF3B47", false);
    check_span(ctx, "yadro", " tagged", "tagged", "#E5B567", false);
    check_span(ctx, "yadro", " untagged", "untagged", "#56C2A8", false);

    /* SNR */
    hl_reconfigure(ctx, true, "snr");
    check_profile_loaded(ctx, "snr");
    check_span(ctx, "snr", "SNR-S2995G#show interface status",
               "SNR-S2995G#", "#FFF275", true);
    check_span(ctx, "snr", "interface Ethernet1/0/1",
               "Ethernet1/0/1", "#6FA8DC", false);
    check_span(ctx, "snr", " 100  00-1b-21-3a-4c-5e  DYNAMIC  Ethernet1/0/1",
               "100", "#C792EA", false);
    check_span(ctx, "snr", " 100  00-1b-21-3a-4c-5e  DYNAMIC  Ethernet1/0/1",
               "00-1b-21-3a-4c-5e", "#D19A66", false);
    check_span(ctx, "snr", " shutdown", "shutdown", "#FF3B47", false);

    /* Auto profile across multiple vendors */
    hl_reconfigure(ctx, true, "auto");
    check_profile_loaded(ctx, "auto");
    check_span(ctx, "auto", "CORE-RTR-01#show ip int br",
               "CORE-RTR-01#", "#FFF275", true);
    check_span(ctx, "auto", "<HUAWEI-SW01>display version",
               "<HUAWEI-SW01>", "#FFF275", true);
    check_span(ctx, "auto", "admin@JNP-EDGE> show bgp summary",
               "admin@JNP-EDGE>", "#FFF275", true);
    check_span(ctx, "auto", "TenGigabitEthernet1/0/1 is down, line protocol is down (err-disabled)",
               "err-disabled", "#FF3B47", true);
    check_span(ctx, "auto", "10GE1/0/2                   down    down         0%    0%          47         19",
               "47", "#E06C75", false);

    hl_free(ctx);

    test_colorize_row();

    if (g_failures > 0) {
        fprintf(stderr, "TOTAL FAILURES: %d\n", g_failures);
        return 1;
    }
    printf("All Putty_Network highlight tests passed.\n");
    return 0;
}
