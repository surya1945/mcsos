# Threat Model Awal

MCSOS 260502 — M0

## Assets

| Asset | Alasan Dilindungi |
|--------|-------------------|
| Source code repository | Menentukan perilaku kernel dan tools. |
| Toolchain | Compiler/linker yang salah dapat menghasilkan artefak yang salah. |
| Build scripts | Script dapat menyisipkan flag berbahaya atau target yang salah. |
| Documentation baseline | Menjadi sumber requirement dan acceptance criteria. |
| Generated artifacts | Image, log, dan map file dapat menjadi bukti penilaian. |
| Signing keys masa depan | Belum dibuat pada M0, tetapi harus direncanakan. |

## Actors

| Actor | Capability |
|--------|------------|
| Mahasiswa | Mengubah repository dan menjalankan build. |
| Anggota kelompok | Mengubah branch dan dokumen. |
| Dosen/Asisten | Melakukan review dan penilaian. |
| Dependency eksternal | Menyediakan paket, source, dan tools. |
| Malicious local process | Dapat memodifikasi file jika permission buruk. |

## Trust Boundaries

1. Windows host ↔ WSL Linux environment.
2. Repository source ↔ generated build output.
3. Package manager ↔ toolchain lokal.
4. Script praktikum ↔ shell pengguna.
5. QEMU guest masa depan ↔ host environment.

## Initial Threats and Mitigations

| Threat | Dampak | Mitigasi M0 |
|----------|--------|-------------|
| Repository ditempatkan di `/mnt/c` dan permission/line ending berubah | Build tidak reproducible | Script validasi memberi warning; repository dipindah ke `~/src/mcsos`. |
| Compiler host dipakai tanpa target eksplisit | Object salah ABI | Smoke test memakai `--target` dan diverifikasi dengan `readelf`. |
| Versi tool tidak tercatat | Hasil tidak dapat diaudit | Catat pada `build/meta/toolchain-versions.txt`. |
| Script dari internet dieksekusi tanpa review | Supply-chain compromise | Gunakan package manager resmi atau source resmi; catat URL dan checksum untuk source manual. |
| Klaim readiness berlebihan | Penilaian tidak valid | Gunakan readiness label berbasis bukti. |
| Anggota kelompok tidak memahami keseluruhan baseline | Integrasi gagal | Laporan mencantumkan peran dan review lintas anggota. |

## Out of Scope M0

1. Enforcement MAC, RBAC, atau capability system.
2. Secure Boot penuh.
3. TPM measured boot.
4. Kernel exploit mitigation.
5. Syscall fuzzing.

Semua item di atas akan dipertimbangkan pada milestone berikutnya setelah baseline boot, memory management, syscall, dan userspace tersedia.

