#include "menu.h"

static const char *const k_page_titles[MENU_PAGE_COUNT] = {
    "PLAYER",
    "UNLOCKS",
    "STAGE",
    "ENEMIES",
    "CO-OP 4P",
    "DIAG"
};

static const uint8_t k_page_counts[MENU_PAGE_COUNT] = {
    9u,  /* PLAYER */
    9u,  /* UNLOCKS */
    10u, /* STAGE */
    8u,  /* ENEMIES */
    7u,  /* CO-OP 4P */
    4u   /* DIAG */
};

static const char *const k_death_labels[COOP4_DEATH_RULE_COUNT] = {
    "REVIVE",
    "RESPAWN",
    "GAMEOVER"
};

static const char *const k_trace_labels[COOP4_TRACE_LEVEL_COUNT] = {
    "OFF",
    "ERRORS",
    "SLOTS",
    "VERBOSE"
};

static size_t append_str(char *dst, size_t cap, size_t pos, const char *src) {
    while (*src != '\0' && pos + 1u < cap) {
        dst[pos++] = *src++;
    }
    if (cap > 0u) {
        dst[pos] = '\0';
    }
    return pos;
}

static size_t append_u32(char *dst, size_t cap, size_t pos, uint32_t val) {
    char tmp[12];
    size_t n = 0u;
    if (val == 0u) {
        return append_str(dst, cap, pos, "0");
    }
    while (val > 0u && n < sizeof(tmp)) {
        tmp[n++] = (char)('0' + (val % 10u));
        val /= 10u;
    }
    while (n > 0u && pos + 1u < cap) {
        dst[pos++] = tmp[--n];
    }
    if (cap > 0u) {
        dst[pos] = '\0';
    }
    return pos;
}

static size_t append_hex32(char *dst, size_t cap, size_t pos, uint32_t val) {
    static const char hex[] = "0123456789ABCDEF";
    int shift = 28;
    pos = append_str(dst, cap, pos, "0x");
    while (shift >= 0 && pos + 1u < cap) {
        dst[pos++] = hex[(val >> shift) & 0xFu];
        shift -= 4;
    }
    if (cap > 0u) {
        dst[pos] = '\0';
    }
    return pos;
}

static uint8_t step_u8_wrap(uint8_t cur, uint8_t min_v, uint8_t max_v, int dir) {
    if (dir < 0) {
        return (cur <= min_v) ? max_v : (uint8_t)(cur - 1u);
    }
    return (cur >= max_v) ? min_v : (uint8_t)(cur + 1u);
}

void menu_init(menu_state_t *menu) {
    menu->open = 0u;
    menu->page = MENU_PAGE_PLAYER;
    menu->cursor = 0u;
    menu->swallow_game_input = 0u;
    menu->prev_buttons = 0u;
    menu->hold_ticks = 0u;
}

