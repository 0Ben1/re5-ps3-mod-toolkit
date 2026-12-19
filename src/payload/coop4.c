#include "coop4.h"
#include "log.h"

volatile uint8_t g_cheat_flags[CHEAT_FLAG_COUNT] = {
    [CHEAT_UNLOCK_ALL_AUTO] = 1u
};
volatile uint32_t g_captured_save_ea = EA32_NULL;
volatile uint32_t g_captured_player_ea = EA32_NULL;

re5_runtime_syms_t g_runtime_syms = {
    .target_id = RE5_TARGET,
    .toc_base = RE5_INIT_TOC_BASE,
    .game_speed_f32_ea = RE5_INIT_GAME_SPEED_EA,
    .stage_id_ea = EA32_NULL,
    .next_stage_ea = EA32_NULL,
    .stage_pos_ea = EA32_NULL,
    .stage_jump_flag_ea = EA32_NULL,
    .checkpoint_flag_ea = EA32_NULL,
    .progress_flag_ea = EA32_NULL,
    .event_trigger_ea = EA32_NULL,
    .cutscene_skip_ea = EA32_NULL,
    .p1_hp_ea = EA32_NULL,
    .p1_max_hp_ea = EA32_NULL,
    .p1_pos_ea = EA32_NULL,
    .p2_pos_ea = EA32_NULL,
    .enemy_ai_flag_ea = EA32_NULL,
    .enemy_idle_flag_ea = EA32_NULL,
    .kill_enemies_flag_ea = EA32_NULL,
    .spawn_enemy_id_ea = EA32_NULL,
    .spawn_enemy_var_ea = EA32_NULL,
    .spawn_enemy_trig_ea = EA32_NULL,
    .hook_pad_read = RE5_INIT_HOOK_PAD_READ,
    .hook_gcm_config = RE5_INIT_HOOK_GCM_CONFIG,
    .hook_gcm_flip = RE5_INIT_HOOK_GCM_FLIP,
    .hook_save_capture = RE5_INIT_HOOK_SAVE_CAPTURE,
    .hook_lobby_max_slots = EA32_NULL,
    .hook_player_spawn = EA32_NULL,
    .hook_join_validate = EA32_NULL,
    .stage_jump_trigger_val = 1u,
    .checkpoint_trigger_val = 1u,
    .event_trigger_val = 1u,
    .cutscene_skip_val = 1u,
};

/* All stage IDs verified present in BLES00816 nativePS3/Image/Archive/s*.arc. */
const stage_preset_t g_stage_presets[STAGE_PRESET_COUNT] = {
    { 100u, 0u, 0u, "s100 1-1 Town (uEm10/11)" },
    { 102u, 0u, 0u, "s102 1-1 Assembly (uEm21)" },
    { 104u, 0u, 0u, "s104 1-2 Urban (uEm13)" },
    { 107u, 0u, 0u, "s107 2-1 Storage/Port" },
    { 114u, 0u, 0u, "s114 2-2 Train Yard" },
    { 200u, 0u, 0u, "s200 3-1 Marsh (uEm12)" },
    { 205u, 0u, 0u, "s205 3-2 Execution" },
    { 300u, 0u, 0u, "s300 4-1 Caves" },
    { 400u, 0u, 0u, "s400 5-1 Garden" },
    { 406u, 0u, 0u, "s406 5-2 Facility (uEm14)" },
    { 500u, 0u, 0u, "s500 6-1 Ship (uEm23)" },
    { 503u, 0u, 0u, "s503 6-2 Main Deck" },
    { 506u, 0u, 0u, "s506 6-3 Volcano" },
    { 700u, 0u, 0u, "s700 Lost in Nightmares" },
};

const char *const g_game_speed_labels[GAME_SPEED_COUNT] = {
    "0.25X", "0.50X", "0.75X", "1.00X", "1.50X", "2.00X", "3.00X"
};

const uint32_t g_game_speed_bits[GAME_SPEED_COUNT] = {
    0x3E800000u, /* 0.25f */
    0x3F000000u, /* 0.50f */
    0x3F400000u, /* 0.75f */
    0x3F800000u, /* 1.00f */
    0x3FC00000u, /* 1.50f */
    0x40000000u, /* 2.00f */
    0x40400000u, /* 3.00f */
};

const char *const g_move_speed_labels[MOVE_SPEED_COUNT] = {
    "1X", "2X", "4X"
};

const char *const g_inspect_enemy_labels[INSPECT_ENEMY_COUNT] = {
    "uEm10 Town Male",
    "uEm11 Town Female",
    "uEm12 Wetlands",
    "uEm13 Big Man",
    "uEm14 Military",
    "uEm21 Agitator",
    "uEm23 Gatling"
};

