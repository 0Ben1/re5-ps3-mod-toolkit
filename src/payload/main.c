#include "coop4.h"
#include "fb_overlay.h"
#include "log.h"
#include "menu.h"

extern uint32_t asm_gcm_get_ctrl(void);
extern int32_t asm_gcm_addr_to_off(uint32_t addr, uint32_t *offset_out);

typedef struct payload_header {
    uint32_t magic;
    uint32_t protocol_version;
    uint32_t flags;
    uint32_t header_size;
    ea32_t coop_state_ea;
    ea32_t menu_state_ea;
    ea32_t runtime_syms_ea;
    ea32_t fb_info_ea;
    ea32_t cheat_flags_ea;
    ea32_t cfg_ea;
    uint32_t cfg_size;
    uint32_t syms_size;
} payload_header_t;

coop4_state_t g_coop_state;
menu_state_t g_menu_state;
fb_info_t g_fb_info;
static fb_slot_t g_resc_slots[FB_MAX_SLOTS];
static uint32_t g_resc_fmt[FB_MAX_SLOTS];
static uint32_t g_resc_active_mask;
static uint32_t g_resc_log_count;
static uint32_t g_disp_log_count;
static uint32_t g_pad_seen_mask;
static uint32_t g_active_pad_port;
static uint32_t g_last_logged_save;
static uint32_t g_last_logged_unlocks;
static volatile uint32_t g_initialized;

static uint32_t g_diag_oom_cnt;

static uint32_t diag_avail_kb(void) {
    ps3_mem_info_t mi;
    mi.total_user_memory = 0u;
    mi.available_user_memory = 0u;
    if (ps3_get_mem_info(&mi) == 0) {
        return mi.available_user_memory >> 10;
    }
    return 0u;
}

static void diag_read_fifo(uint32_t *out_put, uint32_t *out_get) {
    uint32_t ctrl_ea = asm_gcm_get_ctrl();
    *out_put = 0u;
    *out_get = 0u;
    if (ctrl_ea >= 0x00010000u && ctrl_ea < 0xF0000000u && (ctrl_ea & 3u) == 0u) {
        *out_put = *ea32_ptr32(ctrl_ea + 0x00u);
        *out_get = *ea32_ptr32(ctrl_ea + 0x04u);
    }
}

void payload_on_boot(void) {
    uint32_t i;
    if (g_initialized) {
        return;
    }
    fb_info_reset(&g_fb_info);
    for (i = 0u; i < FB_MAX_SLOTS; ++i) {
        g_resc_slots[i].offset = 0u;
        g_resc_slots[i].pitch = 0u;
        g_resc_slots[i].width = 0u;
        g_resc_slots[i].height = 0u;
        g_resc_fmt[i] = 0u;
    }
    g_resc_active_mask = 0u;
    g_resc_log_count = 0u;
    g_disp_log_count = 0u;
    g_pad_seen_mask = 0u;
    g_active_pad_port = 0xFFFFFFFFu;
    g_last_logged_save = 0u;
    g_last_logged_unlocks = 0u;
    g_diag_oom_cnt = 0u;
    coop4_init(&g_coop_state);
    menu_init(&g_menu_state);
    g_initialized = 1u;
}

static uint32_t map_cell_pad(uint16_t d1, uint16_t d2) {
    uint32_t m = 0u;
    if (d1 & 0x0001u) m |= PAD_SELECT;
    if (d1 & 0x0002u) m |= PAD_L3;
    if (d1 & 0x0004u) m |= PAD_R3;
    if (d1 & 0x0008u) m |= PAD_START;
    if (d1 & 0x0010u) m |= PAD_UP;
    if (d1 & 0x0020u) m |= PAD_RIGHT;
    if (d1 & 0x0040u) m |= PAD_DOWN;
    if (d1 & 0x0080u) m |= PAD_LEFT;
    if (d2 & 0x0001u) m |= PAD_L2;
    if (d2 & 0x0002u) m |= PAD_R2;
    if (d2 & 0x0004u) m |= PAD_L1;
    if (d2 & 0x0008u) m |= PAD_R1;
    if (d2 & 0x0010u) m |= PAD_TRI;
    if (d2 & 0x0020u) m |= PAD_CIRCLE;
    if (d2 & 0x0040u) m |= PAD_CROSS;
    if (d2 & 0x0080u) m |= PAD_SQUARE;
    return m;
}

