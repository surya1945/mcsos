#include <mcsos/kernel/vmm.h>

/* Stub host: tidak boleh menjalankan instruksi privileged asli di user-space Linux.
 * Tujuannya hanya membuat kernel/core/vmm.c bisa link dan diuji logikanya di host. */

static uint64_t g_fake_cr3 = 0;

void vmm_invalidate_page(uint64_t vaddr) {
    (void)vaddr;
}

uint64_t vmm_read_cr2(void) {
    return 0;
}

uint64_t vmm_read_cr3(void) {
    return g_fake_cr3;
}

void vmm_write_cr3(uint64_t value) {
    g_fake_cr3 = value;
}
