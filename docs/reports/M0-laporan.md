# Laporan Praktikum M0 — Baseline Requirements, Governance, dan Lingkungan Pengembangan

## 1. Sampul

- Judul Praktikum: Praktikum M0 — Baseline Requirements, Governance, dan Lingkungan Pengembangan Reproducible MCSOS 260502
- Nama Mahasiswa / Kelompok:
- NIM:
- Kelas:
- Dosen: Muhaemin Sidiq, S.Pd., M.Pd.
- Program Studi: Pendidikan Teknologi Informasi, Institut Pendidikan Indonesia
- Tanggal:

## 2. Tujuan

Tuliskan capaian teknis dan konseptual M0.

## 3. Dasar Teori Ringkas

Jelaskan:

- Host vs Target
- WSL 2
- Cross-compilation
- ELF Object
- QEMU
- OVMF
- Git
- Reproducibility
- Evidence-first engineering

## 4. Lingkungan

| Komponen | Versi / Output |
|-----------|----------------|
| Windows | |
| WSL Distro | |
| Kernel Linux WSL | |
| Git | |
| Clang | |
| LLD | |
| Binutils / Readelf | |
| NASM | |
| QEMU | |
| GDB | |
| Python | |

Lampirkan isi `build/meta/toolchain-versions.txt`.

## 5. Desain Baseline

Jelaskan:

- Struktur repository
- Dokumen baseline
- Assumptions
- Non-goals
- Threat model awal

## 6. Langkah Kerja

Tuliskan perintah yang dijalankan, alasan teknis, dan hasilnya.

## 7. Hasil Uji

| Pengujian | Command | Hasil | Pass/Fail |
|-----------|---------|--------|-----------|
| WSL Version | `wsl --list --verbose` | | |
| Tool Check | `bash tools/check_env.sh` | | |
| Metadata | `cat build/meta/toolchain-versions.txt` | | |
| Smoke Object | `make smoke` | | |
| ELF Header | `readelf -h build/smoke/freestanding.o` | | |
| Git Status | `git status` | | |

## 8. Analisis

Jelaskan:

- Kendala yang ditemukan
- Error yang muncul
- Penyebab masalah
- Langkah perbaikan
- Bukti bahwa perbaikan berhasil

## 9. Keamanan dan Reliability

Jelaskan:

- Risiko supply-chain
- Toolchain mismatch
- Repository path
- Permission
- Log integrity
- Mitigasi yang diterapkan

## 10. Failure Modes dan Rollback

| Failure Mode | Gejala | Diagnosis | Rollback / Perbaikan |
|--------------|--------|-----------|----------------------|
| WSL bukan versi 2 | | | |
| Tool tidak ditemukan | | | |
| Repository di `/mnt/c` | | | |
| Smoke object salah target | | | |
| OVMF tidak ditemukan | | | |

## 11. Kesimpulan

Nyatakan:

- Apakah M0 hanya siap untuk validasi lingkungan
- Bahwa M0 belum siap boot
- Syarat untuk masuk ke milestone M1

## 12. Lampiran

- Output `tools/check_env.sh`
- Isi `build/meta/toolchain-versions.txt`
- Output `readelf -h`
- Ringkasan output `objdump`
- Screenshot relevan
- Commit hash

## 13. Referensi

Gunakan format IEEE sesuai panduan praktikum.

