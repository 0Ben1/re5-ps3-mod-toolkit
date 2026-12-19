#ifndef RE5_SYMBOLS_H
#define RE5_SYMBOLS_H

#include "ps3_types.h"

#define RE5_TARGET_UNSET      0
#define RE5_TARGET_BLUS30491  1  /* Gold Edition (USA) */
#define RE5_TARGET_BLES00816  2  /* Gold Edition (EUR) */
#define RE5_TARGET_BLUS30270  3  /* Standard Edition (USA) */
#define RE5_TARGET_BLES00485  4  /* Standard Edition (EUR) */

#ifndef RE5_TARGET
#define RE5_TARGET RE5_TARGET_UNSET
#endif

/* Fixed-width (BE32) runtime-patchable symbol block exposed via payload_header_t
 * so tools/re5_mod_menu.py can bind discovered addresses live over RPCS3 GDB
 * without recompiling or risking writes to unverified locations. */
typedef struct re5_runtime_syms {
    uint32_t target_id;
    ea32_t toc_base;

    /* Verified RW data address(es) */
    ea32_t game_speed_f32_ea;

    /* Stage / progression flow (EA32_NULL until bound live) */
    ea32_t stage_id_ea;
    ea32_t next_stage_ea;
    ea32_t stage_pos_ea;
    ea32_t stage_jump_flag_ea;
    ea32_t checkpoint_flag_ea;
    ea32_t progress_flag_ea;
    ea32_t event_trigger_ea;
    ea32_t cutscene_skip_ea;

    /* Player direct fields (EA32_NULL until bound live) */
    ea32_t p1_hp_ea;         /* int16/uint16 current HP */
    ea32_t p1_max_hp_ea;     /* int16/uint16 max HP */
    ea32_t p1_pos_ea;        /* float[3] XYZ */
    ea32_t p2_pos_ea;        /* float[3] XYZ */

    /* Enemy / QA inspection fields (EA32_NULL until bound live) */
    ea32_t enemy_ai_flag_ea;
    ea32_t enemy_idle_flag_ea;
    ea32_t kill_enemies_flag_ea;
    ea32_t spawn_enemy_id_ea;
    ea32_t spawn_enemy_var_ea;
    ea32_t spawn_enemy_trig_ea;

    /* Core PRX / gameplay hook anchors (informational / diagnostics) */
    ea32_t hook_pad_read;
    ea32_t hook_gcm_config;
    ea32_t hook_gcm_flip;
    ea32_t hook_save_capture;
    ea32_t hook_lobby_max_slots;
    ea32_t hook_player_spawn;
    ea32_t hook_join_validate;

    /* Value written to trigger flags when firing a one-shot action (default 1). */
    uint32_t stage_jump_trigger_val;
    uint32_t checkpoint_trigger_val;
    uint32_t event_trigger_val;
    uint32_t cutscene_skip_val;
} re5_runtime_syms_t;

static inline bool ea32_is_valid_rw(ea32_t ea) {
    /* Main RW segment begins at 0x015B0000; MT Framework sys_mmapper arenas sit
     * up through 0x5FFFFFFF (observed cSaveData around 0x3887xxxx on RE5 Gold). */
    return (ea >= 0x015B0000u && ea < 0x5FFF0000u && (ea & 3u) == 0u);
}

static inline bool ea32_is_valid_rw16(ea32_t ea) {
    return (ea >= 0x015B0000u && ea < 0x5FFF0000u && (ea & 1u) == 0u);
}

#if RE5_TARGET == RE5_TARGET_BLES00816
#define RE5_INIT_TOC_BASE          0x0175C468u
#define RE5_INIT_GAME_SPEED_EA     0x016AEEE0u
#define RE5_INIT_HOOK_PAD_READ     0x00C2FA8Cu
#define RE5_INIT_HOOK_GCM_CONFIG   0x00C426F0u
#define RE5_INIT_HOOK_GCM_FLIP     0x00F908E0u
#define RE5_INIT_HOOK_SAVE_CAPTURE 0x00AEA770u
#else
#define RE5_INIT_TOC_BASE          EA32_NULL
#define RE5_INIT_GAME_SPEED_EA     EA32_NULL
#define RE5_INIT_HOOK_PAD_READ     EA32_NULL
#define RE5_INIT_HOOK_GCM_CONFIG   EA32_NULL
#define RE5_INIT_HOOK_GCM_FLIP     EA32_NULL
#define RE5_INIT_HOOK_SAVE_CAPTURE EA32_NULL
#endif

#endif /* RE5_SYMBOLS_H */
