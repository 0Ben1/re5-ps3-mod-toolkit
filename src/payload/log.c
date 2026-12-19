#include "log.h"

#define LOG_MAX_WRITES      240u
#define LOG_USB_PORT_COUNT  8u
#define LOG_USB_MAX_RETRIES 24u

static const char *const k_usb_paths[LOG_USB_PORT_COUNT] = {
    "/dev_usb000/re5_mod.log",
    "/dev_usb001/re5_mod.log",
    "/dev_usb002/re5_mod.log",
    "/dev_usb003/re5_mod.log",
    "/dev_usb004/re5_mod.log",
    "/dev_usb005/re5_mod.log",
    "/dev_usb006/re5_mod.log",
    "/dev_usb007/re5_mod.log",
};

static const char k_hdd_path[] = "/dev_hdd0/re5_mod.log";

static volatile uint32_t g_log_lock = 0u;
static int32_t g_usb_idx = -1;
static uint32_t g_usb_retries = 0u;
static uint32_t g_hdd_opened = 0u;
static uint32_t g_hdd_fails = 0u;
static uint32_t g_log_writes = 0u;

static void write_fsync_close(int32_t fd, const char *buf, uint32_t len) {
    uint64_t written = 0u;
    (void)ps3_fs_write(fd, buf, len, &written);
    ps3_fs_fsync(fd);
    ps3_fs_close(fd);
}

void re5_log_raw(const char *msg, uint32_t len) {
    int32_t fd = -1;

    if (!msg || len == 0u) {
        return;
    }
    ps3_tty_write(msg, len);

    if (g_log_writes >= LOG_MAX_WRITES) {
        return;
    }
    if (__sync_lock_test_and_set(&g_log_lock, 1u) != 0u) {
        return;
    }

    /* 1. Mirror to internal HDD (/dev_hdd0/re5_mod.log) independently of USB. */
    if (g_hdd_fails < 8u) {
        uint32_t hflags = g_hdd_opened
            ? (PS3_FS_O_WRONLY | PS3_FS_O_CREAT | PS3_FS_O_APPEND)
            : (PS3_FS_O_WRONLY | PS3_FS_O_CREAT | PS3_FS_O_TRUNC);
        fd = -1;
        if (ps3_fs_open(k_hdd_path, hflags, &fd) == 0 && fd >= 0) {
            g_hdd_opened = 1u;
            write_fsync_close(fd, msg, len);
        } else {
            g_hdd_fails += 1u;
        }
    }

    /* 2. Mirror to USB (/dev_usb000..007/re5_mod.log), with fsync(820) like GH-port. */
    if (g_usb_idx < 0 && g_usb_retries < LOG_USB_MAX_RETRIES) {
        uint32_t i;
        uint32_t uflags = PS3_FS_O_WRONLY | PS3_FS_O_CREAT | PS3_FS_O_TRUNC;
        for (i = 0u; i < LOG_USB_PORT_COUNT; ++i) {
            fd = -1;
            if (ps3_fs_open(k_usb_paths[i], uflags, &fd) == 0 && fd >= 0) {
                g_usb_idx = (int32_t)i;
                write_fsync_close(fd, msg, len);
                break;
            }
        }
        if (g_usb_idx < 0) {
            g_usb_retries += 1u;
        }
    } else if (g_usb_idx >= 0) {
        uint32_t uflags = PS3_FS_O_WRONLY | PS3_FS_O_CREAT | PS3_FS_O_APPEND;
        fd = -1;
        if (ps3_fs_open(k_usb_paths[g_usb_idx], uflags, &fd) == 0 && fd >= 0) {
            write_fsync_close(fd, msg, len);
        } else {
            g_usb_idx = -1;
            g_usb_retries += 1u;
        }
    }

    g_log_writes += 1u;
    __sync_lock_release(&g_log_lock);
}

void re5_log_line(const char *msg) {
    uint32_t n = 0u;
    if (!msg) {
        return;
    }
    while (msg[n] != '\0' && n < 240u) {
        n += 1u;
    }
    re5_log_raw(msg, n);
}

size_t re5_fmt_str(char *dst, size_t cap, size_t pos, const char *src) {
    while (*src != '\0' && pos + 1u < cap) {
        dst[pos++] = *src++;
    }
    if (cap > 0u) {
        dst[pos] = '\0';
    }
    return pos;
}

size_t re5_fmt_u32(char *dst, size_t cap, size_t pos, uint32_t val) {
    char tmp[12];
    size_t n = 0u;
    if (val == 0u) {
        return re5_fmt_str(dst, cap, pos, "0");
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

size_t re5_fmt_hex32(char *dst, size_t cap, size_t pos, uint32_t val) {
    static const char hex[] = "0123456789ABCDEF";
    int shift = 28;
    pos = re5_fmt_str(dst, cap, pos, "0x");
    while (shift >= 0 && pos + 1u < cap) {
        dst[pos++] = hex[(val >> shift) & 0xFu];
        shift -= 4;
    }
    if (cap > 0u) {
        dst[pos] = '\0';
    }
    return pos;
}
