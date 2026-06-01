# Risk Register

MCSOS 260502 — M0

| ID | Risiko | Probabilitas | Dampak | Mitigasi | Owner | Trigger Review |
|----|---------|--------------|---------|----------|-------|----------------|
| R-M0-001 | WSL tidak aktif atau masih memakai WSL 1 | Medium | High | Verifikasi `wsl --list --verbose`; konversi ke WSL 2 | Toolchain Engineer | `VERSION` bukan 2 |
| R-M0-002 | Repository berada di `/mnt/c` | High | Medium | Pindahkan ke `~/src/mcsos`; script validasi memberi warning | Koordinator | `pwd` menunjukkan `/mnt/c` |
| R-M0-003 | QEMU tidak tersedia | Medium | High | Pasang `qemu-system-x86`; catat versinya | Toolchain Engineer | `command -v qemu-system-x86_64` gagal |
| R-M0-004 | Path OVMF berbeda antar distribusi | Medium | Medium | Cari dengan `find /usr/share`; jangan hardcode tanpa verifikasi | Toolchain Engineer | `OVMF_CODE.fd` tidak ditemukan |
| R-M0-005 | Compiler menghasilkan target host | Medium | High | Gunakan `--target`; inspeksi hasil dengan `readelf` | Verification Engineer | `Machine` bukan `x86_64` |
| R-M0-006 | Requirement tidak dapat diverifikasi | Medium | Medium | Verification matrix wajib tersedia | Documentation Engineer | Requirement tanpa evidence |
| R-M0-007 | Kelompok tidak sinkron branch | Medium | Medium | Terapkan kebijakan branch dan pull sebelum commit | Koordinator | Konflik merge berulang |
| R-M0-008 | Log error dihapus dari laporan | Medium | Medium | Laporan wajib mencantumkan failure mode | Semua Anggota | Error tidak tercatat |
| R-M0-009 | Build bergantung pada versi package yang tidak tercatat | Medium | High | Jalankan `make meta` sebelum submit | Verification Engineer | Metadata kosong |
| R-M0-010 | Scope M0 melebar menjadi implementasi kernel | Medium | Medium | Ikuti non-goals; tunda kernel ke M1/M2 | Koordinator | Ada kode kernel fungsional tanpa kontrak |

