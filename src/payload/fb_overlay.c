#include "fb_overlay.h"

/* Compact 5x7 ASCII bitmap font for 0x20 (' ') through 0x7E ('~').
 * Each glyph stores 7 row bytes; bit 4 is leftmost pixel, bit 0 is rightmost. */
static const uint8_t g_font5x7[95][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* '!' */
    {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, /* '"' */
    {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}, /* '#' */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, /* '$' */
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* '%' */
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, /* '&' */
    {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, /* '\'' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* '(' */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* ')' */
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, /* '*' */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* '+' */
    {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, /* ',' */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* '-' */
    {0x00,0x00,0x00,0x00,0x00,0x06,0x06}, /* '.' */
    {0x00,0x01,0x02,0x04,0x08,0x10,0x00}, /* '/' */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* '0' */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* '1' */
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, /* '2' */
    {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, /* '3' */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* '4' */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* '5' */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* '6' */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* '7' */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* '8' */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* '9' */
    {0x00,0x06,0x06,0x00,0x06,0x06,0x00}, /* ':' */
    {0x00,0x06,0x06,0x00,0x06,0x04,0x08}, /* ';' */
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, /* '<' */
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, /* '=' */
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, /* '>' */
    {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, /* '?' */
    {0x0E,0x11,0x01,0x0D,0x15,0x15,0x0E}, /* '@' */
    {0x0E,0x11,0x11,0x11,0x1F,0x11,0x11}, /* 'A' */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* 'B' */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* 'C' */
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* 'D' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* 'E' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* 'F' */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* 'G' */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 'H' */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 'I' */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* 'J' */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* 'K' */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* 'L' */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* 'M' */
    {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, /* 'N' */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'O' */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* 'P' */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* 'Q' */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* 'R' */
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* 'S' */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* 'T' */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'U' */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* 'V' */
    {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, /* 'W' */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* 'X' */
    {0x11,0x11,0x11,0x0A,0x04,0x04,0x04}, /* 'Y' */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* 'Z' */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* '[' */
    {0x00,0x10,0x08,0x04,0x02,0x01,0x00}, /* '\\' */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* ']' */
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, /* '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, /* '_' */
    {0x08,0x04,0x02,0x00,0x00,0x00,0x00}, /* '`' */
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, /* 'a' */
    {0x10,0x10,0x16,0x19,0x11,0x11,0x1E}, /* 'b' */
    {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, /* 'c' */
    {0x01,0x01,0x0D,0x13,0x11,0x11,0x0F}, /* 'd' */
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, /* 'e' */
    {0x06,0x09,0x08,0x1C,0x08,0x08,0x08}, /* 'f' */
    {0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E}, /* 'g' */
    {0x10,0x10,0x16,0x19,0x11,0x11,0x11}, /* 'h' */
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, /* 'i' */
    {0x02,0x00,0x06,0x02,0x02,0x12,0x0C}, /* 'j' */
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, /* 'k' */
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 'l' */
    {0x00,0x00,0x1A,0x15,0x15,0x11,0x11}, /* 'm' */
    {0x00,0x00,0x16,0x19,0x11,0x11,0x11}, /* 'n' */
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, /* 'o' */
    {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10}, /* 'p' */
    {0x00,0x00,0x0D,0x13,0x0F,0x01,0x01}, /* 'q' */
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, /* 'r' */
    {0x00,0x00,0x0E,0x10,0x0E,0x01,0x1E}, /* 's' */
    {0x08,0x08,0x1C,0x08,0x08,0x09,0x06}, /* 't' */
    {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}, /* 'u' */
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04}, /* 'v' */
    {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, /* 'w' */
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, /* 'x' */
    {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, /* 'y' */
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, /* 'z' */
    {0x02,0x04,0x04,0x08,0x04,0x04,0x02}, /* '{' */
    {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, /* '|' */
    {0x08,0x04,0x04,0x02,0x04,0x04,0x08}, /* '}' */
    {0x00,0x00,0x08,0x15,0x02,0x00,0x00}, /* '~' */
};

void fb_info_reset(fb_info_t *info) {
    uint32_t i;
    info->local_base = 0u;
    info->local_size = 0u;
    info->io_base = 0u;
    info->io_size = 0u;
    info->config_calls = 0u;
    info->disp_calls = 0u;
    info->flip_calls = 0u;
    info->pad_calls = 0u;
    info->last_buf_id = 0u;
    info->active_mask = 0u;
    for (i = 0u; i < FB_MAX_SLOTS; ++i) {
        info->slots[i].offset = 0u;
        info->slots[i].pitch = 0u;
        info->slots[i].width = 0u;
        info->slots[i].height = 0u;
    }
}

void fb_info_record_config(fb_info_t *info, uint32_t local_base, uint32_t io_base,
                           uint32_t local_size, uint32_t io_size) {
    info->local_base = local_base;
    info->io_base = io_base;
    info->local_size = local_size;
    info->io_size = io_size;
    info->config_calls += 1u;
}

void fb_info_record_display(fb_info_t *info, uint32_t id, uint32_t offset,
                            uint32_t pitch, uint32_t width, uint32_t height) {
    info->disp_calls += 1u;
    if (id >= FB_MAX_SLOTS) {
        return;
    }
    info->slots[id].offset = offset;
    info->slots[id].pitch = pitch;
    info->slots[id].width = width;
    info->slots[id].height = height;
    info->active_mask |= (1u << id);
}

static void mark_dirty(fb_surface_t *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (!s->dirty) {
        s->dirty = 1;
        s->dx0 = x0;
        s->dy0 = y0;
        s->dx1 = x1;
        s->dy1 = y1;
        return;
    }
    if (x0 < s->dx0) s->dx0 = x0;
    if (y0 < s->dy0) s->dy0 = y0;
    if (x1 > s->dx1) s->dx1 = x1;
    if (y1 > s->dy1) s->dy1 = y1;
}

int fb_surface_begin(const fb_info_t *info, uint32_t buf_id, fb_surface_t *out) {
    const fb_slot_t *slot;
    uint64_t end_off;

    if (!info || !out || buf_id >= FB_MAX_SLOTS) {
        return 0;
    }
    if ((info->active_mask & (1u << buf_id)) == 0u) {
        return 0;
    }
    /* PS3 RSX local VRAM window starts at 0xC0000000 (up to 256 MiB). */
    if (info->local_base < 0xC0000000u || info->local_base >= 0xD0000000u) {
        return 0;
    }
    if (info->local_size < 0x00400000u || info->local_size > 0x10000000u) {
        return 0;
    }
    slot = &info->slots[buf_id];
    if (slot->width < 320u || slot->width > 1920u ||
        slot->height < 240u || slot->height > 1080u) {
        return 0;
    }
    if (slot->pitch < slot->width * 4u || slot->pitch > 16384u || (slot->pitch & 3u) != 0u) {
        return 0;
    }
    end_off = (uint64_t)slot->offset + (uint64_t)slot->pitch * (uint64_t)slot->height;
    if (end_off > (uint64_t)info->local_size) {
        return 0;
    }
    out->base = ea32_ptr8(info->local_base + slot->offset);
    out->pitch = slot->pitch;
    out->width = slot->width;
    out->height = slot->height;
    out->scale = (slot->height >= 960u) ? 2 : ((slot->height >= 680u) ? 2 : 1);
    out->dirty = 0;
    out->dx0 = 0;
    out->dy0 = 0;
    out->dx1 = 0;
    out->dy1 = 0;
    return 1;
}

void fb_surface_flush(const fb_surface_t *s) {
#if defined(__powerpc__) || defined(__powerpc64__)
    int32_t y;
    uint32_t bx0, bx1, x;
    if (!s || !s->dirty) {
        return;
    }
    bx0 = ((uint32_t)s->dx0 * 4u) & ~127u;
    bx1 = ((uint32_t)s->dx1 * 4u + 127u) & ~127u;
    if (bx1 > s->pitch) {
        bx1 = s->pitch;
    }
    for (y = s->dy0; y < s->dy1; ++y) {
        volatile uint8_t *row = s->base + (uint32_t)y * s->pitch;
        for (x = bx0; x < bx1; x += 128u) {
            volatile uint8_t *p = row + x;
            __asm__ volatile("dcbst 0, %0" : : "r"(p) : "memory");
        }
    }
    __asm__ volatile("eieio" : : : "memory");
    __asm__ volatile("sync" : : : "memory");
#else
    (void)s;
#endif
}

#if !defined(__powerpc__) && !defined(__powerpc64__)
static inline uint32_t blend_xrgb(uint32_t dst, uint32_t sr, uint32_t sg,
                                  uint32_t sb, uint32_t a) {
    uint32_t inv = 255u - a;
    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;
    uint32_t r = (sr * a + dr * inv + 128u) >> 8;
    uint32_t g = (sg * a + dg * inv + 128u) >> 8;
    uint32_t b = (sb * a + db * inv + 128u) >> 8;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}
#endif

static void fill_rect_raw(fb_surface_t *s, int32_t x, int32_t y,
                          int32_t w, int32_t h, uint32_t rgba) {
    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w;
    int32_t y1 = y + h;
    int32_t py, px;
    uint32_t a = rgba & 0xFFu;
    uint32_t sr = (rgba >> 24) & 0xFFu;
    uint32_t sg = (rgba >> 16) & 0xFFu;
    uint32_t sb = (rgba >> 8) & 0xFFu;

    if (!s || a == 0u || w <= 0 || h <= 0) {
        return;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int32_t)s->width) x1 = (int32_t)s->width;
    if (y1 > (int32_t)s->height) y1 = (int32_t)s->height;
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    mark_dirty(s, x0, y0, x1, y1);
#if defined(__powerpc__) || defined(__powerpc64__)
    /* RSX local GDDR3 reads are ~16 MB/s on Cell PPU; stay strictly write-only. */
    {
        uint32_t solid = 0xFF000000u | (sr << 16) | (sg << 8) | sb;
        for (py = y0; py < y1; ++py) {
            volatile uint32_t *row = (volatile uint32_t *)(s->base + (uint32_t)py * s->pitch);
            for (px = x0; px < x1; ++px) {
                row[px] = solid;
            }
        }
    }
#else
    if (a == 255u) {
        uint32_t solid = 0xFF000000u | (sr << 16) | (sg << 8) | sb;
        for (py = y0; py < y1; ++py) {
            volatile uint32_t *row = (volatile uint32_t *)(s->base + (uint32_t)py * s->pitch);
            for (px = x0; px < x1; ++px) {
                row[px] = solid;
            }
        }
    } else {
        for (py = y0; py < y1; ++py) {
            volatile uint32_t *row = (volatile uint32_t *)(s->base + (uint32_t)py * s->pitch);
            for (px = x0; px < x1; ++px) {
                row[px] = blend_xrgb(row[px], sr, sg, sb, a);
            }
        }
    }
#endif
}

void fb_fill_rect(void *user, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) {
    fb_surface_t *s = (fb_surface_t *)user;
    if (!s) return;
    fill_rect_raw(s, x * s->scale, y * s->scale, w * s->scale, h * s->scale, rgba);
}

void fb_draw_border(void *user, int32_t x, int32_t y, int32_t w, int32_t h,
                    int32_t t, uint32_t rgba) {
    fb_surface_t *s = (fb_surface_t *)user;
    if (!s || t <= 0) return;
    fb_fill_rect(s, x, y, w, t, rgba);
    fb_fill_rect(s, x, y + h - t, w, t, rgba);
    fb_fill_rect(s, x, y + t, t, h - 2 * t, rgba);
    fb_fill_rect(s, x + w - t, y + t, t, h - 2 * t, rgba);
}

void fb_draw_text(void *user, int32_t x, int32_t y, uint32_t rgba, const char *text) {
    fb_surface_t *s = (fb_surface_t *)user;
    int32_t sc, cx, cy, row, col;
    uint32_t sr, sg, sb, a, solid;

    if (!s || !text) {
        return;
    }
    a = rgba & 0xFFu;
    if (a == 0u) {
        return;
    }
    sr = (rgba >> 24) & 0xFFu;
    sg = (rgba >> 16) & 0xFFu;
    sb = (rgba >> 8) & 0xFFu;
    solid = 0xFF000000u | (sr << 16) | (sg << 8) | sb;
    sc = s->scale;
    cx = x * sc;
    cy = y * sc;

    while (*text != '\0') {
        unsigned char ch = (unsigned char)*text++;
        if (ch == '\n') {
            cx = x * sc;
            cy += 9 * sc;
            continue;
        }
        if (ch < 0x20u || ch > 0x7Eu) {
            ch = (unsigned char)'?';
        }
        const uint8_t *glyph = g_font5x7[ch - 0x20u];
        if (cx + 5 * sc > 0 && cx < (int32_t)s->width &&
            cy + 7 * sc > 0 && cy < (int32_t)s->height) {
            for (row = 0; row < 7; ++row) {
                uint8_t bits = glyph[row];
                int32_t py0;
                if (bits == 0u) continue;
                py0 = cy + row * sc;
                for (col = 0; col < 5; ++col) {
                    if ((bits & (0x10u >> col)) != 0u) {
                        int32_t px0 = cx + col * sc;
                        int32_t sy, sx;
                        for (sy = 0; sy < sc; ++sy) {
                            int32_t py = py0 + sy;
                            if (py < 0 || py >= (int32_t)s->height) continue;
                            volatile uint32_t *dst =
                                (volatile uint32_t *)(s->base + (uint32_t)py * s->pitch);
                            for (sx = 0; sx < sc; ++sx) {
                                int32_t px = px0 + sx;
                                if (px < 0 || px >= (int32_t)s->width) continue;
#if defined(__powerpc__) || defined(__powerpc64__)
                                dst[px] = solid;
#else
                                dst[px] = (a == 255u) ? solid : blend_xrgb(dst[px], sr, sg, sb, a);
#endif
                            }
                        }
                    }
                }
            }
            {
                int32_t bx0 = cx < 0 ? 0 : cx;
                int32_t by0 = cy < 0 ? 0 : cy;
                int32_t bx1 = (cx + 5 * sc > (int32_t)s->width) ? (int32_t)s->width : (cx + 5 * sc);
                int32_t by1 = (cy + 7 * sc > (int32_t)s->height) ? (int32_t)s->height : (cy + 7 * sc);
                if (bx0 < bx1 && by0 < by1) {
                    mark_dirty(s, bx0, by0, bx1, by1);
                }
            }
        }
        cx += 6 * sc;
    }
}
