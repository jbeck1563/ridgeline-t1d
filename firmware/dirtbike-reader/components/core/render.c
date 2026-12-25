#include "render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* 5x7 glyphs, one byte per column, bit 0 = top row. Uppercase, digits and the few
 * symbols the screens use; lowercase is drawn as uppercase. */
static const char GLYPH_CHARS[] = " !%()+-./0123456789:<=>?ABCDEFGHIJKLMNOPQRSTUVWXYZ_";
static const uint8_t GLYPHS[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5F, 0x00, 0x00}, {0x23, 0x13, 0x08, 0x64, 0x62},
    {0x00, 0x1C, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1C, 0x00}, {0x08, 0x08, 0x3E, 0x08, 0x08},
    {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02},
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46},
    {0x21, 0x41, 0x45, 0x4B, 0x31}, {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03}, {0x36, 0x49, 0x49, 0x49, 0x36},
    {0x06, 0x49, 0x49, 0x29, 0x1E}, {0x00, 0x36, 0x36, 0x00, 0x00}, {0x08, 0x14, 0x22, 0x41, 0x00},
    {0x14, 0x14, 0x14, 0x14, 0x14}, {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06},
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, {0x7F, 0x49, 0x49, 0x49, 0x36}, {0x3E, 0x41, 0x41, 0x41, 0x22},
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, {0x7F, 0x49, 0x49, 0x49, 0x41}, {0x7F, 0x09, 0x09, 0x09, 0x01},
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, {0x7F, 0x08, 0x08, 0x08, 0x7F}, {0x00, 0x41, 0x7F, 0x41, 0x00},
    {0x20, 0x40, 0x41, 0x3F, 0x01}, {0x7F, 0x08, 0x14, 0x22, 0x41}, {0x7F, 0x40, 0x40, 0x40, 0x40},
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, {0x7F, 0x04, 0x08, 0x10, 0x7F}, {0x3E, 0x41, 0x41, 0x41, 0x3E},
    {0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x51, 0x21, 0x5E}, {0x7F, 0x09, 0x19, 0x29, 0x46},
    {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7F, 0x01, 0x01}, {0x3F, 0x40, 0x40, 0x40, 0x3F},
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F}, {0x63, 0x14, 0x08, 0x14, 0x63},
    {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}, {0x40, 0x40, 0x40, 0x40, 0x40},
};
_Static_assert(sizeof GLYPHS / sizeof GLYPHS[0] == sizeof GLYPH_CHARS - 1, "glyph table size");

static void px(fb_t *fb, int x, int y, int on)
{
    if (x < 0 || y < 0 || x >= FB_W || y >= FB_H)
        return;
    uint8_t *b = &fb->px[(y * FB_W + x) >> 3], m = (uint8_t)(0x80 >> (x & 7));
    *b = on ? (*b | m) : (*b & ~m);
}

static void rect(fb_t *fb, int x, int y, int w, int h, int on)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            px(fb, i, j, on);
}

/* Text at integer scale; advance 6*scale per char. Returns the end x. */
static int text(fb_t *fb, int x, int y, const char *s, int scale, int on)
{
    for (; *s; s++, x += 6 * scale) {
        char c = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : *s;
        const char *g = strchr(GLYPH_CHARS, c);
        if (!g || !c)
            g = strchr(GLYPH_CHARS, '?');
        const uint8_t *col = GLYPHS[g - GLYPH_CHARS];
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 7; j++)
                if (col[i] >> j & 1)
                    rect(fb, x + i * scale, y + j * scale, scale, scale, on);
    }
    return x;
}

static int text_w(const char *s, int scale) { return (int)strlen(s) * 6 * scale - scale; }

/* Seven-segment glyphs for the big value: bold, no curves, legible at a glance. */
enum { SA = 1, SB = 2, SC = 4, SD = 8, SE = 16, SF = 32, SG = 64 };
static int segs(char c)
{
    switch (c) {
    case '0': case 'O': return SA | SB | SC | SD | SE | SF;
    case '1': case 'I': return SB | SC;
    case '2': return SA | SB | SG | SE | SD;
    case '3': return SA | SB | SG | SC | SD;
    case '4': return SF | SG | SB | SC;
    case '5': return SA | SF | SG | SC | SD;
    case '6': return SA | SF | SG | SE | SD | SC;
    case '7': return SA | SB | SC;
    case '8': return 127;
    case '9': return SA | SB | SC | SD | SF | SG;
    case '-': return SG;
    case 'L': return SF | SE | SD;
    case 'H': return SF | SE | SB | SC | SG;
    default: return 0;
    }
}

#define DIG_W 48
#define DIG_H 90
#define DIG_T 12
#define DIG_GAP 10
#define DOT_W 14

/* Outlined (OLD) digits: fill every segment, then clear each segment's inside, which
 * leaves one clean outline around the union of the segments. */
