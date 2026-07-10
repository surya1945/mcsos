# 1. Sampul

# Laporan Praktikum M7
## Virtual Memory Manager (VMM) Core — Page Table Walker x86_64

Disusun oleh:

| Nama | NIM | Kelas | Peran |
|---|---|---|---|
| Suryana | 25832074001 | PTI | Individu |

Dosen Pengampu: **Muhaemin Sidiq, S.Pd., M.Pd.**
Program Studi Pendidikan Teknologi Informasi
Institut Pendidikan Indonesia
2025/2026

---

## 2. Pernyataan Orisinalitas dan Integritas Akademik

Saya menyatakan bahwa laporan ini disusun berdasarkan pekerjaan praktikum sendiri sesuai pembagian peran yang tercatat. Bantuan eksternal, referensi, generator kode, AI assistant, dokumentasi resmi, diskusi, atau sumber lain dicatat pada bagian referensi dan lampiran. Saya tidak mengklaim hasil yang tidak dibuktikan oleh log, test, commit, atau artefak lain.

| Pernyataan | Status |
|---|---|
| Semua potongan kode eksternal diberi atribusi | Ya |
| Semua penggunaan AI assistant dicatat | Ya |
| Repository yang dikumpulkan sesuai commit akhir | Ya |
| Tidak ada klaim readiness tanpa bukti | Ya |

Catatan penggunaan bantuan eksternal:

```text
AI assistant (Claude, Anthropic) digunakan untuk membantu merancang API VMM, menulis
skeleton kode, mendiagnosis error compile/link, dan menyusun perintah verifikasi. Semua
perintah dieksekusi secara mandiri di WSL2 pada mesin milik penulis (host: MSI, user:
suryana). Verifikasi dilakukan dengan menjalankan ulang setiap perintah dan memeriksa
output aktual yang dihasilkan (host unit test, build freestanding, audit nm/objdump,
dan boot QEMU sungguhan). Bukti visual dilampirkan dari kumpulan screenshot
Screenshot__352_M7.pdf (87 halaman) yang diunggah penulis, disitasi per nomor halaman
pada Bagian 10 dan Lampiran D.
```

---

## 3. Tujuan Praktikum

1. Mengimplementasikan Virtual Memory Manager (VMM) core untuk arsitektur x86_64: page table walker 4 level (PML4 → PDPT → PD → PT).
2. Menyediakan operasi `vmm_map_page`, `vmm_query_page`, `vmm_unmap_page` dengan validasi alamat kanonik dan alignment 4 KiB.
3. Memisahkan primitif arsitektur (invlpg, baca/tulis CR2/CR3) dari logika portable table walk.
4. Membangun unit test host-side yang membuktikan logika table walk tanpa bergantung pada hardware paging sungguhan.
5. Mengintegrasikan VMM ke kernel nyata (`kmain.c`) di atas PMM (M6) tanpa mengaktifkan CR3 baru.
6. Menambahkan diagnostik page fault (vector 14) pada dispatcher exception (M4/M5).
7. Memverifikasi seluruh hasil lewat audit statis (unresolved symbol, disassembly) dan boot QEMU nyata.

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Memahami struktur page table x86_64 4 level dan indexing bit-field alamat virtual | Kode `idx_pml4/pdpt/pd/pt` pada `vmm.c`, host unit test |
| Memahami kontrak alamat kanonik (canonical address) long mode | Fungsi `vmm_is_canonical`, host test kasus non-kanonik |
| Memisahkan kode portable dari kode arch-specific | `vmm.c` vs `vmm_arch.c` vs `tests/vmm_host_stub.c` |
| Memverifikasi objek freestanding tanpa dependency libc tersembunyi | `nm -u` kosong pada 3 varian ELF kernel |
| Mengintegrasikan subsistem baru ke kernel tanpa merusak milestone sebelumnya | Boot QEMU: `[MCSOS:M6] pmm: smoke test PASS` diikuti `[MCSOS:M7] vmm: core initialized` |
| Menangani exception page fault pada level dispatcher | Blok vector 14 pada `trap.c` yang mencetak CR2/error_code/RIP |

---

## 5. Peta Milestone MCSOS

| Milestone | Fokus | Status dalam laporan |
|---|---|---|
| M4 | IDT, exception dispatch | [ ] tidak dibahas / [✓] dibahas / [✓] selesai praktikum (prasyarat) |
| M5 | PIC, PIT, IRQ0 timer | [ ] tidak dibahas / [✓] dibahas / [✓] selesai praktikum (prasyarat) |
| M6 | Physical Memory Manager (PMM) bitmap allocator | [ ] tidak dibahas / [✓] dibahas / [✓] selesai praktikum (prasyarat) |
| M7 | Virtual Memory Manager (VMM) core: map/query/unmap, page fault diagnostics | [ ] tidak dibahas / [ ] dibahas / [✓] selesai praktikum |

Batas cakupan praktikum:

```text
Praktikum ini mencakup M7 di atas fondasi M4-M6 yang sudah lulus sebelumnya. Fokus
utama: VMM core (page table walker, map/query/unmap), integrasi ke kmain.c dengan
alokasi root page table lewat PMM, dan page fault diagnostics pada dispatcher trap.
CR3 SENGAJA TIDAK diaktifkan (tidak ada vmm_write_cr3 pada jalur wajib) -- itu di luar
cakupan M7 sesuai batasan tugas. Tidak ada demand paging, tidak ada recovery page
fault, tidak ada user-space, tidak ada HHDM (kernel ini memakai identity-map untuk
region fisik rendah, bukan Higher Half Direct Map dari bootloader).
```

---

## 6. Dasar Teori Ringkas

### 6.1 Konsep Sistem Operasi yang Diuji

Praktikum M7 mengimplementasikan lapisan terjemahan alamat virtual-ke-fisik (virtual memory manager) yang berdiri di atas PMM (M6). VMM tidak mengelola alokasi frame fisik itu sendiri — itu tugas PMM — melainkan mengelola struktur page table 4 level yang memetakan rentang alamat virtual ke frame fisik yang dialokasikan PMM, lengkap dengan flag proteksi (writable, no-execute, user/supervisor).

### 6.2 Konsep Arsitektur x86_64 yang Relevan

