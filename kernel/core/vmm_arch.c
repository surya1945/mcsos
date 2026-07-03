#include <mcsos/kernel/vmm.h>
#include <mcsos/arch/cpu.h>

void vmm_invalidate_page(uint64_t vaddr) {
    cpu_invlpg(vaddr);
}

uint64_t vmm_read_cr3(void) {
    return cpu_read_cr3();
}

void vmm_write_cr3(uint64_t value) {
    cpu_write_cr3(value);
}

uint64_t vmm_read_cr2(void) {
    return cpu_read_cr2();
}
