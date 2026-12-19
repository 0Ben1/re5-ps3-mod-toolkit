/* Freestanding Cell PPU (PPC64 ELF64v1 big-endian) hook trampolines for
 * Resident Evil 5: Gold Edition (BLES00816, disc v02.01 / av01.00).
 *
 * - PRX wrappers (hook_gcm_*, hook_pad_*) replace `bl <stub>` sites that are
 *   each verified to be followed immediately by `ld r2, 40(r1)`.
 * - Inline gameplay/save hooks save r11, r12, and full CR in the PPC64 ABI
 *   288-byte red zone (-240..-256(r1)), touch zero FPR/VMX registers except
 *   the original hooked instruction itself, and branch back with PC-relative `b`.
 */

    .section .text.trampolines, "ax", @progbits
    .align 2

.set CHEAT_GOD_MODE,        0
.set CHEAT_INVINCIBLE,      1
.set CHEAT_INFINITE_AMMO,   2
.set CHEAT_ONE_HIT_KILL,    3
.set CHEAT_MOVE_SPEED_IDX,  4
.set CHEAT_VEHICLE_GOD,     5
.set CHEAT_MAX_MONEY_USE,   6
.set CHEAT_MAX_POINTS_USE,  7
.set CHEAT_UNLOCK_ALL_AUTO, 8
.set CHEAT_MERC_COMBO,      9
.set CHEAT_MERC_KILLS,      10

.macro CALL_OPD fn
    lis   2, __payload_toc@ha
    addi  2, 2, __payload_toc@l
    lis   12, \fn@ha
    addi  12, 12, \fn@l
    mtctr 12
    bctrl
.endm

.macro SAVE_SCRATCH
    std   11, -240(1)
    std   12, -248(1)
    mfcr  12
    std   12, -256(1)
.endm

.macro RESTORE_SCRATCH
    ld    12, -256(1)
    mtcr  12
    ld    12, -248(1)
    ld    11, -240(1)
.endm

.macro LOAD_CHEAT_FLAG idx
    lis   11, g_cheat_flags@ha
    addi  11, 11, g_cheat_flags@l
    lbz   12, \idx(11)
.endm

.macro CAPTURE_RW_R3 dst_sym
    clrldi 11, 3, 32
    andi.  12, 11, 3
    bne    cr0, 99f
    lis    12, 0x015B
    cmplw  cr0, 11, 12
    blt    cr0, 99f
    lis    12, 0x5FFF
    cmplw  cr0, 11, 12
    bge    cr0, 99f
    lis    12, \dst_sym@ha
    stw    11, \dst_sym@l(12)
99:
.endm

/* =========================================================================
 * 1. PRX Call-Site Wrappers (called via `bl`; caller reloads r2 from 40(1))
 * ========================================================================= */

/* void cellGcmGetConfiguration(CellGcmConfig *config) — caller 0x00C426F0.
 * Returns void on PS3, so r3 must NOT be tested for zero after the call. */
    .globl hook_gcm_get_config
hook_gcm_get_config:
    std   2, 40(1)
    mflr  0
    std   0, 16(1)
    stdu  1, -176(1)
    std   2, 168(1)
    std   3, 112(1)
    bl    re5_stub_gcm_get_config
    ld    2, 168(1)
    std   3, 120(1)
    ld    3, 112(1)
    clrldi 3, 3, 32
    CALL_OPD c_on_gcm_get_config
    ld    3, 120(1)
    ld    2, 168(1)
    addi  1, 1, 176
    ld    0, 16(1)
    mtlr  0
    blr

/* int cellGcmSetDisplayBuffer(u8 id, u32 off, u32 pitch, u32 w, u32 h) */
    .globl hook_gcm_set_disp_buf