static void apply_item(coop4_state_t *coop, uint8_t page, uint8_t row, int dir, int step_big, bool confirm) {
    coop4_config_t *c = &coop->cfg;
    bool toggle = confirm || dir != 0;
    int d = dir ? dir : 1;

    switch (page) {
        case MENU_PAGE_PLAYER:
            switch (row) {
                case 0: if (toggle) c->god_mode ^= 1u; break;
                case 1: if (toggle) c->invincible ^= 1u; break;
                case 2: if (toggle) c->infinite_ammo ^= 1u; break;
                case 3: if (toggle) c->one_hit_kill ^= 1u; break;
                case 4: if (toggle) c->move_speed_idx = step_u8_wrap(c->move_speed_idx, 0u, MOVE_SPEED_COUNT - 1u, d); break;
                case 5: if (toggle) c->vehicle_god ^= 1u; break;
                case 6: if (toggle) c->game_speed_idx = step_u8_wrap(c->game_speed_idx, 0u, GAME_SPEED_COUNT - 1u, d); break;
                case 7: if (confirm) coop4_queue_action(coop, COOP4_ACT_REVIVE_ALL); break;
                case 8: if (confirm) coop4_queue_action(coop, COOP4_ACT_WARP_ALL_TO_HOST); break;
                default: break;
            }
            break;

        case MENU_PAGE_UNLOCKS:
            switch (row) {
                case 0:
                    if (toggle) {
                        c->unlock_all_auto ^= 1u;
                        if (c->unlock_all_auto) {
                            coop->unlocked_save_ptr = EA32_NULL; /* re-apply cleanly on next tick */
                        }
                    }
                    break;
                case 1: if (toggle) c->max_money_on_use ^= 1u; break;
                case 2: if (toggle) c->max_points_on_use ^= 1u; break;
                case 3: if (confirm) coop4_queue_action(coop, COOP4_ACT_UNLOCK_ALL); break;
                case 4: if (confirm) coop4_queue_action(coop, COOP4_ACT_MAX_GOLD); break;
                case 5: if (confirm) coop4_queue_action(coop, COOP4_ACT_MAX_POINTS); break;
                case 6: if (confirm) coop4_queue_action(coop, COOP4_ACT_UNLOCK_CHAPTERS); break;
                case 7: if (confirm) coop4_queue_action(coop, COOP4_ACT_UNLOCK_BONUS); break;
                case 8: if (confirm) coop4_queue_action(coop, COOP4_ACT_UNLOCK_SRANKS); break;
                default: break;
            }
            break;

        case MENU_PAGE_STAGE:
            switch (row) {
                case 0:
                    if (toggle) {
                        c->stage_preset_idx = step_u8_wrap(c->stage_preset_idx, 0u, STAGE_PRESET_COUNT - 1u, d);
                        c->target_stage_id = g_stage_presets[c->stage_preset_idx].stage_id;
                        c->target_pos_id = g_stage_presets[c->stage_preset_idx].pos_id;
                    }
                    break;
                case 1:
                    if (dir != 0) {
                        int32_t delta = dir * (step_big ? 10 : 1);
                        int32_t next = (int32_t)c->target_stage_id + delta;
                        if (next < 0) next = 799;
                        if (next > 799) next = 0;
                        c->target_stage_id = (uint16_t)next;
                    }
                    break;
                case 2:
                    if (toggle) c->target_pos_id = step_u8_wrap(c->target_pos_id, 0u, 15u, d);
                    break;
                case 3: if (confirm) coop4_queue_action(coop, COOP4_ACT_JUMP_STAGE); break;
                case 4: if (confirm) coop4_queue_action(coop, COOP4_ACT_RESTART_CHECKPOINT); break;
                case 5: if (confirm) coop4_queue_action(coop, COOP4_ACT_ADVANCE_PROGRESS); break;
                case 6: if (confirm) coop4_queue_action(coop, COOP4_ACT_FORCE_TRIGGER); break;
                case 7: if (confirm) coop4_queue_action(coop, COOP4_ACT_SKIP_CUTSCENE); break;
                case 8: if (confirm) coop4_queue_action(coop, COOP4_ACT_SAVE_BOOKMARK); break;
                case 9: if (confirm) coop4_queue_action(coop, COOP4_ACT_LOAD_BOOKMARK); break;
                default: break;
            }
            break;

        case MENU_PAGE_ENEMIES:
            switch (row) {
                case 0: if (toggle) c->merc_freeze_combo ^= 1u; break;
                case 1: if (toggle) c->merc_freeze_kills ^= 1u; break;
                case 2: if (toggle) c->freeze_ai ^= 1u; break;
                case 3: if (toggle) c->force_enemy_idle ^= 1u; break;
                case 4: if (toggle) c->inspect_enemy_idx = step_u8_wrap(c->inspect_enemy_idx, 0u, INSPECT_ENEMY_COUNT - 1u, d); break;
                case 5: if (toggle) c->inspect_variant = step_u8_wrap(c->inspect_variant, 0u, 15u, d); break;
                case 6: if (confirm) coop4_queue_action(coop, COOP4_ACT_SPAWN_ENEMY); break;
                case 7: if (confirm) coop4_queue_action(coop, COOP4_ACT_KILL_ENEMIES); break;
                default: break;
            }
            break;

        case MENU_PAGE_COOP:
            switch (row) {
                case 0: if (toggle) c->enabled ^= 1u; break;
                case 1: if (toggle) c->max_slots = step_u8_wrap(c->max_slots, 2u, 4u, d); break;
                case 2: if (toggle) c->allow_campaign_join ^= 1u; break;
                case 3: if (toggle) c->protect_npc_slot2 ^= 1u; break;
                case 4: if (toggle) c->death_rule = step_u8_wrap(c->death_rule, 0u, COOP4_DEATH_RULE_COUNT - 1u, d); break;
                case 5: if (confirm) coop4_queue_action(coop, COOP4_ACT_RESYNC_ROOM); break;
                case 6: if (confirm) coop4_queue_action(coop, COOP4_ACT_DUMP_SESSION); break;
                default: break;
            }
            break;

        case MENU_PAGE_DIAG:
            switch (row) {
                case 0: if (toggle) c->corner_hud ^= 1u; break;
                case 1: if (toggle) c->trace_level = step_u8_wrap(c->trace_level, 0u, COOP4_TRACE_LEVEL_COUNT - 1u, d); break;
                case 2: if (toggle) c->allow_swallow_input ^= 1u; break;
                case 3: if (confirm) coop4_queue_action(coop, COOP4_ACT_CLEAR_ERROR); break;
                default: break;
            }
            break;

        default:
            break;
    }

    coop4_sync_cheat_flags(coop);
}

