#ifndef RE5_LOG_H
#define RE5_LOG_H

#include "../common/ps3_types.h"

void re5_log_raw(const char *msg, uint32_t len);
void re5_log_line(const char *msg);

size_t re5_fmt_str(char *dst, size_t cap, size_t pos, const char *src);
size_t re5_fmt_u32(char *dst, size_t cap, size_t pos, uint32_t val);
size_t re5_fmt_hex32(char *dst, size_t cap, size_t pos, uint32_t val);

#endif /* RE5_LOG_H */
