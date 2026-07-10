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
#include <mcsos/kernel/sched.h>
#include <mcsos/kernel/syscall.h>
#include <mcsos/user/m11_elf_loader.h>
#include "mcs_sync.h"
#include "mcs_vfs.h"
#include <mcsos/block.h>
#include <mcsos/fs/m16_mcsfs_journal.h>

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

static mcsos_scheduler_t g_sched;
static mcsos_thread_t g_boot_thread;
static mcsos_thread_t g_thread_a;
static mcsos_thread_t g_thread_b;
static unsigned char g_stack_a[8192] __attribute__((aligned(16)));
static unsigned char g_stack_b[8192] __attribute__((aligned(16)));

static void demo_thread_a(void *arg) {
    (void)arg;
    for (int i = 0; i < 3; i++) {
        log_writeln("[M9] thread A tick");
        mcsos_sched_yield(&g_sched);
    }
    for (;;) {
        mcsos_sched_yield(&g_sched);
    }
}

static void demo_thread_b(void *arg) {
    (void)arg;
    for (int i = 0; i < 3; i++) {
        log_writeln("[M9] thread B tick");
        mcsos_sched_yield(&g_sched);
    }
    for (;;) {
        mcsos_sched_yield(&g_sched);
    }
}

extern void serial_putc(char c);

static int k_yield_current(void) {
    return mcsos_sched_yield(&g_sched);
}

static void k_exit_current(int code) {
    /* M10: scheduler M9 belum punya thread_exit/teardown aman.
     * Untuk smoke test kernel-only, exit_thread wajib gagal terkontrol
     * dulu (bukan mengubah state thread langsung). */
    log_writeln("[M10] exit_thread: teardown belum tersedia di M9");
    log_key_value_hex64("exit_code", (uint64_t)(unsigned)code);
    KERNEL_PANIC("M10: exit_thread stub - scheduler teardown not ready", (uint64_t)(unsigned)code);
}

static int64_t k_write_serial(const char *buf, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        serial_putc(buf[i]);
    }
    return (int64_t)len;
}

#define MCSOS_M10_USER_REGION_BASE  0x0000000000600000ULL
#define MCSOS_M10_USER_REGION_LIMIT 0x0000000000700000ULL

static void m10_syscall_bringup(void) {
    mcsos_syscall_ops_t ops = {
        .get_ticks     = timer_ticks,
        .yield_current = k_yield_current,
        .exit_current  = k_exit_current,
        .write_serial  = k_write_serial,
    };
    mcsos_syscall_init(&ops);
    mcsos_syscall_set_user_region((mcsos_user_region_t){
        .base  = MCSOS_M10_USER_REGION_BASE,
        .limit = MCSOS_M10_USER_REGION_LIMIT,
    });
    log_writeln("[M10] syscall init");

    int64_t r = mcsos_syscall_dispatch(MCSOS_SYS_PING, 0, 0, 0, 0, 0, 0);
    if (r != 0x2605020AL) {
        KERNEL_PANIC("M10 syscall ping failed", (uint64_t)r);
    }
    log_writeln("[M10] syscall ping ok");

    int64_t t = mcsos_syscall_dispatch(MCSOS_SYS_GET_TICKS, 0, 0, 0, 0, 0, 0);
    log_key_value_hex64("m10_get_ticks", (uint64_t)t);
    log_writeln("[M10] syscall get_ticks ok");

    log_writeln("[M10] syscall smoke done");

    /* M10 lanjutan: uji entry int 0x80 sungguhan (kernel-only, DPL 0) */
    long int80_ret;
    __asm__ volatile (
        "movq $0, %%rax\n\t"
        "int $0x80\n\t"
        : "=a"(int80_ret)
        :
        : "rcx", "r11", "memory"
    );
    if (int80_ret != 0x2605020AL) {
        log_key_value_hex64("m10_int80_ret", (uint64_t)int80_ret);
        KERNEL_PANIC("M10 int 0x80 smoke test failed", (uint64_t)int80_ret);
    }
    log_writeln("[M10] syscall int80 ok");
}