void menu_update(menu_state_t *menu, coop4_state_t *coop, uint32_t buttons) {
    uint32_t pressed = buttons & ~menu->prev_buttons;
    uint32_t repeat = 0u;
    uint32_t nav_mask = PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT;
    uint8_t count;
    int dir = 0;
    int step_big = (buttons & PAD_R2) != 0u;
    bool confirm;

    menu->prev_buttons = buttons;

    if (((buttons & MENU_TOGGLE_HOLD) && (pressed & MENU_TOGGLE_TRIGGER)) ||
        ((buttons & MENU_TOGGLE_TRIGGER) && (pressed & MENU_TOGGLE_HOLD))) {
        menu->open ^= 1u;
        menu->hold_ticks = 0u;
        menu->swallow_game_input = (menu->open && coop->cfg.allow_swallow_input) ? 1u : 0u;
        return;
    }

    menu->swallow_game_input = (menu->open && coop->cfg.allow_swallow_input) ? 1u : 0u;
    if (!menu->open) {
        menu->hold_ticks = 0u;
        return;
    }

    if ((buttons & nav_mask) != 0u) {
        menu->hold_ticks += 1u;
        if (menu->hold_ticks > 18u && (menu->hold_ticks % 4u) == 0u) {
            repeat = buttons & nav_mask;
        }
    } else {
        menu->hold_ticks = 0u;
    }

    if (pressed & PAD_CIRCLE) {
        menu->open = 0u;
        menu->swallow_game_input = 0u;
        return;
    }

    if (pressed & PAD_L1) {
        menu->page = step_u8_wrap(menu->page, 0u, MENU_PAGE_COUNT - 1u, -1);
        menu->cursor = 0u;
    } else if (pressed & PAD_R1) {
        menu->page = step_u8_wrap(menu->page, 0u, MENU_PAGE_COUNT - 1u, 1);
        menu->cursor = 0u;
    }

    count = k_page_counts[menu->page % MENU_PAGE_COUNT];
    if ((pressed | repeat) & PAD_UP) {
        menu->cursor = step_u8_wrap(menu->cursor, 0u, (uint8_t)(count - 1u), -1);
    } else if ((pressed | repeat) & PAD_DOWN) {
        menu->cursor = step_u8_wrap(menu->cursor, 0u, (uint8_t)(count - 1u), 1);
    }

    if ((pressed | repeat) & PAD_LEFT) dir = -1;
    if ((pressed | repeat) & PAD_RIGHT) dir = 1;
    confirm = (pressed & PAD_CROSS) != 0u;
    if (dir != 0 || confirm) {
        apply_item(coop, menu->page, menu->cursor, dir, step_big, confirm);
    }
}