static void gcm_flush_and_wait(uint32_t ctx_ea, uint32_t *out_put,
                               uint32_t *out_get, uint32_t *out_iters) {
    uint32_t current, ctrl_ea, put_off = 0u, get_off = 0u, iters = 0u;
    *out_put = 0u;
    *out_get = 0u;
    *out_iters = 0u;
    if (ctx_ea < 0x00010000u || ctx_ea >= 0xF0000000u || (ctx_ea & 3u) != 0u) {
        return;
    }
    current = ea32_read32(ctx_ea + 0x08u);
    if (current < 0x00010000u || current >= 0xF0000000u) {
        return;
    }
    ctrl_ea = asm_gcm_get_ctrl();
    if (ctrl_ea < 0x00010000u || ctrl_ea >= 0xF0000000u || (ctrl_ea & 3u) != 0u) {
        return;
    }
#if defined(__powerpc__) || defined(__powerpc64__)
    __asm__ volatile("sync" : : : "memory");
#endif
    if (asm_gcm_addr_to_off(current, &put_off) != 0) {
        return;
    }
    *ea32_ptr32(ctrl_ea + 0x00u) = put_off;
#if defined(__powerpc__) || defined(__powerpc64__)
    __asm__ volatile("eieio" : : : "memory");
#endif
    for (iters = 0u; iters < 2000u; ++iters) {
        get_off = *ea32_ptr32(ctrl_ea + 0x04u);
        if (get_off == put_off) {
            break;
        }
        ps3_usleep(30u);
    }
#if defined(__powerpc__) || defined(__powerpc64__)
    __asm__ volatile("sync" : : : "memory");
#endif
    *out_put = put_off;
    *out_get = get_off;
    *out_iters = iters;
}

static int should_log_flip(uint32_t n) {
    return (n <= 3u || n == 60u || n == 300u || (n > 300u && (n % 900u) == 0u));
}

static void present_overlay(const char *tag, uint32_t ctx_ea, uint32_t buf_id,
                            const fb_info_t *info) {
    fb_surface_t surf;
    menu_renderer_t rend;
    int surf_ok = 0;
    uint32_t put_off = 0u, get_off = 0u, iters = 0u;
    uint32_t n;

    if (!g_initialized) {
        payload_on_boot();
    }
    g_fb_info.flip_calls += 1u;
    g_fb_info.last_buf_id = buf_id;
    n = g_fb_info.flip_calls;
    coop4_tick(&g_coop_state);

    if (g_coop_state.save_data_ptr != g_last_logged_save ||
        g_coop_state.unlock_count != g_last_logged_unlocks) {
        char buf[128];
        size_t p = 0u;
        g_last_logged_save = g_coop_state.save_data_ptr;
        g_last_logged_unlocks = g_coop_state.unlock_count;
        p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] save=");
        p = re5_fmt_hex32(buf, sizeof(buf), p, g_coop_state.save_data_ptr);
        p = re5_fmt_str(buf, sizeof(buf), p, " unlk=");
        p = re5_fmt_u32(buf, sizeof(buf), p, g_coop_state.unlock_count);
        (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
        re5_log_line(buf);
    }

    if (g_menu_state.open || g_coop_state.cfg.corner_hud) {
        surf_ok = fb_surface_begin(info, buf_id, &surf);
        if (surf_ok) {
            gcm_flush_and_wait(ctx_ea, &put_off, &get_off, &iters);
            rend.user = &surf;
            rend.fill_rect = fb_fill_rect;
            rend.draw_border = fb_draw_border;
            rend.draw_text = fb_draw_text;
            menu_render(&g_menu_state, &g_coop_state, info, &rend);
            fb_surface_flush(&surf);
        }
    }

    if (should_log_flip(n)) {
        char buf[196];
        size_t p = 0u;
        p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] flip ");
        p = re5_fmt_str(buf, sizeof(buf), p, tag);
        p = re5_fmt_str(buf, sizeof(buf), p, " n=");
        p = re5_fmt_u32(buf, sizeof(buf), p, n);
        p = re5_fmt_str(buf, sizeof(buf), p, " id=");
        p = re5_fmt_u32(buf, sizeof(buf), p, buf_id);
        p = re5_fmt_str(buf, sizeof(buf), p, " ok=");
        p = re5_fmt_u32(buf, sizeof(buf), p, (uint32_t)surf_ok);
        p = re5_fmt_str(buf, sizeof(buf), p, " pad=");
        p = re5_fmt_hex32(buf, sizeof(buf), p, g_coop_state.last_pad_raw);
        (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
        re5_log_line(buf);
    }
}