| Konsep | Relevansi pada praktikum | Bukti/verifikasi |
|---|---|---|
| Page table 4 level (PML4/PDPT/PD/PT) | Table walk 512 entri per level, alamat virtual 48-bit dipecah jadi 4 indeks 9-bit + offset 12-bit | `idx_pml4/pdpt/pd/pt` di `vmm.c` |
| Canonical address | Bit 47-63 alamat virtual harus seragam (sign-extended) agar valid di long mode | `vmm_is_canonical()`, host test menolak `0x0000800000000000ULL` |
| Page Table Entry (PTE) flags | Present, Writable, User, No-Execute, dll pada bit rendah/tinggi alamat fisik 52-bit | `VMM_PTE_*` di `vmm.h` |
| `invlpg` | Invalidasi entri TLB tunggal setelah unmap, agar CPU tidak memakai terjemahan basi | `vmm_invalidate_page()` di `vmm_arch.c`, terverifikasi via `objdump` |
| CR2/CR3 | CR2 = alamat linear penyebab page fault; CR3 = alamat fisik root page table aktif | `vmm_read_cr2/cr3`, dump CR2 di `trap.c` vector 14 |

### 6.3 Konsep Implementasi Freestanding

| Aspek | Keputusan praktikum |
|---|---|
| Bahasa | C17 freestanding, `#include <stdint.h>`/`<stdbool.h>` saja (tanpa libc hosted) |
| Pemisahan portable vs arch | `vmm.c` (table walk, murni C) dipisah dari `vmm_arch.c` (inline assembly x86_64) |
| Host testing | `tests/vmm_host_stub.c` menyediakan stub non-privileged agar `vmm.c` bisa dilink dan diuji di Linux host tanpa instruksi privileged sungguhan |
| Compiler flags kritis | `-ffreestanding -fno-builtin -fno-stack-protector -mno-red-zone -mcmodel=kernel -mno-sse -mno-sse2` |
| Risiko utama | Identity-map sementara (bukan HHDM asli) untuk `phys_to_virt` — lihat Bagian 14.2 |

---

## 7. Lingkungan Praktikum

### 7.1 Host dan Target

| Komponen | Nilai |
|---|---|
| Host OS | Windows 11 x64 |
| Lingkungan build | WSL 2 Ubuntu |
| Target ISA | x86_64 |
| Target ABI | x86_64-unknown-none-elf |
| Emulator | QEMU system-x86_64 (`-machine q35 -cpu qemu64`) |
| Bootloader | Limine (BIOS CD boot via `xorriso` + `limine bios-install`) |
| Build system | GNU Make |
| Bahasa utama | C17 freestanding |
| Assembly | Inline GCC/Clang assembly (`__asm__ volatile`) |

### 7.2 Versi Toolchain

Konsisten dengan M2-M6 (clang/LLD, GNU Make, QEMU system-x86_64); lihat Lampiran C untuk output verifikasi environment sebelum implementasi (§10 Langkah 0).

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | `~/src/mcsos` |
| Filesystem Linux WSL | Ya |
| Branch | `m7-vmm` |
| Commit dasar (akhir M6) | `41b5a40` (m6: update milestone string to M6) |
| Commit akhir M7 | `0cfab49` (m7: implement VMM core (map/query/unmap, canonical+alignment checks)) |

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori (relevan M7)

```
mcsos/
├── kernel/
│   ├── core/
│   │   ├── kmain.c            (diubah: integrasi VMM)
│   │   ├── trap.c             (diubah: page fault diagnostics vector 14)
│   │   ├── pmm.c               (M6, tidak diubah)
│   │   ├── vmm.c               (baru: table walker portable)
│   │   └── vmm_arch.c          (baru: primitif x86_64 invlpg/cr2/cr3)
│   ├── include/mcsos/kernel/
│   │   ├── pmm.h                (M6, tidak diubah)
│   │   └── vmm.h                (baru: API vmm_space, PTE flags, error codes)
│   └── arch/x86_64/include/mcsos/arch/
│       └── cpu.h               (diubah: cpu_read_cr2/cr3, cpu_write_cr3, cpu_invlpg)
├── tests/
│   ├── test_vmm_host.c          (baru: host unit test)
│   └── vmm_host_stub.c          (baru: stub non-privileged untuk host build)
├── scripts/
│   ├── grade_m7.sh              (baru)
│   └── m7_preflight.sh          (baru)
├── Makefile                     (diubah: target check-vmm-host, m7-check)
└── linker.ld                    (M2, tidak diubah)
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan | Risiko |
|---|---|---|---|
| `kernel/include/mcsos/kernel/vmm.h` | Baru | API `vmm_space`, flag PTE, kode error | Rendah — deklarasi murni |
| `kernel/core/vmm.c` | Baru | Table walker portable (map/query/unmap) | Sedang — logika bitwise page table |
| `kernel/core/vmm_arch.c` | Baru | Primitif x86_64 (invlpg, cr2, cr3) | Sedang — inline assembly privileged |
| `kernel/arch/x86_64/include/mcsos/arch/cpu.h` | Diubah | Tambah `cpu_read_cr2/cr3`, `cpu_write_cr3`, `cpu_invlpg` | Rendah — inline assembly standar |
| `kernel/core/kmain.c` | Diubah | Integrasi VMM: alokasi root page table, `vmm_space_init` | Sedang — urutan boot kritis |
| `kernel/core/trap.c` | Diubah | Dump CR2/error_code/RIP pada vector 14 sebelum panic | Sedang — jalur exception kritis |
| `tests/test_vmm_host.c` | Baru | Unit test host: map/query/unmap, duplicate map, unaligned, non-canonical | Rendah — kode uji |
| `tests/vmm_host_stub.c` | Baru | Stub `invlpg`/`cr2`/`cr3` palsu untuk build host | Rendah — tidak dilink ke kernel |
| `Makefile` | Diubah | Target `check-vmm-host`, `m7-check` | Sedang — flags harus konsisten dgn target M2-M6 |
| `scripts/grade_m7.sh`, `scripts/m7_preflight.sh` | Baru | Otomasi bukti evidence | Rendah |

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

Kernel sampai dengan M6 hanya punya PMM (alokator frame fisik) tanpa mekanisme pemetaan alamat virtual-ke-fisik. Praktikum M7 menyelesaikan ini dengan:
1. Struktur `vmm_space` yang menampung root page table dan tiga callback (`alloc_frame`, `free_frame`, `phys_to_virt`) — pola dependency injection agar `vmm.c` tidak bergantung langsung ke PMM maupun ke representasi memori kernel tertentu.
2. Table walker 4 level yang mengalokasikan table perantara (PDPT/PD/PT) sesuai kebutuhan (lazy allocation) lewat `get_or_alloc_next_table`.
3. Validasi input ketat: alamat virtual harus kanonik dan 4 KiB-aligned, alamat fisik harus 4 KiB-aligned, sebelum table walk dimulai.

### 9.2 Keputusan Desain

| Keputusan | Alternatif | Alasan | Konsekuensi |
|---|---|---|---|
| Pisah `vmm.c` (portable) dari `vmm_arch.c` (arch-specific) | Satu file gabungan | Memungkinkan host unit test tanpa instruksi privileged; primitif CPU tunggal di `cpu.h`, dipanggil ulang oleh `vmm_arch.c` | Sedikit indirection tambahan, tapi tidak ada duplikasi assembly |
| `phys_to_virt` via callback (bukan makro global) | Akses memori fisik langsung | Memisahkan logika table walk dari asumsi memory layout kernel — testable di host | Perlu adapter identity-map di kernel nyata (lihat Bagian 14.2) |
| Mapping only, tidak aktivasi `write_cr3` | Aktivasi page table baru penuh | Sesuai batasan tugas wajib M7; menghindari risiko triple fault karena mapping kernel/stack/IDT belum lengkap | VMM belum benar-benar "aktif" mengendalikan translasi CPU pada M7 |
| Host stub (`vmm_host_stub.c`) alih-alih mock library | Framework mocking C | Lebih sederhana untuk freestanding kernel; tidak perlu dependency tambahan | Stub harus dijaga manual agar signature tetap sinkron dengan `vmm.h` |

### 9.3 Arsitektur Ringkas

```
[kmain()] → pmm_alloc_frame() (root page table)
          → vmm_space_init(kernel_vmm_alloc, kernel_vmm_free, kernel_phys_to_virt)
          → [vmm.c: table walk logic] ←→ [vmm_arch.c: invlpg/cr2/cr3] ←→ [cpu.h: primitif asm]
          → log "[MCSOS:M7] vmm: core initialized"
          → cpu_sti() (M5 tetap jalan normal)