static void m11_run_boot_smoke(void) {
    unsigned char image[12288];
    for (unsigned i = 0; i < sizeof(image); ++i) { image[i] = 0; }

    struct m11_elf64_ehdr *eh = (struct m11_elf64_ehdr *)(void *)image;
    eh->e_ident[0] = M11_ELFMAG0;
    eh->e_ident[1] = M11_ELFMAG1;
    eh->e_ident[2] = M11_ELFMAG2;
    eh->e_ident[3] = M11_ELFMAG3;
    eh->e_ident[4] = M11_ELFCLASS64;
    eh->e_ident[5] = M11_ELFDATA2LSB;
    eh->e_ident[6] = M11_EV_CURRENT;
    eh->e_type = M11_ET_EXEC;
    eh->e_machine = M11_EM_X86_64;
    eh->e_version = M11_EV_CURRENT;
    eh->e_entry = 0x0000000000401000ull;
    eh->e_phoff = sizeof(struct m11_elf64_ehdr);
    eh->e_ehsize = sizeof(struct m11_elf64_ehdr);
    eh->e_phentsize = sizeof(struct m11_elf64_phdr);
    eh->e_phnum = 2u;

    struct m11_elf64_phdr *ph = (struct m11_elf64_phdr *)(void *)(image + eh->e_phoff);
    ph[0].p_type = M11_PT_LOAD;
    ph[0].p_flags = M11_PF_R | M11_PF_X;
    ph[0].p_offset = 0x1000u;
    ph[0].p_vaddr = 0x0000000000400000ull;
    ph[0].p_filesz = 16u;
    ph[0].p_memsz = 4096u;
    ph[0].p_align = M11_PAGE_SIZE;
    ph[1].p_type = M11_PT_LOAD;
    ph[1].p_flags = M11_PF_R | M11_PF_W;
    ph[1].p_offset = 0x2000u;
    ph[1].p_vaddr = 0x0000000000401000ull;
    ph[1].p_filesz = 8u;
    ph[1].p_memsz = 4096u;
    ph[1].p_align = M11_PAGE_SIZE;

    struct m11_user_region region;
    region.base = 0x0000000000400000ull;
    region.limit = 0x0000008000000000ull;
    struct m11_process_image_plan plan;

    log_writeln("[M11] elf: plan_load start");
    int rc = m11_elf64_plan_load(image, sizeof(image), region, &plan);
    log_key_value_hex64("m11_plan_rc", (uint64_t)(int64_t)rc);
    if (rc == M11_OK) {
        log_key_value_hex64("m11_entry", plan.entry);
        log_key_value_hex64("m11_segment_count", plan.segment_count);
        log_writeln("[M11] user image plan ready");
    } else {
        log_writeln(m11_error_name(rc));
    }
}

static mcs_ramfs_t g_kernel_ramfs;
static mcs_process_t g_kernel_process;

static void m13_vfs_bringup(void) {
    char buf[32];
    mcs_ssize_t n;
    int fd;
    size_t i;

    mcs_ramfs_init(&g_kernel_ramfs);
    if (mcs_ramfs_seed_file(&g_kernel_ramfs, "/m13_demo.txt",
                             (const uint8_t *)"mcsos-m13-ramfs", 15) != MCS_OK) {
        KERNEL_PANIC("M13: seed file failed", 0);
    }

    g_kernel_process.pid = 1u;
    mcs_fd_table_init(&g_kernel_process.fd_table);
    mcsos_syscall_set_vfs_context(&g_kernel_process, &g_kernel_ramfs);

    fd = mcs_sys_open(&g_kernel_process, &g_kernel_ramfs, "/m13_demo.txt", MCS_O_RDONLY);
    if (fd < 0) {
        KERNEL_PANIC("M13: sys_open demo file failed", (uint64_t)(int64_t)fd);
    }

    for (i = 0; i < sizeof(buf); i++) { buf[i] = 0; }
    n = mcs_sys_read(&g_kernel_process, fd, buf, 15);
    if (n != 15) {
        KERNEL_PANIC("M13: sys_read demo file failed", (uint64_t)(int64_t)n);
    }

    if (mcs_sys_close(&g_kernel_process, fd) != MCS_OK) {
        KERNEL_PANIC("M13: sys_close demo file failed", 0);
    }

    if (mcs_sys_read(&g_kernel_process, fd, buf, 1) != MCS_EBADF) {
        KERNEL_PANIC("M13: use-after-close should return EBADF", 0);
    }

    log_key_value_hex64("m13_demo_bytes_read", (uint64_t)n);
    log_writeln("[M13] vfs/fd/ramfs selftest passed");
}