static void format_row(const coop4_state_t *coop, uint8_t page, uint8_t row,
                       char *out, size_t cap, uint32_t *val_accent) {
    const coop4_config_t *c = &coop->cfg;
    const re5_runtime_syms_t *sym = &g_runtime_syms;
    size_t p = 0u;
    const char *tail = NULL;
    *val_accent = 0u;

    switch (page) {
        case MENU_PAGE_PLAYER:
            switch (row) {
                case 0: p = append_str(out, cap, p, "God Mode (Inf HP):     "); tail = c->god_mode ? "ON" : "OFF"; *val_accent = c->god_mode; break;
                case 1: p = append_str(out, cap, p, "Invincible (No Hit):   "); tail = c->invincible ? "ON" : "OFF"; *val_accent = c->invincible; break;
                case 2: p = append_str(out, cap, p, "Infinite Ammo / Clip:  "); tail = c->infinite_ammo ? "ON" : "OFF"; *val_accent = c->infinite_ammo; break;
                case 3: p = append_str(out, cap, p, "One-Hit Kill:          "); tail = c->one_hit_kill ? "ON" : "OFF"; *val_accent = c->one_hit_kill; break;
                case 4: p = append_str(out, cap, p, "Move Speed:            "); tail = g_move_speed_labels[c->move_speed_idx % MOVE_SPEED_COUNT]; *val_accent = (c->move_speed_idx > 0u); break;
                case 5: p = append_str(out, cap, p, "Vehicle Max Health:    "); tail = c->vehicle_god ? "ON" : "OFF"; *val_accent = c->vehicle_god; break;
                case 6: p = append_str(out, cap, p, "Game Speed (Slow-Mo):  "); tail = g_game_speed_labels[c->game_speed_idx % GAME_SPEED_COUNT]; *val_accent = (c->game_speed_idx != 3u); break;
                case 7: p = append_str(out, cap, p, "[Run] Heal P1 "); tail = ea32_is_valid_rw16(sym->p1_hp_ea) ? "[READY]" : "[TBD]"; break;
                case 8: p = append_str(out, cap, p, "[Run] Warp Partner->P1 "); tail = (ea32_is_valid_rw(sym->p1_pos_ea) && ea32_is_valid_rw(sym->p2_pos_ea)) ? "[READY]" : "[TBD]"; break;
                default: break;
            }
            break;

        case MENU_PAGE_UNLOCKS:
            switch (row) {
                case 0: p = append_str(out, cap, p, "Auto Unlock All:       "); tail = c->unlock_all_auto ? "ON" : "OFF"; *val_accent = c->unlock_all_auto; break;
                case 1: p = append_str(out, cap, p, "Max Gold On Use:       "); tail = c->max_money_on_use ? "ON" : "OFF"; *val_accent = c->max_money_on_use; break;
                case 2: p = append_str(out, cap, p, "Max Points On Gain:    "); tail = c->max_points_on_use ? "ON" : "OFF"; *val_accent = c->max_points_on_use; break;
                case 3: p = append_str(out, cap, p, "[Run] Unlock Everything Now"); break;
                case 4: p = append_str(out, cap, p, "[Run] Max Gold (9,999,999)"); break;
                case 5: p = append_str(out, cap, p, "[Run] Max Points (9,999,999)"); break;
                case 6: p = append_str(out, cap, p, "[Run] All Chapters + Pro + DLC"); break;
                case 7: p = append_str(out, cap, p, "[Run] Bonus / Shop / Figs"); break;
                case 8: p = append_str(out, cap, p, "[Run] All 64 S-Rank Medals"); break;
                default: break;
            }
            break;

        case MENU_PAGE_STAGE:
            switch (row) {
                case 0: p = append_str(out, cap, p, "Preset: "); tail = g_stage_presets[c->stage_preset_idx % STAGE_PRESET_COUNT].label; break;
                case 1: p = append_str(out, cap, p, "Stage ID (R2=x10):     s"); p = append_u32(out, cap, p, c->target_stage_id); break;
                case 2: p = append_str(out, cap, p, "Spawn Pos ID:          "); p = append_u32(out, cap, p, c->target_pos_id); break;
                case 3: p = append_str(out, cap, p, "[Run] Jump to Stage    "); tail = ea32_is_valid_rw(sym->next_stage_ea) ? "[READY]" : "[TBD]"; break;
                case 4: p = append_str(out, cap, p, "[Run] Restart Checkpt  "); tail = ea32_is_valid_rw(sym->checkpoint_flag_ea) ? "[READY]" : "[TBD]"; break;
                case 5: p = append_str(out, cap, p, "[Run] Advance Progress "); tail = ea32_is_valid_rw(sym->progress_flag_ea) ? "[READY]" : "[TBD]"; break;
                case 6: p = append_str(out, cap, p, "[Run] Force Event/Door "); tail = ea32_is_valid_rw(sym->event_trigger_ea) ? "[READY]" : "[TBD]"; break;
                case 7: p = append_str(out, cap, p, "[Run] Skip Cutscene    "); tail = ea32_is_valid_rw(sym->cutscene_skip_ea) ? "[READY]" : "[TBD]"; break;
                case 8: p = append_str(out, cap, p, "[Run] Save XYZ Mark    "); tail = ea32_is_valid_rw(sym->p1_pos_ea) ? "[READY]" : "[TBD]"; break;
                case 9: p = append_str(out, cap, p, "[Run] Teleport Mark    "); tail = coop->bookmark_valid ? "[SAVED]" : "[EMPTY]"; break;
                default: break;
            }
            break;

        case MENU_PAGE_ENEMIES:
            switch (row) {
                case 0: p = append_str(out, cap, p, "Merc Freeze Combo:     "); tail = c->merc_freeze_combo ? "ON" : "OFF"; *val_accent = c->merc_freeze_combo; break;
                case 1: p = append_str(out, cap, p, "Merc Endless (No Cap): "); tail = c->merc_freeze_kills ? "ON" : "OFF"; *val_accent = c->merc_freeze_kills; break;
                case 2: p = append_str(out, cap, p, "Freeze AI [TBD]:       "); tail = c->freeze_ai ? "ON" : "OFF"; *val_accent = c->freeze_ai; break;
                case 3: p = append_str(out, cap, p, "Force Idle [TBD]:      "); tail = c->force_enemy_idle ? "ON" : "OFF"; *val_accent = c->force_enemy_idle; break;
                case 4: p = append_str(out, cap, p, "Enemy: "); tail = g_inspect_enemy_labels[c->inspect_enemy_idx % INSPECT_ENEMY_COUNT]; break;
                case 5: p = append_str(out, cap, p, "Variant Group:         "); p = append_u32(out, cap, p, c->inspect_variant); break;
                case 6: p = append_str(out, cap, p, "[Run] Spawn Enemy      "); tail = ea32_is_valid_rw(sym->spawn_enemy_trig_ea) ? "[READY]" : "[TBD]"; break;
                case 7: p = append_str(out, cap, p, "[Run] Kill Nearby      "); tail = ea32_is_valid_rw(sym->kill_enemies_flag_ea) ? "[READY]" : "[TBD]"; break;
                default: break;
            }
            break;

        case MENU_PAGE_COOP:
            switch (row) {
                case 0: p = append_str(out, cap, p, "Enable 4P Mod:         "); tail = c->enabled ? "ON" : "OFF"; *val_accent = c->enabled; break;
                case 1: p = append_str(out, cap, p, "Max Player Slots:      "); p = append_u32(out, cap, p, c->max_slots); break;
                case 2: p = append_str(out, cap, p, "Campaign Joins:        "); tail = c->allow_campaign_join ? "ON" : "OFF"; *val_accent = c->allow_campaign_join; break;
                case 3: p = append_str(out, cap, p, "Protect NPC Slot 2:    "); tail = c->protect_npc_slot2 ? "ON" : "OFF"; *val_accent = c->protect_npc_slot2; break;
                case 4: p = append_str(out, cap, p, "P3/P4 Death Rule:      "); tail = k_death_labels[c->death_rule % COOP4_DEATH_RULE_COUNT]; break;
                case 5: p = append_str(out, cap, p, "[Run] Resync Room      [TBD]"); break;
                case 6: p = append_str(out, cap, p, "[Run] Dump Session TTY"); break;
                default: break;
            }
            break;

        case MENU_PAGE_DIAG:
            switch (row) {
                case 0: p = append_str(out, cap, p, "Corner Status HUD:     "); tail = c->corner_hud ? "ON" : "OFF"; *val_accent = c->corner_hud; break;
                case 1: p = append_str(out, cap, p, "Trace Level:           "); tail = k_trace_labels[c->trace_level % COOP4_TRACE_LEVEL_COUNT]; break;
                case 2: p = append_str(out, cap, p, "Block Game Pad Open:   "); tail = c->allow_swallow_input ? "ON" : "OFF"; *val_accent = c->allow_swallow_input; break;
                case 3: p = append_str(out, cap, p, "[Run] Clear Last Error"); break;
                default: break;
            }
            break;

        default:
            break;
    }

    if (tail != NULL) {
        (void)append_str(out, cap, p, tail);
    }
}

