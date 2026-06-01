# Invariants

MCSOS 260502 — Baseline M0

## Repository Invariants

1. Repository utama berada di filesystem Linux WSL.
2. Semua generated artifact berada di `build/` atau lokasi generated yang terdokumentasi.
3. Source, dokumen, dan script validasi dikomit ke Git.
4. File generated besar seperti image, object, ISO, dan log penuh tidak dikomit kecuali diminta sebagai fixture.

## Toolchain Invariants

1. Setiap praktikum mencatat versi tool pada `build/meta/toolchain-versions.txt` atau file metadata setara.
2. Compiler target harus dinyatakan eksplisit; kernel tidak boleh diam-diam memakai ABI host.
3. Object smoke test harus diperiksa dengan `readelf`, `objdump`, atau tool setara.
4. Flag freestanding dan kebijakan red-zone harus terdokumentasi sebelum kode kernel nyata dibuat.

## Documentation Invariants

1. Requirement harus memiliki metode verifikasi.
2. Risiko harus memiliki mitigasi atau trigger review.
3. Threat model harus ada sejak M0 dan diperbarui ketika subsistem baru ditambahkan.
4. Readiness label harus berbasis bukti.

## Evidence Invariants

1. Klaim "berhasil" harus memiliki command output, log, checksum, screenshot, commit, atau artefak yang dapat diperiksa.
2. Error tidak boleh dihapus dari laporan; error harus diklasifikasi dan dianalisis.
3. Setiap rollback harus didokumentasikan.

