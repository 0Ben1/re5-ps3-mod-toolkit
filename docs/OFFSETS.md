# Resident Evil 5 (PS3) — Verified Addresses & Symbols

> **Rule:** Never record unverified or guessed addresses here. Every active entry below was statically verified directly against the decrypted `BLES00816` `EBOOT.ELF` (`v02.01 / av01.00`) disassembly. Dynamic/unconfirmed gameplay slots remain `EA32_NULL` in `re5_runtime_syms_t` and can be bound live via `tools/re5_mod_menu.py` without rebuilding.

## Target Build Identity

| Field | Value |
| :--- | :--- |
| Edition / Region | `RESIDENT EVIL 5 GOLD EDITION` (Europe / PAL, En/Ja/Fr/De/Es/It) |
| Title ID | `BLES00816` (`NPWR00404_00`, `PS3_SYSTEM_VER` `03.4000`) |
| Disc Version (`PARAM.SFO` `VERSION`) | `02.01` |
| App Version (`PARAM.SFO` `APP_VER`) | `01.00` (disc `EBOOT.BIN`, `25,067,328` bytes) |
| Encrypted `EBOOT.BIN` SHA-256 | `8c2d873620bac52df8204169c9b09d6faaa82fd8ecde13d6400dd370ac6a8b21` |
| Decrypted `EBOOT.ELF` SHA-256 | `82cbf29d85a070e59f096946c49c0363a98f7593df7620236945267f6b03a3a4` |
| Entry OPD (`e_entry`) | `0x016F19E8` (file offset `0x016E19E8`) → `_start` `0x00010230` |
| Primary TOC Base (`r2`) | `0x0175C468` (verified from entry OPD) |
| Injected Payload Base (`PT_LOAD[2]`) | `0x01B00000` (above `LOAD[1]` end `0x01A42AE8`; 64 KiB aligned, `RWX`) |

## EBOOT Segment Map

```text
  Type           Offset    VirtAddr            FileSiz    MemSiz     Flg Align
  LOAD[0]        0x000000  0x0000000000010000  0x159c3e0  0x159c3e0  R E 0x10000
  LOAD[1]        0x15a0000 0x00000000015b0000  0x0243c10  0x0492ae8  RW  0x10000
  LOAD[2] (RX)   0x17f0000 0x0000000001b00000  0x0007000  0x0007000  R E 0x10000
  LOAD[3] (RW)   0x1800000 0x0000000001b10000  0x0001000  0x0001000  RW  0x10000
  LOAD[4]        spare zero-sized slot preserved intact
```

*Note:* `cellDbgFont` is **not** imported by this binary. The in-game overlay draws with a built-in 5×7 bitmap font directly into the active pitch-linear RSX `X8R8G8B8` scanout buffer and flushes touched cache lines with `dcbst` + `sync`.

## Verified PRX Import Call Sites (Overlay & Input Hooks)

Every call site below is `bl <stub>` immediately followed by `0xE8410028` (`ld r2, 40(r1)`), verified in `work/eboot/EBOOT.ELF`:

| PRX Import (FNID) | Stub EA | Import Slot | Verified Call Sites (`bl`) |
| :--- | :--- | :--- | :--- |
| `cellPadGetData` (`0x8B72CDA1`) | `0x013B4A50` | `0x016A8DBC` | `0x00C2FA8C` |
| `cellGcmGetConfiguration` (`0xE315A0B2`) | `0x013B4990` | `0x016A898C` | `0x00C426F0` |
| `cellGcmSetDisplayBuffer` (`0xA53D12AE`) | `0x013B4870` | `0x016A8968` | `0x00C43818`, `0x00C43890`, `0x00C438FC`, `0x00C43974`, `0x00C43F38` |
| `cellGcmSetFlipCommand` (`0xBD100DBC`) | `0x013B48F0` | `0x016A8978` | `0x00C413B0`, `0x00C41644`, `0x00C420AC`, `0x00C422E8` |
| `cellGcmSetFlipCommandWithWaitLabel` | `0x013B4790` | — | `0x00F908E0` |

## Verified Live-Toggle Gameplay & Save Hooks (`EBOOT.ELF`)

All instruction sites below were matched byte-for-byte against `work/eboot/EBOOT.ELF` disassembly (cross-checked with `ArtemisPS3` RE5 Gold AoBs) and wired through register- and `CR`-preserving relative branch trampolines into `0x01B00000` (no runtime self-modifying code):

