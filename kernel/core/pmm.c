#include <mcsos/kernel/pmm.h>

/* ------------------------------------------------------------------ */
/* Internal state                                                       */
/* ------------------------------------------------------------------ */

static uint8_t  s_bitmap[PMM_BITMAP_BYTES];
static uint64_t s_frame_count;
static uint64_t s_free_frames;
static uint64_t s_used_frames;
static uint64_t s_next_hint;
static int      s_initialized;

/* Tipe minimal tanpa stdint karena kita hanya butuh uint8_t dari pmm.h */
typedef unsigned char      u8;
typedef unsigned long long u64;

/* ------------------------------------------------------------------ */
/* Helper: overflow-safe addition                                       */
/* ------------------------------------------------------------------ */

static int checked_add_u64(u64 a, u64 b, u64 *out) {
    if (a > (~(u64)0) - b) return 0; /* overflow */
    *out = a + b;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Helper: bitmap bit operations                                        */
/* ------------------------------------------------------------------ */

static void bit_set(u64 idx) {
    s_bitmap[idx / 8] |= (u8)(1u << (idx % 8));
}

static void bit_clear(u64 idx) {
    s_bitmap[idx / 8] &= (u8)~(1u << (idx % 8));
}

static int bit_test(u64 idx) {
    return (s_bitmap[idx / 8] >> (idx % 8)) & 1u;
}

/* ------------------------------------------------------------------ */
/* Helper: tandai range [base, base+length) sebagai used               */
/* ------------------------------------------------------------------ */

static void mark_range_used(u64 base, u64 length) {
    u64 end;
    if (!checked_add_u64(base, length, &end)) return;
    /* Alignment bawah ke frame boundary */
    u64 frame_start = base / PMM_FRAME_SIZE;
    u64 frame_end   = (end + PMM_FRAME_SIZE - 1) / PMM_FRAME_SIZE;
    if (frame_end > s_frame_count) frame_end = s_frame_count;
    for (u64 i = frame_start; i < frame_end; i++) {
        if (!bit_test(i)) {
            bit_set(i);
            if (s_free_frames > 0) s_free_frames--;
            s_used_frames++;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Helper: tandai range [base, base+length) sebagai free               */
/* (hanya untuk region USABLE)                                         */
/* ------------------------------------------------------------------ */

static void mark_range_free(u64 base, u64 length) {
    u64 end;
    if (!checked_add_u64(base, length, &end)) return;
    /* Konservatif: align base ke atas, end ke bawah */
    u64 frame_start = (base + PMM_FRAME_SIZE - 1) / PMM_FRAME_SIZE;
    u64 frame_end   =  end  / PMM_FRAME_SIZE;
    if (frame_end > s_frame_count) frame_end = s_frame_count;
    for (u64 i = frame_start; i < frame_end; i++) {
        if (bit_test(i)) {
            bit_clear(i);
            s_free_frames++;
            if (s_used_frames > 0) s_used_frames--;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Public API                                                           */
/* ------------------------------------------------------------------ */

void pmm_zero_state(void) {
    for (u64 i = 0; i < PMM_BITMAP_BYTES; i++) s_bitmap[i] = 0;
    s_frame_count = 0;
    s_free_frames = 0;
    s_used_frames = 0;
    s_next_hint   = 0;
    s_initialized = 0;
}

int pmm_init_from_map(const boot_mem_region_t *regions, uint64_t count) {
    if (!regions || count == 0) return 0;

    s_frame_count = PMM_MAX_FRAMES;
    s_free_frames = 0;
    s_used_frames = s_frame_count;

    /* Langkah 1: semua frame dianggap USED */
    for (u64 i = 0; i < PMM_BITMAP_BYTES; i++) s_bitmap[i] = 0xFF;

    /* Langkah 2: buka region USABLE menjadi free */
    for (u64 i = 0; i < count; i++) {
        if (regions[i].type == BOOT_MEM_USABLE) {
            mark_range_free(regions[i].base, regions[i].length);
        }
    }

    /* Langkah 3: frame 0 selalu reserved */
    if (!bit_test(0)) {
        bit_set(0);
        if (s_free_frames > 0) s_free_frames--;
        s_used_frames++;
    }

    /* Langkah 4: paksa semua non-USABLE kembali menjadi used
       (menangani overlap firmware) */
    for (u64 i = 0; i < count; i++) {
        if (regions[i].type != BOOT_MEM_USABLE) {
            mark_range_used(regions[i].base, regions[i].length);
        }
    }

    s_next_hint   = 1; /* mulai dari frame 1, bukan frame 0 */
    s_initialized = 1;
    return 1;
}

uint64_t pmm_alloc_frame(void) {
    if (!s_initialized || s_free_frames == 0) return PMM_INVALID_FRAME;

    /* Linear scan dengan hint */
    for (u64 pass = 0; pass < 2; pass++) {
        u64 start = (pass == 0) ? s_next_hint : 1;
        u64 end   = (pass == 0) ? s_frame_count : s_next_hint;
        for (u64 i = start; i < end; i++) {
            if (!bit_test(i)) {
                bit_set(i);
                s_free_frames--;
                s_used_frames++;
                s_next_hint = i + 1;
                if (s_next_hint >= s_frame_count) s_next_hint = 1;
                return i * PMM_FRAME_SIZE;
            }
        }
    }
    return PMM_INVALID_FRAME;
}

int pmm_free_frame(uint64_t phys_addr) {
    /* Validasi alignment */
    if (phys_addr % PMM_FRAME_SIZE != 0) return 0;
    /* Tolak frame 0 */
    if (phys_addr == 0) return 0;
    u64 idx = phys_addr / PMM_FRAME_SIZE;
    /* Tolak out-of-range */
    if (idx >= s_frame_count) return 0;
    /* Tolak double-free */
    if (!bit_test(idx)) return 0;

    bit_clear(idx);
    s_free_frames++;
    if (s_used_frames > 0) s_used_frames--;
    /* Update hint agar alokasi berikutnya bisa pakai frame ini */
    if (idx < s_next_hint) s_next_hint = idx;
    return 1;
}

int pmm_reserve_range(uint64_t base, uint64_t length) {
    if (!s_initialized) return 0;
    mark_range_used(base, length);
    return 1;
}

int pmm_is_frame_free(uint64_t phys_addr) {
    if (phys_addr % PMM_FRAME_SIZE != 0) return 0;
    u64 idx = phys_addr / PMM_FRAME_SIZE;
    if (idx >= s_frame_count) return 0;
    return !bit_test(idx);
}

uint64_t pmm_free_count(void)  { return s_free_frames;  }
uint64_t pmm_used_count(void)  { return s_used_frames;  }
uint64_t pmm_frame_count(void) { return s_frame_count;  }
