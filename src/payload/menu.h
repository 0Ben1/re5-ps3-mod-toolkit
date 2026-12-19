#ifndef RE5_MENU_H
#define RE5_MENU_H

#include "coop4.h"
#include "fb_overlay.h"

/* Standard normalized controller mask mapped from PS3 CellPadData button[2..3]. */
enum re5_pad_bit {
    PAD_UP     = 1u << 0,
    PAD_DOWN   = 1u << 1,
    PAD_LEFT   = 1u << 2,
    PAD_RIGHT  = 1u << 3,
    PAD_CROSS  = 1u << 4,
    PAD_CIRCLE = 1u << 5,
    PAD_L1     = 1u << 6,
    PAD_R1     = 1u << 7,
    PAD_L3     = 1u << 8,
    PAD_R3     = 1u << 9,
    PAD_L2     = 1u << 10,
    PAD_R2     = 1u << 11,
    PAD_SQUARE = 1u << 12,
    PAD_TRI    = 1u << 13,
    PAD_START  = 1u << 14,
    PAD_SELECT = 1u << 15
};

#define MENU_TOGGLE_HOLD    PAD_L1
#define MENU_TOGGLE_TRIGGER PAD_R3

typedef enum menu_page {
    MENU_PAGE_PLAYER  = 0,
    MENU_PAGE_UNLOCKS = 1,
    MENU_PAGE_STAGE   = 2,
    MENU_PAGE_ENEMIES = 3,
    MENU_PAGE_COOP    = 4,
    MENU_PAGE_DIAG    = 5,
    MENU_PAGE_COUNT   = 6
} menu_page_t;

typedef struct menu_state {
    uint8_t open;
    uint8_t page;
    uint8_t cursor;
    uint8_t swallow_game_input;
    uint32_t prev_buttons;
    uint32_t hold_ticks;
} menu_state_t;

typedef struct menu_renderer {
    void *user;
    void (*fill_rect)(void *user, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba);
    void (*draw_border)(void *user, int32_t x, int32_t y, int32_t w, int32_t h,
                        int32_t thickness, uint32_t rgba);
    void (*draw_text)(void *user, int32_t x, int32_t y, uint32_t rgba, const char *text);
} menu_renderer_t;

void menu_init(menu_state_t *menu);
void menu_update(menu_state_t *menu, coop4_state_t *coop, uint32_t buttons);
void menu_render(const menu_state_t *menu, const coop4_state_t *coop,
                 const fb_info_t *fb, const menu_renderer_t *r);

#endif /* RE5_MENU_H */
