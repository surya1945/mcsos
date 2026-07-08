#include <mcsos/kernel/syscall.h>
#include "mcs_vfs.h"

static mcsos_syscall_ops_t g_ops;
static mcsos_user_region_t g_user_region;
static mcs_process_t *g_vfs_proc = (mcs_process_t *)0;
static mcs_ramfs_t *g_vfs_fs = (mcs_ramfs_t *)0;

static int64_t default_write_serial(const char *buf, size_t len) {
    (void)buf;
    return (int64_t)len;
}

void mcsos_syscall_init(const mcsos_syscall_ops_t *ops) {
    g_ops.get_ticks     = 0;
    g_ops.yield_current = 0;
    g_ops.exit_current  = 0;
    g_ops.write_serial  = default_write_serial;
    if (ops != 0) {
        if (ops->get_ticks     != 0) g_ops.get_ticks     = ops->get_ticks;
        if (ops->yield_current != 0) g_ops.yield_current = ops->yield_current;
        if (ops->exit_current  != 0) g_ops.exit_current  = ops->exit_current;
        if (ops->write_serial  != 0) g_ops.write_serial  = ops->write_serial;
    }
}

void mcsos_syscall_set_user_region(mcsos_user_region_t region) {
    g_user_region = region;
}

void mcsos_syscall_set_vfs_context(void *process, void *ramfs) {
    g_vfs_proc = (mcs_process_t *)process;
    g_vfs_fs = (mcs_ramfs_t *)ramfs;
}

int mcsos_user_check_range(uintptr_t addr, size_t len) {
    if (len == 0u) return 1;
    if (g_user_region.base == 0u || g_user_region.limit <= g_user_region.base) return 0;
    if (addr < g_user_region.base) return 0;
    if (addr > g_user_region.limit) return 0;
    uintptr_t last = addr + (uintptr_t)len - 1u;
    if (last < addr) return 0;               /* overflow */
    if (last >= g_user_region.limit) return 0;
    return 1;
}

int mcsos_copy_from_user(void *dst, const void *src, size_t len) {
    if (len == 0u) return MCSOS_OK;
    if (dst == 0 || src == 0) return MCSOS_EINVAL;
    if (!mcsos_user_check_range((uintptr_t)src, len)) return MCSOS_EFAULT;
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < len; ++i) d[i] = s[i];
    return MCSOS_OK;
}

static int64_t sys_ping(uint64_t a0, uint64_t a1, uint64_t a2,
                         uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    return 0x2605020AL;
}

static int64_t sys_get_ticks(uint64_t a0, uint64_t a1, uint64_t a2,
                              uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    if (g_ops.get_ticks == 0) return MCSOS_EBUSY;
    return (int64_t)g_ops.get_ticks();
}

static int64_t sys_write_serial(uint64_t ptr, uint64_t len, uint64_t a2,
                                 uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a2; (void)a3; (void)a4; (void)a5;
    if (ptr == 0u) return MCSOS_EINVAL;
    if (len > MCSOS_SYSCALL_MAX_WRITE) return MCSOS_EINVAL;
    if (!mcsos_user_check_range((uintptr_t)ptr, (size_t)len)) return MCSOS_EFAULT;
    /* M10: belum ada copy_from_user->kernel_buf di sini karena len bisa besar;
     * untuk smoke test kernel-only, buf sudah dianggap kernel-readable setelah
     * range check. Ini BUKAN fault-containment penuh (lihat Bagian 2B.3). */
    return g_ops.write_serial((const char *)(uintptr_t)ptr, (size_t)len);
}

static int64_t sys_yield(uint64_t a0, uint64_t a1, uint64_t a2,
                          uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    if (g_ops.yield_current == 0) return MCSOS_EBUSY;
    int rc = g_ops.yield_current();
    return (rc == 0) ? MCSOS_OK : MCSOS_EBUSY;
}

static int64_t sys_exit_thread(uint64_t code, uint64_t a1, uint64_t a2,
                                uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    if (g_ops.exit_current == 0) return MCSOS_EBUSY;
    g_ops.exit_current((int)code);
    return MCSOS_OK;
}

/* M13: wrapper dispatch VFS. Path/buffer belum di-copy_from_user penuh,
 * hanya divalidasi lewat mcsos_user_check_range (residual risk yang sama
 * dengan sys_write_serial di atas; lihat OS_panduan_M13.md Bagian 17). */
static int64_t sys_vfs_open(uint64_t path_ptr, uint64_t flags, uint64_t a2,
                             uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a2; (void)a3; (void)a4; (void)a5;
    if (g_vfs_proc == 0 || g_vfs_fs == 0) return MCSOS_EBUSY;
    if (path_ptr == 0u) return MCSOS_EINVAL;
    if (!mcsos_user_check_range((uintptr_t)path_ptr, MCS_MAX_PATH)) return MCSOS_EFAULT;
    return (int64_t)mcs_sys_open(g_vfs_proc, g_vfs_fs, (const char *)(uintptr_t)path_ptr, (uint32_t)flags);
}

static int64_t sys_vfs_read(uint64_t fd, uint64_t buf_ptr, uint64_t len,
                             uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a3; (void)a4; (void)a5;
    if (g_vfs_proc == 0) return MCSOS_EBUSY;
    if (len > 0u && !mcsos_user_check_range((uintptr_t)buf_ptr, (size_t)len)) return MCSOS_EFAULT;
    return (int64_t)mcs_sys_read(g_vfs_proc, (int)fd, (void *)(uintptr_t)buf_ptr, (size_t)len);
}

static int64_t sys_vfs_write(uint64_t fd, uint64_t buf_ptr, uint64_t len,
                              uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a3; (void)a4; (void)a5;
    if (g_vfs_proc == 0) return MCSOS_EBUSY;
    if (len > 0u && !mcsos_user_check_range((uintptr_t)buf_ptr, (size_t)len)) return MCSOS_EFAULT;
    return (int64_t)mcs_sys_write(g_vfs_proc, (int)fd, (const void *)(uintptr_t)buf_ptr, (size_t)len);
}

static int64_t sys_vfs_close(uint64_t fd, uint64_t a1, uint64_t a2,
                              uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    if (g_vfs_proc == 0) return MCSOS_EBUSY;
    return (int64_t)mcs_sys_close(g_vfs_proc, (int)fd);
}

static int64_t sys_vfs_lseek(uint64_t fd, uint64_t offset, uint64_t whence,
                              uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a3; (void)a4; (void)a5;
    if (g_vfs_proc == 0) return MCSOS_EBUSY;
    return (int64_t)mcs_sys_lseek(g_vfs_proc, (int)fd, (long)offset, (int)whence);
}

typedef int64_t (*syscall_fn_t)(uint64_t, uint64_t, uint64_t,
                                 uint64_t, uint64_t, uint64_t);

static syscall_fn_t g_table[MCSOS_SYS_MAX] = {
    sys_ping,
    sys_get_ticks,
    sys_write_serial,
    sys_yield,
    sys_exit_thread,
    sys_vfs_open,
    sys_vfs_read,
    sys_vfs_write,
    sys_vfs_close,
    sys_vfs_lseek
};

int64_t mcsos_syscall_dispatch(uint64_t nr, uint64_t arg0, uint64_t arg1,
                                uint64_t arg2, uint64_t arg3, uint64_t arg4,
                                uint64_t arg5) {
    if (nr >= (uint64_t)MCSOS_SYS_MAX) return MCSOS_ENOSYS;
    syscall_fn_t fn = g_table[nr];
    if (fn == 0) return MCSOS_ENOSYS;
    return fn(arg0, arg1, arg2, arg3, arg4, arg5);
}
