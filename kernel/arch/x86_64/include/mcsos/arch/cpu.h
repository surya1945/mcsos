#ifndef MCSOS_ARCH_CPU_H
#define MCSOS_ARCH_CPU_H
#include <stdint.h>
static inline void cpu_cli(void) {
    __asm__ volatile ("cli" : : : "memory");
}
static inline void cpu_sti(void) {
    __asm__ volatile ("sti" : : : "memory");
}
static inline void cpu_hlt(void) {
    __asm__ volatile ("hlt" : : : "memory");
}
static inline void cpu_pause(void) {
    __asm__ volatile ("pause" : : : "memory");
}
static inline void cpu_breakpoint(void) {
    __asm__ volatile ("int3" : : : "memory");
}
static inline uint64_t cpu_read_rflags(void) {
    uint64_t flags;
    __asm__ volatile ("pushfq; popq %0" : "=r"(flags) : : "memory");
    return flags;
}
static inline uint64_t cpu_read_cr2(void) {
    uint64_t v;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(v) : : "memory");
    return v;
}
static inline uint64_t cpu_read_cr3(void) {
    uint64_t v;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(v) : : "memory");
    return v;
}
static inline void cpu_write_cr3(uint64_t value) {
    __asm__ volatile ("mov %0, %%cr3" : : "r"(value) : "memory");
}
static inline void cpu_invlpg(uint64_t vaddr) {
    __asm__ volatile ("invlpg (%0)" : : "r"((void *)vaddr) : "memory");
}
__attribute__((noreturn)) static inline void cpu_halt_forever(void) {
    cpu_cli();
    for (;;) {
        cpu_hlt();
    }
}
#endif
