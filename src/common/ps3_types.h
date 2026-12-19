#ifndef RE5_PS3_TYPES_H
#define RE5_PS3_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* PlayStation 3 PPU userspace operates with 32-bit effective addresses inside
 * a 64-bit big-endian ELF executable. Store game pointers explicitly as ea32_t
 * so struct layouts remain accurate even when compiled with an LP64 target. */
typedef uint32_t ea32_t;

#define EA32_NULL ((ea32_t)0u)

/* CellOS LV2 sys_fs_open flags (0x0241 = 577 verified against RE5 cellFsOpen
 * call sites at 0x009CDFA4 and 0x00B1B854 in BLES00816). */
#define PS3_FS_O_RDONLY 0x0000u
#define PS3_FS_O_WRONLY 0x0001u
#define PS3_FS_O_CREAT  0x0040u
#define PS3_FS_O_TRUNC  0x0200u
#define PS3_FS_O_APPEND 0x0400u

static inline volatile uint8_t *ea32_ptr8(ea32_t addr) {
    return (volatile uint8_t *)(uintptr_t)addr;
}

static inline volatile uint16_t *ea32_ptr16(ea32_t addr) {
    return (volatile uint16_t *)(uintptr_t)addr;
}

static inline volatile uint32_t *ea32_ptr32(ea32_t addr) {
    return (volatile uint32_t *)(uintptr_t)addr;
}

static inline volatile float *ea32_ptrf32(ea32_t addr) {
    return (volatile float *)(uintptr_t)addr;
}

static inline uint32_t ea32_read32(ea32_t addr) {
    return *ea32_ptr32(addr);
}

static inline void ea32_write32(ea32_t addr, uint32_t value) {
    *ea32_ptr32(addr) = value;
}

#if defined(__powerpc__) || defined(__powerpc64__)
static inline int64_t ps3_lv2_syscall0(uint64_t num) {
    register uint64_t r3 __asm__("r3");
    register uint64_t r11 __asm__("r11") = num;
    __asm__ volatile("sc"
                     : "=r"(r3), "+r"(r11)
                     :
                     : "r0", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12",
                       "lr", "ctr", "xer", "cr0", "cr1", "cr5", "cr6", "cr7",
                       "memory");
    return (int64_t)r3;
}

static inline int64_t ps3_lv2_syscall1(uint64_t num, uint64_t a1) {
    register uint64_t r3 __asm__("r3") = a1;
    register uint64_t r11 __asm__("r11") = num;
    __asm__ volatile("sc"
                     : "+r"(r3), "+r"(r11)
                     :
                     : "r0", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12",
                       "lr", "ctr", "xer", "cr0", "cr1", "cr5", "cr6", "cr7",
                       "memory");
    return (int64_t)r3;
}

static inline int64_t ps3_lv2_syscall4(uint64_t num, uint64_t a1, uint64_t a2,
                                       uint64_t a3, uint64_t a4) {
    register uint64_t r3 __asm__("r3") = a1;
    register uint64_t r4 __asm__("r4") = a2;
    register uint64_t r5 __asm__("r5") = a3;
    register uint64_t r6 __asm__("r6") = a4;
    register uint64_t r11 __asm__("r11") = num;
    __asm__ volatile("sc"
                     : "+r"(r3), "+r"(r4), "+r"(r5), "+r"(r6), "+r"(r11)
                     :
                     : "r0", "r7", "r8", "r9", "r10", "r12",
                       "lr", "ctr", "xer", "cr0", "cr1", "cr5", "cr6", "cr7",
                       "memory");
    return (int64_t)r3;
}

static inline int64_t ps3_lv2_syscall6(uint64_t num, uint64_t a1, uint64_t a2,
                                       uint64_t a3, uint64_t a4, uint64_t a5,
                                       uint64_t a6) {
    register uint64_t r3 __asm__("r3") = a1;
    register uint64_t r4 __asm__("r4") = a2;
    register uint64_t r5 __asm__("r5") = a3;
    register uint64_t r6 __asm__("r6") = a4;
    register uint64_t r7 __asm__("r7") = a5;
    register uint64_t r8 __asm__("r8") = a6;
    register uint64_t r11 __asm__("r11") = num;
    __asm__ volatile("sc"
                     : "+r"(r3), "+r"(r4), "+r"(r5), "+r"(r6), "+r"(r7),
                       "+r"(r8), "+r"(r11)
                     :
                     : "r0", "r9", "r10", "r12",
                       "lr", "ctr", "xer", "cr0", "cr1", "cr5", "cr6", "cr7",
                       "memory");
    return (int64_t)r3;
}

/* LV2 sys_timer_usleep (syscall 141). */
static inline void ps3_usleep(uint32_t usec) {
    (void)ps3_lv2_syscall1(141u, (uint64_t)usec);
}

/* LV2 sys_tty_write (syscall 403): writes to DEX/CFW kernel TTY if attached. */
static inline void ps3_tty_write(const char *msg, uint32_t len) {
    uint32_t written = 0;
    (void)ps3_lv2_syscall4(403u, 0u, (uint64_t)(uintptr_t)msg, len,
                           (uint64_t)(uintptr_t)&written);
}

static inline int32_t ps3_fs_open(const char *path, uint32_t flags, int32_t *fd) {
    return (int32_t)ps3_lv2_syscall6(801u, (uint64_t)(uintptr_t)path,
                                     (uint64_t)flags, (uint64_t)(uintptr_t)fd,
                                     0x1B6u, 0u, 0u);
}

static inline int32_t ps3_fs_write(int32_t fd, const void *buf, uint32_t len,
                                   uint64_t *written) {
    return (int32_t)ps3_lv2_syscall4(803u, (uint64_t)(int64_t)fd,
                                     (uint64_t)(uintptr_t)buf, (uint64_t)len,
                                     (uint64_t)(uintptr_t)written);
}

static inline void ps3_fs_fsync(int32_t fd) {
    (void)ps3_lv2_syscall1(820u, (uint64_t)(int64_t)fd);
}

typedef struct ps3_mem_info {
    uint32_t total_user_memory;
    uint32_t available_user_memory;
} ps3_mem_info_t;

/* LV2 sys_memory_get_user_memory_size (syscall 352). */
static inline int32_t ps3_get_mem_info(ps3_mem_info_t *info) {
    return (int32_t)ps3_lv2_syscall1(352u, (uint64_t)(uintptr_t)info);
}

static inline void ps3_fs_close(int32_t fd) {
    (void)ps3_lv2_syscall1(804u, (uint64_t)(int64_t)fd);
}
#else
typedef struct ps3_mem_info {
    uint32_t total_user_memory;
    uint32_t available_user_memory;
} ps3_mem_info_t;
static inline int32_t ps3_get_mem_info(ps3_mem_info_t *info) {
    if (info) { info->total_user_memory = 0u; info->available_user_memory = 0u; }
    return -1;
}
static inline void ps3_usleep(uint32_t usec) { (void)usec; }
static inline void ps3_tty_write(const char *msg, uint32_t len) { (void)msg; (void)len; }
static inline int32_t ps3_fs_open(const char *p, uint32_t f, int32_t *fd) {
    (void)p; (void)f; if (fd) *fd = -1; return -1;
}
static inline int32_t ps3_fs_write(int32_t fd, const void *b, uint32_t l, uint64_t *w) {
    (void)fd; (void)b; (void)l; if (w) *w = 0; return -1;
}
static inline void ps3_fs_fsync(int32_t fd) { (void)fd; }
static inline void ps3_fs_close(int32_t fd) { (void)fd; }
#endif

#endif /* RE5_PS3_TYPES_H */