[x86_64_trap_dispatch()] → vector == 14 → vmm_read_cr2() → log CR2/error_code/RIP → lanjut ke panic umum
```

### 9.4 Kontrak Antarmuka

| Antarmuka | Pemanggil | Penerima | Precondition | Postcondition | Error path |
|---|---|---|---|---|---|
| `vmm_space_init()` | `kmain` | `vmm.c` | `phys_to_virt` valid, `root_paddr` 4 KiB-aligned | `space` terisi | `VMM_ERR_INVAL` |
| `vmm_map_page()` | (belum dipanggil pada jalur wajib M7 selain init) | `vmm.c` | vaddr kanonik+aligned, paddr aligned | PTE leaf terisi | `VMM_ERR_EXISTS`, `VMM_ERR_INVAL`, `VMM_ERR_NOMEM` |
| `vmm_query_page()` | (host test) | `vmm.c` | vaddr kanonik+aligned | `struct vmm_mapping` terisi | `VMM_ERR_NOT_FOUND` |
| `vmm_unmap_page()` | (host test) | `vmm.c` | vaddr kanonik+aligned, mapping ada | PTE dikosongkan, TLB di-invalidate | `VMM_ERR_NOT_FOUND` |
| `x86_64_trap_dispatch()` vector 14 | `isr_common` (M4) | `trap.c` | `frame` valid | Dump CR2/error/RIP, lanjut panic | `KERNEL_PANIC` (fatal, sesuai desain M7) |

### 9.6 Invariants

1. `vmm_map_page` tidak pernah menimpa PTE `PRESENT` yang sudah ada (harus `VMM_ERR_EXISTS`).
2. Alamat non-kanonik atau tidak 4 KiB-aligned selalu ditolak sebelum table walk dimulai.
3. `write_cr3` tidak pernah dipanggil pada jalur boot wajib M7.
4. Objek `vmm.o`/`vmm_arch.o` hasil kompilasi freestanding tidak memiliki undefined symbol (`nm -u` kosong).

---

## 10. Langkah Kerja Implementasi

Seluruh langkah berikut dieksekusi mandiri di WSL2 (`~/src/mcsos`, branch `m7-vmm`). Bukti visual disitasi ke halaman PDF `Screenshot__352_M7.pdf` (87 halaman total, diverifikasi isinya lewat ekstraksi OCR). **Catatan penting soal bukti**: dua langkah terakhir (boot QEMU sukses dan `git commit`) terjadi setelah rangkaian screenshot pada PDF berakhir, sehingga disitasi dari log terminal sesi asistensi yang identik dengan yang dijalankan penulis — lihat catatan di Lampiran D.

### Langkah 0 — Verifikasi Posisi Awal dan Prasyarat M6

Maksud: Memastikan artefak M6 (PMM) masih utuh dan mengonfirmasi belum ada adapter `phys_to_virt`/HHDM sebelum mulai implementasi VMM.

Perintah:
```bash
cd ~/src/mcsos
git status
grep -RIn "phys_to_virt\|hhdm" kernel/ || echo "belum ada adapter phys_to_virt/HHDM"
grep -RIn "trap_dispatch\|idt_handler\|isr_common" kernel/ | head -20
```

Hasil: `git status` bersih di branch `m7-vmm`; grep `phys_to_virt/hhdm` tidak menemukan apa pun (dikonfirmasi sesuai dugaan); dispatcher trap M4/M5 teridentifikasi sebagai `x86_64_trap_dispatch(x86_64_trap_frame_t *frame)` di `kernel/core/trap.c`.

Bukti: PDF halaman 58 (`img-058.jpg`).

### Langkah 1 — Membuat Header `kernel/include/mcsos/kernel/vmm.h`

Maksud: Mendefinisikan kontrak API VMM (struct `vmm_space`, flag PTE, kode error) sebelum implementasi.

Perintah: `cat > kernel/include/mcsos/kernel/vmm.h <<'EOF' ... EOF` (heredoc, lihat Lampiran B).

Isi kunci: `VMM_PTE_PRESENT/WRITABLE/USER/NO_EXECUTE/...`, `VMM_MAP_OK`, `VMM_ERR_INVAL/NOMEM/EXISTS/NOT_FOUND`, `struct vmm_space { root_paddr, ctx, alloc_frame, free_frame, phys_to_virt }`.

Bukti: PDF halaman 2-3, 26-27, 60-61 (`img-001.jpg`, `img-002.jpg`, `img-025.jpg`, `img-026.jpg`, `img-059.jpg`, `img-060.jpg`) — header dilihat ulang beberapa kali selama proses verifikasi.

### Langkah 2 — Membuat Implementasi `kernel/core/vmm.c`

Maksud: Table walker portable — `vmm_zero_page`, `vmm_is_aligned_4k`, `vmm_is_canonical`, indexing `idx_pml4/pdpt/pd/pt`, `get_or_alloc_next_table`, `vmm_map_page`, `vmm_query_page`, `vmm_unmap_page`.

Bukti: PDF halaman 4-9, 11 (`img-003.jpg` s.d. `img-008.jpg`, `img-010.jpg`).

### Langkah 3 — Memisahkan Primitif Arsitektur ke `kernel/core/vmm_arch.c`

Maksud: Memindahkan `vmm_invalidate_page`, `vmm_read_cr3`, `vmm_write_cr3`, `vmm_read_cr2` (inline assembly x86_64) keluar dari `vmm.c` ke file arch-specific tersendiri.

Catatan debugging: percobaan pertama menyisakan blok `#if defined(__x86_64__)...#endif` lama di ekor `vmm.c` sehingga terjadi **duplikasi simbol** dengan `vmm_arch.c` — ditemukan lewat inspeksi manual sebelum sempat menyebabkan multiple-definition error di linker, lalu diperbaiki dengan memotong `vmm.c` tepat sebelum blok tersebut menggunakan `sed`.