hook_gcm_set_disp_buf:
    std   2, 40(1)
    mflr  0
    std   0, 16(1)
    stdu  1, -176(1)
    std   2, 168(1)
    std   3, 112(1)
    std   4, 120(1)
    std   5, 128(1)
    std   6, 136(1)
    std   7, 144(1)
    bl    re5_stub_gcm_set_disp_buf
    ld    2, 168(1)
    std   3, 152(1)
    cmpwi cr0, 3, 0
    bne   cr0, 1f
    ld    3, 112(1)
    ld    4, 120(1)
    ld    5, 128(1)
    ld    6, 136(1)
    ld    7, 144(1)
    clrldi 3, 3, 32
    clrldi 4, 4, 32
    clrldi 5, 5, 32
    clrldi 6, 6, 32
    clrldi 7, 7, 32
    CALL_OPD c_on_gcm_set_disp_buf
1:
    ld    3, 152(1)
    ld    2, 168(1)
    addi  1, 1, 176
    ld    0, 16(1)
    mtlr  0
    blr

/* int _cellGcmSetFlipCommand(CellGcmContextData *ctx, u8 id) — caller 0x00F908E0 */
    .globl hook_gcm_set_flip_cmd
hook_gcm_set_flip_cmd:
    std   2, 40(1)
    mflr  0
    std   0, 16(1)
    stdu  1, -176(1)
    std   2, 168(1)
    std   3, 112(1)
    std   4, 120(1)
    clrldi 3, 3, 32
    clrldi 4, 4, 32
    CALL_OPD c_on_gcm_set_flip
    ld    2, 168(1)
    ld    3, 112(1)
    ld    4, 120(1)
    bl    re5_stub_gcm_set_flip_cmd
    ld    2, 168(1)
    addi  1, 1, 176
    ld    0, 16(1)
    mtlr  0
    blr

/* int cellRescSetSrc(int32_t idx, const CellRescSrc *src) — callers 0x00C3D868, 0x00C3F1A0 */
    .globl hook_resc_set_src
hook_resc_set_src:
    std   2, 40(1)
    mflr  0
    std   0, 16(1)
    stdu  1, -176(1)
    std   2, 168(1)
    std   3, 112(1)
    std   4, 120(1)
    bl    re5_stub_resc_set_src
    ld    2, 168(1)
    std   3, 128(1)
    cmpwi cr0, 3, 0
    bne   cr0, 1f
    ld    3, 112(1)
    ld    4, 120(1)
    clrldi 3, 3, 32
    clrldi 4, 4, 32
    CALL_OPD c_on_resc_set_src
1:
    ld    3, 128(1)
    ld    2, 168(1)
    addi  1, 1, 176
    ld    0, 16(1)
    mtlr  0
    blr

/* int cellRescSetConvertAndFlip(CellGcmContextData *ctx, int32_t idx) — callers 0x00C3D894, 0x00C43ADC */
    .globl hook_resc_convert_flip
hook_resc_convert_flip:
    std   2, 40(1)
    mflr  0
    std   0, 16(1)
    stdu  1, -176(1)
    std   2, 168(1)
    std   3, 112(1)
    std   4, 120(1)
    clrldi 3, 3, 32
    clrldi 4, 4, 32
    CALL_OPD c_on_resc_convert_flip
    ld    2, 168(1)
    ld    3, 112(1)
    ld    4, 120(1)
    bl    re5_stub_resc_conv_flip
    ld    2, 168(1)
    addi  1, 1, 176
    ld    0, 16(1)
    mtlr  0
    blr

/* uint32_t asm_gcm_get_ctrl(void) — preserves payload TOC in r2 */
    .globl asm_gcm_get_ctrl
asm_gcm_get_ctrl:
    mflr  0
    std   0, 16(1)
    stdu  1, -128(1)
    std   2, 120(1)
    bl    re5_stub_gcm_get_ctrl
    ld    2, 120(1)
    clrldi 3, 3, 32
    addi  1, 1, 128
    ld    0, 16(1)
    mtlr  0
    blr

