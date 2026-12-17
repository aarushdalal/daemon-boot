#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../src/render.h"

static uint8_t *read_all(const char *path, uint32_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 16 * 1024 * 1024) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = 0;
    *out_len = (uint32_t)got;
    return buf;
}

static void write_ppm(const char *path, const uint8_t *bgra, uint32_t w, uint32_t h) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    uint8_t *row = (uint8_t *)malloc(w * 3);
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *src = bgra + (size_t)y * w * 4;
        for (uint32_t x = 0; x < w; x++) {
            row[x * 3 + 0] = src[x * 4 + 2];
            row[x * 3 + 1] = src[x * 4 + 1];
            row[x * 3 + 2] = src[x * 4 + 0];
        }
        fwrite(row, 1, w * 3, f);
    }
    free(row);
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <asset_dir> <out_prefix>\n", argv[0]);
        return 1;
    }
    const char *dir = argv[1];
    const char *prefix = argv[2];
    uint32_t w = 1920, h = 1080;
    uint8_t *fb = (uint8_t *)calloc((size_t)w * h, 4);
    UiState ui;
    ui_init_defaults(&ui, w, h, fb);

    char path[512];
    uint32_t len = 0;
    uint8_t *b;

    snprintf(path, sizeof(path), "%s/theme.cfg", dir);
    if ((b = read_all(path, &len))) { ui_parse_theme_cfg(&ui.cfg, (char *)b, len); free(b); }
    snprintf(path, sizeof(path), "%s/daemon_logo.bgra", dir);
    if ((b = read_all(path, &len))) ui_load_sprite_memory(&ui.daemon_logo, b, len);
    snprintf(path, sizeof(path), "%s/windows_logo.bgra", dir);
    if ((b = read_all(path, &len))) ui_load_sprite_memory(&ui.windows_logo, b, len);
    snprintf(path, sizeof(path), "%s/daemon_label.bgra", dir);
    if ((b = read_all(path, &len))) ui_load_sprite_memory(&ui.daemon_label, b, len);
    snprintf(path, sizeof(path), "%s/windows_label.bgra", dir);
    if ((b = read_all(path, &len))) ui_load_sprite_memory(&ui.windows_label, b, len);
    snprintf(path, sizeof(path), "%s/hint_bar.bgra", dir);
    if ((b = read_all(path, &len))) ui_load_sprite_memory(&ui.hint_bar, b, len);

    /* Frame 1: DaemonOS selected, auto-boot countdown at 25% */
    ui_tick(&ui, 1000);
    ui_render_frame(&ui);
    snprintf(path, sizeof(path), "%s_daemon.ppm", prefix);
    write_ppm(path, fb, w, h);

    /* Frame 2: Mid-animation switching Right -> Windows */
    ui_select(&ui, 1);
    ui_tick(&ui, 96);
    ui_render_frame(&ui);
    snprintf(path, sizeof(path), "%s_mid.ppm", prefix);
    write_ppm(path, fb, w, h);

    /* Frame 3: Animation settled on Windows */
    ui_tick(&ui, 240);
    ui_render_frame(&ui);
    snprintf(path, sizeof(path), "%s_windows.ppm", prefix);
    write_ppm(path, fb, w, h);

    free(fb);
    return 0;
}
