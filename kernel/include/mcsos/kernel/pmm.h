#ifndef MCSOS_KERNEL_PMM_H
#define MCSOS_KERNEL_PMM_H

#include <stdint.h>

/* Ukuran frame fisik: 4096 byte */
#define PMM_FRAME_SIZE     4096ULL
/* Batas fisik maksimum yang dikelola: 4 GiB awal */
#define PMM_MAX_PHYS_BYTES (4ULL * 1024 * 1024 * 1024)
#define PMM_MAX_FRAMES     (PMM_MAX_PHYS_BYTES / PMM_FRAME_SIZE)
#define PMM_BITMAP_BYTES   (PMM_MAX_FRAMES / 8)

/* Nilai gagal alokasi */
#define PMM_INVALID_FRAME  (~(uint64_t)0)

/* Tipe region dari bootloader */
typedef enum {
    BOOT_MEM_USABLE    = 1,
    BOOT_MEM_RESERVED  = 2,
    BOOT_MEM_ACPI      = 3,
    BOOT_MEM_BAD       = 4,
    BOOT_MEM_OTHER     = 5,
} boot_mem_type_t;

/* Satu entri memory map dari bootloader */
typedef struct {
    uint64_t       base;
    uint64_t       length;
    boot_mem_type_t type;
} boot_mem_region_t;

/* Inisialisasi state PMM ke nol — panggil sebelum pmm_init_from_map */
void     pmm_zero_state(void);

/* Inisialisasi bitmap dari array boot_mem_region_t */
int      pmm_init_from_map(const boot_mem_region_t *regions, uint64_t count);

/* Alokasi satu frame fisik; mengembalikan PMM_INVALID_FRAME jika gagal */
uint64_t pmm_alloc_frame(void);

/* Bebaskan satu frame; menolak non-aligned, nol, out-of-range, double-free */
int      pmm_free_frame(uint64_t phys_addr);

/* Paksa range [base, base+length) menjadi reserved (tidak bisa dialokasi) */
int      pmm_reserve_range(uint64_t base, uint64_t length);

/* Query status frame */
int      pmm_is_frame_free(uint64_t phys_addr);

/* Statistik */
uint64_t pmm_free_count(void);
uint64_t pmm_used_count(void);
uint64_t pmm_frame_count(void);

#endif /* MCSOS_KERNEL_PMM_H */
