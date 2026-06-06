# Readiness Review M1 - Toolchain Reproducible

## Identitas

- Nama mahasiswa/kelompok:
- NIM anggota:
- Kelas:
- Dosen: Muhaemin Sidiq, S.Pd., M.Pd.
- Program Studi: Pendidikan Teknologi Informasi, Institut Pendidikan Indonesia
- Tanggal:
- Commit hash:

## Ringkasan Hasil

Tuliskan ringkasan singkat hasil M1.

Gunakan istilah terukur: **"siap untuk M2"** hanya bila semua acceptance criteria M1 terpenuhi.

## Evidence Checklist

| Evidence | Path | Status | Catatan |
|----------|------|--------|----------|
| Toolchain versions | `build/meta/toolchain-versions.txt` | | |
| Host readiness | `build/meta/host-readiness.txt` | | |
| QEMU capabilities | `build/meta/qemu-capabilities.txt` | | |
| Freestanding object | `build/proof/freestanding_probe.o` | | |
| Freestanding ELF | `build/proof/freestanding_probe.elf` | | |
| ELF header | `build/proof/readelf-header.txt` | | |
| ELF sections | `build/proof/readelf-sections.txt` | | |
| Disassembly | `build/proof/objdump-disassembly.txt` | | |
| Undefined symbol report | `build/proof/nm-undefined.txt` | | |
| Reproducibility hash | `build/repro/sha256-run1.txt`, `build/repro/sha256-run2.txt` | | |

## Acceptance Criteria M1

| Kriteria | Lulus/Gagal | Bukti |
|-----------|------------|--------|
| Repository berada di filesystem Linux WSL | | |
| Semua tool wajib tersedia | | |
| `make meta` berhasil | | |
| `make check` berhasil | | |
| `make proof` berhasil | | |
| `make qemu-probe` berhasil | | |
| `make repro` berhasil | | |
| `make test` berhasil dari clean checkout | | |
| `nm-undefined.txt` kosong | | |
| Hasil `readelf` menunjukkan ELF64 x86_64 | | |

## Known Limitations

Tuliskan keterbatasan yang masih ada.

Contoh:

- Belum ada cross compiler `x86_64-elf-gcc`
- Belum ada CI/CD pipeline
- Belum ada hardware test
- Belum ada boot image
- Belum ada kernel loader

## Risiko dan Mitigasi

Tuliskan minimal tiga risiko teknis M1 dan mitigasinya.

| Risiko | Dampak | Mitigasi |
|---------|---------|----------|
| | | |
| | | |
| | | |

## Readiness Decision

Pilih salah satu:

- [ ] Belum siap lanjut M2
- [ ] Siap lanjut M2 dengan catatan
- [ ] Siap lanjut M2

### Alasan Keputusan

Tuliskan alasan keputusan readiness berdasarkan evidence dan acceptance criteria di atas.