/* int32_t asm_gcm_addr_to_off(uint32_t addr, uint32_t *offset_out) */
    .globl asm_gcm_addr_to_off
asm_gcm_addr_to_off:
    mflr  0
    std   0, 16(1)
    stdu  1, -128(1)
    std   2, 120(1)
    clrldi 3, 3, 32
    clrldi 4, 4, 32
    bl    re5_stub_gcm_addr_to_off
    ld    2, 120(1)
    extsw 3, 3
    addi  1, 1, 128
    ld    0, 16(1)
    mtlr  0
    blr

/* 0x00B6C7FC: SFH error dispatcher (r3=cSafeFile*, r4=err: 0=access, 1=corrupt).
 * Logs the exact failing path & LR to re5_mod.log, then runs the original prologue. */
    .globl hook_sfh_error
hook_sfh_error:
    mflr  0
    std   0, 16(1)
    stdu  1, -160(1)
    std   2, 152(1)
    std   3, 112(1)
    std   4, 120(1)
    std   0, 128(1)
    clrldi 3, 3, 32
    clrldi 4, 4, 32
    clrldi 5, 0, 32
    CALL_OPD c_on_sfh_error
    ld    2, 152(1)
    ld    3, 112(1)
    ld    4, 120(1)
    addi  1, 1, 160
    ld    0, 16(1)
    mtlr  0
    stdu  1, -144(1)
    b     re5_ret_sfh_error

/* Cold-path OOM trap macro for MT Framework allocators (zero overhead unless NULL). */
.macro OOM_TRAMP name, kind, alloc_reg, size_reg, lr_off, zero_reg, ret_sym
    .globl \name
\name:
    stdu  1, -208(1)
    std   2, 200(1)
    std   3, 112(1)
    std   4, 120(1)
    std   5, 128(1)
    std   6, 136(1)
    std   7, 144(1)
    std   8, 152(1)
    std   9, 160(1)
    std   10, 168(1)
    std   0, 176(1)
    mflr  11
    std   11, 184(1)
    mfcr  12
    stw   12, 192(1)
    li    3, \kind
    clrldi 4, \alloc_reg, 32
    clrldi 5, \size_reg, 32
    ld    6, (\lr_off + 208)(1)
    clrldi 6, 6, 32
    CALL_OPD c_on_oom
    lwz   12, 192(1)
    mtcr  12
    ld    11, 184(1)
    mtlr  11
    ld    0, 176(1)
    ld    2, 200(1)
    ld    3, 112(1)
    ld    4, 120(1)
    ld    5, 128(1)
    ld    6, 136(1)
    ld    7, 144(1)
    ld    8, 152(1)
    ld    9, 160(1)
    ld    10, 168(1)
    addi  1, 1, 208
    li    \zero_reg, 0
    b     \ret_sym
.endm

OOM_TRAMP hook_oom_pool, 2, 31, 27, 176, 29, re5_ret_oom_pool
OOM_TRAMP hook_oom_738a, 3, 26, 25, 208, 31, re5_ret_oom_738a
OOM_TRAMP hook_oom_738b, 3, 26, 25, 208, 31, re5_ret_oom_738b
OOM_TRAMP hook_oom_660a, 4, 28, 26, 224, 31, re5_ret_oom_660a
OOM_TRAMP hook_oom_660b, 4, 28, 26, 224, 31, re5_ret_oom_660b
OOM_TRAMP hook_oom_rsxa, 5, 26, 22, 224, 21, re5_ret_oom_rsxa
OOM_TRAMP hook_oom_rsxb, 5, 26, 22, 224, 21, re5_ret_oom_rsxb

/* 0x00FF57F4: libc abort / stack backtrace printer */
    .globl hook_abort
