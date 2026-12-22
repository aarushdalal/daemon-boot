#include "render.h"

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static uint32_t min_u32(uint32_t a, uint32_t b) { return a < b ? a : b; }
static uint32_t max_u32(uint32_t a, uint32_t b) { return a > b ? a : b; }

static float ease_out_cubic(float t) {
    t = clampf(t, 0.0f, 1.0f);
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

static uint8_t rgb_r(uint32_t c) { return (uint8_t)((c >> 16) & 0xFFu); }
static uint8_t rgb_g(uint32_t c) { return (uint8_t)((c >> 8) & 0xFFu); }
static uint8_t rgb_b(uint32_t c) { return (uint8_t)(c & 0xFFu); }

static uint32_t lerp_rgb(uint32_t a, uint32_t b, float t) {
    t = clampf(t, 0.0f, 1.0f);
    uint32_t r = (uint32_t)(rgb_r(a) + (rgb_r(b) - rgb_r(a)) * t + 0.5f);
    uint32_t g = (uint32_t)(rgb_g(a) + (rgb_g(b) - rgb_g(a)) * t + 0.5f);
    uint32_t bl = (uint32_t)(rgb_b(a) + (rgb_b(b) - rgb_b(a)) * t + 0.5f);
    return (r << 16) | (g << 8) | bl;
}

static int hex_val(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static int parse_hex_color(const char *s, uint32_t *out) {
    if (!s) return 0;
    if (*s == '#') s++;
    uint32_t val = 0;
    for (int i = 0; i < 6; i++) {
        int d = hex_val(s[i]);
        if (d < 0) return 0;
        val = (val << 4) | (uint32_t)d;
    }
    *out = val;
    return 1;
}

static uint32_t parse_u32(const char *s, uint32_t fallback) {
    if (!s || *s < '0' || *s > '9') return fallback;
    uint32_t v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint32_t)(*s - '0');
        s++;
    }
    return v;
}

static int str_eq_n(const char *a, const char *b, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        if (a[i] != b[i] || a[i] == '\0') return 0;
    }
    return b[n] == '\0';
}

void ui_init_defaults(UiState *ui, uint32_t w, uint32_t h, uint8_t *backbuffer) {
    uint8_t *p = (uint8_t *)ui;
    for (uint32_t i = 0; i < sizeof(*ui); i++) p[i] = 0;

    ui->screen_w = w;
    ui->screen_h = h;
    ui->backbuffer = backbuffer;

    ui->cfg.accent = 0x509475u;
    ui->cfg.glow = 0x77B898u;
    ui->cfg.fg = 0xE0E1E2u;
    ui->cfg.secondary = 0x83A2A3u;
    ui->cfg.muted = 0x4A5258u;
    ui->cfg.timeout_ms = 4000u;
    ui->cfg.default_os = 0u;
    ui->cfg.win_bootnext = 0u;

    ui->sel_pos = 0.0f;
    ui->sel_start = 0.0f;
    ui->sel_target = 0.0f;
    ui->target_index = 0;
    ui->timer_fade = 1.0f;
}