const uint16_t g_inspect_enemy_ids[INSPECT_ENEMY_COUNT] = {
    0x10u, 0x11u, 0x12u, 0x13u, 0x14u, 0x21u, 0x23u
};

static void log_msg(const coop4_state_t *st, uint8_t level, const char *msg, uint32_t len) {
    if (st->cfg.trace_level >= level) {
        re5_log_raw(msg, len);
    }
}

/* Unlock helpers operating on the live captured cSaveData* (see docs/OFFSETS.md). */
static void save_unlock_chapters(ea32_t save) {
    uint32_t i;
    /* Main chapters 1-1..6-3 (bits 0..15) across Amateur, Normal, Veteran, Professional. */
    for (i = 0u; i < 4u; ++i) {
        ea32_t ea = save + 0x0100u + i * 4u;
        ea32_write32(ea, ea32_read32(ea) | 0x0000FFFFu);
    }
    /* Gold Edition Extra Episodes (Lost in Nightmares, Desperate Escape), all 4 difficulties. */
    ea32_write32(save + 0x3F38u, ea32_read32(save + 0x3F38u) | 0x0000000Fu);
    ea32_write32(save + 0x3F3Cu, ea32_read32(save + 0x3F3Cu) | 0x0000000Fu);
}

static void save_unlock_bonus_and_shop(ea32_t save) {
    /* Files (+0x7A u16) and main-game figurines (+0x7C u32, +0x82 u16). */
    *ea32_ptr16(save + 0x007Au) = 0xFFFFu;
    ea32_write32(save + 0x007Cu, 0xFFFFFFFFu);
    *ea32_ptr16(save + 0x0082u) = 0xFFFFu;
    /* Cutscenes (+0x84..+0x8B). */
    ea32_write32(save + 0x0084u, 0xFFFFFFFFu);
    ea32_write32(save + 0x0088u, 0xFFFFFFFFu);
    /* Shop items and upgrades (+0x8C..+0x93). */
    ea32_write32(save + 0x008Cu, 0xFFFFFFFFu);
    ea32_write32(save + 0x0090u, 0xFFFFFFFFu);
    /* Bonus features: costumes, filters, figures, Mercenaries, infinite weapons (+0x9C..+0xA7). */
    ea32_write32(save + 0x009Cu, 0xFFFFFFFFu);
    ea32_write32(save + 0x00A0u, 0xFFFFFFFFu);
    ea32_write32(save + 0x00A4u, 0xFFFFFFFFu);
    /* All 30 BSAA emblems (+0x110). */
    ea32_write32(save + 0x0110u, ea32_read32(save + 0x0110u) | 0x3FFFFFFFu);
}

static void save_unlock_sranks(ea32_t save) {
    uint32_t i;
    for (i = 0u; i < 64u; ++i) {
        *ea32_ptr8(save + 0x08D0u + i * 0x0Cu) = 1u;
    }
}

static void save_set_max_gold(ea32_t save) {
    if (ea32_read32(save + 0x00D8u) < RE5_MAX_CURRENCY) {
        ea32_write32(save + 0x00D8u, RE5_MAX_CURRENCY);
    }
}

static void save_set_max_points(ea32_t save) {
    if (ea32_read32(save + 0x00DCu) < RE5_MAX_CURRENCY) {
        ea32_write32(save + 0x00DCu, RE5_MAX_CURRENCY);
    }
}

static uint32_t apply_full_unlock(coop4_state_t *st, ea32_t save) {
    if (!ea32_is_valid_rw(save)) {
        return COOP4_ERR_NO_SAVE_PTR;
    }
    save_unlock_chapters(save);
    save_unlock_bonus_and_shop(save);
    save_set_max_gold(save);
    save_set_max_points(save);
    st->unlocked_save_ptr = save;
    st->unlock_count += 1u;
    log_msg(st, COOP4_TRACE_ERRORS, "[RE5-MOD] unlocked all chapters/bonus/episodes/currency\n", 56u);
    return COOP4_ERR_OK;
}