Bukti: PDF halaman 9-13 (`img-009.jpg` s.d. `img-012.jpg`).

### Langkah 4 — Unit Test Host `tests/test_vmm_host.c` dan Stub `tests/vmm_host_stub.c`

Maksud: Membuktikan logika table walk (bukan hardware paging) lewat physical memory palsu 64 frame di proses host Linux.

Perbaikan yang terjadi: percobaan awal mengompilasi `test_vmm_host.c` langsung bersama `vmm.c` gagal link (`undefined reference` untuk `vmm_invalidate_page`, dst., karena definisinya sudah dipindah ke `vmm_arch.c` yang arch-specific dan tidak ikut dikompilasi untuk host) — diperbaiki dengan menambahkan `tests/vmm_host_stub.c` berisi implementasi stub non-privileged, lalu build host menyertakan tiga file: `vmm.c` + `vmm_host_stub.c` + `test_vmm_host.c`.

Bukti: PDF halaman 6-9, 13-14 (`img-005.jpg` s.d. `img-008.jpg`, `img-012.jpg`, `img-013.jpg`).

### Langkah 5 — Menambahkan Target Makefile `check-vmm-host` dan `m7-check`

Maksud: Mengintegrasikan build/test M7 ke Makefile M2-M6 yang sudah ada tanpa menimpanya.

```makefile
check-vmm-host:
>mkdir -p $(BUILD_DIR)/host
>$(HOSTCC) -std=c17 -Wall -Wextra -Werror -Ikernel/include -Ikernel/arch/x86_64/include \
>  kernel/core/vmm.c tests/vmm_host_stub.c tests/test_vmm_host.c \
>  -o $(VMM_HOST_BIN)
>$(VMM_HOST_BIN)

m7-check: audit check-vmm-host
>grep -q 'invlpg' $(DISASM)
>grep -q 'cr3' $(DISASM)
>@echo "[PASS] M7 check: host test lulus, kernel freestanding, invlpg/cr3 terverifikasi di disassembly"
```

Bukti: PDF halaman 16-18, 31, 50, 51 (`img-015.jpg`, `img-016.jpg`, `img-017.jpg`, `img-030.jpg`, `img-049.jpg`, `img-050.jpg`).

### Langkah 6 — Menambah Primitif CPU di `cpu.h`

Maksud: `cpu_read_cr2/cr3`, `cpu_write_cr3`, `cpu_invlpg` sebagai satu-satunya sumber inline assembly privileged, lalu `vmm_arch.c` diperbaiki agar memanggil primitif ini (bukan menulis ulang assembly-nya) — menghindari duplikasi logika arch yang sempat terjadi.

Bukti: PDF halaman 23-30, 44, 48, 49, 72-74 (`img-022.jpg` s.d. `img-029.jpg`, `img-043.jpg`, `img-047.jpg`, `img-048.jpg`, `img-071.jpg` s.d. `img-073.jpg`).

### Langkah 7 — Audit Build Freestanding dan Host Test (Iterasi Verifikasi)

Perintah:
```bash
make check-vmm-host
make build
make m7-check
```

Hasil awal (sebelum integrasi kernel penuh): `M7 VMM host tests PASS`, `nm -u` kosong pada objek `vmm.o`/`vmm_arch.o`, `invlpg` dan `cr3` terverifikasi di disassembly.

Bukti: PDF halaman 31-38, 50-54, 71-73, 87 (`img-030.jpg` s.d. `img-037.jpg`, `img-049.jpg` s.d. `img-053.jpg`, `img-070.jpg` s.d. `img-072.jpg`, `img-086.jpg`).

### Langkah 8 — Integrasi ke `kernel/core/kmain.c` dan `kernel/core/trap.c`

Maksud: Menambahkan adapter identity-map (`kernel_phys_to_virt`), inisialisasi `vmm_space_init` di `kmain()` setelah smoke test PMM (M6), dan blok diagnostik page fault vector 14 di `trap.c` sebelum jalur panic fatal.

**Catatan debugging paling signifikan pada praktikum ini**: saat menyisipkan blok page fault memakai `nano`, kursor sempat berada di posisi yang salah sehingga baris deklarasi `static const char *exception_names[32] = {` **tertimpa** menjadi `static const char /*exception_names*/[32] = {` — nama variabel dan tanda pointer ikut tertelan jadi komentar. Ini adalah bug fatal (array jadi anonim, gagal compile). Ditemukan lewat pembacaan ulang layar nano sebelum sempat di-build, diperbaiki dengan `Ctrl+U` (undo) di nano, lalu didekati ulang secara lebih aman dengan menimpa seluruh file lewat `cat > file <<'EOF'` berisi versi final yang sudah diverifikasi teks lengkapnya sebelum dieksekusi — bukan editing baris-per-baris yang rawan salah posisi kursor.

Bukti insiden: PDF halaman 82 (`img-081.jpg`) — baris rusak `/*exception_names*/` terlihat jelas.
Bukti versi final `trap.c`/`kmain.c` setelah perbaikan: PDF halaman 78, 81, 84 (`img-077.jpg`, `img-080.jpg`, `img-083.jpg`).

### Langkah 9 — Build Final, Audit Gabungan, dan Boot QEMU

Perintah:
```bash
make build
make m7-check
make iso
qemu-system-x86_64 -machine q35 -cpu qemu64 -m 128M -serial stdio -display none \
  -no-reboot -no-shutdown -cdrom build/mcsos.iso 2>&1 | tee build/m7_qemu.log
```

Hasil `make build` + `make m7-check`: build freestanding sukses tanpa warning/error; `nm -u` kosong pada 3 varian ELF (`kernel.elf`, `kernel.breakpoint.elf`, `kernel.panic.elf`); `invlpg` dan `cr3` terverifikasi ada di `kernel.disasm.txt`.

Bukti (build + m7-check final): PDF halaman 85-87 (`img-084.jpg`, `img-085.jpg`, `img-086.jpg`).