void ui_parse_theme_cfg(ThemeConfig *cfg, const char *data, uint32_t len) {
    uint32_t i = 0;
    while (i < len) {
        while (i < len && (data[i] == ' ' || data[i] == '\t' || data[i] == '\r' || data[i] == '\n')) i++;
        if (i >= len) break;
        if (data[i] == '#') {
            while (i < len && data[i] != '\n') i++;
            continue;
        }
        uint32_t kstart = i;
        while (i < len && data[i] != '=' && data[i] != '\n') i++;
        if (i >= len || data[i] != '=') {
            while (i < len && data[i] != '\n') i++;
            continue;
        }
        uint32_t kend = i;
        while (kend > kstart && (data[kend - 1] == ' ' || data[kend - 1] == '\t')) kend--;
        i++; /* skip '=' */
        while (i < len && (data[i] == ' ' || data[i] == '\t')) i++;
        uint32_t vstart = i;
        while (i < len && data[i] != '\r' && data[i] != '\n') i++;

        char val[64];
        uint32_t vlen = i - vstart;
        if (vlen >= sizeof(val)) vlen = sizeof(val) - 1;
        for (uint32_t j = 0; j < vlen; j++) val[j] = data[vstart + j];
        val[vlen] = '\0';

        uint32_t klen = kend - kstart;
        const char *key = data + kstart;
        uint32_t color = 0;
        if (str_eq_n(key, "accent", klen) && parse_hex_color(val, &color)) cfg->accent = color;
        else if (str_eq_n(key, "glow", klen) && parse_hex_color(val, &color)) cfg->glow = color;
        else if (str_eq_n(key, "fg", klen) && parse_hex_color(val, &color)) cfg->fg = color;
        else if (str_eq_n(key, "secondary", klen) && parse_hex_color(val, &color)) cfg->secondary = color;
        else if (str_eq_n(key, "muted", klen) && parse_hex_color(val, &color)) cfg->muted = color;
        else if (str_eq_n(key, "timeout_ms", klen)) cfg->timeout_ms = parse_u32(val, cfg->timeout_ms);
        else if (str_eq_n(key, "default_os", klen)) cfg->default_os = (val[0] == 'w' || val[0] == '1') ? 1u : 0u;
        else if (str_eq_n(key, "win_bootnext", klen)) cfg->win_bootnext = parse_u32(val, 0u) ? 1u : 0u;
    }
}

int ui_load_sprite_memory(Sprite *sp, const uint8_t *buf, uint32_t len) {
    if (!sp || !buf || len < sizeof(DbgrHeader)) return 0;
    const DbgrHeader *hdr = (const DbgrHeader *)buf;
    if (hdr->magic != DBGR_MAGIC) return 0;
    if (hdr->width == 0 || hdr->height == 0 || hdr->width > 2048 || hdr->height > 2048) return 0;
    uint64_t expected = (uint64_t)hdr->width * (uint64_t)hdr->height * 4ULL + sizeof(DbgrHeader);
    if ((uint64_t)len < expected) return 0;
    sp->width = hdr->width;
    sp->height = hdr->height;
    sp->bgra = (uint8_t *)(buf + sizeof(DbgrHeader));
    return 1;
}

void ui_select(UiState *ui, int index) {
    index = index ? 1 : 0;
    ui->auto_paused = 1;
    if (ui->target_index == index) return;
    ui->target_index = index;
    ui->sel_start = ui->sel_pos;
    ui->sel_target = (float)index;
    ui->sel_anim_t = 0.0f;
    ui->sel_animating = 1;
}

void ui_tick(UiState *ui, uint32_t dt_ms) {
    if (ui->sel_animating) {
        ui->sel_anim_t += (float)dt_ms / 240.0f;
        if (ui->sel_anim_t >= 1.0f) {
            ui->sel_anim_t = 1.0f;
            ui->sel_pos = ui->sel_target;
            ui->sel_animating = 0;
        } else {
            float e = ease_out_cubic(ui->sel_anim_t);
            ui->sel_pos = ui->sel_start + (ui->sel_target - ui->sel_start) * e;
        }
    }
    if (!ui->auto_paused && ui->cfg.timeout_ms > 0) {
        ui->elapsed_ms += dt_ms;
    } else if (ui->auto_paused && ui->timer_fade > 0.0f) {
        ui->timer_fade -= (float)dt_ms / 220.0f;
        if (ui->timer_fade < 0.0f) ui->timer_fade = 0.0f;
    }
    if (ui->launch_flash > 0) ui->launch_flash--;
}

static void clear_black(uint8_t *buf, uint32_t w, uint32_t h) {
    uint64_t total = (uint64_t)w * (uint64_t)h;
    uint64_t *q = (uint64_t *)buf;
    uint64_t pairs = total / 2;
    for (uint64_t i = 0; i < pairs; i++) q[i] = 0ULL;
    if (total & 1ULL) ((uint32_t *)buf)[total - 1] = 0U;
}

static void blend_pixel(uint8_t *dst, uint8_t r, uint8_t g, uint8_t b, uint32_t a) {
    if (a == 0) return;
    if (a >= 255) {
        dst[0] = b;
        dst[1] = g;
        dst[2] = r;
        dst[3] = 0;
        return;
    }
    uint32_t inv = 255u - a;
    dst[0] = (uint8_t)((b * a + dst[0] * inv + 127u) / 255u);
    dst[1] = (uint8_t)((g * a + dst[1] * inv + 127u) / 255u);
    dst[2] = (uint8_t)((r * a + dst[2] * inv + 127u) / 255u);
}