void coop4_sync_cheat_flags(const coop4_state_t *st) {
    const coop4_config_t *c = &st->cfg;
    g_cheat_flags[CHEAT_GOD_MODE] = c->god_mode ? 1u : 0u;
    g_cheat_flags[CHEAT_INVINCIBLE] = c->invincible ? 1u : 0u;
    g_cheat_flags[CHEAT_INFINITE_AMMO] = c->infinite_ammo ? 1u : 0u;
    g_cheat_flags[CHEAT_ONE_HIT_KILL] = c->one_hit_kill ? 1u : 0u;
    g_cheat_flags[CHEAT_MOVE_SPEED_IDX] = (c->move_speed_idx < MOVE_SPEED_COUNT) ? c->move_speed_idx : 0u;
    g_cheat_flags[CHEAT_VEHICLE_GOD] = c->vehicle_god ? 1u : 0u;
    g_cheat_flags[CHEAT_MAX_MONEY_USE] = c->max_money_on_use ? 1u : 0u;
    g_cheat_flags[CHEAT_MAX_POINTS_USE] = c->max_points_on_use ? 1u : 0u;
    g_cheat_flags[CHEAT_UNLOCK_ALL_AUTO] = c->unlock_all_auto ? 1u : 0u;
    g_cheat_flags[CHEAT_MERC_COMBO] = c->merc_freeze_combo ? 1u : 0u;
    g_cheat_flags[CHEAT_MERC_KILLS] = c->merc_freeze_kills ? 1u : 0u;
}

void coop4_init(coop4_state_t *st) {
    uint32_t i;
    st->magic = COOP4_MAGIC;
    st->protocol_version = COOP4_PROTOCOL_VERSION;
    st->frame_counter = 0u;
    st->active_slot_mask = 0u;
    st->pending_action = COOP4_ACT_NONE;
    st->last_error = COOP4_ERR_OK;
    st->current_stage_id = 0u;
    st->last_pad_raw = 0u;
    st->save_data_ptr = EA32_NULL;
    st->unlocked_save_ptr = EA32_NULL;
    st->last_player_ptr = EA32_NULL;
    st->unlock_count = 0u;
    st->last_applied_speed_bits = g_game_speed_bits[3];
    st->bookmark_valid = 0u;
    st->bookmark_pos_bits[0] = 0u;
    st->bookmark_pos_bits[1] = 0u;
    st->bookmark_pos_bits[2] = 0u;

    st->cfg.enabled = 1u;
    st->cfg.max_slots = 4u;
    st->cfg.allow_campaign_join = 1u;
    st->cfg.protect_npc_slot2 = 1u;
    st->cfg.death_rule = COOP4_DEATH_REVIVE_ONLY;

    st->cfg.god_mode = 0u;
    st->cfg.invincible = 0u;
    st->cfg.infinite_ammo = 0u;
    st->cfg.one_hit_kill = 0u;
    st->cfg.move_speed_idx = 0u;   /* 1X */
    st->cfg.vehicle_god = 0u;
    st->cfg.game_speed_idx = 3u;   /* 1.00X */

    st->cfg.unlock_all_auto = 1u;  /* Enabled by default per request */
    st->cfg.max_money_on_use = 0u;
    st->cfg.max_points_on_use = 0u;

    st->cfg.merc_freeze_combo = 0u;
    st->cfg.merc_freeze_kills = 0u;
    st->cfg.freeze_ai = 0u;
    st->cfg.force_enemy_idle = 0u;
    st->cfg.inspect_enemy_idx = 0u;
    st->cfg.inspect_variant = 0u;

    st->cfg.corner_hud = 0u;
    st->cfg.trace_level = COOP4_TRACE_ERRORS;
    st->cfg.allow_swallow_input = 1u;

    st->cfg.stage_preset_idx = 0u;
    st->cfg.target_pos_id = g_stage_presets[0].pos_id;
    st->cfg.target_stage_id = g_stage_presets[0].stage_id;

    for (i = 0u; i < COOP4_MAX_SLOTS; ++i) {
        st->slots[i].entity_ptr = EA32_NULL;
        st->slots[i].hp = 0;
        st->slots[i].max_hp = 0;
        st->slots[i].pos_bits[0] = 0u;
        st->slots[i].pos_bits[1] = 0u;
        st->slots[i].pos_bits[2] = 0u;
        st->slots[i].active = 0u;
        st->slots[i].is_local = 0u;
        st->slots[i].state = 0u;
        st->slots[i].char_id = 0u;
    }

    for (i = 0u; i < CHEAT_FLAG_COUNT; ++i) {
        g_cheat_flags[i] = 0u;
    }
    coop4_sync_cheat_flags(st);
    re5_log_raw("[RE5-MOD] BLES00816 payload v2.4 ready (L1+R3 menu)\n", 52u);
}

void coop4_queue_action(coop4_state_t *st, coop4_action_t action) {
    st->pending_action = (uint32_t)action;
}

