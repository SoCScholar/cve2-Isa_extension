// Minimal runtime for the CVE2 testbench: console, exit, CSRs, mini printf.
#ifndef SOC_H
#define SOC_H
#include <stdint.h>

#define CONSOLE   (*(volatile uint32_t *)0x10000000)
#define EXIT_REG  (*(volatile uint32_t *)0x10000004)

#define csr_read(csr) ({ uint32_t __v; __asm__ volatile("csrr %0, " #csr : "=r"(__v)); __v; })
#define csr_write(csr, v) __asm__ volatile("csrw " #csr ", %0" :: "r"((uint32_t)(v)))
#define csr_set(csr, v)   __asm__ volatile("csrs " #csr ", %0" :: "r"((uint32_t)(v)))
#define csr_clear(csr, v) __asm__ volatile("csrc " #csr ", %0" :: "r"((uint32_t)(v)))

static inline uint32_t cycles(void)  { return csr_read(mcycle); }
static inline uint32_t instret(void) { return csr_read(minstret); }

void putchar_(char c);
int  printf(const char *fmt, ...);
void exit(int code) __attribute__((noreturn));
#endif