hook_abort:
    mr    11, 1
    mflr  0
    std   0, 16(1)
    stdu  1, -208(1)
    std   2, 200(1)
    std   3, 112(1)
    std   4, 120(1)
    std   5, 128(1)
    std   6, 136(1)
    std   7, 144(1)
    std   8, 152(1)
    std   9, 160(1)
    std   10, 168(1)
    clrldi 3, 11, 32
    clrldi 4, 0, 32
    CALL_OPD c_on_abort
    ld    2, 200(1)
    ld    3, 112(1)
    ld    4, 120(1)
    ld    5, 128(1)
    ld    6, 136(1)
    ld    7, 144(1)
    ld    8, 152(1)
    ld    9, 160(1)
    ld    10, 168(1)
    addi  1, 1, 208
    ld    0, 16(1)
    mtlr  0
    stdu  1, -192(1)
    b     re5_ret_abort

/* 0x00C4FB24: DRAW_INDEX_ARRAY gcm->callback != 0 error */
    .globl hook_gcm_cb_err
hook_gcm_cb_err:
    stdu  1, -208(1)
    std   2, 200(1)
    std   3, 112(1)
    std   4, 120(1)
    std   5, 128(1)
    std   6, 136(1)
    std   7, 144(1)
    std   8, 152(1)
    std   9, 160(1)
    std   10, 168(1)
    std   0, 176(1)
    mflr  11
    std   11, 184(1)
    mfcr  12
    stw   12, 192(1)
    clrldi 3, 3, 32
    clrldi 4, 31, 32
    CALL_OPD c_on_gcm_cb_err
    lwz   12, 192(1)
    mtcr  12
    ld    11, 184(1)
    mtlr  11
    ld    0, 176(1)
    ld    2, 200(1)
    ld    3, 112(1)
    ld    4, 120(1)
    ld    5, 128(1)
    ld    6, 136(1)
    ld    7, 144(1)
    ld    8, 152(1)
    ld    9, 160(1)
    ld    10, 168(1)
    addi  1, 1, 208
    li    11, 0
    b     re5_ret_gcm_cb_err

/* int cellPadGetData(u32 port_no, CellPadData *data) — caller 0x00C2FA8C */
    .globl hook_pad_get_data
hook_pad_get_data:
    std   2, 40(1)
    mflr  0
    std   0, 16(1)
    stdu  1, -176(1)
    std   2, 168(1)
    std   3, 112(1)
    std   4, 120(1)
    bl    re5_stub_pad_get_data
    ld    2, 168(1)
    std   3, 128(1)
    cmpwi cr0, 3, 0
    bne   cr0, 1f
    ld    3, 112(1)
    ld    4, 120(1)
    clrldi 3, 3, 32
    clrldi 4, 4, 32
    CALL_OPD c_on_pad_get_data
1:
    ld    3, 128(1)
    ld    2, 168(1)
    addi  1, 1, 176
    ld    0, 16(1)
    mtlr  0
    blr

/* =========================================================================
 * 2. Verified Live-Toggle Gameplay Hooks (all jumped to with `b`)
 * ========================================================================= */

/* 0x0085EEB4: sth r9, 4(r10) -> skip if god_mode != 0; capture r3 */
    .globl hook_inf_hp_1
hook_inf_hp_1:
    SAVE_SCRATCH
    CAPTURE_RW_R3 g_captured_player_ea
    LOAD_CHEAT_FLAG CHEAT_GOD_MODE
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    sth   9, 4(10)
    b     re5_ret_inf_hp_1
1:
    RESTORE_SCRATCH
    b     re5_ret_inf_hp_1

/* 0x0085EF38: sth r11, 4(r10) -> skip if god_mode != 0 */
    .globl hook_inf_hp_2
hook_inf_hp_2:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_GOD_MODE
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    sth   11, 4(10)
    b     re5_ret_inf_hp_2
1:
    RESTORE_SCRATCH
    b     re5_ret_inf_hp_2

/* 0x009C6FB0: lwz 0, 0xC4(23); cmpwi cr7, 0, 1; beq cr7, 0x9C7024 */
    .globl hook_invincible