static void apply_continuous_bindings(coop4_state_t *st) {
    uint8_t sidx = (st->cfg.game_speed_idx < GAME_SPEED_COUNT) ? st->cfg.game_speed_idx : 3u;
    uint32_t sbits = g_game_speed_bits[sidx];
    ea32_t save_ea = g_captured_save_ea;
    ea32_t plr_ea = g_captured_player_ea;

    if (ea32_is_valid_rw(save_ea)) {
        st->save_data_ptr = save_ea;
        if (st->cfg.unlock_all_auto && st->unlocked_save_ptr != save_ea) {
            st->last_error = apply_full_unlock(st, save_ea);
        }
    }
    if (ea32_is_valid_rw(plr_ea)) {
        st->last_player_ptr = plr_ea;
        st->slots[0].entity_ptr = plr_ea;
        st->slots[0].active = 1u;
        st->slots[0].is_local = 1u;
        st->active_slot_mask |= 1u;
    }

    if (ea32_is_valid_rw(g_runtime_syms.game_speed_f32_ea) &&
        sbits != st->last_applied_speed_bits) {
        ea32_write32(g_runtime_syms.game_speed_f32_ea, sbits);
        st->last_applied_speed_bits = sbits;
    }
    if (ea32_is_valid_rw(g_runtime_syms.stage_id_ea)) {
        st->current_stage_id = ea32_read32(g_runtime_syms.stage_id_ea);
    }
    if (ea32_is_valid_rw(g_runtime_syms.enemy_ai_flag_ea)) {
        ea32_write32(g_runtime_syms.enemy_ai_flag_ea, st->cfg.freeze_ai ? 1u : 0u);
    }
    if (ea32_is_valid_rw(g_runtime_syms.enemy_idle_flag_ea)) {
        ea32_write32(g_runtime_syms.enemy_idle_flag_ea, st->cfg.force_enemy_idle ? 1u : 0u);
    }
}