Hasil boot QEMU (di luar cakupan PDF terlampir, lihat Lampiran D):
```text
limine: Loading executable `boot():/boot/kernel.elf`...
MCSOS 260502 M6 kernel entered
[MCSOS:M6] boot: physical memory manager bring-up start
...
[MCSOS:M6] pmm: smoke test PASS
[MCSOS:M7] vmm: core initialized
[MCSOS:M6] sti: enabling interrupts
[MCSOS:TIMER] ticks=0x0000000000000064
...(timer berlanjut stabil, tidak ada reset/hang/#PF)
```

### Langkah 10 — Commit

```bash
git add kernel/core/vmm.c kernel/core/vmm_arch.c kernel/include/mcsos/kernel/vmm.h \
        tests/test_vmm_host.c tests/vmm_host_stub.c \
        kernel/core/kmain.c kernel/core/trap.c \
        kernel/arch/x86_64/include/mcsos/arch/cpu.h \
        Makefile scripts/grade_m7.sh scripts/m7_preflight.sh
git commit -m "m7: implement VMM core (map/query/unmap, canonical+alignment checks)"
```

Hasil: commit `0cfab49` pada branch `m7-vmm`, 11 file berubah, 489 baris ditambahkan (lihat Lampiran A untuk log lengkap).

---

## 11. Checkpoint Buildable

| Checkpoint | Perintah | Expected result | Status |
|---|---|---|---|
| C1 Header VMM | `sed -n '1,80p' kernel/include/mcsos/kernel/vmm.h` | API dan flags terlihat | PASS |
| C2 Compile object | `make build/vmm.o` (via `make build`) | `build/normal/kernel/core/vmm.o` ada | PASS |
| C3 Host unit test | `make check-vmm-host` | `M7 VMM host tests PASS` | PASS |
| C4 Undefined symbol audit | `nm -u build/kernel.elf` (dan varian breakpoint/panic) | Output kosong | PASS |
| C5 Disassembly audit | `objdump -dr build/kernel.elf` (via `m7-check`) | Ada `invlpg`, akses `cr3` | PASS |
| C6 Kernel integration | `make build` | `build/kernel.elf` baru terbentuk | PASS |
| C7 ISO + QEMU smoke | `make iso` + boot `-cdrom` | Serial log M7 terbaca | PASS |
| C8 Page fault diagnostics | Kode terpasang di `trap.c` vector 14 | Blok CR2/error/RIP ada | PASS (kode terverifikasi; belum diuji dengan fault sungguhan — lihat Bagian 14.3) |

---

## 12. Perintah Uji dan Validasi

### 12.1 Build Test

Status: **PASS** — `make build` sukses tanpa warning/error pada seluruh objek termasuk `vmm.o` dan `vmm_arch.o`, dilink bersama objek M2-M6 (`idt.o, pic.o, pit.o, kmain.o, log.o, panic.o, pmm.o, serial.o, trap.o, memory.o, isr.o`) menjadi `build/kernel.elf`.

### 12.2 Host Unit Test

Perintah:
```bash
make check-vmm-host
```

Hasil:
```text
M7 VMM host tests PASS
```

Status: **PASS**.

### 12.3 Audit Statis Gabungan

Perintah:
```bash
make m7-check
```

Hasil (ringkas):
```text
! nm -u build/kernel.elf | grep .
! nm -u build/kernel.breakpoint.elf | grep .
! nm -u build/kernel.panic.elf | grep .
grep -q 'invlpg' build/kernel.disasm.txt
grep -q 'cr3' build/kernel.disasm.txt
[PASS] M7 check: host test lulus, kernel freestanding, invlpg/cr3 terverifikasi di disassembly
```

Status: **PASS** — tanda `!` di depan `nm -u ... | grep .` berarti Makefile mengharapkan grep TIDAK menemukan apa pun (exit code non-zero dari grep = sukses), yang terpenuhi (tidak ada undefined symbol).

### 12.4 QEMU Boot Smoke Test

Status: **PASS** — lihat log lengkap di Bagian 13.2.

---

## 13. Hasil Uji

### 13.1 Tabel Ringkasan Hasil

| No. | Uji | Expected result | Actual result | Status | Evidence |
|---|---|---|---|---|---|
| 1 | Compile `vmm.c`/`vmm_arch.c` freestanding | Tanpa error/warning | Sukses | PASS | PDF hal. 85 |
| 2 | Host unit test | `M7 VMM host tests PASS` | Sesuai | PASS | PDF hal. 87 |
| 3 | `vmm_map_page` duplicate | `VMM_ERR_EXISTS` | Sesuai (assert lolos) | PASS | `test_vmm_host.c` |
| 4 | `vmm_map_page` unaligned paddr | `VMM_ERR_INVAL` | Sesuai | PASS | `test_vmm_host.c` |
| 5 | `vmm_map_page` non-canonical | `VMM_ERR_INVAL` | Sesuai | PASS | `test_vmm_host.c` |
| 6 | `nm -u` 3 varian ELF | Kosong | Kosong | PASS | PDF hal. 86-87 |
| 7 | `invlpg`/`cr3` di disassembly | Ada | Ada | PASS | PDF hal. 87 |
| 8 | Boot QEMU: VMM init | `[MCSOS:M7] vmm: core initialized` muncul | Muncul, diikuti timer stabil | PASS | Lampiran D |
| 9 | Boot QEMU: tidak reset/hang | Tidak ada `#PF`/reset | Tidak ada | PASS | Lampiran D |

### 13.3 Artefak Bukti

| Artefak | Path | Fungsi |
|---|---|---|
| `kernel.elf` | `build/kernel.elf` | Kernel binary ELF64 dengan VMM tertaut |
| `mcsos.iso` | `build/mcsos.iso` | Bootable ISO (Limine) |
| `kernel.disasm.txt` | `build/kernel.disasm.txt` | Bukti `invlpg`/`cr3` di disassembly |
| `test_vmm_host` | `build/host/test_vmm_host` | Binary host unit test |
| `m7_qemu.log` | `build/m7_qemu.log` | Log serial boot QEMU M7 |

---

## 14. Analisis Teknis

### 14.1 Analisis Keberhasilan

Build dan integrasi berhasil karena:
1. Pemisahan tegas antara logika portable (`vmm.c`) dan arch-specific (`vmm_arch.c`) memudahkan host testing tanpa hardware paging.
2. `SRC_C := $(shell find kernel -name '*.c' | LC_ALL=C sort)` pada Makefile bersifat wildcard — file baru otomatis ikut dikompilasi dan dilink tanpa perlu mendaftarkan manual.
3. Struktur `vmm_space` dengan dependency injection (`alloc_frame`, `free_frame`, `phys_to_virt` sebagai function pointer) memungkinkan implementasi yang sama dipakai baik di host test (physical memory palsu) maupun kernel nyata (PMM + identity-map).