static void draw_glow(UiState *ui, float cx, float cy, float radius, uint32_t color, float max_alpha) {
    if (max_alpha <= 0.005f || radius <= 1.0f) return;
    int32_t x0 = (int32_t)(cx - radius);
    int32_t y0 = (int32_t)(cy - radius);
    int32_t x1 = (int32_t)(cx + radius);
    int32_t y1 = (int32_t)(cy + radius);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= (int32_t)ui->screen_w) x1 = (int32_t)ui->screen_w - 1;
    if (y1 >= (int32_t)ui->screen_h) y1 = (int32_t)ui->screen_h - 1;

    uint8_t r = rgb_r(color), g = rgb_g(color), b = rgb_b(color);
    float inv_r2 = 1.0f / (radius * radius);
    for (int32_t y = y0; y <= y1; y++) {
        float dy = (float)y - cy;
        float dy2 = dy * dy;
        uint8_t *row = ui->backbuffer + ((uint32_t)y * ui->screen_w + (uint32_t)x0) * 4u;
        for (int32_t x = x0; x <= x1; x++) {
            float dx = (float)x - cx;
            float d2 = (dx * dx + dy2) * inv_r2;
            if (d2 < 1.0f) {
                float k = 1.0f - d2;
                float a = max_alpha * k * k;
                uint32_t ia = (uint32_t)(a * 255.0f);
                if (ia > 0) blend_pixel(row, r, g, b, ia);
            }
            row += 4;
        }
    }
}

static void draw_rounded_rect(UiState *ui, float fx, float fy, float fw, float fh, float radius,
                              uint32_t color, float alpha, int filled, float border_w) {
    if (alpha <= 0.005f || fw <= 0.0f || fh <= 0.0f) return;
    if (radius > fw * 0.5f) radius = fw * 0.5f;
    if (radius > fh * 0.5f) radius = fh * 0.5f;

    int32_t x0 = (int32_t)(fx - 2.0f);
    int32_t y0 = (int32_t)(fy - 2.0f);
    int32_t x1 = (int32_t)(fx + fw + 2.0f);
    int32_t y1 = (int32_t)(fy + fh + 2.0f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= (int32_t)ui->screen_w) x1 = (int32_t)ui->screen_w - 1;
    if (y1 >= (int32_t)ui->screen_h) y1 = (int32_t)ui->screen_h - 1;

    float hx = fw * 0.5f - radius;
    float hy = fh * 0.5f - radius;
    float cx = fx + fw * 0.5f;
    float cy = fy + fh * 0.5f;
    uint8_t r = rgb_r(color), g = rgb_g(color), b = rgb_b(color);

    for (int32_t y = y0; y <= y1; y++) {
        float py = (float)y + 0.5f - cy;
        float ay = (py < 0.0f ? -py : py) - hy;
        if (ay < 0.0f) ay = 0.0f;
        uint8_t *row = ui->backbuffer + ((uint32_t)y * ui->screen_w + (uint32_t)x0) * 4u;
        for (int32_t x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f - cx;
            float ax = (px < 0.0f ? -px : px) - hx;
            if (ax < 0.0f) ax = 0.0f;

            /* Fast approximation without sqrt: evaluate inside/outside via radius */
            float d2 = ax * ax + ay * ay;
            float cov = 0.0f;
            if (filled) {
                float r_out = radius + 0.7f;
                float r_in = radius - 0.7f;
                if (r_in < 0.0f) r_in = 0.0f;
                if (d2 <= r_in * r_in) cov = 1.0f;
                else if (d2 < r_out * r_out) {
                    cov = 1.0f - (d2 - r_in * r_in) / (r_out * r_out - r_in * r_in);
                }
            } else {
                float r_outer = radius;
                float r_inner = radius - border_w;
                if (r_inner < 0.0f) r_inner = 0.0f;
                if (d2 <= r_outer * r_outer && d2 >= r_inner * r_inner) {
                    cov = 1.0f;
                }
            }
            if (cov > 0.0f) {
                uint32_t ia = (uint32_t)(alpha * cov * 255.0f + 0.5f);
                blend_pixel(row, r, g, b, ia);
            }
            row += 4;
        }
    }
}

