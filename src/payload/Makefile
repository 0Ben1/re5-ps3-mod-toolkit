ifeq ($(origin CC),default)
CC := clang
endif
ifeq ($(origin LD),default)
LD := ld.lld
endif
OBJCOPY ?= llvm-objcopy

BASE_ADDR  ?= 0x01B00000
RE5_TARGET ?= RE5_TARGET_BLES00816
BUILD_DIR  ?= ../../build/payload

# Compile payload C+ASM with -mabi=elfv2 (direct .text function symbols, no .opd
# stubs so ld.lld never targets .opd descriptors on R_PPC64_REL24), bridging to
# RE5's ELF64v1 call sites in trampolines.S. -msoft-float -mno-altivec keeps C
# callbacks from touching RE5's FPR or VMX/AltiVec registers.
TARGET_COMMON := --target=powerpc64-unknown-none-elf -mcpu=ppc64 -mbig-endian -mabi=elfv2
CFLAGS := $(TARGET_COMMON) -msoft-float -mno-altivec -std=c11 -O2 -ffreestanding -fno-builtin \
          -fno-stack-protector -fno-exceptions -fno-asynchronous-unwind-tables \
          -ffunction-sections -fdata-sections -Wall -Wextra -Werror \
          -DRE5_TARGET=$(RE5_TARGET)
ASFLAGS := $(TARGET_COMMON) -mhard-float -c

LDFLAGS := -T link.ld --defsym=PAYLOAD_BASE_ADDR=$(BASE_ADDR) --gc-sections \
           -u g_payload_header \
           -u hook_gcm_get_config -u hook_gcm_set_disp_buf \
           -u hook_gcm_set_flip_cmd -u hook_resc_set_src \
           -u hook_resc_convert_flip -u hook_pad_get_data \
           -u hook_inf_hp_1 -u hook_inf_hp_2 -u hook_invincible \
           -u hook_inf_ammo_1 -u hook_inf_ammo_2 -u hook_inf_ammo_3 \
           -u hook_one_hit_kill -u hook_speed_2x -u hook_speed_4x -u hook_vehicle_hp \
           -u hook_add_money -u hook_add_point \
           -u hook_extra_ep_chk -u hook_chap_chk_1 -u hook_chap_chk_2 \
           -u hook_merc_combo -u hook_merc_chain -u hook_merc_bonus -u hook_merc_kills \
           -u hook_sfh_error \
           -u hook_oom_pool -u hook_oom_738a -u hook_oom_738b \
           -u hook_oom_660a -u hook_oom_660b -u hook_oom_rsxa -u hook_oom_rsxb \
           -u hook_abort -u hook_gcm_cb_err

C_SRCS  := main.c coop4.c menu.c fb_overlay.c log.c
AS_SRCS := trampolines.S
OBJS    := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRCS)) $(patsubst %.S,$(BUILD_DIR)/%.o,$(AS_SRCS))

ELF := $(BUILD_DIR)/re5_coop4.elf
BIN := $(BUILD_DIR)/re5_coop4.bin

.PHONY: all clean

all: $(ELF) $(BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) $< -o $@

$(ELF): $(OBJS) link.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf $(BUILD_DIR)