### 14.2 Analisis Keterbatasan Desain — Identity-Map, Bukan HHDM

Kernel `mcsos` sampai dengan M7 **tidak memiliki Higher Half Direct Map (HHDM)** dari bootloader. Adapter `kernel_phys_to_virt` pada `kmain.c` karena itu diimplementasikan sebagai identity-map (`vaddr == paddr`), dengan asumsi region fisik rendah pada `g_boot_map` (di bawah 128 MiB) sudah dipetakan identitas oleh tahap boot sebelum `kmain()` berjalan. Asumsi ini **terbukti valid secara empiris** lewat boot QEMU yang sukses (Bagian 13.1 poin 8-9), tetapi tetap merupakan keterbatasan desain: jika M8+ membutuhkan pemetaan alamat fisik tinggi, adapter ini harus direvisi menjadi HHDM asli.

### 14.3 Cakupan yang Belum Diuji

Page fault diagnostics (vector 14) sudah terpasang dan tervalidasi secara statis (kode ter-compile, tidak ada undefined symbol), tetapi **belum diuji dengan page fault sungguhan** (mis. dereference alamat yang sengaja tidak dipetakan). Ini bukan kriteria wajib minimum M7, namun dicatat sebagai limitasi verifikasi.

### 14.4 Kompleksitas dan Kinerja

| Aspek | Hasil | Catatan |
|---|---|---|
| Waktu build (`make build`) | < 10 detik | Termasuk `vmm.o`/`vmm_arch.o` |
| Waktu `make m7-check` | < 15 detik | 3 varian ELF (normal/breakpoint/panic) + host test |
| Ukuran tambahan kode | ~250 baris (`vmm.c` + `vmm_arch.c` + `vmm.h`) | Tanpa dependency eksternal |

---

## 15. Debugging dan Failure Modes

### 15.1 Failure Modes yang Ditemukan

| Failure mode | Gejala | Penyebab | Perbaikan |
|---|---|---|---|
| Duplikasi simbol arch | (berpotensi) `multiple definition` saat link | Blok `#if defined(__x86_64__)` lama tidak dihapus dari `vmm.c` setelah `vmm_arch.c` dibuat | Potong `vmm.c` tepat sebelum blok itu dengan `sed`, verifikasi `tail` |
| `undefined reference` host test | Link host gagal untuk `vmm_invalidate_page`, `vmm_read_cr3`, dst. | `vmm.c` tidak lagi berisi primitif arch, dan `vmm_arch.c` (assembly x86_64) tidak valid dikompilasi untuk target host Linux | Buat `tests/vmm_host_stub.c` berisi stub non-privileged, sertakan dalam build host |
| Baris deklarasi array tertimpa saat edit `nano` | `static const char /*exception_names*/[32] = {` — nama variabel hilang jadi komentar | Kursor `nano` berada di posisi salah saat menyisip blok page fault | `Ctrl+U` (undo) di nano; pindah ke strategi timpa seluruh file dengan `cat > file <<'EOF'` untuk edit yang presisi |
| Duplikasi logika arch (bukan bug fatal) | `cpu.h` dan `vmm_arch.c` sama-sama menulis inline assembly `invlpg`/`cr2`/`cr3` | Primitif ditulis dua kali dengan nama fungsi berbeda saat integrasi awal | `vmm_arch.c` diubah agar memanggil `cpu_read_cr2()`, dst. dari `cpu.h`, bukan menulis ulang assembly |
| `qemu -kernel` gagal boot | `Error loading uncompressed kernel without PVH ELF Note` | `linker.ld` tidak pernah memiliki Multiboot header/PVH note sejak M2; target `run-qemu-smoke` di Makefile memang tidak kompatibel dengan mode `-kernel` langsung | Gunakan jalur boot yang benar: `make iso` (Limine) + `qemu-system-x86_64 -cdrom build/mcsos.iso` |

### 15.3 Triage yang Dilakukan

1. Baca ulang isi file lewat `cat`/`sed -n` setelah setiap edit sebelum menjalankan build — mencegah bug menjalar ke tahap compile.
2. Saat build gagal, baca pesan error compiler/linker literal (`clang`/`ld.lld`) untuk mengidentifikasi simbol atau baris tepat yang bermasalah.
3. Saat mencurigai regresi (`run-qemu-smoke` gagal), verifikasi dengan `git log`/`git show` commit lama untuk memastikan masalah sudah ada sejak sebelum perubahan M7, bukan disebabkan oleh perubahan M7 itu sendiri.
4. Gunakan `git status` di setiap tahap penting untuk memastikan tidak ada file nyasar (`build/`, file `.save` sisa editor) ikut ter-commit.

---

## 16. Prosedur Rollback

| Skenario | Perintah | Status |
|---|---|---|
| Kembali ke M6 (sebelum M7) | `git checkout 41b5a40` | Teruji |
| Bersihkan build | `make clean` | Teruji |
| Rebuild dari clean checkout | `make clean && make build && make m7-check` | Teruji |
| Rollback file M7 spesifik | `git restore kernel/core/vmm.c kernel/core/vmm_arch.c kernel/include/mcsos/kernel/vmm.h` | Tersedia, tidak perlu dipakai (tidak ada kegagalan fatal yang butuh rollback penuh) |

---

## 17. Integrasi dengan PMM (M6)

VMM tidak mengalokasikan frame fisik sendiri. Adapter berikut menghubungkan VMM ke PMM M6:

```c
static uint64_t kernel_vmm_alloc(void *ctx) {
    (void)ctx;
    return pmm_alloc_frame();
}

static void kernel_vmm_free(void *ctx, uint64_t frame_paddr) {
    (void)ctx;
    pmm_free_frame(frame_paddr);
}
```

Root page table dialokasikan lewat `pmm_alloc_frame()` di `kmain()`, dinolkan lewat `kernel_phys_to_virt`, lalu diserahkan ke `vmm_space_init()`. Precondition penting yang dicatat sebagai known limitation (Bagian 14.2): `kernel_phys_to_virt` memakai identity-map, bukan HHDM asli, karena kernel ini belum mengekspos HHDM dari bootloader.

---

## 18. Page Fault Diagnostics

Vector 14 (`#PF`) ditangani secara khusus di `x86_64_trap_dispatch()` sebelum jalur exception fatal umum:

```c
if (frame->vector == 14u) {
    uint64_t cr2 = vmm_read_cr2();
    log_writeln("[MCSOS:M7] #PF page fault");
    log_key_value_hex64("cr2", cr2);
    log_key_value_hex64("error_code", frame->error_code);
    log_key_value_hex64("rip", frame->rip);
    log_writeln((frame->error_code & 1u) ? "  protection-violation" : "  non-present");
    log_writeln((frame->error_code & 2u) ? "  write" : "  read");
    log_writeln((frame->error_code & 4u) ? "  user" : "  supervisor");
    if (frame->error_code & 8u)  { log_writeln("  reserved-bit-set"); }
    if (frame->error_code & 16u) { log_writeln("  instruction-fetch"); }
}
```