static unsigned char g_m14_ramdisk_storage[512u * 64u];
static mcsos_blk_device_t g_m14_ramdisk_dev;
static mcsos_ramblk_t g_m14_ramdisk;

static struct m16_blockdev g_m16_dev;

static void m16_fs_bringup(void) {
    m16_dev_init(&g_m16_dev);

    if (m16_format(&g_m16_dev) != M16_E_OK) {
        KERNEL_PANIC("M16: format failed", 0);
    }

    struct m16_super sb;
    int mount_rc = m16_mount(&g_m16_dev, &sb);
    if (mount_rc == M16_E_OK) {
        log_writeln("[M16] journal: empty");
    } else if (mount_rc == M16_E_CORRUPT) {
        log_writeln("[M16] journal: corrupt");
        KERNEL_PANIC("M16: mount reported corrupt journal", (uint64_t)mount_rc);
    } else {
        KERNEL_PANIC("M16: mount failed", (uint64_t)mount_rc);
    }

    if (m16_fsck(&g_m16_dev) != M16_E_OK) {
        KERNEL_PANIC("M16: fsck failed after mount", 0);
    }
    log_writeln("[M16] fsck: clean");

    const uint8_t demo_data[] = { 'm', '1', '6', '-', 'o', 'k' };
    if (m16_write_file(&g_m16_dev, "m16_demo.txt", demo_data, (uint32_t)sizeof(demo_data)) != M16_E_OK) {
        KERNEL_PANIC("M16: write_file demo failed", 0);
    }

    uint8_t readback[16];
    uint32_t readback_size = 0;
    if (m16_read_file(&g_m16_dev, "m16_demo.txt", readback, sizeof(readback), &readback_size) != M16_E_OK) {
        KERNEL_PANIC("M16: read_file demo failed", 0);
    }
    if (readback_size != sizeof(demo_data) || readback[0] != 'm' || readback[5] != 'k') {
        KERNEL_PANIC("M16: read_file demo mismatch", (uint64_t)readback_size);
    }

    /* Re-run recovery explicitly to demonstrate the mount-time replay path,
     * mirroring m16_journal_recover being exercised before the filesystem
     * is exposed to VFS (see panduan Langkah 7 / GDB breakpoint guidance). */
    if (m16_journal_recover(&g_m16_dev) != M16_E_OK) {
        KERNEL_PANIC("M16: explicit journal_recover failed", 0);
    }
    log_writeln("[M16] journal: replayed");

    if (m16_fsck(&g_m16_dev) != M16_E_OK) {
        KERNEL_PANIC("M16: fsck failed after replay", 0);
    }
    log_writeln("[M16] fsck: clean after replay");
    log_writeln("[M16] mcsfs1j bringup ok (host-RAM backed, not yet wired to M14 block device)");
}