hook_invincible:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_INVINCIBLE
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    lwz   0, 196(23)
    cmpwi cr7, 0, 1
    bne   cr7, 2f
    b     re5_tgt_invincible_skip
2:
    b     re5_ret_invincible
1:
    RESTORE_SCRATCH
    lwz   0, 208(23)
    cmpwi cr7, 0, 15
    ble   cr7, 3f
    b     re5_tgt_invincible_skip
3:
    b     re5_ret_invincible

/* 0x001A7AB4: stw r23, 8(r24) */
    .globl hook_inf_ammo_1
hook_inf_ammo_1:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_INFINITE_AMMO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    stw   23, 8(24)
    b     re5_ret_inf_ammo_1
1:
    RESTORE_SCRATCH
    b     re5_ret_inf_ammo_1

/* 0x001A812C: stw r20, 8(r27) */
    .globl hook_inf_ammo_2
hook_inf_ammo_2:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_INFINITE_AMMO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    stw   20, 8(27)
    b     re5_ret_inf_ammo_2
1:
    RESTORE_SCRATCH
    b     re5_ret_inf_ammo_2

/* 0x009D2B18: stw r0, 8(r4) */
    .globl hook_inf_ammo_3
hook_inf_ammo_3:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_INFINITE_AMMO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    stw   0, 8(4)
    b     re5_ret_inf_ammo_3
1:
    RESTORE_SCRATCH
    b     re5_ret_inf_ammo_3

/* 0x0053F9E8: ble cr7, 0x0053F9F0 (fallthrough 0x0053F9EC sets r3 = 32767) */
    .globl hook_one_hit_kill
hook_one_hit_kill:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_ONE_HIT_KILL
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    bgt   cr7, 2f
    b     re5_tgt_ohk_normal
2:
    b     re5_ret_ohk_kill
1:
    RESTORE_SCRATCH
    b     re5_ret_ohk_kill

/* 0x008609FC: fmr f3, f27 (2x/4x -> fadds f3, f27, f27) */
    .globl hook_speed_2x
hook_speed_2x:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_MOVE_SPEED_IDX
    cmplwi cr0, 12, 1
    bge    cr0, 1f
    RESTORE_SCRATCH
    fmr    3, 27
    b      re5_ret_speed_2x
1:
    RESTORE_SCRATCH
    fadds  3, 27, 27
    b      re5_ret_speed_2x

/* 0x008607C8: fmr f27, f3 (4x -> fadds f27, f3, f3) */
    .globl hook_speed_4x
hook_speed_4x:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_MOVE_SPEED_IDX
    cmplwi cr0, 12, 2
    bge    cr0, 1f
    RESTORE_SCRATCH
    fmr    27, 3
    b      re5_ret_speed_4x
1:
    RESTORE_SCRATCH
    fadds  27, 3, 3
    b      re5_ret_speed_4x

/* 0x00725218: li r8, 3500 (vehicle_god -> li r8, 32767) */
    .globl hook_vehicle_hp
hook_vehicle_hp:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_VEHICLE_GOD
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    li    8, 0x0DAC
    b     re5_ret_vehicle_hp
1:
    RESTORE_SCRATCH
    li    8, 0x7FFF
    b     re5_ret_vehicle_hp

/* =========================================================================
 * 3. cSaveData Auto-Capture, Unlock-All & Max Gold/Points Hooks
 * ========================================================================= */

/* 0x00AEA728: cSaveData::addMoney(r3=save, r4=delta) */
    .globl hook_add_money
hook_add_money:
    SAVE_SCRATCH
    CAPTURE_RW_R3 g_captured_save_ea
    LOAD_CHEAT_FLAG CHEAT_MAX_MONEY_USE
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    lis   9, 152
    lwz   0, 216(3)
    ori   9, 9, 38527
    add   4, 4, 0
    b     re5_ret_add_money
