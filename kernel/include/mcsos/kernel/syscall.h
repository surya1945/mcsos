#ifndef MCSOS_KERNEL_SYSCALL_H
#define MCSOS_KERNEL_SYSCALL_H

#include <stddef.h>
#include <stdint.h>

#define MCSOS_SYSCALL_ABI_VERSION  1u
#define MCSOS_SYSCALL_INT80_VECTOR 0x80u
#define MCSOS_SYSCALL_MAX_WRITE    4096u

typedef enum mcsos_syscall_nr {
    MCSOS_SYS_PING          = 0,
    MCSOS_SYS_GET_TICKS     = 1,
    MCSOS_SYS_WRITE_SERIAL  = 2,
    MCSOS_SYS_YIELD         = 3,
    MCSOS_SYS_EXIT_THREAD   = 4,
    /* M13: VFS file I/O awal. Angka ini masih pendidikan/subject-to-change
     * sebelum ABI final (lihat OS_panduan_M13.md Bagian 7.3). */
    MCSOS_SYS_VFS_OPEN      = 5,
    MCSOS_SYS_VFS_READ      = 6,
    MCSOS_SYS_VFS_WRITE     = 7,
    MCSOS_SYS_VFS_CLOSE     = 8,
    MCSOS_SYS_VFS_LSEEK     = 9,
    MCSOS_SYS_MAX           = 10
} mcsos_syscall_nr_t;

typedef enum mcsos_syscall_status {
    MCSOS_OK     = 0,
    MCSOS_EPERM  = -1,
    MCSOS_EFAULT = -14,
    MCSOS_EBUSY  = -16,
    MCSOS_EINVAL = -22,
    MCSOS_ENOSYS = -38
} mcsos_syscall_status_t;

typedef struct mcsos_user_region {
    uintptr_t base;
    uintptr_t limit;
} mcsos_user_region_t;

/* Callback ops: syscall layer tidak boleh depend langsung ke scheduler,
 * timer, atau serial driver. Semua dihubungkan lewat mcsos_syscall_init(). */
typedef struct mcsos_syscall_ops {
    uint64_t (*get_ticks)(void);
    int      (*yield_current)(void);   /* 0 = ok, non-zero = gagal */
    void     (*exit_current)(int code);
    int64_t  (*write_serial)(const char *buf, size_t len);
} mcsos_syscall_ops_t;

void mcsos_syscall_init(const mcsos_syscall_ops_t *ops);
void mcsos_syscall_set_user_region(mcsos_user_region_t region);
int  mcsos_user_check_range(uintptr_t addr, size_t len);
int  mcsos_copy_from_user(void *dst, const void *src, size_t len);
int64_t mcsos_syscall_dispatch(uint64_t nr, uint64_t arg0, uint64_t arg1,
                                uint64_t arg2, uint64_t arg3, uint64_t arg4,
                                uint64_t arg5);

/* M13: binding VFS process/ramfs context. Tipe disengaja opaque (void *)
 * di sini agar syscall.h tetap tidak depend langsung ke mcs_vfs.h;
 * cast ke tipe konkret dilakukan di dalam syscall.c. */
void mcsos_syscall_set_vfs_context(void *process, void *ramfs);

#endif
