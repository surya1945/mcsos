/*
 * Host unit test untuk PMM M6.
 * Dikompil dengan gcc/clang HOST (bukan freestanding),
 * sehingga boleh memakai stdio dan stdlib.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

/* Sertakan pmm.h langsung — path relatif dari root repo */
#include "../kernel/include/mcsos/kernel/pmm.h"

/* ------------------------------------------------------------------ */
/* Minimal stub: pmm.c memakai tipe internal u8/u64 dari stdint.h host */
/* Kompil pmm.c bersama test ini dengan -I kernel/include              */
/* ------------------------------------------------------------------ */

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { printf("  PASS: %s\n", msg); g_pass++; } \
    else       { printf("  FAIL: %s\n", msg); g_fail++; } \
} while(0)

/* ------------------------------------------------------------------ */
/* Test 1: inisialisasi tiga region sederhana                          */
/* ------------------------------------------------------------------ */
static void test_basic_init(void) {
    printf("[T1] Basic init tiga region\n");

    boot_mem_region_t map[] = {
        { .base = 0x0000,        .length = 0x1000,   .type = BOOT_MEM_RESERVED }, /* low 4K */
        { .base = 0x1000,        .length = 0x9F000,  .type = BOOT_MEM_USABLE   }, /* ~636K */
        { .base = 0x100000,      .length = 0xF00000, .type = BOOT_MEM_USABLE   }, /* 15 MiB */
        { .base = 0xFF000,       .length = 0x1000,   .type = BOOT_MEM_RESERVED }, /* BIOS area */
    };
    uint64_t n = sizeof(map) / sizeof(map[0]);

    pmm_zero_state();
    int ok = pmm_init_from_map(map, n);
    CHECK(ok == 1, "pmm_init_from_map berhasil");
    CHECK(pmm_frame_count() == PMM_MAX_FRAMES, "frame_count == PMM_MAX_FRAMES");
    CHECK(pmm_free_count() > 0, "ada frame bebas setelah init");
    CHECK(pmm_free_count() + pmm_used_count() == pmm_frame_count(),
          "invariant: free + used == total");
    CHECK(!pmm_is_frame_free(0), "frame 0 selalu reserved");
}

/* ------------------------------------------------------------------ */
/* Test 2: alokasi dan pembebasan frame                                */
/* ------------------------------------------------------------------ */
static void test_alloc_free(void) {
    printf("[T2] Alokasi dan pembebasan frame\n");

    boot_mem_region_t map[] = {
        { .base = 0x0,      .length = 0x1000,   .type = BOOT_MEM_RESERVED },
        { .base = 0x1000,   .length = 0xFF000,  .type = BOOT_MEM_USABLE   },
    };
    pmm_zero_state();
    pmm_init_from_map(map, 2);

    uint64_t free_before = pmm_free_count();
    uint64_t f1 = pmm_alloc_frame();
    CHECK(f1 != PMM_INVALID_FRAME, "alloc frame pertama berhasil");
    CHECK(f1 % PMM_FRAME_SIZE == 0, "frame pertama aligned 4096");
    CHECK(f1 != 0, "frame pertama bukan frame 0");
    CHECK(pmm_free_count() == free_before - 1, "free_count berkurang 1 setelah alloc");

    uint64_t f2 = pmm_alloc_frame();
    CHECK(f2 != PMM_INVALID_FRAME, "alloc frame kedua berhasil");
    CHECK(f2 != f1, "frame kedua berbeda dari pertama");

    int freed = pmm_free_frame(f1);
    CHECK(freed == 1, "free frame pertama berhasil");
    CHECK(pmm_free_count() == free_before - 1, "free_count kembali naik setelah free f1");
    CHECK(!pmm_is_frame_free(f2), "frame kedua masih used");
    CHECK(pmm_is_frame_free(f1), "frame pertama kini free");
}

/* ------------------------------------------------------------------ */
/* Test 3: double-free, free frame 0, free non-aligned ditolak        */
/* ------------------------------------------------------------------ */
static void test_invalid_free(void) {
    printf("[T3] Invalid free ditolak\n");

    boot_mem_region_t map[] = {
        { .base = 0x0,    .length = 0x1000,  .type = BOOT_MEM_RESERVED },
        { .base = 0x1000, .length = 0xF000,  .type = BOOT_MEM_USABLE   },
    };
    pmm_zero_state();
    pmm_init_from_map(map, 2);

    uint64_t f = pmm_alloc_frame();
    CHECK(f != PMM_INVALID_FRAME, "alloc untuk setup test 3");

    CHECK(pmm_free_frame(f)  == 1, "free pertama berhasil");
    CHECK(pmm_free_frame(f)  == 0, "double-free ditolak");
    CHECK(pmm_free_frame(0)  == 0, "free frame 0 ditolak");
    CHECK(pmm_free_frame(0x1500) == 0, "free non-aligned ditolak");
}

/* ------------------------------------------------------------------ */
/* Test 4: reserve_range menutup region yang sebelumnya free          */
/* ------------------------------------------------------------------ */
static void test_reserve_range(void) {
    printf("[T4] reserve_range menutup frame\n");

    boot_mem_region_t map[] = {
        { .base = 0x0,    .length = 0x1000,   .type = BOOT_MEM_RESERVED },
        { .base = 0x1000, .length = 0x10000,  .type = BOOT_MEM_USABLE   },
    };
    pmm_zero_state();
    pmm_init_from_map(map, 2);

    /* Frame 0x2000 seharusnya free */
    CHECK(pmm_is_frame_free(0x2000), "0x2000 free sebelum reserve");

    pmm_reserve_range(0x2000, 0x1000);
    CHECK(!pmm_is_frame_free(0x2000), "0x2000 tidak free setelah reserve");

    uint64_t f = pmm_alloc_frame();
    /* Pastikan alloc tidak mengembalikan frame yang direserve */
    if (f != PMM_INVALID_FRAME) {
        CHECK(f != 0x2000, "alloc tidak mengembalikan frame reserved 0x2000");
        pmm_free_frame(f);
    }
}

/* ------------------------------------------------------------------ */
/* Test 5: non-usable menimpa usable (overlap firmware)               */
/* ------------------------------------------------------------------ */
static void test_nonusable_wins(void) {
    printf("[T5] Non-usable menimpa usable\n");

    /* Region 0x5000–0x6000 usable tapi juga di-overlap non-usable */
    boot_mem_region_t map[] = {
        { .base = 0x0,    .length = 0x1000,  .type = BOOT_MEM_RESERVED },
        { .base = 0x1000, .length = 0xF000,  .type = BOOT_MEM_USABLE   },
        { .base = 0x5000, .length = 0x1000,  .type = BOOT_MEM_RESERVED },
    };
    pmm_zero_state();
    pmm_init_from_map(map, 3);

    CHECK(!pmm_is_frame_free(0x5000),
          "frame 0x5000 tidak free karena ditimpa reserved");
    CHECK(pmm_is_frame_free(0x4000),
          "frame 0x4000 tetap free (usable, tidak overlap)");
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */
int main(void) {
    printf("=== M6 PMM host unit test ===\n");
    test_basic_init();
    test_alloc_free();
    test_invalid_free();
    test_reserve_range();
    test_nonusable_wins();
    printf("\nHasil: %d PASS, %d FAIL\n", g_pass, g_fail);
    if (g_fail > 0) {
        printf("M6 PMM host unit test: FAIL\n");
        return 1;
    }
    printf("M6 PMM host unit test: PASS\n");
    return 0;
}
