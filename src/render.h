#ifndef DAEMON_BOOT_RENDER_H
#define DAEMON_BOOT_RENDER_H

#include <stdint.h>

#define DBGR_MAGIC 0x52474244u /* "DBGR" little-endian */

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t width;
    uint32_t height;
    uint32_t flags;
} DbgrHeader;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint8_t *bgra; /* straight alpha: B, G, R, A */
} Sprite;

typedef struct {
    uint32_t accent;      /* 0x00RRGGBB */
    uint32_t glow;        /* 0x00RRGGBB */
    uint32_t fg;          /* 0x00RRGGBB */
    uint32_t secondary;   /* 0x00RRGGBB */
    uint32_t muted;       /* 0x00RRGGBB */
    uint32_t timeout_ms;  /* 0 = disabled, default 4000 */
    uint32_t default_os;  /* 0 = DaemonOS, 1 = Windows */
    uint32_t win_bootnext;/* 0 = direct chainload, 1 = BootNext warm reset */
} ThemeConfig;

typedef struct {
    uint32_t screen_w;
    uint32_t screen_h;
    uint8_t *backbuffer; /* screen_w * screen_h * 4 (B,G,R,0) */

    ThemeConfig cfg;

    Sprite daemon_logo;
    Sprite windows_logo;
    Sprite daemon_label;
    Sprite windows_label;
    Sprite hint_bar;

    /* Animation state: 0.0f = DaemonOS selected, 1.0f = Windows selected */
    float sel_pos;
    float sel_start;
    float sel_target;
    float sel_anim_t;     /* 0.0 -> 1.0 */
    int   sel_animating;

    int   target_index;   /* 0 = DaemonOS, 1 = Windows */
    int   auto_paused;
    uint32_t elapsed_ms;
    float timer_fade;     /* 1.0 -> 0.0 when paused */
    int   launch_flash;   /* 0..10 frames brief feedback */
    char  status_msg[96];
} UiState;

void ui_init_defaults(UiState *ui, uint32_t w, uint32_t h, uint8_t *backbuffer);
void ui_parse_theme_cfg(ThemeConfig *cfg, const char *data, uint32_t len);
int  ui_load_sprite_memory(Sprite *sp, const uint8_t *buf, uint32_t len);
void ui_render_frame(UiState *ui);
void ui_select(UiState *ui, int index);
void ui_tick(UiState *ui, uint32_t dt_ms);

#endif