1:
    RESTORE_SCRATCH
    lis   9, 152
    ori   9, 9, 38527
    mr    4, 9
    b     re5_ret_add_money

/* 0x00AEA74C: cSaveData::addPoint(r3=save, r4=delta) */
    .globl hook_add_point
hook_add_point:
    SAVE_SCRATCH
    CAPTURE_RW_R3 g_captured_save_ea
    LOAD_CHEAT_FLAG CHEAT_MAX_POINTS_USE
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    lis   9, 152
    lwz   0, 220(3)
    ori   9, 9, 38527
    add   4, 4, 0
    b     re5_ret_add_point
1:
    RESTORE_SCRATCH
    lis   9, 152
    ori   9, 9, 38527
    mr    4, 9
    b     re5_ret_add_point

/* 0x00AEA770: cSaveData::isExtraEpisodeCleared(r3=save, r4=ep) */
    .globl hook_extra_ep_chk
hook_extra_ep_chk:
    SAVE_SCRATCH
    CAPTURE_RW_R3 g_captured_save_ea
    LOAD_CHEAT_FLAG CHEAT_UNLOCK_ALL_AUTO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    slwi  4, 4, 2
    b     re5_ret_extra_ep_chk
1:
    RESTORE_SCRATCH
    li    3, 1
    blr

/* 0x00AEA5DC: cSaveData::isChapterCleared(r3=save, r4=ch) */
    .globl hook_chap_chk_1
hook_chap_chk_1:
    SAVE_SCRATCH
    CAPTURE_RW_R3 g_captured_save_ea
    LOAD_CHEAT_FLAG CHEAT_UNLOCK_ALL_AUTO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    li    0, 1
    b     re5_ret_chap_chk_1
1:
    RESTORE_SCRATCH
    li    3, 1
    blr

/* 0x00AEA638: cSaveData::isChapterRangeCleared(r3=save, r4=count) */
    .globl hook_chap_chk_2
hook_chap_chk_2:
    SAVE_SCRATCH
    CAPTURE_RW_R3 g_captured_save_ea
    LOAD_CHEAT_FLAG CHEAT_UNLOCK_ALL_AUTO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    cmpwi cr7, 4, 0
    b     re5_ret_chap_chk_2
1:
    RESTORE_SCRATCH
    li    3, 1
    blr

/* =========================================================================
 * 4. Mercenaries QA Inspection Hooks
 * ========================================================================= */

/* 0x0001E924: fsubs f0, f0, f31 */
    .globl hook_merc_combo
hook_merc_combo:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_MERC_COMBO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    fsubs 0, 0, 31
    b     re5_ret_merc_combo
1:
    RESTORE_SCRATCH
    b     re5_ret_merc_combo

/* 0x0001E944: stfs f0, 0x404(r11) */
    .globl hook_merc_chain
hook_merc_chain:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_MERC_COMBO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    stfs  0, 0x0404(11)
    b     re5_ret_merc_chain
1:
    RESTORE_SCRATCH
    b     re5_ret_merc_chain

/* 0x0001E984: stfs f0, 0x40C(r11) */
    .globl hook_merc_bonus
hook_merc_bonus:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_MERC_COMBO
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    stfs  0, 0x040C(11)
    b     re5_ret_merc_bonus
1:
    RESTORE_SCRATCH
    b     re5_ret_merc_bonus

/* 0x00022EF4: addi r11, r11, 1 */
    .globl hook_merc_kills
hook_merc_kills:
    SAVE_SCRATCH
    LOAD_CHEAT_FLAG CHEAT_MERC_KILLS
    cmpwi cr0, 12, 0
    bne   cr0, 1f
    RESTORE_SCRATCH
    addi  11, 11, 1
    b     re5_ret_merc_kills
1:
    RESTORE_SCRATCH
    b     re5_ret_merc_kills