void c_on_gcm_get_config(uint32_t cfg_ea) {
    uint32_t local_base, io_base, local_size, io_size;
    char buf[160];
    size_t p = 0u;
    if (!g_initialized) {
        payload_on_boot();
    }
    if (cfg_ea < 0x00010000u || cfg_ea >= 0xF0000000u || (cfg_ea & 3u) != 0u) {
        return;
    }
    local_base = ea32_read32(cfg_ea + 0x00u);
    io_base    = ea32_read32(cfg_ea + 0x04u);
    local_size = ea32_read32(cfg_ea + 0x08u);
    io_size    = ea32_read32(cfg_ea + 0x0Cu);
    fb_info_record_config(&g_fb_info, local_base, io_base, local_size, io_size);

    p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] gcm_cfg local=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, local_base);
    p = re5_fmt_str(buf, sizeof(buf), p, " lsz=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, local_size);
    p = re5_fmt_str(buf, sizeof(buf), p, " io=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, io_base);
    p = re5_fmt_str(buf, sizeof(buf), p, " isz=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, io_size);
    (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
    re5_log_line(buf);
}

void c_on_gcm_set_disp_buf(uint32_t id, uint32_t offset, uint32_t pitch,
                           uint32_t width, uint32_t height) {
    if (!g_initialized) {
        payload_on_boot();
    }
    fb_info_record_display(&g_fb_info, id, offset, pitch, width, height);
    if (g_disp_log_count < 10u) {
        char buf[160];
        size_t p = 0u;
        g_disp_log_count += 1u;
        p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] gcm_disp id=");
        p = re5_fmt_u32(buf, sizeof(buf), p, id);
        p = re5_fmt_str(buf, sizeof(buf), p, " off=");
        p = re5_fmt_hex32(buf, sizeof(buf), p, offset);
        p = re5_fmt_str(buf, sizeof(buf), p, " pitch=");
        p = re5_fmt_u32(buf, sizeof(buf), p, pitch);
        p = re5_fmt_str(buf, sizeof(buf), p, " ");
        p = re5_fmt_u32(buf, sizeof(buf), p, width);
        p = re5_fmt_str(buf, sizeof(buf), p, "x");
        p = re5_fmt_u32(buf, sizeof(buf), p, height);
        (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
        re5_log_line(buf);
    }
}

void c_on_resc_set_src(uint32_t idx, uint32_t src_ea) {
    uint32_t fmt, pitch, width, height, offset;
    int changed = 0;
    if (!g_initialized) {
        payload_on_boot();
    }
    if (idx >= FB_MAX_SLOTS || src_ea < 0x00010000u || src_ea >= 0xF0000000u ||
        (src_ea & 3u) != 0u) {
        return;
    }
    /* CellRescSrc (BE32): int32 format, u32 pitch, u16 width, u16 height, u32 offset. */
    fmt    = ea32_read32(src_ea + 0x00u);
    pitch  = ea32_read32(src_ea + 0x04u);
    width  = (uint32_t)*ea32_ptr16(src_ea + 0x08u);
    height = (uint32_t)*ea32_ptr16(src_ea + 0x0Au);
    offset = ea32_read32(src_ea + 0x0Cu);
    if ((g_resc_active_mask & (1u << idx)) == 0u ||
        g_resc_fmt[idx] != fmt || g_resc_slots[idx].pitch != pitch ||
        g_resc_slots[idx].width != width || g_resc_slots[idx].height != height) {
        changed = 1;
    }
    g_resc_fmt[idx] = fmt;
    g_resc_slots[idx].offset = offset;
    g_resc_slots[idx].pitch = pitch;
    g_resc_slots[idx].width = width;
    g_resc_slots[idx].height = height;
    g_resc_active_mask |= (1u << idx);

    if (changed && g_resc_log_count < 10u) {
        char buf[160];
        size_t p = 0u;
        g_resc_log_count += 1u;
        p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] resc_src idx=");
        p = re5_fmt_u32(buf, sizeof(buf), p, idx);
        p = re5_fmt_str(buf, sizeof(buf), p, " fmt=");
        p = re5_fmt_u32(buf, sizeof(buf), p, fmt);
        p = re5_fmt_str(buf, sizeof(buf), p, " off=");
        p = re5_fmt_hex32(buf, sizeof(buf), p, offset);
        p = re5_fmt_str(buf, sizeof(buf), p, " pitch=");
        p = re5_fmt_u32(buf, sizeof(buf), p, pitch);
        p = re5_fmt_str(buf, sizeof(buf), p, " ");
        p = re5_fmt_u32(buf, sizeof(buf), p, width);
        p = re5_fmt_str(buf, sizeof(buf), p, "x");
        p = re5_fmt_u32(buf, sizeof(buf), p, height);
        (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
        re5_log_line(buf);
    }
}

void c_on_gcm_set_flip(uint32_t ctx_ea, uint32_t buf_id) {
    present_overlay("GCM", ctx_ea, buf_id, &g_fb_info);
}

void c_on_resc_convert_flip(uint32_t ctx_ea, uint32_t idx) {
    fb_info_t resc_info;
    uint32_t i;
    resc_info.local_base = g_fb_info.local_base;
    resc_info.local_size = g_fb_info.local_size;
    resc_info.io_base = g_fb_info.io_base;
    resc_info.io_size = g_fb_info.io_size;
    resc_info.config_calls = g_fb_info.config_calls;
    resc_info.disp_calls = g_fb_info.disp_calls;
    resc_info.flip_calls = g_fb_info.flip_calls;
    resc_info.pad_calls = g_fb_info.pad_calls;
    resc_info.last_buf_id = idx;
    resc_info.active_mask = 0u;
    for (i = 0u; i < FB_MAX_SLOTS; ++i) {
        if ((g_resc_active_mask & (1u << i)) != 0u && g_resc_fmt[i] == 0u) {
            resc_info.slots[i].offset = g_resc_slots[i].offset;
            resc_info.slots[i].pitch = g_resc_slots[i].pitch;
            resc_info.slots[i].width = g_resc_slots[i].width;
            resc_info.slots[i].height = g_resc_slots[i].height;
            resc_info.active_mask |= (1u << i);
        } else {
            resc_info.slots[i].offset = 0u;
            resc_info.slots[i].pitch = 0u;
            resc_info.slots[i].width = 0u;
            resc_info.slots[i].height = 0u;
        }
    }
    present_overlay("RESC", ctx_ea, idx, &resc_info);
}

void c_on_sfh_error(uint32_t stream_ea, uint32_t err_code, uint32_t lr_ea) {
    char buf[200];
    size_t p = 0u;
    uint32_t file_ea = 0u;
    if (!g_initialized) {
        payload_on_boot();
    }
    p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] sfh_err code=");
    p = re5_fmt_u32(buf, sizeof(buf), p, err_code);
    p = re5_fmt_str(buf, sizeof(buf), p, " lr=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, lr_ea);
    if (stream_ea >= 0x00010000u && stream_ea < 0xF0000000u && (stream_ea & 3u) == 0u) {
        file_ea = ea32_read32(stream_ea + 4u);
        if (file_ea >= 0x00010000u && file_ea < 0xF0000000u && (file_ea & 3u) == 0u) {
            uint32_t i;
            p = re5_fmt_str(buf, sizeof(buf), p, " path=");
            for (i = 0u; i < 96u && p + 2u < sizeof(buf); ++i) {
                uint8_t ch = *ea32_ptr8(file_ea + 40u + i);
                if (ch == 0u) {
                    break;
                }
                buf[p++] = (ch >= 32u && ch < 127u) ? (char)ch : '?';
            }
            buf[p] = '\0';
        }
    }
    (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
    re5_log_line(buf);
}

void c_on_oom(uint32_t kind, uint32_t alloc_ea, uint32_t req_sz, uint32_t lr_ea) {
    char buf[220];
    size_t p = 0u;
    uint32_t used = 0u;
    const char *tag = (kind == 1u) ? "HEAP" : (kind == 2u ? "POOL" : (kind == 3u ? "738" : (kind == 4u ? "660" : "RSX")));
    if (!g_initialized) {
        payload_on_boot();
    }
    if (g_diag_oom_cnt >= 64u) {
        return;
    }
    g_diag_oom_cnt += 1u;
    if (alloc_ea >= 0x00010000u && alloc_ea < 0xF0000000u && (alloc_ea & 3u) == 0u) {
        used = ea32_read32(alloc_ea + 4u);
    }
    p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] OOM-");
    p = re5_fmt_str(buf, sizeof(buf), p, tag);
    p = re5_fmt_str(buf, sizeof(buf), p, " n=");
    p = re5_fmt_u32(buf, sizeof(buf), p, g_fb_info.flip_calls);
    p = re5_fmt_str(buf, sizeof(buf), p, " a=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, alloc_ea);
    p = re5_fmt_str(buf, sizeof(buf), p, " used=");
    p = re5_fmt_u32(buf, sizeof(buf), p, used);
    p = re5_fmt_str(buf, sizeof(buf), p, " req=");
    p = re5_fmt_u32(buf, sizeof(buf), p, req_sz);
    p = re5_fmt_str(buf, sizeof(buf), p, " lr=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, lr_ea);
    p = re5_fmt_str(buf, sizeof(buf), p, " mem=");
    p = re5_fmt_u32(buf, sizeof(buf), p, diag_avail_kb());
    (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
    re5_log_line(buf);
}

void c_on_abort(uint32_t sp_ea, uint32_t lr_ea) {
    char buf[220];
    size_t p = 0u;
    uint32_t cur_sp = sp_ea, i;
    if (!g_initialized) {
        payload_on_boot();
    }
    p = re5_fmt_str(buf, sizeof(buf), p, "[DIAG] ABORT n=");
    p = re5_fmt_u32(buf, sizeof(buf), p, g_fb_info.flip_calls);
    p = re5_fmt_str(buf, sizeof(buf), p, " lr=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, lr_ea);
    p = re5_fmt_str(buf, sizeof(buf), p, " bt=");
    for (i = 0u; i < 6u; ++i) {
        if (cur_sp < 0xD0000000u || cur_sp >= 0xE0000000u || (cur_sp & 15u) != 0u) {
            break;
        }
        uint32_t next_sp = ea32_read32(cur_sp + 4u);
        uint32_t ret_lr = ea32_read32(cur_sp + 20u);
        if (i > 0u) {
            p = re5_fmt_str(buf, sizeof(buf), p, ",");
        }
        p = re5_fmt_hex32(buf, sizeof(buf), p, ret_lr);
        if (next_sp <= cur_sp) {
            break;
        }
        cur_sp = next_sp;
    }
    (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
    re5_log_line(buf);
}

void c_on_gcm_cb_err(uint32_t ret_code, uint32_t ctx_ea) {
    char buf[200];
    size_t p = 0u;
    uint32_t put = 0u, get = 0u;
    if (!g_initialized) {
        payload_on_boot();
    }
    diag_read_fifo(&put, &get);
    p = re5_fmt_str(buf, sizeof(buf), p, "[DIAG] GCM-CB-ERR n=");
    p = re5_fmt_u32(buf, sizeof(buf), p, g_fb_info.flip_calls);
    p = re5_fmt_str(buf, sizeof(buf), p, " ret=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, ret_code);
    p = re5_fmt_str(buf, sizeof(buf), p, " ctx=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, ctx_ea);
    p = re5_fmt_str(buf, sizeof(buf), p, " put=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, put);
    p = re5_fmt_str(buf, sizeof(buf), p, " get=");
    p = re5_fmt_hex32(buf, sizeof(buf), p, get);
    (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
    re5_log_line(buf);
}

void c_on_pad_get_data(uint32_t port_no, uint32_t pad_data_ea) {
    int32_t len;
    uint16_t d1, d2;
    uint32_t raw, norm;
    uint8_t prev_open;
    if (!g_initialized) {
        payload_on_boot();
    }
    g_fb_info.pad_calls += 1u;
    if (port_no >= 4u || pad_data_ea < 0x00010000u || pad_data_ea >= 0xF0000000u ||
        (pad_data_ea & 3u) != 0u) {
        return;
    }
    len = (int32_t)ea32_read32(pad_data_ea + 0x00u);
    if (len < 4) {
        return;
    }
    d1 = *ea32_ptr16(pad_data_ea + 0x08u);
    d2 = *ea32_ptr16(pad_data_ea + 0x0Au);
    raw = ((uint32_t)d1 << 16) | (uint32_t)d2;

    if ((g_pad_seen_mask & (1u << port_no)) == 0u) {
        char buf[128];
        size_t p = 0u;
        g_pad_seen_mask |= (1u << port_no);
        p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] pad port=");
        p = re5_fmt_u32(buf, sizeof(buf), p, port_no);
        p = re5_fmt_str(buf, sizeof(buf), p, " len=");
        p = re5_fmt_u32(buf, sizeof(buf), p, (uint32_t)len);
        p = re5_fmt_str(buf, sizeof(buf), p, " raw=");
        p = re5_fmt_hex32(buf, sizeof(buf), p, raw);
        (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
        re5_log_line(buf);
    }

    if (g_active_pad_port == 0xFFFFFFFFu) {
        g_active_pad_port = port_no;
    } else if (port_no != g_active_pad_port) {
        if (raw != 0u && g_coop_state.last_pad_raw == 0u && !g_menu_state.open) {
            g_active_pad_port = port_no;
        } else {
            return;
        }
    }

    g_coop_state.last_pad_raw = raw;
    norm = map_cell_pad(d1, d2);
    prev_open = g_menu_state.open;
    menu_update(&g_menu_state, &g_coop_state, norm);
    if (g_menu_state.open != prev_open) {
        char buf[96];
        size_t p = 0u;
        p = re5_fmt_str(buf, sizeof(buf), p, "[RE5-MOD] menu open=");
        p = re5_fmt_u32(buf, sizeof(buf), p, g_menu_state.open);
        p = re5_fmt_str(buf, sizeof(buf), p, " port=");
        p = re5_fmt_u32(buf, sizeof(buf), p, port_no);
        p = re5_fmt_str(buf, sizeof(buf), p, " raw=");
        p = re5_fmt_hex32(buf, sizeof(buf), p, raw);
        (void)re5_fmt_str(buf, sizeof(buf), p, "\n");
        re5_log_line(buf);
    }

    if (g_menu_state.swallow_game_input) {
        *ea32_ptr16(pad_data_ea + 0x08u) = 0u;
        *ea32_ptr16(pad_data_ea + 0x0Au) = 0u;
        if (len >= 8) {
            *ea32_ptr16(pad_data_ea + 0x0Cu) = 0x0080u;
            *ea32_ptr16(pad_data_ea + 0x0Eu) = 0x0080u;
            *ea32_ptr16(pad_data_ea + 0x10u) = 0x0080u;
            *ea32_ptr16(pad_data_ea + 0x12u) = 0x0080u;
        }
    }
}

void *payload_keep_refs(void) {
    return (void *)((uintptr_t)&g_coop_state + (uintptr_t)&g_menu_state +
                    (uintptr_t)&g_fb_info + (uintptr_t)&g_runtime_syms);
}

__asm__(
    ".section .payload_header, \"a\", @progbits\n"
    ".align 4\n"
    ".globl g_payload_header\n"
    "g_payload_header:\n"
    "  .long 0x52453534\n"
    "  .long 0x00020000\n"
    "  .long 0x00000001\n"
    "  .long 48\n"
    "  .long g_coop_state\n"
    "  .long g_menu_state\n"
    "  .long g_runtime_syms\n"
    "  .long g_fb_info\n"
    "  .long g_cheat_flags\n"
    "  .long g_coop_state + 68\n"
    "  .long 28\n"
    "  .long 128\n"
    ".previous\n"
);

_Static_assert(offsetof(coop4_state_t, cfg) == 68u, "update cfg_ea offset in g_payload_header");
_Static_assert(sizeof(coop4_config_t) == 28u, "update cfg_size in g_payload_header");
_Static_assert(sizeof(re5_runtime_syms_t) == 128u, "update syms_size in g_payload_header");
_Static_assert(sizeof(payload_header_t) == 48u, "payload_header_t size mismatch");

uint32_t payload_on_query_max_slots(uint32_t vanilla_max) {
    if (!g_initialized) {
        return vanilla_max;
    }
    return coop4_resolve_max_slots(&g_coop_state, vanilla_max);
}

coop4_state_t *const g_coop_state_export = &g_coop_state;
menu_state_t *const g_menu_state_export = &g_menu_state;
fb_info_t *const g_fb_info_export = &g_fb_info;