static void m14_block_bringup(void) {
    uint8_t pattern[512];
    uint8_t readback[512];
    size_t i;

    mcsos_blk_registry_reset();
    if (mcsos_ramblk_init(&g_m14_ramdisk_dev, &g_m14_ramdisk, "ram0",
                           g_m14_ramdisk_storage, sizeof(g_m14_ramdisk_storage),
                           512u) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: ramblk init failed", 0);
    }
    if (mcsos_blk_register(&g_m14_ramdisk_dev) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: blk_register failed", 0);
    }
    for (i = 0; i < sizeof(pattern); i++) {
        pattern[i] = (uint8_t)(i & 0xFFu);
    }
    if (mcsos_blk_write(&g_m14_ramdisk_dev, 0u, 1u, pattern) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: blk_write demo failed", 0);
    }
    for (i = 0; i < sizeof(readback); i++) {
        readback[i] = 0;
    }
    if (mcsos_blk_read(&g_m14_ramdisk_dev, 0u, 1u, readback) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: blk_read demo failed", 0);
    }
    for (i = 0; i < sizeof(pattern); i++) {
        if (pattern[i] != readback[i]) {
            KERNEL_PANIC("M14: readback mismatch", (uint64_t)i);
        }
    }
    log_key_value_hex64("m14_block_count", g_m14_ramdisk_dev.block_count);
    log_key_value_hex64("m14_block_size", (uint64_t)g_m14_ramdisk_dev.block_size);
    log_writeln("[M14] block layer initialized");
    log_writeln("[M14] ramblk read/write selftest passed");
}
static void m12_sync_selftest(void) {
    mcs_lockdep_state_t boot_lockdep;
    mcs_spinlock_t boot_stats_lock;
    uint64_t boot_counter = 0u;

    mcs_lockdep_init(&boot_lockdep);
    mcs_spin_init(&boot_stats_lock, 10u, "boot_stats");

    if (mcs_lockdep_before_acquire(&boot_lockdep, 10u, "boot_stats") != MCS_SYNC_OK) {
        KERNEL_PANIC("M12 lockdep acquire failed", 0);
    }

    mcs_spin_lock(&boot_stats_lock);
    boot_counter++;
    mcs_spin_unlock(&boot_stats_lock);

    if (mcs_lockdep_after_release(&boot_lockdep, 10u, "boot_stats") != MCS_SYNC_OK) {
        KERNEL_PANIC("M12 lockdep release failed", 0);
    }

    if (mcs_spin_is_locked(&boot_stats_lock)) {
        KERNEL_PANIC("M12 spinlock stuck locked after selftest", 0);
    }

    log_key_value_hex64("m12_boot_counter", boot_counter);
    log_writeln("[M12] sync selftest passed");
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

    /* --- M9: scheduler bring-up ------------------------------------ */
    if (mcsos_scheduler_init(&g_sched, &g_boot_thread) != MCSOS_SCHED_OK) {
        KERNEL_PANIC("M9: mcsos_scheduler_init failed", 0);
    }
    if (mcsos_thread_prepare(&g_thread_a, "demo-a", demo_thread_a, 0,
                              g_stack_a, sizeof(g_stack_a), g_sched.next_id++) != MCSOS_SCHED_OK) {
        KERNEL_PANIC("M9: thread_prepare A failed", 0);
    }
    if (mcsos_thread_prepare(&g_thread_b, "demo-b", demo_thread_b, 0,
                              g_stack_b, sizeof(g_stack_b), g_sched.next_id++) != MCSOS_SCHED_OK) {
        KERNEL_PANIC("M9: thread_prepare B failed", 0);
    }
    if (mcsos_sched_enqueue(&g_sched, &g_thread_a) != MCSOS_SCHED_OK) {
        KERNEL_PANIC("M9: enqueue A failed", 0);
    }
    if (mcsos_sched_enqueue(&g_sched, &g_thread_b) != MCSOS_SCHED_OK) {
        KERNEL_PANIC("M9: enqueue B failed", 0);
    }
    log_writeln("[M9] scheduler initialized");
    m10_syscall_bringup();
    m11_run_boot_smoke();
    m12_sync_selftest();
    m13_vfs_bringup();
    m14_block_bringup();
    m16_fs_bringup();
    mcsos_sched_yield(&g_sched);

    /* --- Enable interrupts dan idle loop -------------------------- */
    log_writeln("[MCSOS:M6] sti: enabling interrupts");
    cpu_sti();

    for (;;) {
        cpu_hlt();
    }
}
