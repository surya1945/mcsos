#include <stdint.h>
#include <mcsos/arch/cpu.h>
#include <mcsos/arch/idt.h>
#include <mcsos/arch/pic.h>
#include <mcsos/arch/pit.h>
#include <mcsos/kernel/log.h>
#include <mcsos/kernel/panic.h>
#include <mcsos/kernel/pmm.h>
#include <mcsos/kernel/vmm.h>
#include <mcsos/kernel/version.h>
#include <mcsos/kmem.h>

extern char __kernel_start[];
extern char __kernel_end[];

static const boot_mem_region_t g_boot_map[] = {
    { .base = 0x0000000000000000ULL, .length = 0x0000000000001000ULL, .type = BOOT_MEM_RESERVED },
    { .base = 0x0000000000001000ULL, .length = 0x000000000009F000ULL, .type = BOOT_MEM_USABLE   },
    { .base = 0x00000000000A0000ULL, .length = 0x0000000000060000ULL, .type = BOOT_MEM_RESERVED },
    { .base = 0x0000000000100000ULL, .length = 0x0000000007F00000ULL, .type = BOOT_MEM_USABLE   },
};
#define BOOT_MAP_COUNT (sizeof(g_boot_map) / sizeof(g_boot_map[0]))

static struct vmm_space g_kernel_space;

static uint64_t kernel_vmm_alloc(void *ctx) {
    (void)ctx;
    return pmm_alloc_frame();
}

static void kernel_vmm_free(void *ctx, uint64_t frame_paddr) {
    (void)ctx;
    pmm_free_frame(frame_paddr);
}

/* CATATAN: identity map sementara. Kernel ini belum punya HHDM;
 * asumsi region fisik rendah di g_boot_map sudah identity-mapped
 * oleh boot stage sebelum kmain() berjalan. */
static void *kernel_phys_to_virt(void *ctx, uint64_t paddr) {
    (void)ctx;
    return (void *)paddr;
}

#define M8_BOOT_HEAP_SIZE (64u * 1024u)
static unsigned char m8_boot_heap[M8_BOOT_HEAP_SIZE] __attribute__((aligned(4096)));

static void m8_heap_bootstrap(void) {
    int rc = kmem_init(m8_boot_heap, sizeof(m8_boot_heap));
    if (rc != 0) {
        KERNEL_PANIC("M8: kmem_init failed", (uint64_t)rc);
    }

    void *probe = kmem_alloc(128);
    if (probe == 0) {
        KERNEL_PANIC("M8: kmem_alloc probe failed", 0);
    }

    if (kmem_free_checked(probe) != 0) {
        KERNEL_PANIC("M8: kmem_free_checked probe failed", 0);
    }

    kmem_stats_t st;
    kmem_get_stats(&st);
    log_writeln("[MCSOS:M8] kmem: heap initialized");
    log_key_value_hex64("m8_total_bytes", (uint64_t)st.total_bytes);
    log_key_value_hex64("m8_free_bytes", (uint64_t)st.free_bytes);
    log_key_value_hex64("m8_largest_free", (uint64_t)st.largest_free);
    log_key_value_hex64("m8_block_count", (uint64_t)st.block_count);
}

void kmain(void) {
    cpu_cli();
    log_init();
    log_write(MCSOS_NAME);
    log_write(" ");
    log_write(MCSOS_VERSION);
    log_write(" ");
    log_write(MCSOS_MILESTONE);
    log_writeln(" kernel entered");
    log_writeln("[MCSOS:M6] boot: physical memory manager bring-up start");

    /* --- M5: IDT, PIC, PIT ---------------------------------------- */
    x86_64_idt_init();
    pic_remap(PIC_MASTER_OFFSET, PIC_SLAVE_OFFSET);
    pic_mask_all();
    pic_unmask_irq(0u);
    pit_configure_hz(100u);
    log_writeln("[MCSOS:M6] m5: idt/pic/pit ok");

    /* --- M6: PMM init --------------------------------------------- */
    pmm_zero_state();
    if (!pmm_init_from_map(g_boot_map, BOOT_MAP_COUNT)) {
        KERNEL_PANIC("pmm_init_from_map failed", 0);
    }
    log_writeln("[MCSOS:M6] pmm: init ok");
    log_key_value_hex64("frame_count", pmm_frame_count());
    log_key_value_hex64("free_frames", pmm_free_count());
    log_key_value_hex64("used_frames", pmm_used_count());

    /* --- M6: smoke test alloc/free -------------------------------- */
    uint64_t f1 = pmm_alloc_frame();
    if (f1 == PMM_INVALID_FRAME) {
        KERNEL_PANIC("pmm_alloc_frame f1 returned INVALID", 0);
    }
    log_key_value_hex64("alloc_f1", f1);

    uint64_t f2 = pmm_alloc_frame();
    if (f2 == PMM_INVALID_FRAME) {
        KERNEL_PANIC("pmm_alloc_frame f2 returned INVALID", 0);
    }
    log_key_value_hex64("alloc_f2", f2);

    if (!pmm_free_frame(f1)) {
        KERNEL_PANIC("pmm_free_frame f1 failed", f1);
    }
    log_writeln("[MCSOS:M6] pmm: free f1 ok");

    if (!pmm_free_frame(f2)) {
        KERNEL_PANIC("pmm_free_frame f2 failed", f2);
    }
    log_writeln("[MCSOS:M6] pmm: free f2 ok");

    log_key_value_hex64("free_after", pmm_free_count());
    log_writeln("[MCSOS:M6] pmm: smoke test PASS");

    /* --- M7: VMM core init (mapping only, TIDAK aktivasi CR3) ----- */
    uint64_t vmm_root = pmm_alloc_frame();
    if (vmm_root == PMM_INVALID_FRAME) {
        KERNEL_PANIC("M7: cannot allocate root page table", 0);
    }
    uint64_t *vmm_root_virt = (uint64_t *)kernel_phys_to_virt(0, vmm_root);
    for (int vmm_i = 0; vmm_i < 512; vmm_i++) {
        vmm_root_virt[vmm_i] = 0;
    }
    if (vmm_space_init(&g_kernel_space, vmm_root, 0,
                        kernel_vmm_alloc, kernel_vmm_free, kernel_phys_to_virt) != VMM_MAP_OK) {
        KERNEL_PANIC("M7: vmm_space_init failed", 0);
    }
    log_writeln("[MCSOS:M7] vmm: core initialized");

    /* --- M8: kernel heap bootstrap --------------------------------- */
    log_writeln("[MCSOS:M8] boot: kernel heap bring-up start");
    m8_heap_bootstrap();

    /* --- Enable interrupts dan idle loop -------------------------- */
    log_writeln("[MCSOS:M6] sti: enabling interrupts");
    cpu_sti();

    for (;;) {
        cpu_hlt();
    }
}