static void draw_sprite_scaled(UiState *ui, const Sprite *sp, float cx, float cy, float scale, float alpha_mul) {
    if (!sp || !sp->bgra || sp->width == 0 || sp->height == 0 || alpha_mul <= 0.01f) return;

    float dw = (float)sp->width * scale;
    float dh = (float)sp->height * scale;
    int32_t x0 = (int32_t)(cx - dw * 0.5f);
    int32_t y0 = (int32_t)(cy - dh * 0.5f);
    int32_t x1 = (int32_t)(cx + dw * 0.5f);
    int32_t y1 = (int32_t)(cy + dh * 0.5f);

    int32_t cx0 = x0 < 0 ? 0 : x0;
    int32_t cy0 = y0 < 0 ? 0 : y0;
    int32_t cx1 = x1 >= (int32_t)ui->screen_w ? (int32_t)ui->screen_w - 1 : x1;
    int32_t cy1 = y1 >= (int32_t)ui->screen_h ? (int32_t)ui->screen_h - 1 : y1;

    float inv_scale = 1.0f / scale;
    uint32_t sw = sp->width, sh = sp->height;
    int32_t amul = (int32_t)(alpha_mul * 256.0f);

    for (int32_t dy = cy0; dy <= cy1; dy++) {
        float syf = ((float)(dy - y0) + 0.5f) * inv_scale - 0.5f;
        int32_t sy0 = (int32_t)syf;
        if (sy0 < 0) sy0 = 0;
        int32_t sy1 = sy0 + 1;
        if (sy1 >= (int32_t)sh) sy1 = (int32_t)sh - 1;
        float fy = clampf(syf - (float)sy0, 0.0f, 1.0f);
        int32_t wy1 = (int32_t)(fy * 256.0f);
        int32_t wy0 = 256 - wy1;

        const uint8_t *srow0 = sp->bgra + ((uint32_t)sy0 * sw) * 4u;
        const uint8_t *srow1 = sp->bgra + ((uint32_t)sy1 * sw) * 4u;
        uint8_t *drow = ui->backbuffer + ((uint32_t)dy * ui->screen_w + (uint32_t)cx0) * 4u;

        for (int32_t dx = cx0; dx <= cx1; dx++) {
            float sxf = ((float)(dx - x0) + 0.5f) * inv_scale - 0.5f;
            int32_t sx0 = (int32_t)sxf;
            if (sx0 < 0) sx0 = 0;
            int32_t sx1 = sx0 + 1;
            if (sx1 >= (int32_t)sw) sx1 = (int32_t)sw - 1;
            float fx = clampf(sxf - (float)sx0, 0.0f, 1.0f);
            int32_t wx1 = (int32_t)(fx * 256.0f);
            int32_t wx0 = 256 - wx1;

            const uint8_t *p00 = srow0 + (uint32_t)sx0 * 4u;
            const uint8_t *p10 = srow0 + (uint32_t)sx1 * 4u;
            const uint8_t *p01 = srow1 + (uint32_t)sx0 * 4u;
            const uint8_t *p11 = srow1 + (uint32_t)sx1 * 4u;

            int32_t w00 = (wx0 * wy0) >> 8;
            int32_t w10 = (wx1 * wy0) >> 8;
            int32_t w01 = (wx0 * wy1) >> 8;
            int32_t w11 = (wx1 * wy1) >> 8;

            uint32_t sa = (uint32_t)((p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11) >> 8);
            uint32_t a = (sa * (uint32_t)amul) >> 8;
            if (a > 0) {
                uint8_t sb = (uint8_t)((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11) >> 8);
                uint8_t sg = (uint8_t)((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11) >> 8);
                uint8_t sr = (uint8_t)((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11) >> 8);
                blend_pixel(drow, sr, sg, sb, a);
            }
            drow += 4;
        }
    }
}