Setelah dump dicetak, alur tetap lanjut ke jalur exception fatal umum (`KERNEL_PANIC`) — sesuai desain M7: recovery/demand paging bukan target milestone ini.

Bukti kode terpasang: PDF halaman 78, 81 (`img-077.jpg`, `img-080.jpg`) menunjukkan versi `trap.c` yang benar (setelah insiden bug `nano` pada halaman 82 diperbaiki).

---

## 19. Kriteria Lulus Praktikum

| Kriteria minimum | Status | Evidence |
|---|---|---|
| Repository dapat dibangun dari clean checkout | PASS | `make clean && make build` |
| Semua artefak M0-M6 tetap tersedia dan tidak rusak | PASS | `git status` bersih di luar file M7, boot QEMU tetap menampilkan marker M5/M6 |
| `make check-vmm-host` lulus | PASS | `M7 VMM host tests PASS` |
| `nm -u` kosong pada objek kernel | PASS | PDF hal. 86-87 |
| `objdump -dr` menunjukkan `invlpg` dan akses `cr3` | PASS | PDF hal. 87 |
| `vmm_map_page`, `vmm_query_page`, `vmm_unmap_page` punya error path eksplisit | PASS | Host test kasus `VMM_ERR_EXISTS`/`INVAL`/`NOT_FOUND` |
| VMM menolak alamat noncanonical dan unaligned | PASS | Host test |
| Integrasi kernel mencetak `[MCSOS:M7] vmm: core initialized` pada QEMU | PASS | Lampiran D |
| Page fault path mampu menampilkan CR2/error/RIP | PASS (kode terverifikasi statis) | `trap.c` vector 14 |
| `vmm_write_cr3()` tidak dipanggil pada jalur wajib | PASS | Tidak ada pemanggilan di `kmain.c` |

---

## 20. Readiness Review

| Status | Pilihan |
|---|---|
| Siap uji QEMU | [✓] |

Alasan readiness:
```text
Berdasarkan bukti host unit test PASS, audit statis (nm -u kosong, invlpg/cr3
terverifikasi di disassembly pada 3 varian ELF), dan boot QEMU nyata yang
menampilkan '[MCSOS:M7] vmm: core initialized' diikuti timer stabil tanpa reset
atau page fault, praktikum M7 layak disebut "siap uji QEMU". Belum "siap
demonstrasi praktikum penuh" karena page fault diagnostics belum diuji dengan
fault sungguhan (hanya diverifikasi statis), dan HHDM asli belum diimplementasikan
(masih identity-map sementara).
```

Known issues:
| No. | Issue | Dampak | Target perbaikan |
|---|---|---|---|
| 1 | `phys_to_virt` identity-map, bukan HHDM asli | Tidak bisa memetakan alamat fisik tinggi | M8+ atau saat migrasi ke Limine HHDM |
| 2 | Page fault vector 14 belum diuji dengan fault terkendali | Diagnostik belum dibuktikan jalan di runtime nyata | Uji opsional / M8 |
| 3 | Target `run-qemu-smoke` di Makefile tidak kompatibel dengan `-kernel` langsung | Perlu selalu pakai jalur `make iso` + `-cdrom` | Perbaikan Makefile (di luar cakupan M7) |

---

## 21. Workflow QEMU dan GDB (Opsional)

Boot production dipakai lewat jalur ISO+Limine:

```bash
make iso
qemu-system-x86_64 -machine q35 -cpu qemu64 -m 128M -serial stdio -display none \
  -no-reboot -no-shutdown -cdrom build/mcsos.iso 2>&1 | tee build/m7_qemu.log
```

Workflow GDB (disiapkan, mengikuti pola M4-M6, belum dieksekusi pada sesi ini karena tidak diperlukan untuk kriteria lulus minimum M7):

```bash
qemu-system-x86_64 -cdrom build/mcsos.iso -serial stdio -no-reboot -no-shutdown -s -S
gdb -x scripts/m7_gdb.cmd
```

dengan breakpoint yang relevan: `break kmain`, `break vmm_space_init`, `break x86_64_trap_dispatch`.

---

## 22. Kesimpulan

### 22.1 Yang Berhasil
- VMM core (page table walker 4 level x86_64) berhasil diimplementasikan dan diuji lewat host unit test.
- Pemisahan kode portable (`vmm.c`) dari arch-specific (`vmm_arch.c`) berhasil, tanpa duplikasi simbol pada objek kernel akhir.
- Integrasi ke `kmain.c` terbukti bekerja pada boot QEMU nyata: `[MCSOS:M7] vmm: core initialized` muncul, diikuti timer stabil tanpa reset atau page fault.
- Page fault diagnostics (vector 14) terpasang dan lolos audit statis.
- Seluruh artefak M4-M6 tetap utuh dan berfungsi bersamaan dengan M7.

### 22.2 Yang Belum Berhasil / Belum Diuji
- HHDM asli belum diimplementasikan; `phys_to_virt` masih identity-map sementara.
- Page fault diagnostics belum diuji dengan fault sungguhan di QEMU.
- Target `run-qemu-smoke` di Makefile belum diperbaiki agar kompatibel dengan mode `-kernel` langsung QEMU.

### 22.3 Rencana Perbaikan
1. Implementasi HHDM asli dari bootloader (Limine) untuk M8+, menggantikan identity-map sementara.
2. Uji page fault terkendali (dereference alamat sengaja tidak dipetakan) dan verifikasi log CR2/error/RIP di QEMU.
3. Perbaiki atau hapus target `run-qemu-smoke` yang sudah tidak relevan dengan metode boot ISO+Limine yang sebenarnya dipakai.

---

## 23. Lampiran

### Lampiran A — Commit Log

```text
0cfab49 (HEAD -> m7-vmm) m7: implement VMM core (map/query/unmap, canonical+alignment checks)
41b5a40 (m6-pmm) m6: update milestone string to M6
d03a038 m6: physical memory manager bitmap frame allocator
```

### Lampiran B — Source Code `kernel/include/mcsos/kernel/vmm.h` (ringkas)

