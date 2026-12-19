#ifndef RE5_COOP4_H
#define RE5_COOP4_H

#include "../common/ps3_types.h"
#include "../common/re5_symbols.h"

#define COOP4_MAGIC            0x52453534u /* "RE54" */
#define COOP4_PROTOCOL_VERSION 0x00020000u /* v2.0 (extensible 6-page QA + unlock + 4P menu) */
#define COOP4_MAX_SLOTS        4u

#define COOP4_ERR_OK           0u
#define COOP4_ERR_UNBOUND_HOOK 0x80000001u
#define COOP4_ERR_NO_SAVE_PTR  0x80000002u
#define COOP4_ERR_NO_BOOKMARK  0x80000003u

#define RE5_MAX_CURRENCY       9999999u /* 0x0098967F, verified clamp at 0x00AEA728/0x00AEA74C */

/* Flat byte-indexed cheat toggle bank read directly by register-safe ASM hooks
 * in trampolines.S (no TOC load, zero pointer indirection). */
enum cheat_flag_index {
    CHEAT_GOD_MODE        = 0,  /* 0x0085EEB4, 0x0085EF38 */
    CHEAT_INVINCIBLE      = 1,  /* 0x009C6FB0 */
    CHEAT_INFINITE_AMMO   = 2,  /* 0x001A7AB4, 0x001A812C, 0x009D2B18 */
    CHEAT_ONE_HIT_KILL    = 3,  /* 0x0053F9E8 */
    CHEAT_MOVE_SPEED_IDX  = 4,  /* 0=1x, 1=2x (0x008609FC), 2=4x (+0x008607C8) */
    CHEAT_VEHICLE_GOD     = 5,  /* 0x00725218 */
    CHEAT_MAX_MONEY_USE   = 6,  /* 0x00AEA734 */
    CHEAT_MAX_POINTS_USE  = 7,  /* 0x00AEA758 */
    CHEAT_UNLOCK_ALL_AUTO = 8,  /* 0x00AEA5DC, 0x00AEA638, 0x00AEA770 + cSaveData patch */
    CHEAT_MERC_COMBO      = 9,  /* 0x0001E924, 0x0001E944, 0x0001E984 */
    CHEAT_MERC_KILLS      = 10, /* 0x00022EF4 */
    CHEAT_FLAG_COUNT      = 16
};

extern volatile uint8_t g_cheat_flags[CHEAT_FLAG_COUNT];
extern volatile uint32_t g_captured_save_ea;
extern volatile uint32_t g_captured_player_ea;

typedef enum coop4_death_rule {
    COOP4_DEATH_REVIVE_ONLY = 0,
    COOP4_DEATH_RESPAWN = 1,
    COOP4_DEATH_GAME_OVER = 2,
    COOP4_DEATH_RULE_COUNT = 3
} coop4_death_rule_t;

typedef enum coop4_trace_level {
    COOP4_TRACE_OFF = 0,
    COOP4_TRACE_ERRORS = 1,
    COOP4_TRACE_SLOTS = 2,
    COOP4_TRACE_VERBOSE = 3,
    COOP4_TRACE_LEVEL_COUNT = 4
} coop4_trace_level_t;

typedef enum coop4_action {
    COOP4_ACT_NONE = 0,
    COOP4_ACT_RESYNC_ROOM = 1,
    COOP4_ACT_DUMP_SESSION = 2,
    COOP4_ACT_WARP_ALL_TO_HOST = 3,
    COOP4_ACT_REVIVE_ALL = 4,
    COOP4_ACT_SPAWN_TEST_PLAYER = 5,
    COOP4_ACT_JUMP_STAGE = 6,
    COOP4_ACT_RESTART_CHECKPOINT = 7,
    COOP4_ACT_FORCE_TRIGGER = 8,
    COOP4_ACT_SKIP_CUTSCENE = 9,
    COOP4_ACT_ADVANCE_PROGRESS = 10,
    COOP4_ACT_SAVE_BOOKMARK = 11,
    COOP4_ACT_LOAD_BOOKMARK = 12,
    COOP4_ACT_UNLOCK_ALL = 13,
    COOP4_ACT_MAX_GOLD = 14,
    COOP4_ACT_MAX_POINTS = 15,
    COOP4_ACT_UNLOCK_CHAPTERS = 16,
    COOP4_ACT_UNLOCK_BONUS = 17,
    COOP4_ACT_UNLOCK_SRANKS = 18,
    COOP4_ACT_SPAWN_ENEMY = 19,
    COOP4_ACT_KILL_ENEMIES = 20,
    COOP4_ACT_CLEAR_ERROR = 21
} coop4_action_t;