/* Fallback 5x7 uppercase bitmap font for status/missing-sprite labels */
static uint8_t glyph_col(char c, int col) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    switch (c) {
        case 'A': { static const uint8_t g[5] = {0x7E,0x09,0x09,0x09,0x7E}; return g[col]; }
        case 'B': { static const uint8_t g[5] = {0x7F,0x49,0x49,0x49,0x36}; return g[col]; }
        case 'C': { static const uint8_t g[5] = {0x3E,0x41,0x41,0x41,0x22}; return g[col]; }
        case 'D': { static const uint8_t g[5] = {0x7F,0x41,0x41,0x22,0x1C}; return g[col]; }
        case 'E': { static const uint8_t g[5] = {0x7F,0x49,0x49,0x49,0x41}; return g[col]; }
        case 'F': { static const uint8_t g[5] = {0x7F,0x09,0x09,0x09,0x01}; return g[col]; }
        case 'G': { static const uint8_t g[5] = {0x3E,0x41,0x49,0x49,0x3A}; return g[col]; }
        case 'H': { static const uint8_t g[5] = {0x7F,0x08,0x08,0x08,0x7F}; return g[col]; }
        case 'I': { static const uint8_t g[5] = {0x00,0x41,0x7F,0x41,0x00}; return g[col]; }
        case 'K': { static const uint8_t g[5] = {0x7F,0x08,0x14,0x22,0x41}; return g[col]; }
        case 'L': { static const uint8_t g[5] = {0x7F,0x40,0x40,0x40,0x40}; return g[col]; }
        case 'M': { static const uint8_t g[5] = {0x7F,0x02,0x0C,0x02,0x7F}; return g[col]; }
        case 'N': { static const uint8_t g[5] = {0x7F,0x04,0x08,0x10,0x7F}; return g[col]; }
        case 'O': { static const uint8_t g[5] = {0x3E,0x41,0x41,0x41,0x3E}; return g[col]; }
        case 'P': { static const uint8_t g[5] = {0x7F,0x09,0x09,0x09,0x06}; return g[col]; }
        case 'R': { static const uint8_t g[5] = {0x7F,0x09,0x19,0x29,0x46}; return g[col]; }
        case 'S': { static const uint8_t g[5] = {0x26,0x49,0x49,0x49,0x32}; return g[col]; }
        case 'T': { static const uint8_t g[5] = {0x01,0x01,0x7F,0x01,0x01}; return g[col]; }
        case 'U': { static const uint8_t g[5] = {0x3F,0x40,0x40,0x40,0x3F}; return g[col]; }
        case 'W': { static const uint8_t g[5] = {0x3F,0x40,0x38,0x40,0x3F}; return g[col]; }
        case 'X': { static const uint8_t g[5] = {0x63,0x14,0x08,0x14,0x63}; return g[col]; }
        case 'Y': { static const uint8_t g[5] = {0x07,0x08,0x70,0x08,0x07}; return g[col]; }
        case '.': { static const uint8_t g[5] = {0x00,0x60,0x60,0x00,0x00}; return g[col]; }
        case ':': { static const uint8_t g[5] = {0x00,0x36,0x36,0x00,0x00}; return g[col]; }
        case '-': { static const uint8_t g[5] = {0x08,0x08,0x08,0x08,0x08}; return g[col]; }
        case '/': { static const uint8_t g[5] = {0x20,0x10,0x08,0x04,0x02}; return g[col]; }
        default: return 0;
    }
}

static void draw_text_centered(UiState *ui, float cx, float cy, const char *s, int scale, uint32_t color, float alpha) {
    uint32_t len = 0;
    while (s[len]) len++;
    if (len == 0) return;
    int step = 6 * scale;
    int total_w = (int)len * step - scale;
    int x0 = (int)(cx - total_w * 0.5f);
    int y0 = (int)(cy - (7 * scale) * 0.5f);
    uint8_t r = rgb_r(color), g = rgb_g(color), b = rgb_b(color);
    uint32_t ia = (uint32_t)(clampf(alpha, 0.0f, 1.0f) * 255.0f);

    for (uint32_t idx = 0; idx < len; idx++) {
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph_col(s[idx], col);
            for (int row = 0; row < 7; row++) {
                if ((bits >> row) & 1u) {
                    int px = x0 + (int)idx * step + col * scale;
                    int py = y0 + row * scale;
                    for (int sy = 0; sy < scale; sy++) {
                        int yy = py + sy;
                        if (yy < 0 || yy >= (int)ui->screen_h) continue;
                        for (int sx = 0; sx < scale; sx++) {
                            int xx = px + sx;
                            if (xx < 0 || xx >= (int)ui->screen_w) continue;
                            uint8_t *dst = ui->backbuffer + ((uint32_t)yy * ui->screen_w + (uint32_t)xx) * 4u;
                            blend_pixel(dst, r, g, b, ia);
                        }
                    }
                }
            }
        }
    }
}

