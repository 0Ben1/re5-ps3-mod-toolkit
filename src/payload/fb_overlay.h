#ifndef RE5_FB_OVERLAY_H
#define RE5_FB_OVERLAY_H

#include "../common/ps3_types.h"

#define FB_MAX_SLOTS 8u

typedef struct fb_slot {
    uint32_t offset;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
} fb_slot_t;

typedef struct fb_info {
    uint32_t local_base;
    uint32_t local_size;
    uint32_t io_base;
    uint32_t io_size;
    uint32_t config_calls;
    uint32_t disp_calls;
    uint32_t flip_calls;
    uint32_t pad_calls;
    uint32_t last_buf_id;
    uint32_t active_mask;
    fb_slot_t slots[FB_MAX_SLOTS];
} fb_info_t;

typedef struct fb_surface {
    volatile uint8_t *base;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    int32_t scale;
    int32_t dirty;
    int32_t dx0;
    int32_t dy0;
    int32_t dx1;
    int32_t dy1;
} fb_surface_t;

void fb_info_reset(fb_info_t *info);
void fb_info_record_config(fb_info_t *info, uint32_t local_base, uint32_t io_base,
                           uint32_t local_size, uint32_t io_size);
void fb_info_record_display(fb_info_t *info, uint32_t id, uint32_t offset,
                            uint32_t pitch, uint32_t width, uint32_t height);

/* Validate buffer bounds and bind a pitch-linear X8R8G8B8 drawing surface. */
int fb_surface_begin(const fb_info_t *info, uint32_t buf_id, fb_surface_t *out);
void fb_surface_flush(const fb_surface_t *surf);

void fb_fill_rect(void *user, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba);
void fb_draw_border(void *user, int32_t x, int32_t y, int32_t w, int32_t h,
                    int32_t thickness, uint32_t rgba);
void fb_draw_text(void *user, int32_t x, int32_t y, uint32_t rgba, const char *text);

#endif /* RE5_FB_OVERLAY_H */
