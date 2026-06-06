# Threat Model Ringkas M1 - Toolchain dan Lingkungan

## Assets

1. Source code MCSOS.
2. Script build dan test.
3. Toolchain compiler, linker, assembler, emulator, dan debugger.
4. Artefak generated: object, ELF, log, dan metadata.
5. Bukti praktikum dan laporan.

## Trust Assumptions

1. Paket Ubuntu/Debian berasal dari repository resmi atau mirror kampus yang disetujui.
2. Mahasiswa tidak mengubah binary compiler atau linker secara manual.
3. Repository berada pada filesystem Linux WSL agar permission dan executable bit tetap stabil.
4. Build M1 belum mengeksekusi kode guest MCSOS; risiko utama adalah salah konfigurasi dan supply-chain.

## Threats

| Threat | Dampak | Mitigasi M1 |
|----------|----------|----------|
| Compiler host salah target | Object tidak cocok untuk kernel | Inspect `readelf` dan target triple |
| Linker memakai libc/startup host | Kernel bergantung pada runtime yang tidak tersedia | Gunakan `-nostdlib`, cek `nm -u` |
| Repository berada di `/mnt/c` | Permission, symlink, case sensitivity, dan I/O tidak stabil | Check path pada `check_toolchain.sh` |
| Generated artifact dikomit ke Git | Repository menjadi kotor dan sulit direproduksi | Gunakan `.gitignore` dan `make distclean` |
| OVMF tidak tersedia | M2 gagal boot UEFI | Jalankan `qemu_probe.sh` |
| Versi tool tidak dicatat | Build tidak dapat diaudit atau direproduksi | Jalankan `collect_meta.sh` |

