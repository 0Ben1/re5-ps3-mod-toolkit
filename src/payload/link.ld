OUTPUT_FORMAT("elf64-powerpc")
OUTPUT_ARCH(powerpc:common64)
ENTRY(payload_on_boot)

PROVIDE(PAYLOAD_BASE_ADDR = 0x01B00000);

/* Verified BLES00816 (disc v02.01 / av01.00) PRX stubs & hook return addresses. */
PROVIDE(re5_stub_gcm_addr_to_off   = 0x013B2950); /* cellGcmAddressToOffset */
PROVIDE(re5_stub_gcm_get_ctrl      = 0x013B29F0); /* cellGcmGetControlRegister */
PROVIDE(re5_stub_gcm_get_config    = 0x013B4990); /* cellGcmGetConfiguration */
PROVIDE(re5_stub_gcm_set_disp_buf  = 0x013B4870); /* cellGcmSetDisplayBuffer */
PROVIDE(re5_stub_gcm_set_flip_cmd  = 0x013B4790); /* _cellGcmSetFlipCommand */
PROVIDE(re5_stub_resc_conv_flip    = 0x013B50D0); /* cellRescSetConvertAndFlip */
PROVIDE(re5_stub_resc_set_src      = 0x013B5150); /* cellRescSetSrc */
PROVIDE(re5_stub_pad_get_data      = 0x013B4A50); /* cellPadGetData */

PROVIDE(re5_ret_inf_hp_1           = 0x0085EEB8);
PROVIDE(re5_ret_inf_hp_2           = 0x0085EF3C);
PROVIDE(re5_ret_invincible         = 0x009C6FBC);
PROVIDE(re5_tgt_invincible_skip    = 0x009C7024);
PROVIDE(re5_ret_inf_ammo_1         = 0x001A7AB8);
PROVIDE(re5_ret_inf_ammo_2         = 0x001A8130);
PROVIDE(re5_ret_inf_ammo_3         = 0x009D2B1C);
PROVIDE(re5_ret_ohk_kill           = 0x0053F9EC);
PROVIDE(re5_tgt_ohk_normal         = 0x0053F9F0);
PROVIDE(re5_ret_speed_2x           = 0x00860A00);
PROVIDE(re5_ret_speed_4x           = 0x008607CC);
PROVIDE(re5_ret_vehicle_hp         = 0x0072521C);
PROVIDE(re5_ret_add_money          = 0x00AEA738);
PROVIDE(re5_ret_add_point          = 0x00AEA75C);
PROVIDE(re5_ret_extra_ep_chk       = 0x00AEA774);
PROVIDE(re5_ret_chap_chk_1         = 0x00AEA5E0);
PROVIDE(re5_ret_chap_chk_2         = 0x00AEA63C);
PROVIDE(re5_ret_merc_combo         = 0x0001E928);
PROVIDE(re5_ret_merc_chain         = 0x0001E948);
PROVIDE(re5_ret_merc_bonus         = 0x0001E988);
PROVIDE(re5_ret_merc_kills         = 0x00022EF8);
PROVIDE(re5_ret_sfh_error          = 0x00B6C800);
PROVIDE(re5_ret_oom_pool           = 0x00B2AA8C);
PROVIDE(re5_ret_oom_738a           = 0x00B2A654);
PROVIDE(re5_ret_oom_738b           = 0x00B2A6E8);
PROVIDE(re5_ret_oom_660a           = 0x00B2B13C);
PROVIDE(re5_ret_oom_660b           = 0x00B2B1E4);
PROVIDE(re5_ret_oom_rsxa           = 0x00B2BB8C);
PROVIDE(re5_ret_oom_rsxb           = 0x00B2BC0C);
PROVIDE(re5_ret_abort              = 0x00FF57F8);
PROVIDE(re5_ret_gcm_cb_err         = 0x00C4FB28);

SECTIONS {
    . = PAYLOAD_BASE_ADDR;

    .payload_header ALIGN(16) : {
        KEEP(*(.payload_header))
    }

    .text ALIGN(16) : {
        KEEP(*(.text.trampolines))
        *(.text .text.*)
    }

    .rodata ALIGN(16) : {
        *(.rodata .rodata.*)
    }

    __rx_end = .;

    /* Place writable state in its own 64 KiB page for strict PS3 Lv2 W^X segments. */
    . = ALIGN(0x10000);
    __rw_start = .;

    .opd ALIGN(8) : {
        *(.opd)
    }

    .got ALIGN(8) : {
        __toc_anchor = .;
        *(.got)
    }

    .toc ALIGN(8) : {
        *(.toc)
    }

    PROVIDE(__payload_toc = __toc_anchor + 0x8000);

    .data ALIGN(16) : {
        *(.data .data.*)
    }

    __filesz_end = .;

    .bss ALIGN(16) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        __bss_end = .;
    }

    /DISCARD/ : {
        *(.comment)
        *(.note.*)
        *(.eh_frame*)
    }
}