| Feature | EA32 | Original BE32 | Disassembly | Live Toggle Behavior |
| :--- | :--- | :--- | :--- | :--- |
| Invincible (no damage/stagger) | `0x009C6FB0` | `0x801700C4` (+`0x2F800001`, `0x419E006C`) | `lwz r0, 0xC4(r23); cmpwi cr7, r0, 1; beq cr7, 0x9C7024` | `lwz r0, 0xD0(r23); cmpwi cr7, r0, 15; bgt cr7, 0x9C7024` |
| God Mode (HP write 1) | `0x0085EEB4` | `0xB12A0004` | `sth r9, 4(r10)` | Skip store when `god_mode != 0`; capture `r3` |
| God Mode (HP clamp write 2) | `0x0085EF38` | `0xB16A0004` | `sth r11, 4(r10)` | Skip store when `god_mode != 0` |
| Infinite Ammo 1 | `0x001A7AB4` | `0x92F80008` | `stw r23, 8(r24)` | Skip store when `infinite_ammo != 0` |
| Infinite Ammo 2 | `0x001A812C` | `0x929B0008` | `stw r20, 8(r27)` | Skip store when `infinite_ammo != 0` |
| Infinite Ammo 3 (decrement leaf) | `0x009D2B18` | `0x90040008` | `stw r0, 8(r4)` | Skip store when `infinite_ammo != 0` |
| One-Hit Kill clamp branch | `0x0053F9E8` | `0x409D0008` | `ble cr7, 0x53F9F0` (next: `li r3, 32767`) | Fall through to `li r3, 32767` when `one_hit_kill != 0` |
| Move Speed 2× | `0x008609FC` | `0xFC60D890` | `fmr f3, f27` | `fadds f3, f27, f27` when `move_speed_idx >= 1` |
| Move Speed 4× stage | `0x008607C8` | `0xFF601890` | `fmr f27, f3` | `fadds f27, f3, f3` when `move_speed_idx >= 2` |
| Vehicle Max Health | `0x00725218` | `0x39000DAC` | `li r8, 3500` | `li r8, 32767` when `vehicle_god != 0` |
| `Game Speed` float (`LOAD[1]` RW) | `0x016AEEE0` | `0x3F800000` (`1.0f`) | Direct RW IEEE-754 float between `30.0f` and `0.01f` | Written directly (`0.25f..3.0f`) |
| `cSaveData::addMoney` entry / add | `0x00AEA728` / `0x00AEA734` | `0x3D200098` / `0x7C840214` | `lis r9, 152` ... `add r4, r4, r0` (`r3+0xD8`, cap `9,999,999`) | Captures live `r3` (`cSaveData*`); sets `r4=r9` when `max_money_on_use != 0` |
| `cSaveData::addPoint` entry / add | `0x00AEA74C` / `0x00AEA758` | `0x3D200098` / `0x7C840214` | `lis r9, 152` ... `add r4, r4, r0` (`r3+0xDC`, cap `9,999,999`) | Captures live `r3` (`cSaveData*`); sets `r4=r9` when `max_points_on_use != 0` |
| `cSaveData::isExtraEpisodeCleared` | `0x00AEA770` | `0x5484103A` | `slwi r4, r4, 2` (reads `r3+0x3F38+ep*4` bits `0..3`) | Captures live `r3` (`cSaveData*`); returns `1` when `unlock_all_auto != 0` |
| `cSaveData::isChapterCleared` | `0x00AEA5DC` | `0x38000001` | `li r0, 1` (reads `r3+0x100..0x10C`) | Captures live `r3` (`cSaveData*`); returns `1` when `unlock_all_auto != 0` |
| `cSaveData::isChapterRangeCleared` | `0x00AEA638` | `0x2F840000` | `cmpwi cr7, r4, 0` (reads `r3+0x100..0x10C`) | Captures live `r3` (`cSaveData*`); returns `1` when `unlock_all_auto != 0` |
| Mercenaries Combo Decay | `0x0001E924` | `0xEC00F828` | `fsubs f0, f0, f31` | Skip when `merc_freeze_combo != 0` |
| Mercenaries Chain Timer Store | `0x0001E944` | `0xD00B0404` | `stfs f0, 0x404(r11)` | Skip when `merc_freeze_combo != 0` |
| Mercenaries Bonus Timer Store | `0x0001E984` | `0xD00B040C` | `stfs f0, 0x40C(r11)` | Skip when `merc_freeze_combo != 0` |
| Mercenaries Stage Kill Counter | `0x00022EF4` | `0x396B0001` | `addi r11, r11, 1` | Skip increment when `merc_freeze_kills != 0` |