static void draw_fallback_daemon_logo(UiState *ui, float cx, float cy, float size, float alpha) {
    float r_outer = size * 0.36f;
    float r_inner = size * 0.25f;
    draw_rounded_rect(ui, cx - r_outer, cy - r_outer, r_outer * 2.0f, r_outer * 2.0f,
                      r_outer, ui->cfg.fg, alpha * 0.9f, 0, 7.0f);
    draw_rounded_rect(ui, cx - r_inner, cy - r_inner, r_inner * 2.0f, r_inner * 2.0f,
                      r_inner, ui->cfg.accent, alpha, 0, 5.0f);
    draw_rounded_rect(ui, cx - 8.0f, cy - 8.0f, 16.0f, 16.0f, 8.0f, ui->cfg.secondary, alpha, 1, 0.0f);
}

static void draw_fallback_windows_logo(UiState *ui, float cx, float cy, float size, float alpha) {
    float half = size * 0.34f;
    float gap = size * 0.045f;
    float pane = half - gap * 0.5f;
    draw_rounded_rect(ui, cx - half, cy - half, pane, pane, 3.0f, ui->cfg.accent, alpha, 1, 0.0f);
    draw_rounded_rect(ui, cx + gap * 0.5f, cy - half, pane, pane, 3.0f, ui->cfg.secondary, alpha, 1, 0.0f);
    draw_rounded_rect(ui, cx - half, cy + gap * 0.5f, pane, pane, 3.0f, ui->cfg.glow, alpha, 1, 0.0f);
    draw_rounded_rect(ui, cx + gap * 0.5f, cy + gap * 0.5f, pane, pane, 3.0f, ui->cfg.fg, alpha * 0.9f, 1, 0.0f);
}