static const char *err_tag(uint32_t err) {
    if (err == COOP4_ERR_OK) return "OK";
    if (err == COOP4_ERR_UNBOUND_HOOK) return "HOOK NOT YET BOUND (TBD)";
    if (err == COOP4_ERR_NO_SAVE_PTR) return "OPEN PLAY/BONUS MENU FIRST";
    if (err == COOP4_ERR_NO_BOOKMARK) return "NO BOOKMARK SAVED";
    return "ERR";
}

void menu_render(const menu_state_t *menu, const coop4_state_t *coop,
                 const fb_info_t *fb, const menu_renderer_t *r) {
    char line[96];
    const int32_t px = 20;
    const int32_t py = 32;
    const int32_t pw = 296;
    const int32_t row_h = 12;
    uint8_t count;
    int32_t ph;
    uint8_t i;

    if (r == NULL || r->draw_text == NULL) {
        return;
    }

    if (coop->cfg.corner_hud) {
        size_t p = 0u;
        p = append_str(line, sizeof(line), p, "RE5 MOD v2 [L1+R3]");
        if (coop->cfg.god_mode) p = append_str(line, sizeof(line), p, " GOD");
        if (coop->cfg.invincible) p = append_str(line, sizeof(line), p, " INV");
        if (coop->cfg.infinite_ammo) p = append_str(line, sizeof(line), p, " INF");
        if (coop->cfg.one_hit_kill) p = append_str(line, sizeof(line), p, " OHK");
        if (coop->unlock_count > 0u) p = append_str(line, sizeof(line), p, " UNLK");
        if (r->fill_rect != NULL) {
            r->fill_rect(r->user, 20, 14, (int32_t)p * 6 + 8, 12, 0x0B0F18FFu);
        }
        if (r->draw_border != NULL) {
            r->draw_border(r->user, 20, 14, (int32_t)p * 6 + 8, 12, 1, 0xE5A93CFFu);
        }
        r->draw_text(r->user, 24, 16, 0xF2D16BFFu, line);
    }

    if (!menu->open) {
        return;
    }

    count = k_page_counts[menu->page % MENU_PAGE_COUNT];
    ph = 24 + (int32_t)count * row_h + 38;

    if (r->fill_rect != NULL) {
        r->fill_rect(r->user, px, py, pw, ph, 0x0A0E16DCu);
        r->fill_rect(r->user, px, py, pw, 17, 0x1F2C44F0u);
    }
    if (r->draw_border != NULL) {
        r->draw_border(r->user, px, py, pw, ph, 1, 0xE5A93CFFu);
    }

    {
        size_t hp = 0u;
        hp = append_str(line, sizeof(line), hp, "<L1> ");
        hp = append_u32(line, sizeof(line), hp, (uint32_t)menu->page + 1u);
        hp = append_str(line, sizeof(line), hp, "/");
        hp = append_u32(line, sizeof(line), hp, MENU_PAGE_COUNT);
        hp = append_str(line, sizeof(line), hp, " ");
        hp = append_str(line, sizeof(line), hp, k_page_titles[menu->page % MENU_PAGE_COUNT]);
        (void)append_str(line, sizeof(line), hp, " <R1>   [O] Close");
        r->draw_text(r->user, px + 8, py + 5, 0xFFD966FFu, line);
    }

    for (i = 0u; i < count; ++i) {
        char body[80];
        uint32_t accent = 0u;
        int32_t ry = py + 22 + (int32_t)i * row_h;
        size_t rp = 0u;
        uint32_t col;
        body[0] = '\0';
        format_row(coop, menu->page, i, body, sizeof(body), &accent);
        if (i == menu->cursor && r->fill_rect != NULL) {
            r->fill_rect(r->user, px + 4, ry - 2, pw - 8, row_h - 1, 0x2F5A46D8u);
        }
        rp = append_str(line, sizeof(line), rp, (i == menu->cursor) ? "> " : "  ");
        (void)append_str(line, sizeof(line), rp, body);
        col = (i == menu->cursor) ? 0x7CFFB2FFu : (accent ? 0xFFE680FFu : 0xE8EEF5FFu);
        r->draw_text(r->user, px + 8, ry, col, line);
    }

    /* Compact telemetry footer */
    {
        int32_t fy = py + 25 + (int32_t)count * row_h;
        size_t p = 0u;
        if (r->fill_rect != NULL) {
            r->fill_rect(r->user, px + 4, fy - 2, pw - 8, 1, 0x4A5B78FFu);
        }
        p = append_str(line, sizeof(line), p, "SAVE:");
        p = append_hex32(line, sizeof(line), p, coop->save_data_ptr);
        p = append_str(line, sizeof(line), p, (coop->unlock_count > 0u) ? " [OK]" : " [WAIT]");
        p = append_str(line, sizeof(line), p, " F:");
        (void)append_u32(line, sizeof(line), p, coop->frame_counter);
        r->draw_text(r->user, px + 8, fy + 2, 0x9FB6D4FFu, line);

        p = 0u;
        if (fb != NULL && fb->last_buf_id < FB_MAX_SLOTS) {
            const fb_slot_t *sl = &fb->slots[fb->last_buf_id];
            p = append_str(line, sizeof(line), p, "FB:");
            p = append_u32(line, sizeof(line), p, sl->width);
            p = append_str(line, sizeof(line), p, "x");
            p = append_u32(line, sizeof(line), p, sl->height);
            p = append_str(line, sizeof(line), p, " PAD:");
            (void)append_hex32(line, sizeof(line), p, coop->last_pad_raw);
        }
        r->draw_text(r->user, px + 8, fy + 12, 0x9FB6D4FFu, line);

        p = 0u;
        p = append_str(line, sizeof(line), p, "ST: ");
        (void)append_str(line, sizeof(line), p, err_tag(coop->last_error));
        r->draw_text(r->user, px + 8, fy + 22,
                     (coop->last_error == COOP4_ERR_OK) ? 0x80F0A8FFu : 0xFF8A80FFu,
                     line);
    }
}