## Verified `cSaveData` Layout (`r3` vs. `DATA0.DAT` / `savedata.bin`, delta = `-0x08`)

`cSaveData::addMoney` (`+0xD8`), `addPoint` (`+0xDC`), `isChapterCleared` (`+0x100..0x10C`), and `isExtraEpisodeCleared` (`+0x3F38/+0x3F3C`) match `BLES00816.savepatch` / `BLUS30491.savepatch` shifted by `-0x08` (the 8-byte file header + checksum prefix at `0x08`, `dwadd(0x10, 0x4BBF)`):

| RAM Offset (`cSaveData*`) | Save File Offset | Type | Field | Verification |
| :--- | :--- | :--- | :--- | :--- |
| `+0x007A` | `0x0082` | `u16` | `mViewerFile` (All Files mask) | Cross-checked via `BLES00816.savepatch` |
| `+0x007C` | `0x0084` | `u32` | `mViewerModel[0]` (Main figurines low) | Cross-checked via `BLES00816.savepatch` |
| `+0x0082` | `0x008A` | `u16` | `mViewerModel[1]` (Main figurines high) | Cross-checked via `BLES00816.savepatch` |
| `+0x0084..+0x008B` | `0x008C..0x0093` | `u32[2]` | `mViewerEvent[0..1]` (Cutscenes) | Cross-checked via `cSystemInfo` + `savepatch` |
| `+0x008C..+0x0093` | `0x0094..0x009B` | `u32[2]` | `mShopBuyItem[0..1]` (Shop items & upgrades) | Cross-checked via `cSystemInfo` + `savepatch` |
| `+0x009C..+0x00A7` | `0x00A4..0x00AF` | `u32[3]` | `mShopChgItem[0..2]` (Bonus features / costumes / filters / inf ammo) | Cross-checked via `cSystemInfo` + `savepatch` |
| `+0x00D8` | `0x00E0` | `u32` | `mMoney` (Gold, capped `9,999,999` = `0x0098967F`) | Verified in `0x00AEA728` |
| `+0x00DC` | `0x00E4` | `u32` | `mPoint` (Exchange points, capped `9,999,999`) | Verified in `0x00AEA74C` |
| `+0x0100..+0x010F` | `0x0108..0x0117` | `u32[4]` | Main chapter clear masks (Amateur, Normal, Veteran, Professional; bits `0..15`) | Verified in `0x00AEA5E0..0x00AEA618` |
| `+0x0110` | `0x0118` | `u32` | BSAA Emblems (30 bits, `0x3FFFFFFF`) | Cross-checked via `BLES00816.savepatch` |
| `+0x08D0` | `0x08D8` | `u8[64]` stride `0x0C` | Chapter S-Rank medals (`1` = S) | Cross-checked via `BLES00816.savepatch` |
| `+0x3F38`, `+0x3F3C` | `0x3F40`, `0x3F44` | `u32[2]` | Extra Episodes clear masks (Lost in Nightmares / Desperate Escape; bits `0..3`) | Verified in `0x00AEA770..0x00AEA7D4` |

## Runtime-Bindable Symbols (`EA32_NULL` by default — bind via `tools/re5_mod_menu.py`)

| Field (`re5_runtime_syms_t`) | Purpose | Status |
| :--- | :--- | :--- |
| `stage_id_ea` / `next_stage_ea` / `stage_pos_ea` / `stage_jump_flag_ea` | Direct in-engine stage jump & spawn point | TBD (live GDB scan; `sMain`/`sArea` TU pool candidates: `0x0195AB44`, `0x0195ABB4`, `0x0195B074`, `0x0195ABFC`, `0x0183C254`) |
| `checkpoint_flag_ea` / `progress_flag_ea` / `event_trigger_ea` / `cutscene_skip_ea` | Checkpoint reload, story progress bump, door/event force, cutscene skip | TBD (live GDB scan) |
| `p1_hp_ea` / `p1_max_hp_ea` / `p1_pos_ea` / `p2_pos_ea` | Direct player HP heal, XYZ bookmark teleport, partner warp | TBD (live GDB scan) |
| `enemy_ai_flag_ea` / `enemy_idle_flag_ea` / `kill_enemies_flag_ea` / `spawn_enemy_id_ea` / `spawn_enemy_var_ea` / `spawn_enemy_trig_ea` | Enemy AI freeze, forced idle inspection, wipe/spawn | TBD (live GDB scan) |
| `hook_lobby_max_slots` / `hook_player_spawn` / `hook_join_validate` | 3–4P campaign co-op expansion hooks | TBD (runtime-verified during RPCS3 netplay analysis) |