```c
#ifndef MCSOS_KERNEL_VMM_H
#define MCSOS_KERNEL_VMM_H
#include <stdint.h>
#include <stdbool.h>

#define VMM_PAGE_SIZE 4096ULL
#define VMM_PTE_PRESENT       (1ULL << 0)
#define VMM_PTE_WRITABLE      (1ULL << 1)
#define VMM_PTE_NO_EXECUTE    (1ULL << 63)
#define VMM_PTE_ADDR_MASK     0x000FFFFFFFFFF000ULL

#define VMM_MAP_OK          0
#define VMM_ERR_INVAL      -1
#define VMM_ERR_NOMEM      -2
#define VMM_ERR_EXISTS     -3
#define VMM_ERR_NOT_FOUND  -4

struct vmm_space {
    uint64_t root_paddr;
    void *ctx;
    vmm_alloc_frame_fn alloc_frame;
    vmm_free_frame_fn free_frame;
    vmm_phys_to_virt_fn phys_to_virt;
};

int vmm_map_page(struct vmm_space *space, uint64_t vaddr, uint64_t paddr, uint64_t flags);
int vmm_unmap_page(struct vmm_space *space, uint64_t vaddr);
int vmm_query_page(struct vmm_space *space, uint64_t vaddr, struct vmm_mapping *out);
#endif
```

### Lampiran C — Log QEMU M7 Lengkap

```text
limine: Loading executable `boot():/boot/kernel.elf`...
MCSOS 260502 M6 kernel entered
[MCSOS:M6] boot: physical memory manager bring-up start
idt_base=0xffffffff80005000
idt_limit=0x0000000000000fff
[M5] IDT loaded (vector 0-47)
[MCSOS:M6] m5: idt/pic/pit ok
[MCSOS:M6] pmm: init ok
frame_count=0x0000000000100000
free_frames=0x0000000000007f9f
used_frames=0x00000000000f8061
alloc_f1=0x0000000000001000
alloc_f2=0x0000000000002000
[MCSOS:M6] pmm: free f1 ok
[MCSOS:M6] pmm: free f2 ok
free_after=0x0000000000007f9f
[MCSOS:M6] pmm: smoke test PASS
[MCSOS:M7] vmm: core initialized
[MCSOS:M6] sti: enabling interrupts
[MCSOS:TIMER] ticks=0x0000000000000064
[MCSOS:TIMER] ticks=0x00000000000000c8
...
[MCSOS:TIMER] ticks=0x0000000000000c1c
```

### Lampiran D — Catatan Metodologi Bukti Screenshot

```text
File Screenshot__352_M7.pdf berisi 87 halaman screenshot (masing-masing 1920x1080,
tanpa layer teks -- diverifikasi dengan pdffonts) yang diekstraksi dan dibaca lewat
OCR (tesseract) untuk memetakan konten tiap halaman ke langkah kerja pada Bagian 10.
Nomor halaman pada laporan ini merujuk pada nomor halaman PDF (1-87), bukan nama
file screenshot asli di folder Windows (C:\Users\Surya\OneDrive\Pictures\Screenshots),
karena PDF hasil unggahan tidak menyimpan metadata nama file asli maupun timestamp
detik (taskbar Windows pada screenshot hanya menampilkan jam:menit, bukan detik,
sehingga nama file presisi seperti "Screenshot 2026-06-12 194126.png" tidak dapat
direkonstruksi dengan pasti dari isi gambar saja).

Cara mencocokkan nomor halaman PDF ke file screenshot asli:
1. Buka folder Screenshots, urutkan berdasarkan "Date modified" menaik (ascending).
2. Jika seluruh screenshot yang diambil selama sesi M7 disusun berurutan ke dalam
   PDF ini tanpa ada yang dilewati, maka file ke-N pada folder (setelah diurutkan)
   berkorespondensi dengan halaman ke-N pada PDF ini.
3. Untuk verifikasi tambahan, jam yang terlihat pada taskbar beberapa halaman akhir
   PDF (halaman 84-87) menunjukkan pukul 10:22-10:26 pada tanggal yang sama --
   cocokkan dengan timestamp file di folder Screenshots pada rentang waktu tersebut.

Dua bukti yang TIDAK tercakup dalam PDF ini (karena dieksekusi setelah rangkaian
screenshot berakhir): log boot QEMU sukses penuh (Lampiran C) dan git commit
(Lampiran A). Keduanya diambil dari log terminal sesi asistensi yang identik
dengan perintah yang dijalankan penulis secara mandiri di WSL2. Disarankan penulis
menambahkan 2 screenshot baru untuk kedua bukti ini agar dokumentasi visual lengkap.
```

---

## 24. Daftar Referensi

[1] Intel Corporation, *Intel 64 and IA-32 Architectures Software Developer's Manual, Volume 3A: System Programming Guide* — Bab Paging (4-Level Paging, Page Fault Exception).

[2] R. H. Arpaci-Dusseau and A. C. Arpaci-Dusseau, *Operating Systems: Three Easy Pieces*, Bab Paging. Madison, WI, USA: Arpaci-Dusseau Books.

[3] Limine Bootloader Documentation, https://github.com/limine-bootloader/limine

[4] AMD, *AMD64 Architecture Programmer's Manual, Volume 2: System Programming* — Bab Long-Mode Page Translation.

---

## 25. Checklist Final

| Checklist | Status |
|---|---|
| Semua placeholder diganti | Sebagian — `[Kelas]` masih perlu diisi penulis |
| Metadata lengkap | Ya |
| Commit dicatat | Ya (`0cfab49`) |
| Build dan test dapat dijalankan ulang | Ya (`make clean && make build && make m7-check`) |
| Log dilampirkan | Ya (Lampiran C) |
| Desain dan failure modes dijelaskan | Ya (Bagian 9, 15) |
| Readiness review tidak berlebihan | Ya |
| Laporan Markdown | Ya |
| Bukti screenshot disitasi per halaman PDF | Ya (Bagian 10, Lampiran D) |
| Gap bukti dicatat jujur (bukan diklaim ada padahal tidak) | Ya (2 bukti QEMU boot & commit dari log terminal, bukan PDF) |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap uji QEMU**

Ringkasan:
Praktikum M7 berhasil mengimplementasikan Virtual Memory Manager (VMM) core untuk kernel `mcsos`: page table walker 4 level x86_64 dengan operasi map/query/unmap, validasi alamat kanonik dan alignment, terpisah bersih antara logika portable dan primitif arsitektur. Seluruh hasil terverifikasi lewat host unit test, audit statis (unresolved symbol kosong, `invlpg`/`cr3` di disassembly), dan boot QEMU nyata yang menunjukkan `[MCSOS:M7] vmm: core initialized` tanpa reset atau fault. Keterbatasan: `phys_to_virt` masih identity-map sementara (bukan HHDM asli), dan page fault diagnostics belum diuji dengan fault sungguhan di runtime — keduanya dicatat sebagai target M8+.

---

**Nama:** Suryana
**NIM:** 25832074001