void ui_render_frame(UiState *ui) {
    clear_black(ui->backbuffer, ui->screen_w, ui->screen_h);

    float w = (float)ui->screen_w;
    float h = (float)ui->screen_h;
    float ui_scale = clampf(h / 1080.0f, 0.65f, 1.8f);

    float gap = w * 0.175f;
    if (gap < 210.0f * ui_scale) gap = 210.0f * ui_scale;
    float cx0 = w * 0.5f - gap;
    float cx1 = w * 0.5f + gap;
    float card_cy = h * 0.44f;

    float act0 = 1.0f - ui->sel_pos;
    float act1 = ui->sel_pos;

    float card_w = 320.0f * ui_scale;
    float card_h = 300.0f * ui_scale;
    float label_y = card_cy + 112.0f * ui_scale;

    /* 1. Soft radial glow behind the active selection */
    float sel_cx = cx0 + (cx1 - cx0) * ui->sel_pos;
    draw_glow(ui, sel_cx, card_cy - 12.0f * ui_scale, 200.0f * ui_scale, ui->cfg.glow, 0.17f);

    /* 2. Sliding card border & bottom accent pill */
    draw_rounded_rect(ui, sel_cx - card_w * 0.5f, card_cy - card_h * 0.5f + 10.0f * ui_scale,
                      card_w, card_h, 24.0f * ui_scale, ui->cfg.accent, 0.34f, 0, 2.0f * ui_scale);

    /* Stretch pill gently mid-flight */
    float mid_stretch = 1.0f - 2.0f * (ui->sel_pos - 0.5f < 0.0f ? -(ui->sel_pos - 0.5f) : (ui->sel_pos - 0.5f));
    float pill_w = (74.0f + 46.0f * mid_stretch) * ui_scale;
    float pill_h = 4.5f * ui_scale;
    float pill_y = card_cy + 150.0f * ui_scale;
    draw_rounded_rect(ui, sel_cx - pill_w * 0.5f, pill_y, pill_w, pill_h,
                      pill_h * 0.5f, lerp_rgb(ui->cfg.accent, ui->cfg.glow, 0.5f), 0.96f, 1, 0.0f);

    /* 3. Logos (smooth scale + brightness transition) */
    float scale0 = (0.90f + 0.15f * act0) * ui_scale;
    float scale1 = (0.90f + 0.15f * act1) * ui_scale;
    float alpha0 = 0.38f + 0.62f * act0;
    float alpha1 = 0.38f + 0.62f * act1;
    float logo_cy = card_cy - 18.0f * ui_scale;

    if (ui->daemon_logo.bgra) draw_sprite_scaled(ui, &ui->daemon_logo, cx0, logo_cy, scale0, alpha0);
    else draw_fallback_daemon_logo(ui, cx0, logo_cy, 156.0f * scale0, alpha0);

    if (ui->windows_logo.bgra) draw_sprite_scaled(ui, &ui->windows_logo, cx1, logo_cy, scale1, alpha1);
    else draw_fallback_windows_logo(ui, cx1, logo_cy, 156.0f * scale1, alpha1);

    /* 4. Preserved visible labels underneath each logo */
    float lbl_alpha0 = 0.54f + 0.46f * act0;
    float lbl_alpha1 = 0.54f + 0.46f * act1;
    float lbl_scale0 = (0.96f + 0.06f * act0) * ui_scale;
    float lbl_scale1 = (0.96f + 0.06f * act1) * ui_scale;

    if (ui->daemon_label.bgra) draw_sprite_scaled(ui, &ui->daemon_label, cx0, label_y, lbl_scale0, lbl_alpha0);
    else draw_text_centered(ui, cx0, label_y, "DAEMON OS", 3, lerp_rgb(ui->cfg.muted, ui->cfg.fg, act0), lbl_alpha0);

#ifndef DAEMON_BOOT_WIN_LABEL
#define DAEMON_BOOT_WIN_LABEL "WINDOWS 11"
#endif
    if (ui->windows_label.bgra) draw_sprite_scaled(ui, &ui->windows_label, cx1, label_y, lbl_scale1, lbl_alpha1);
    else draw_text_centered(ui, cx1, label_y, DAEMON_BOOT_WIN_LABEL, 2, lerp_rgb(ui->cfg.muted, ui->cfg.fg, act1), lbl_alpha1);

    /* 5. Auto-boot countdown progress bar */
    if (ui->cfg.timeout_ms > 0 && ui->timer_fade > 0.01f) {
        float bar_w = 240.0f * ui_scale;
        float bar_h = 4.0f * ui_scale;
        float bar_x = w * 0.5f - bar_w * 0.5f;
        float bar_y = h * 0.81f;
        float rem = 1.0f - clampf((float)ui->elapsed_ms / (float)ui->cfg.timeout_ms, 0.0f, 1.0f);
        draw_rounded_rect(ui, bar_x, bar_y, bar_w, bar_h, bar_h * 0.5f, ui->cfg.muted, 0.35f * ui->timer_fade, 1, 0.0f);
        if (rem > 0.01f) {
            draw_rounded_rect(ui, bar_x, bar_y, bar_w * rem, bar_h, bar_h * 0.5f,
                              lerp_rgb(ui->cfg.accent, ui->cfg.glow, rem), 0.92f * ui->timer_fade, 1, 0.0f);
        }
    }

    /* 6. Bottom key hint bar & optional status message */
    float hint_y = h * 0.90f;
    if (ui->hint_bar.bgra) {
        draw_sprite_scaled(ui, &ui->hint_bar, w * 0.5f, hint_y, ui_scale, 0.78f);
    } else {
        draw_text_centered(ui, w * 0.5f, hint_y, "ARROWS SELECT  -  ENTER BOOT  -  S SNAPSHOTS  -  F UEFI", 2, ui->cfg.muted, 0.85f);
    }

    if (ui->status_msg[0] != '\0') {
        draw_text_centered(ui, w * 0.5f, h * 0.74f, ui->status_msg, 2, ui->cfg.fg, 0.95f);
    }
    (void)min_u32;
    (void)max_u32;
}