static void dispatch_pending_action(coop4_state_t *st) {
    uint32_t act = st->pending_action;
    ea32_t save = st->save_data_ptr;
    const re5_runtime_syms_t *sym = &g_runtime_syms;

    st->pending_action = COOP4_ACT_NONE;
    if (act == COOP4_ACT_NONE) {
        return;
    }

    switch (act) {
        case COOP4_ACT_CLEAR_ERROR:
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_UNLOCK_ALL:
            st->last_error = apply_full_unlock(st, save);
            break;

        case COOP4_ACT_MAX_GOLD:
            if (!ea32_is_valid_rw(save)) { st->last_error = COOP4_ERR_NO_SAVE_PTR; break; }
            ea32_write32(save + 0x00D8u, RE5_MAX_CURRENCY);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_MAX_POINTS:
            if (!ea32_is_valid_rw(save)) { st->last_error = COOP4_ERR_NO_SAVE_PTR; break; }
            ea32_write32(save + 0x00DCu, RE5_MAX_CURRENCY);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_UNLOCK_CHAPTERS:
            if (!ea32_is_valid_rw(save)) { st->last_error = COOP4_ERR_NO_SAVE_PTR; break; }
            save_unlock_chapters(save);
            st->unlock_count += 1u;
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_UNLOCK_BONUS:
            if (!ea32_is_valid_rw(save)) { st->last_error = COOP4_ERR_NO_SAVE_PTR; break; }
            save_unlock_bonus_and_shop(save);
            st->unlock_count += 1u;
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_UNLOCK_SRANKS:
            if (!ea32_is_valid_rw(save)) { st->last_error = COOP4_ERR_NO_SAVE_PTR; break; }
            save_unlock_sranks(save);
            st->unlock_count += 1u;
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_JUMP_STAGE:
            if (!ea32_is_valid_rw(sym->next_stage_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->next_stage_ea, (uint32_t)st->cfg.target_stage_id);
            if (ea32_is_valid_rw(sym->stage_pos_ea)) {
                ea32_write32(sym->stage_pos_ea, (uint32_t)st->cfg.target_pos_id);
            }
            if (ea32_is_valid_rw(sym->stage_jump_flag_ea)) {
                ea32_write32(sym->stage_jump_flag_ea, sym->stage_jump_trigger_val);
            }
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_RESTART_CHECKPOINT:
            if (!ea32_is_valid_rw(sym->checkpoint_flag_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->checkpoint_flag_ea, sym->checkpoint_trigger_val);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_ADVANCE_PROGRESS:
            if (!ea32_is_valid_rw(sym->progress_flag_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->progress_flag_ea, ea32_read32(sym->progress_flag_ea) + 1u);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_FORCE_TRIGGER:
            if (!ea32_is_valid_rw(sym->event_trigger_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->event_trigger_ea, sym->event_trigger_val);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_SKIP_CUTSCENE:
            if (!ea32_is_valid_rw(sym->cutscene_skip_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->cutscene_skip_ea, sym->cutscene_skip_val);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_SAVE_BOOKMARK:
            if (!ea32_is_valid_rw(sym->p1_pos_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            st->bookmark_pos_bits[0] = ea32_read32(sym->p1_pos_ea + 0u);
            st->bookmark_pos_bits[1] = ea32_read32(sym->p1_pos_ea + 4u);
            st->bookmark_pos_bits[2] = ea32_read32(sym->p1_pos_ea + 8u);
            st->bookmark_valid = 1u;
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_LOAD_BOOKMARK:
            if (!st->bookmark_valid) {
                st->last_error = COOP4_ERR_NO_BOOKMARK;
                break;
            }
            if (!ea32_is_valid_rw(sym->p1_pos_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->p1_pos_ea + 0u, st->bookmark_pos_bits[0]);
            ea32_write32(sym->p1_pos_ea + 4u, st->bookmark_pos_bits[1]);
            ea32_write32(sym->p1_pos_ea + 8u, st->bookmark_pos_bits[2]);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_REVIVE_ALL:
            if (!ea32_is_valid_rw16(sym->p1_hp_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            {
                uint16_t max_hp = ea32_is_valid_rw16(sym->p1_max_hp_ea)
                                      ? *ea32_ptr16(sym->p1_max_hp_ea)
                                      : 1000u;
                if (max_hp == 0u) max_hp = 1000u;
                *ea32_ptr16(sym->p1_hp_ea) = max_hp;
            }
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_WARP_ALL_TO_HOST:
            if (!ea32_is_valid_rw(sym->p1_pos_ea) || !ea32_is_valid_rw(sym->p2_pos_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->p2_pos_ea + 0u, ea32_read32(sym->p1_pos_ea + 0u));
            ea32_write32(sym->p2_pos_ea + 4u, ea32_read32(sym->p1_pos_ea + 4u));
            ea32_write32(sym->p2_pos_ea + 8u, ea32_read32(sym->p1_pos_ea + 8u));
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_SPAWN_ENEMY:
            if (!ea32_is_valid_rw(sym->spawn_enemy_id_ea) ||
                !ea32_is_valid_rw(sym->spawn_enemy_trig_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            {
                uint8_t idx = (st->cfg.inspect_enemy_idx < INSPECT_ENEMY_COUNT)
                                  ? st->cfg.inspect_enemy_idx
                                  : 0u;
                ea32_write32(sym->spawn_enemy_id_ea, (uint32_t)g_inspect_enemy_ids[idx]);
                if (ea32_is_valid_rw(sym->spawn_enemy_var_ea)) {
                    ea32_write32(sym->spawn_enemy_var_ea, (uint32_t)st->cfg.inspect_variant);
                }
                ea32_write32(sym->spawn_enemy_trig_ea, 1u);
            }
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_KILL_ENEMIES:
            if (!ea32_is_valid_rw(sym->kill_enemies_flag_ea)) {
                st->last_error = COOP4_ERR_UNBOUND_HOOK;
                break;
            }
            ea32_write32(sym->kill_enemies_flag_ea, 1u);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_DUMP_SESSION:
            ps3_tty_write("[RE5-MOD] session dump requested (read 0x01B00000 via GDB)\n", 59u);
            st->last_error = COOP4_ERR_OK;
            break;

        case COOP4_ACT_RESYNC_ROOM:
        case COOP4_ACT_SPAWN_TEST_PLAYER:
        default:
            st->last_error = COOP4_ERR_UNBOUND_HOOK;
            log_msg(st, COOP4_TRACE_ERRORS, "[RE5-MOD] action unbound: bind symbol in re5_mod_menu.py\n", 57u);
            break;
    }
}

void coop4_tick(coop4_state_t *st) {
    st->frame_counter += 1u;
    coop4_sync_cheat_flags(st);
    apply_continuous_bindings(st);
    dispatch_pending_action(st);
}

uint32_t coop4_resolve_max_slots(const coop4_state_t *st, uint32_t vanilla_max) {
    if (!st->cfg.enabled || !st->cfg.allow_campaign_join) {
        return vanilla_max;
    }
    if (st->cfg.max_slots >= 2u && st->cfg.max_slots <= COOP4_MAX_SLOTS) {
        return (uint32_t)st->cfg.max_slots;
    }
    return vanilla_max;
}