static void digit(fb_t *fb, int x, int y, char c, int pass)
{
    int s = segs(c), h2 = DIG_H / 2, in = pass ? 3 : 0, on = !pass;
    const int R[7][4] = {
        {x, y, DIG_W, DIG_T},                                         /* a */
        {x + DIG_W - DIG_T, y, DIG_T, h2 + DIG_T / 2},                /* b */
        {x + DIG_W - DIG_T, y + h2 - DIG_T / 2, DIG_T, h2 + DIG_T / 2}, /* c */
        {x, y + DIG_H - DIG_T, DIG_W, DIG_T},                         /* d */
        {x, y + h2 - DIG_T / 2, DIG_T, h2 + DIG_T / 2},               /* e */
        {x, y, DIG_T, h2 + DIG_T / 2},                                /* f */
        {x, y + h2 - DIG_T / 2, DIG_W, DIG_T},                        /* g */
    };
    for (int i = 0; i < 7; i++)
        if (s >> i & 1)
            rect(fb, R[i][0] + in, R[i][1] + in, R[i][2] - 2 * in, R[i][3] - 2 * in, on);
}

static int big_w(const char *s)
{
    int w = 0;
    for (; *s; s++)
        w += (*s == '.' ? DOT_W : DIG_W) + DIG_GAP;
    return w - DIG_GAP;
}

static void big(fb_t *fb, int x0, int y, const char *s, int outlined)
{
    for (int pass = 0; pass <= outlined; pass++) {
        int x = x0;
        for (const char *p = s; *p; p++) {
            if (*p == '.') {
                rect(fb, x + 3 * pass, y + DIG_H - DOT_W + 3 * pass, DOT_W - 6 * pass, DOT_W - 6 * pass, !pass);
                x += DOT_W + DIG_GAP;
            } else {
                digit(fb, x, y, *p, pass);
                x += DIG_W + DIG_GAP;
            }
        }
    }
}

/* Filled arrow centred at (cx, cy) pointing at angle a (radians, screen coords). */
static void arrow(fb_t *fb, int cx, int cy, double a, double len, double head_w, double shaft_w, double head_l)
{
    double P[7][2] = {{-len / 2, -shaft_w / 2}, {len / 2 - head_l, -shaft_w / 2}, {len / 2 - head_l, -head_w / 2},
                      {len / 2, 0},             {len / 2 - head_l, head_w / 2},   {len / 2 - head_l, shaft_w / 2},
                      {-len / 2, shaft_w / 2}};
    double ca = cos(a), sa = sin(a);
    for (int i = 0; i < 7; i++) {
        double x = P[i][0], y = P[i][1];
        P[i][0] = cx + x * ca - y * sa;
        P[i][1] = cy + x * sa + y * ca;
    }
    int r = (int)(len / 2 + head_w) + 1;
    for (int y = cy - r; y <= cy + r; y++)
        for (int x = cx - r; x <= cx + r; x++) {
            double qx = x + 0.5, qy = y + 0.5;
            int in = 0;
            for (int i = 0, j = 6; i < 7; j = i++)
                if ((P[i][1] > qy) != (P[j][1] > qy) &&
                    qx < (P[j][0] - P[i][0]) * (qy - P[i][1]) / (P[j][1] - P[i][1]) + P[i][0])
                    in = !in;
            if (in)
                px(fb, x, y, 1);
        }
}

static void trend(fb_t *fb, int code, int x, int y, int w, int h)
{
    const double PI = 3.14159265358979;
    int cx = x + w / 2, cy = y + h / 2;
    switch (code) {
    case 1: /* double up: two arrows side by side */
        arrow(fb, x + w / 4, cy, -PI / 2, h - 4, 34, 12, 22);
        arrow(fb, x + 3 * w / 4, cy, -PI / 2, h - 4, 34, 12, 22);
        break;
    case 7:
        arrow(fb, x + w / 4, cy, PI / 2, h - 4, 34, 12, 22);
        arrow(fb, x + 3 * w / 4, cy, PI / 2, h - 4, 34, 12, 22);
        break;
    case 2: arrow(fb, cx, cy, -PI / 2, h - 2, 44, 16, 26); break;
    case 3: arrow(fb, cx, cy, -PI / 4, h + 4, 44, 16, 26); break;
    case 4: arrow(fb, cx, cy, 0, w - 8, 44, 16, 26); break;
    case 5: arrow(fb, cx, cy, PI / 4, h + 4, 44, 16, 26); break;
    case 6: arrow(fb, cx, cy, PI / 2, h - 2, 44, 16, 26); break;
    default: break;
    }
}

static void spark(fb_t *fb, const ride_t *r, int64_t now, int x, int y, int w, int h)
{
    const int lo = 40, hi = 300; /* mg/dL range of the plot */
    for (int t = 0; t < 2; t++) { /* dotted target lines at 3.9 and 10.0 mmol/L */
        int ly = y + h - 1 - (t ? 180 - lo : 70 - lo) * (h - 1) / (hi - lo);
        for (int i = x; i < x + w; i += 4)
            px(fb, i, ly, 1);
    }
    if (now < 0)
        return;
    for (int i = 0; i < r->count; i++) {
        const ride_pt_t *p = &r->pt[i];
        int64_t dt = now - p->t;
        if (dt < 0 || dt > 7200)
            continue;
        int v = p->mgdl < lo ? lo : p->mgdl > hi ? hi : p->mgdl;
        int sx = x + w - 1 - (int)(dt * (w - 1) / 7200);
        int sy = y + h - 1 - (v - lo) * (h - 1) / (hi - lo);
        rect(fb, sx - 1, sy - 1, 3, 3, 1); /* dots only: gaps stay gaps */
    }
}

