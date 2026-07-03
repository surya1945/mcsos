#!/usr/bin/env bash
set -euo pipefail

printf '[M8] checking repository baseline...\n'
required=(
  kernel/include/mcsos/kmem.h
  kernel/mm/kmem.c
  tests/test_kmem.c
  Makefile
)
for f in "${required[@]}"; do
  if [[ ! -f "$f" ]]; then
    printf '[FAIL] missing %s\n' "$f" >&2
    exit 1
  fi
done

printf '[M8] checking toolchain...\n'
command -v clang >/dev/null
command -v nm >/dev/null
command -v objdump >/dev/null
command -v readelf >/dev/null
command -v make >/dev/null

printf '[M8] tool versions...\n'
clang --version | head -n 1
ld.lld --version 2>/dev/null | head -n 1 || true
make --version | head -n 1

printf '[M8] running make m8-all...\n'
make m8-clean
make m8-all

printf '[M8] verifying evidence files...\n'
test -s build/m8/test_kmem.log
test ! -s build/m8/nm_u.txt
test -s build/m8/readelf_h.txt
grep -q 'PASS' build/m8/test_kmem.log
grep -q 'ELF64' build/m8/readelf_h.txt

printf '[PASS] M8 preflight completed.\n'