typedef struct stage_preset {
    uint16_t stage_id;
    uint8_t pos_id;
    uint8_t pad;
    const char *label;
} stage_preset_t;

#define STAGE_PRESET_COUNT  14u
#define GAME_SPEED_COUNT    7u
#define MOVE_SPEED_COUNT    3u
#define INSPECT_ENEMY_COUNT 7u

extern const stage_preset_t g_stage_presets[STAGE_PRESET_COUNT];
extern const char *const g_game_speed_labels[GAME_SPEED_COUNT];
extern const uint32_t g_game_speed_bits[GAME_SPEED_COUNT];
extern const char *const g_move_speed_labels[MOVE_SPEED_COUNT];
extern const char *const g_inspect_enemy_labels[INSPECT_ENEMY_COUNT];
extern const uint16_t g_inspect_enemy_ids[INSPECT_ENEMY_COUNT];

typedef struct coop4_slot_snapshot {
    ea32_t entity_ptr;
    int32_t hp;
    int32_t max_hp;
    uint32_t pos_bits[3]; /* raw IEEE-754 BE32 bits (soft-float safe) */
    uint8_t active;
    uint8_t is_local;
    uint8_t state;
    uint8_t char_id;
} coop4_slot_snapshot_t;

typedef struct coop4_config {
    /* 4P co-op settings */
    uint8_t enabled;
    uint8_t max_slots;             /* 2..4 */
    uint8_t allow_campaign_join;
    uint8_t protect_npc_slot2;
    uint8_t death_rule;            /* coop4_death_rule_t */

    /* Verified live player / world cheats */
    uint8_t god_mode;
    uint8_t invincible;
    uint8_t infinite_ammo;
    uint8_t one_hit_kill;
    uint8_t move_speed_idx;        /* 0=1x, 1=2x, 2=4x */
    uint8_t vehicle_god;
    uint8_t game_speed_idx;        /* index into g_game_speed_bits (default 3 = 1.0x) */

    /* Verified live unlock & currency helpers */
    uint8_t unlock_all_auto;       /* default 1: unlocks chapters, modes, shop, bonus, max currency */
    uint8_t max_money_on_use;
    uint8_t max_points_on_use;

    /* Mercenaries & enemy QA toggles */
    uint8_t merc_freeze_combo;
    uint8_t merc_freeze_kills;
    uint8_t freeze_ai;
    uint8_t force_enemy_idle;
    uint8_t inspect_enemy_idx;
    uint8_t inspect_variant;       /* 0..15 */

    /* Diagnostics & UI */
    uint8_t corner_hud;
    uint8_t trace_level;           /* coop4_trace_level_t */
    uint8_t allow_swallow_input;   /* default 1 */

    /* Stage selector */
    uint8_t stage_preset_idx;
    uint8_t target_pos_id;         /* 0..15 */
    uint16_t target_stage_id;      /* e.g. 100..706 */
} coop4_config_t;

typedef struct coop4_state {
    uint32_t magic;
    uint32_t protocol_version;
    uint32_t frame_counter;
    uint32_t active_slot_mask;
    uint32_t pending_action;
    uint32_t last_error;
    uint32_t current_stage_id;
    uint32_t last_pad_raw;         /* (button[2] << 16) | button[3] */
    ea32_t save_data_ptr;          /* auto-captured live cSaveData* */
    ea32_t unlocked_save_ptr;      /* last cSaveData* patched by unlock_all */
    ea32_t last_player_ptr;        /* auto-captured r3 from HP routine */
    uint32_t unlock_count;
    uint32_t last_applied_speed_bits;
    uint32_t bookmark_valid;
    uint32_t bookmark_pos_bits[3];
    coop4_config_t cfg;
    coop4_slot_snapshot_t slots[COOP4_MAX_SLOTS];
} coop4_state_t;

extern re5_runtime_syms_t g_runtime_syms;

void coop4_init(coop4_state_t *st);
void coop4_sync_cheat_flags(const coop4_state_t *st);
void coop4_queue_action(coop4_state_t *st, coop4_action_t action);
void coop4_tick(coop4_state_t *st);
uint32_t coop4_resolve_max_slots(const coop4_state_t *st, uint32_t vanilla_max);

#endif /* RE5_COOP4_H */
