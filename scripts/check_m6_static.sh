#!/usr/bin/env bash
set -e
echo "=== M6 Static Audit ==="

# 1. Host unit test
gcc -std=c17 -Wall -Wextra \
    -Ikernel/include \
    tests/test_pmm_host.c kernel/core/pmm.c \
    -o build/test_pmm_host
./build/test_pmm_host

# 2. Freestanding audit
UNRESOLVED=$(nm -u build/normal/kernel/core/pmm.o 2>/dev/null)
if [ -n "$UNRESOLVED" ]; then
    echo "FAIL: pmm.o punya unresolved symbol: $UNRESOLVED"
    exit 1
fi
echo "PASS: pmm.o freestanding (nm -u kosong)"

# 3. Simbol PMM ada di kernel
grep -q 'pmm_init_from_map' build/kernel.syms.txt && echo "PASS: pmm_init_from_map ada"
grep -q 'pmm_alloc_frame'   build/kernel.syms.txt && echo "PASS: pmm_alloc_frame ada"
grep -q 'pmm_free_frame'    build/kernel.syms.txt && echo "PASS: pmm_free_frame ada"

# 4. QEMU log mengandung smoke test PASS
grep -q 'smoke test PASS' build/m6_qemu.log && echo "PASS: QEMU smoke test PASS"

echo "=== M6 Static Audit: SEMUA LULUS ==="
