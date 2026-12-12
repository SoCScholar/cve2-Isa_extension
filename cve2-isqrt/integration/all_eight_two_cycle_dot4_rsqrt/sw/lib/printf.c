// Small printf: %d %u %x %X %c %s %%, optional 0 flag and width.
#include <stdarg.h>
#include "soc.h"

void putchar_(char c) { CONSOLE = (uint32_t)(unsigned char)c; }

static void put_num(uint32_t v, int base, int upper, int neg, int width, int zero) {
  char buf[12]; int n = 0;
  if (v == 0) buf[n++] = '0';
  while (v) { uint32_t d = v % base; buf[n++] = d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10; v /= base; }
  if (neg) buf[n++] = '-';
  for (int i = n; i < width; i++) putchar_(zero ? '0' : ' ');
  while (n) putchar_(buf[--n]);
}

int printf(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  for (; *fmt; fmt++) {
    if (*fmt != '%') { putchar_(*fmt); continue; }
    fmt++;
    int zero = 0, width = 0;
    if (*fmt == '0') { zero = 1; fmt++; }
    while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
    switch (*fmt) {
      case 'd': { int32_t v = va_arg(ap, int32_t); put_num(v < 0 ? -(uint32_t)v : (uint32_t)v, 10, 0, v < 0, width, zero); break; }
      case 'u': put_num(va_arg(ap, uint32_t), 10, 0, 0, width, zero); break;
      case 'x': put_num(va_arg(ap, uint32_t), 16, 0, 0, width, zero); break;
      case 'X': put_num(va_arg(ap, uint32_t), 16, 1, 0, width, zero); break;
      case 'c': putchar_((char)va_arg(ap, int)); break;
      case 's': { const char *s = va_arg(ap, const char *); while (*s) putchar_(*s++); break; }
      case '%': putchar_('%'); break;
      default: putchar_('?'); break;
    }
  }
  va_end(ap);
  return 0;
}