/* Live-ness strip (moonshot G6): full height, STRIP_W wide, on the left or right edge,
 * swapping sides on every refresh (at least once a minute). Content keeps MARGIN clear. */
#define STRIP_W 6
#define MARGIN 9
#define COL_X 202 /* right column: arrow, now clock, graph */
#define COL_W (FB_W - MARGIN - COL_X)

bool render_main(fb_t *fb, const view_t *v, const ride_t *ride, int64_t pump_time, unsigned live_tick)
{
    memset(fb->px, 0, sizeof fb->px);

    /* Status bar: reading clock time and age always, then the top problem; inverted if any. */
    if (v->bar_alert)
        rect(fb, 0, 0, FB_W, 20, 1);
    int fg = !v->bar_alert;
    int x = text(fb, MARGIN, 3, v->clock[0] ? v->clock : "--:--", 2, fg);
    /* Then, while they fit before the bar: IOB (small label, like NOW), the reader battery (small
     * when the large one does not fit), the reading age. The clock and the bar always stay. */
    int bw = text_w(v->bar, 2), right = FB_W - MARGIN - bw - 10;
    if (v->iob[0] && x + 10 + text_w("IOB", 1) + 3 + text_w(v->iob, 2) <= right)
        x = text(fb, text(fb, x + 10, 10, "IOB", 1, fg) + 3, 3, v->iob, 2, fg);
    if (v->batt[0] && x + 10 + text_w(v->batt, 2) <= right)
        x = text(fb, x + 10, 3, v->batt, 2, fg);
    else if (v->batt[0] && x + 8 + text_w(v->batt, 1) <= right)
        x = text(fb, x + 8, 10, v->batt, 1, fg);
    bool age = v->age[0] && x + 8 + text_w(v->age, 2) <= right;
    if (age)
        text(fb, x + 8, 3, v->age, 2, fg);
    text(fb, FB_W - MARGIN - bw, 3, v->bar, 2, fg);
    if (!v->bar_alert)
        rect(fb, 0, 21, FB_W, 2, 1);

    /* Big value, left area x MARGIN..197, y 28..117. */
    const char *s = v->big == BIG_VALUE ? v->digits : v->big == BIG_LO ? "LO" : v->big == BIG_HI ? "HI" : "---";
    int w = big_w(s), area = 198 - MARGIN;
    big(fb, MARGIN + (area - w > 0 ? (area - w) / 2 : 0), 28, s, v->outlined);
    if (v->sub[0]) { /* reason under the dashes; split in two lines if too wide */
        char a[32], *b = NULL;
        snprintf(a, sizeof a, "%s", v->sub);
        if (text_w(a, 2) > area - 4 && ((b = strstr(a, " (")) || (b = strrchr(a, ' '))))
            *b++ = 0;
        rect(fb, MARGIN, 88, area, 34, 0);
        text(fb, MARGIN + (area - text_w(a, 2)) / 2, b ? 90 : 100, a, 2, 1);
        if (b)
            text(fb, MARGIN + (area - text_w(b, 2)) / 2, 107, b, 2, 1);
    }

    /* Right column: arrow, the pump clock now (G6), 2 h sparkline. */
    trend(fb, v->arrow, COL_X, 25, COL_W, 44);
    const char *now = v->now[0] ? v->now : "--:--";
    int nx = COL_X + (COL_W - (text_w("NOW", 1) + 4 + text_w(now, 2))) / 2;
    nx = text(fb, nx, 79, "NOW", 1, 1) + 3;
    text(fb, nx, 72, now, 2, 1);
    rect(fb, COL_X - 2, 88, COL_W + 2, 1, 1);
    spark(fb, ride, pump_time, COL_X, 90, COL_W, 37);

    rect(fb, live_tick & 1 ? FB_W - STRIP_W : 0, 0, STRIP_W, FB_H, 1);

    if (v->alert == GA_LOW) /* G1: the most dangerous state is the most different shape */
        for (int i = 0; i < FB_BYTES; i++)
            fb->px[i] ^= 0xFF;
    return age;
}

static void fit_line(fb_t *fb, int y, int h, const char *s, int on)
{
    int scale = 5;
    while (scale > 1 && (text_w(s, scale) > FB_W - 8 || 7 * scale > h))
        scale--;
    text(fb, (FB_W - text_w(s, scale)) / 2, y + (h - 7 * scale) / 2, s, scale, on);
}

void render_message(fb_t *fb, const char *title, const char *line2, const char *line3)
{
    memset(fb->px, 0, sizeof fb->px);
    rect(fb, 0, 0, FB_W, 52, 1);
    fit_line(fb, 0, 52, title, 0);
    if (line2)
        fit_line(fb, 56, 34, line2, 1);
    if (line3)
        fit_line(fb, 92, 34, line3, 1);
}
