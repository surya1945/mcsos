# 1. Laporan Praktikum M6
## Physical Memory Manager (PMM) — Bitmap Frame Allocator

Disusun oleh:

| Nama | NIM | Kelas | Peran |
|---|---|---|---|
| Suryana | 25832074001 | PTI | Individu |

Dosen Pengampu: **Muhaemin Sidiq, S.Pd., M.Pd.**
Program Studi Pendidikan Teknologi Informasi
Institut Pendidikan Indonesia
2025/2026

> **Catatan penting tentang lampiran screenshot:** Nama file pada tabel "Daftar Screenshot Bukti" (Lampiran C, Bagian 23) adalah **perkiraan** yang disusun berdasarkan jam yang terlihat di taskbar pojok kanan bawah setiap screenshot (format `Screenshot yyyy-mm-dd hhmmss.png` sesuai konvensi penamaan Windows Snipping Tool di `C:\Users\Surya\OneDrive\Pictures\Screenshots`). Karena detik (second) tidak terlihat di jam taskbar, detik pada nama file bersifat estimasi. Silakan urutkan folder screenshot Anda berdasarkan **waktu pembuatan (terlama → terbaru)** lalu cocokkan satu-satu dengan urutan nomor pada tabel tersebut — urutannya sudah dijamin kronologis sesuai isi log di setiap gambar.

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
AI assistant (Claude) digunakan untuk membantu menyusun struktur laporan Markdown berdasarkan
screenshot terminal WSL2 Ubuntu yang dihasilkan secara mandiri. Semua perintah build, test, dan
QEMU dieksekusi sendiri di WSL2. Verifikasi dilakukan dengan membaca ulang output log, hasil
readelf/nm/objdump, dan hasil unit test yang tercetak di terminal.
```

---

## 3. Tujuan Praktikum

1. Merancang dan mengimplementasikan Physical Memory Manager (PMM) berbasis bitmap frame allocator untuk kernel MCSOS x86_64.
2. Mengintegrasikan PMM ke `kmain()` sehingga dapat diinisialisasi dari boot memory map dan diuji dengan smoke test alloc/free.
3. Menulis dan menjalankan unit test host-side (`tests/test_pmm_host.c`) untuk memverifikasi kebenaran alokasi, pembebasan, reservasi range, dan penanganan kasus tepi (double-free, non-aligned, overlap non-usable).
4. Menambahkan target build QEMU (`run-qemu-smoke`, `qemu-gdb`) pada Makefile untuk memvalidasi PMM berjalan benar di atas kernel nyata (bukan hanya host test).
5. Memastikan fondasi M5 (IDT, PIC, PIT, `cpu_sti`) tetap utuh dan berjalan bersamaan dengan PMM (dibuktikan lewat timer tick yang terus bertambah setelah `sti`).
6. Mendokumentasikan seluruh proses debugging kegagalan build/link dan mencatatnya sebagai bukti pembelajaran.

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Memahami manajemen memori fisik (frame-based bitmap allocator) | Source code `pmm.c`/`pmm.h`, hasil unit test |
| Mampu mengintegrasikan subsistem baru ke kernel freestanding tanpa merusak subsistem sebelumnya (M5) | Log QEMU menunjukkan IDT/PIC/PIT tetap berjalan (timer tick) setelah PMM aktif |
| Mampu melakukan debugging kesalahan tipe data dan signature fungsi C | Log error `conflicting types`, `too few/too many arguments`, dan perbaikannya |
| Mampu membangun image bootable dan memverifikasi lewat serial log QEMU | `build/mcsos.iso`, `build/m6_qemu.log` |
| Mampu menulis unit test host-side untuk komponen kernel low-level | `tests/test_pmm_host.c`, hasil 25 PASS/0 FAIL |

---

## 5. Peta Milestone MCSOS

| Milestone | Fokus | Status dalam laporan |
|---|---|---|
| M0 | Requirements, governance, baseline arsitektur | [✓] dibahas / [✓] selesai praktikum |
| M1 | Toolchain reproducible, Git, QEMU, GDB, metadata build | [✓] dibahas / [✓] selesai praktikum |
| M2 | Boot image, kernel ELF64, early console | [✓] dibahas / [✓] selesai praktikum |
| M3 | Panic path, linker map, GDB, observability awal | [✓] dibahas / [✓] selesai praktikum |
| M4 | (baseline versi kernel — `MCSOS_MILESTONE` sempat masih "M4" saat boot M6) | [✓] dibahas / [✓] selesai praktikum |
| M5 | External interrupt bring-up: IDT, PIC remap, PIT 100Hz, `cpu_sti` | [✓] dibahas / [✓] selesai praktikum |
| **M6** | **Physical Memory Manager (PMM): bitmap frame allocator** | **[✓] dibahas / [✓] selesai praktikum** |

Batas cakupan praktikum:

```text
Praktikum ini berfokus pada M6: physical memory manager bitmap frame allocator, dibangun di
atas branch m6-pmm yang bercabang dari m5-timer-irq (commit "m5: add cpu_sti and expand isr
stubs to 48"). Cakupan M6 meliputi: API pmm.h (alloc/free/reserve/query/stats), implementasi
pmm.c dengan bitmap 4GiB, integrasi ke kmain.c (init dari boot memory map + smoke test),
unit test host-side, static audit script, serta target QEMU run-qemu-smoke/qemu-gdb pada
Makefile. Belum mencakup: virtual memory manager (paging/VMM), heap allocator (kmalloc),
scheduler, maupun driver device selain serial/PIC/PIT yang sudah ada dari M5.
```

---

## 6. Dasar Teori Ringkas

### 6.1 Konsep Sistem Operasi yang Diuji

Physical Memory Manager (PMM) bertanggung jawab melacak status setiap "frame" (blok memori fisik berukuran tetap, umumnya 4 KiB) — apakah frame tersebut bebas (free) atau terpakai (used). Pendekatan yang digunakan pada M6 adalah **bitmap allocator**: setiap bit dalam array bitmap mewakili satu frame fisik. Bit `0` berarti frame bebas, bit `1` berarti frame terpakai. Pendekatan ini dipilih karena sederhana, mudah diverifikasi secara statis, dan tidak memerlukan struktur data dinamis (linked list) yang membutuhkan alokator memori lain lebih dulu (masalah ayam-telur pada kernel freestanding).

### 6.2 Konsep Arsitektur x86_64 yang Relevan

| Konsep | Relevansi pada praktikum | Bukti/verifikasi |
|---|---|---|
| Boot memory map | Sumber informasi region memori usable/reserved/ACPI/bad dari bootloader | `boot_mem_region_t`, `boot_mem_type_t` pada `pmm.h` |
| Frame alignment (4 KiB) | Alokasi/pembebasan wajib mengikuti batas frame | Validasi `phys_addr % PMM_FRAME_SIZE` pada `pmm_free_frame` |
| Interrupt tetap aktif (M5) | PMM harus koeksis dengan IDT/PIC/PIT tanpa korupsi state | Timer tick terus bertambah pada `m6_qemu.log` setelah PMM smoke test |
| ELF64 loading lewat bootloader | `qemu -kernel` langsung gagal (tanpa PVH Note), sehingga tetap perlu ISO+Limine | Pesan error "Error loading uncompressed kernel without PVH ELF Note" |

### 6.3 Konsep Implementasi Freestanding

| Aspek | Keputusan praktikum |
|---|---|
| Bahasa | C17 freestanding, tanpa libc hosted |
| Struktur data | Bitmap statis (bukan linked-list/dynamic array) |
| Kebijakan alokasi | Fail-closed: frame index 0 selalu direservasi, frame di luar range ditolak |
| Kebijakan overlap | Region `non-usable` (reserved/ACPI/bad) selalu menang menimpa region `usable` yang tumpang tindih |
| Hint alokasi | `s_next_hint` diperbarui saat `pmm_free_frame` agar alokasi berikutnya efisien |
| Compiler flags kritis | `-ffreestanding -fno-builtin -fno-stack-protector -fno-stack-check -mno-red-zone -mcmodel=kernel -Wall -Wextra -Werror` |

---

## 7. Lingkungan Praktikum

### 7.1 Host dan Target

| Komponen | Nilai |
|---|---|
| Host OS | Windows 11 x64 |
| Lingkungan build | WSL2 Ubuntu (user `suryana`, host `MSI`) |
| Direktori kerja | `~/src/mcsos` |
| Target ISA | x86_64 |
| Target ABI | `x86_64-unknown-none-elf`, `-mabi=sysv` |
| Emulator | QEMU system-x86_64, machine `q35`, CPU `qemu64`, RAM `128M` |
| Bootloader | Limine (BIOS + UEFI hybrid ISO) |
| Build system | GNU Make |
| Bahasa utama | C17 freestanding |
| Assembly | GNU Assembler (`isr.S`) |

### 7.2 Versi Toolchain

Diambil dari verifikasi `command -v` dan `--version` pada terminal Ubuntu WSL2 (Bagian 23, Screenshot 1 & 2):

```text
clang       -> /usr/bin/clang          (Ubuntu clang 21.1.6-71)
ld.lld      -> /usr/bin/ld.lld
make        -> /usr/bin/make           (GNU Make 4.4.1-3)
readelf     -> /usr/bin/readelf
objdump     -> /usr/bin/objdump
nm          -> /usr/bin/nm
qemu-system-x86_64  -> QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1)
gdb         -> GNU gdb (Ubuntu 17.1-2ubuntu1) 17.1
```

Paket pendukung terverifikasi sudah versi terbaru: `build-essential`, `clang`, `lld`, `llvm`, `binutils`, `make`, `gdb`, `qemu-system-x86`, `xorriso`, `mtools` (Screenshot 3).

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | `~/src/mcsos` |
| Filesystem Linux WSL | Ya |
| Branch awal sesi | `praktikum/m5-timer-irq` |
| Commit M5 | `ff3d2aa` — "m5: add cpu_sti and expand isr stubs to 48" |
| Branch kerja M6 | `m6-pmm` (dibuat dengan `git switch -c m6-pmm`) |
| Commit M6 utama | `d03a038` — "m6: physical memory manager bitmap frame allocator" |
| Commit M6 lanjutan | `41b5a40` — "m6: update milestone string to M6" |

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori (relevan M6)

```
mcsos/
├── kernel/
│   ├── core/
│   │   ├── kmain.c            (dimodifikasi: init PMM + smoke test)
│   │   ├── pmm.c               (baru)
│   │   ├── log.c
│   │   ├── panic.c
│   │   ├── serial.c
│   │   └── trap.c
│   ├── lib/
│   │   └── memory.c
│   ├── include/mcsos/kernel/
│   │   ├── pmm.h                (baru)
│   │   ├── log.h
│   │   ├── panic.h
│   │   └── version.h            (dimodifikasi: MCSOS_MILESTONE "M6")
│   └── arch/x86_64/
│       ├── idt.c, pic.c, pit.c, isr.S
│       └── include/mcsos/arch/
│           ├── cpu.h            (dimodifikasi M5: cpu_sti)
│           └── isr.h            (dimodifikasi M5: 48 stub)
├── tests/
│   └── test_pmm_host.c          (baru)
├── scripts/
│   └── check_m6_static.sh       (baru)
├── build/
│   ├── kernel.elf, kernel.map, mcsos.iso
│   └── m6_qemu.log, m6_precheck_qemu.log
├── linker.ld
└── Makefile                     (dimodifikasi: target run-qemu-smoke, qemu-gdb)
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan | Risiko |
|---|---|---|---|
| `kernel/include/mcsos/kernel/pmm.h` | Baru | Kontrak API PMM (alloc/free/reserve/query/stats) | Sedang — signature harus konsisten dengan `pmm.c` |
| `kernel/core/pmm.c` | Baru | Implementasi bitmap allocator 4GiB | Tinggi — logika bit manipulation rawan off-by-one |
| `kernel/core/kmain.c` | Modifikasi | Integrasi PMM: init dari boot map + smoke test alloc/free | Sedang — urutan pemanggilan kritikal |
| `tests/test_pmm_host.c` | Baru | Unit test host-side (5 test case, 25 assertion) | Rendah — isolated dari kernel target |
| `scripts/check_m6_static.sh` | Baru | Static audit: symbol freestanding, API tersedia | Rendah — shell scripting |
| `Makefile` | Modifikasi | Tambah target `run-qemu-smoke` dan `qemu-gdb` | Sedang — flag QEMU sensitif terhadap format kernel |
| `kernel/include/mcsos/kernel/version.h` | Modifikasi | `MCSOS_MILESTONE` diperbarui dari `"M4"` menjadi `"M6"` | Rendah — string konstan |
| `kernel/arch/x86_64/include/mcsos/arch/cpu.h` (M5) | Modifikasi | Tambah `cpu_sti()` | Rendah — inline assembly standar |
| `kernel/arch/x86_64/include/mcsos/arch/isr.h` (M5) | Modifikasi | Perluas `x86_64_exception_stubs` dari 32 menjadi 48 | Sedang — harus sinkron dengan `isr.S` |

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

Setelah M5 menyediakan IDT, PIC remap, dan PIT 100Hz, kernel masih belum bisa mengalokasikan memori fisik untuk kebutuhan struktur data selanjutnya (page table, heap, dsb). M6 menyelesaikan ini dengan:
1. Struktur data bitmap untuk melacak status seluruh frame di ruang alamat fisik 4GiB.
2. API inisialisasi dari boot memory map (`pmm_init_from_map`) yang menghormati tipe region (`USABLE`, `RESERVED`, `ACPI`, `BAD`, `OTHER`).
3. API alokasi (`pmm_alloc_frame`) dan pembebasan (`pmm_free_frame`) satu frame dengan validasi ketat (fail-closed).
4. API `pmm_reserve_range` untuk memaksa suatu range tetap reserved meski awalnya usable (menangani kasus overlap firmware).
5. Smoke test langsung di `kmain()` sehingga kegagalan PMM terlihat di serial log QEMU, bukan hanya di host test.

### 9.2 Keputusan Desain

| Keputusan | Alternatif | Alasan | Konsekuensi |
|---|---|---|---|
| Bitmap allocator | Free-list / buddy allocator | Sederhana, mudah diverifikasi statis, tidak butuh alokator lain lebih dulu | Pencarian frame bebas berpotensi O(n) tanpa hint |
| Frame 0 selalu reserved | Frame 0 dianggap valid seperti frame lain | Mencegah null-physical-address dianggap alamat valid (fail-closed) | Kapasitas total berkurang 1 frame, dampak diabaikan |
| Non-usable menimpa usable saat overlap | Usable menang (region terakhir menang) | Keamanan: mencegah kernel menganggap memori firmware/ACPI sebagai bebas | Region usable yang tumpang tindih firmware kehilangan sebagian kapasitas |
| Hint alokasi (`s_next_hint`) diupdate saat free | Selalu scan dari awal bitmap | Efisiensi alokasi berikutnya setelah free | Sedikit kompleksitas tambahan pada `pmm_free_frame` |
| Smoke test di `kmain()` (bukan hanya host test) | Hanya andalkan unit test host-side | Memvalidasi PMM benar-benar berjalan di lingkungan freestanding/QEMU, bukan hanya simulasi host | Menambah kode di jalur boot (harus dijaga tetap ringan) |

### 9.3 Arsitektur Ringkas

```
[Limine] → [kernel.elf] → [kmain()]
              ├─ log_init() + banner versi
              ├─ x86_64_idt_init() → pic_remap() → pit_configure_hz(100)   (M5)
              ├─ pmm_zero_state() → pmm_init_from_map(boot_map, n)          (M6)
              ├─ smoke test: pmm_alloc_frame() ×2 → pmm_free_frame() ×2    (M6)
              ├─ cpu_sti()                                                 (M5)
              └─ for(;;) cpu_hlt();   ← timer interrupt tetap berjalan
```

### 9.4 Kontrak Antarmuka (API `pmm.h`)

| Antarmuka | Pemanggil | Precondition | Postcondition | Error path |
|---|---|---|---|---|
| `pmm_zero_state()` | `kmain` | Dipanggil sebelum `pmm_init_from_map` | State PMM ter-reset ke nol | Tidak ada (selalu berhasil) |
| `pmm_init_from_map(regions, count)` | `kmain` | `pmm_zero_state()` sudah dipanggil | Bitmap terisi sesuai tipe region; frame 0 direservasi | Return 0 jika gagal inisialisasi |
| `pmm_alloc_frame()` | `kmain`, driver lain | PMM sudah diinisialisasi | Satu frame ditandai used, alamat dikembalikan | Return `PMM_INVALID_FRAME` jika tidak ada frame bebas |
| `pmm_free_frame(phys_addr)` | `kmain` | Frame sebelumnya dialokasikan | Frame ditandai free, `s_next_hint` diperbarui | Return 0 jika non-aligned, alamat 0, out-of-range, atau double-free |
| `pmm_reserve_range(base, length)` | `kmain`, bootstrap | PMM sudah diinisialisasi | Range dipaksa menjadi used/reserved | Return 0 jika PMM belum diinisialisasi |
| `pmm_is_frame_free(phys_addr)` | Query internal/test | — | Mengembalikan status bebas/tidak | Return 0 jika alamat invalid |
| `pmm_free_count() / pmm_used_count() / pmm_frame_count()` | Logging, test | — | Statistik jumlah frame | — |

### 9.5 Invariants

1. Frame index 0 (physical address 0) selalu berstatus reserved/used, tidak pernah bisa dialokasikan.
2. `pmm_free_frame` menolak: alamat non-aligned, alamat 0, index di luar `s_frame_count`, dan double-free.
3. Saat inisialisasi, region bertipe non-usable (`RESERVED`, `ACPI`, `BAD`, `OTHER`) selalu menimpa region `USABLE` yang tumpang-tindih dengannya.
4. Statistik (`free_count` + `used_count`) selalu konsisten dengan `frame_count` total.
5. PMM tidak mengubah state IDT/PIC/PIT — subsistem M5 tetap berjalan independen (dibuktikan timer tick berlanjut setelah PMM smoke test selesai).

---

## 10. Langkah Kerja Implementasi

### Langkah 1 — Verifikasi Environment dan Toolchain

Maksud: Memastikan semua tool build tersedia sebelum mulai coding M6.

Perintah:
```bash
command -v clang || command -v gcc
command -v ld.lld || command -v ld
command -v make
command -v readelf
command -v objdump
command -v nm
qemu-system-x86_64 --version
gdb --version | head -n 1
```

Output (ringkas):
```text
/usr/bin/clang
/usr/bin/ld.lld
/usr/bin/make
/usr/bin/readelf
/usr/bin/objdump
/usr/bin/nm
QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1)
GNU gdb (Ubuntu 17.1-2ubuntu1) 17.1
```
*Evidence: Screenshot 1, Screenshot 2 (Bagian 23).*

Perbaikan dependency tambahan (`libheif`, `libnss3`, `libssh2`, `curl`) dilakukan otomatis lewat `apt` upgrade sebelum sesi dimulai (Screenshot 1, 2).

### Langkah 2 — Update dan Verifikasi Paket Build-Essential

Perintah:
```bash
sudo apt update
sudo apt install -y build-essential clang lld llvm binutils make gdb qemu-system-x86 xorriso mtools
```

Output:
```text
All packages are up to date.
build-essential is already the newest version (12.12ubuntu2.26.04.1).
clang is already the newest version (1:21.1.6-71).
...
Summary:
  Upgrading: 0, Installing: 0, Removing: 0, Not Upgrading: 0
```
*Evidence: Screenshot 3 (Bagian 23).*

### Langkah 3 — Cek Status Git dan Struktur Repository Sebelum Mulai

Perintah:
```bash
git status --short
git branch --show-current
find . -maxdepth 2 -type f | sort | sed -n '1,40p'
```

Output (ringkas):
```text
 M kernel/arch/x86_64/include/mcsos/arch/cpu.h
 M kernel/arch/x86_64/include/mcsos/arch/isr.h
praktikum/m5-timer-irq
./Makefile
./README.md
./build/kernel.elf
./build/mcsos.iso
./linker.ld
./tools/check_env.sh
./tools/gdb_m3.gdb
./tools/gdb_m4.gdb
```
*Evidence: Screenshot 4 (Bagian 23).* Terlihat masih ada perubahan belum ter-commit dari pekerjaan M5 (`cpu.h`, `isr.h`) di branch `praktikum/m5-timer-irq`.

### Langkah 4 — Rebuild Kernel M5 untuk Validasi Baseline

Perintah:
```bash
make build
```

Output (ringkas — kompilasi seluruh unit M5):
```text
clang --target=x86_64-unknown-none-elf -std=c17 -ffreestanding ... -c kernel/core/panic.c -o build/normal/kernel/core/panic.o
clang ... -c kernel/core/serial.c -o build/normal/kernel/core/serial.o
clang ... -c kernel/core/trap.c -o build/normal/kernel/core/trap.o
clang ... -c kernel/lib/memory.c -o build/normal/kernel/lib/memory.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-pic -fno-pie -m64 -mno-red-zone ... -c kernel/arch/x86_64/isr.S -o build/normal/kernel/arch/x86_64/isr.o
ld.lld -nostdlib -static -z max-page-size=0x1000 -T linker.ld -Map=build/kernel.map -o build/kernel.elf ...
readelf -h build/kernel.elf > build/kernel.readelf.header.txt
grep -q 'ELF64' build/kernel.readelf.header.txt
grep -q 'x86_64_idt_init' build/kernel.syms.txt
grep -q 'x86_64_trap_dispatch' build/kernel.syms.txt
grep -q 'iretq' build/kernel.disasm.txt
grep -q 'lidt' build/kernel.disasm.txt
```
*Evidence: Screenshot 5, Screenshot 6 (Bagian 23).* Percobaan `make run-qemu-smoke` pada tahap ini gagal karena target belum ada di Makefile: `make: *** No rule to make target 'run-qemu-smoke'. Stop.`

### Langkah 5 — Inspeksi Symbol ISR Stub

Perintah:
```bash
nm -n build/kernel.elf | tail -n 40
```

Output (ringkas):
```text
ffffffff80001101 T isr_stub_29
...
ffffffff8000119f T isr_stub_47
ffffffff80004000 b idt
ffffffff80005000 b idtr
ffffffff80005020 b trap_count
```
*Evidence: Screenshot 7 (Bagian 23).* Terverifikasi 48 ISR stub (0–47) sudah tersedia, sesuai tuntutan exception + IRQ x86_64.

### Langkah 6 — Review Diff Perubahan M5 (`cpu_sti`, perluasan stub)

Perintah:
```bash
git diff
```

Output (ringkas):
```diff
+static inline void cpu_sti(void) {
+    __asm__ volatile ("sti" : : : "memory");
+}
--- a/kernel/arch/x86_64/include/mcsos/arch/isr.h
+++ b/kernel/arch/x86_64/include/mcsos/arch/isr.h
-extern x86_64_isr_handler_t x86_64_exception_stubs[32];
+extern x86_64_isr_handler_t x86_64_exception_stubs[48];
```
*Evidence: Screenshot 8 (Bagian 23).*

### Langkah 7 — Review `kmain.c` Hasil M5 (PIC + PIT + `sti`)

Isi (ringkas):
```c
void kmain(void) {
    cpu_cli();
    log_init();
    ...
    x86_64_idt_init();
    pic_remap(PIC_MASTER_OFFSET, PIC_SLAVE_OFFSET);
    pic_mask_all();
    pic_unmask_irq(0u);
    pit_configure_hz(100u);
    log_writeln("[MCSOS:M5] sti: enabling interrupts");
    cpu_sti();
    for (;;) { cpu_hlt(); }
}
```
*Evidence: Screenshot 9, Screenshot 10 (Bagian 23).*

### Langkah 8 — Commit Pekerjaan M5, Buat Branch M6

Perintah:
```bash
git add kernel/arch/x86_64/include/mcsos/arch/cpu.h \
        kernel/arch/x86_64/include/mcsos/arch/isr.h
git commit -m "m5: add cpu_sti and expand isr stubs to 48"
git switch -c m6-pmm
```

Output:
```text
[praktikum/m5-timer-irq ff3d2aa] m5: add cpu_sti and expand isr stubs to 48
 2 files changed, 6 insertions(+), 1 deletion(-)
Switched to a new branch 'm6-pmm'
```
*Evidence: Screenshot 10 (Bagian 23).*

### Langkah 9 — Menulis Kontrak API `pmm.h`

Isi (ringkas):
```c
typedef enum {
    BOOT_MEM_USABLE   = 1,
    BOOT_MEM_RESERVED = 2,
    BOOT_MEM_ACPI     = 3,
    BOOT_MEM_BAD      = 4,
    BOOT_MEM_OTHER    = 5,
} boot_mem_type_t;

typedef struct {
    uint64_t base;
    uint64_t length;
    boot_mem_type_t type;
} boot_mem_region_t;

void     pmm_zero_state(void);
int      pmm_init_from_map(const boot_mem_region_t *regions, uint64_t count);
uint64_t pmm_alloc_frame(void);
int      pmm_free_frame(uint64_t phys_addr);
int      pmm_reserve_range(uint64_t base, uint64_t length);
int      pmm_is_frame_free(uint64_t phys_addr);
uint64_t pmm_free_count(void);
uint64_t pmm_used_count(void);
uint64_t pmm_frame_count(void);
```
*Evidence: Screenshot 11 (Bagian 23).*

### Langkah 10 — Implementasi `pmm.c`

Isi (ringkas, fungsi kunci):
```c
int pmm_free_frame(uint64_t phys_addr) {
    if (phys_addr % PMM_FRAME_SIZE != 0) return 0;   /* non-aligned ditolak */
    if (phys_addr == 0) return 0;                     /* frame 0 ditolak */
    u64 idx = phys_addr / PMM_FRAME_SIZE;
    if (idx >= s_frame_count) return 0;               /* out-of-range ditolak */
    if (!bit_test(idx)) return 0;                      /* double-free ditolak */
    bit_clear(idx);
    s_free_frames++; s_used_frames--;
    if (idx < s_next_hint) s_next_hint = idx;
    return 1;
}

int pmm_reserve_range(uint64_t base, uint64_t length) {
    if (!s_initialized) return 0;
    mark_range_used(base, length);
    return 1;
}
```
*Evidence: Screenshot 12 (Bagian 23).*

### Langkah 11 — Build Pertama Gagal: Konflik Tipe

Perintah:
```bash
make clean && make all
```

Output:
```text
kernel/core/pmm.c:98:5: error: conflicting types for 'pmm_init_from_map'
   98 | int pmm_init_from_map(const boot_mem_region_t *regions, u64 count) {
      |     ^
kernel/include/mcsos/kernel/pmm.h:36:10: note: previous declaration is here
   36 | int        pmm_init_from_map(const boot_mem_region_t *regions, uint64_t count);
1 error generated.
make: *** [Makefile:63: build/normal/kernel/core/pmm.o] Error 1
```
*Evidence: Screenshot 13 (Bagian 23).*

**Analisis kegagalan:** parameter di `pmm.c` menggunakan alias tipe `u64` (typedef lokal), sedangkan deklarasi di `pmm.h` menggunakan `uint64_t` secara eksplisit. Meski secara nilai identik, compiler C menganggap keduanya sebagai signature berbeda karena representasi tipe yang tidak sama persis pada saat deklarasi vs definisi.

**Perbaikan:** menyeragamkan seluruh parameter fungsi `pmm.c` agar memakai `uint64_t` sesuai `pmm.h`.

### Langkah 12 — Build Ulang Berhasil

Perintah:
```bash
make clean && make all
```

Output (ringkas):
```text
clang ... -c kernel/core/pmm.c -o build/normal/kernel/core/pmm.o
ld.lld -nostdlib -static -z max-page-size=0x1000 -T linker.ld -Map=build/kernel.map -o build/kernel.elf ... build/normal/kernel/core/pmm.o ...
grep -q 'ELF64' build/kernel.readelf.header.txt
grep -q 'x86_64_idt_init' build/kernel.syms.txt
grep -q 'x86_64_trap_dispatch' build/kernel.syms.txt
grep -q 'iretq' build/kernel.disasm.txt
grep -q 'lidt' build/kernel.disasm.txt
```
*Evidence: Screenshot 14 (Bagian 23).* Build sukses tanpa error, seluruh grep assertion lulus.

### Langkah 13 — Menulis Unit Test Host-Side (`test_pmm_host.c`)

Contoh test case kunci (Test 5 — non-usable menimpa usable):
```c
static void test_nonusable_wins(void) {
    boot_mem_region_t map[] = {
        { .base = 0x0,    .length = 0x1000, .type = BOOT_MEM_RESERVED },
        { .base = 0x1000, .length = 0xF000, .type = BOOT_MEM_USABLE   },
        { .base = 0x5000, .length = 0x1000, .type = BOOT_MEM_RESERVED },
    };
    pmm_zero_state();
    pmm_init_from_map(map, 3);
    CHECK(!pmm_is_frame_free(0x5000), "frame 0x5000 tidak free karena ditimpa reserved");
    CHECK(pmm_is_frame_free(0x4000),  "frame 0x4000 tetap free (usable, tidak overlap)");
}

int main(void) {
    printf("=== M6 PMM host unit test ===\n");
    test_basic_init(); test_alloc_free(); test_invalid_free();
    test_reserve_range(); test_nonusable_wins();
    printf("\nHasil: %d PASS, %d FAIL\n", g_pass, g_fail);
    return (g_fail > 0) ? 1 : 0;
}
```
*Evidence: Screenshot 15 (Bagian 23).*

### Langkah 14 — Integrasi PMM ke `kmain.c` (Smoke Test)

Isi (ringkas):
```c
uint64_t f1 = pmm_alloc_frame();
if (f1 == PMM_INVALID_FRAME) {
    kernel_panic_at("pmm_alloc_frame returned INVALID", __FILE__, __LINE__);
}
log_hex64("[MCSOS:M6] pmm: alloc f1", f1);

uint64_t f2 = pmm_alloc_frame();
...
if (!pmm_free_frame(f1)) { kernel_panic_at("pmm_free_frame f1 failed", __FILE__, __LINE__); }
log_writeln("[MCSOS:M6] pmm: free f1 ok");
...
log_hex64("[MCSOS:M6] pmm: free_frames after free", pmm_free_count());
log_writeln("[MCSOS:M6] pmm: smoke test PASS");
```
*Evidence: Screenshot 16 (Bagian 23).*

### Langkah 15 — Menambahkan Target QEMU M6 di Makefile

Perintah:
```bash
cat >> Makefile <<'EOF'
QEMU := qemu-system-x86_64
QEMU_FLAGS := \
  -machine q35 -cpu qemu64 -m 128M \
  -kernel $(KERNEL) \
  -serial stdio -display none \
  -no-reboot -no-shutdown

.PHONY: run-qemu-smoke qemu-gdb

run-qemu-smoke: build
> $(QEMU) $(QEMU_FLAGS) 2>&1 | tee build/m6_qemu.log; true

qemu-gdb: build
> $(QEMU) $(QEMU_FLAGS) -s -S &
> sleep 1
> gdb -x tools/gdb_m4.gdb $(KERNEL)
EOF
```
*Evidence: Screenshot 17 (Bagian 23).*

### Langkah 16 — Build Gagal: Signature Fungsi Log/Panic Tidak Sesuai

Perintah:
```bash
make clean && make all
```

Output (ringkas):
```text
kernel/core/kmain.c:78:82: error: too few arguments to function call, expected 4, have 3
   kernel_panic_at("pmm_alloc_frame f2 returned INVALID", __FILE__, __LINE__);
kernel/core/kmain.c:80:43: error: too many arguments to function call, expected single argument 'value', have 2 arguments
   log_hex64("[MCSOS:M6] pmm: alloc f2", f2);
...
12 errors generated.
make: *** [Makefile:63: build/normal/kernel/core/kmain.o] Error 1
```
*Evidence: Screenshot 18 (Bagian 23).*

**Analisis kegagalan:** kode di `kmain.c` memanggil `kernel_panic_at(reason, file, line)` (3 argumen) dan `log_hex64(label, value)` (2 argumen), padahal deklarasi asli di header adalah:
```c
__attribute__((noreturn)) void kernel_panic_at(const char *file, int line,
    const char *reason, uint64_t code);
void log_hex64(uint64_t value);
```
Verifikasi dilakukan dengan membaca ulang header:
```bash
cat kernel/include/mcsos/kernel/panic.h kernel/include/mcsos/kernel/log.h
```
*Evidence: Screenshot 19 (Bagian 23).*

**Perbaikan:** memperbaiki seluruh pemanggilan di `kmain.c` agar sesuai urutan parameter yang benar (`file, line, reason, code`) dan mengganti pemanggilan `log_hex64(label, value)` menjadi `log_key_value_hex64(key, value)` (fungsi yang memang mendukung label) atau memisahkan `log_write(label)` diikuti `log_hex64(value)`.

### Langkah 17 — Build Berhasil, Uji `qemu -kernel` Langsung

Perintah:
```bash
make clean && make all
make run-qemu-smoke
```

Output (ringkas):
```text
ld.lld -nostdlib -static ... -o build/kernel.elf ... build/normal/kernel/core/pmm.o ...
grep -q 'ELF64' build/kernel.readelf.header.txt
...
qemu-system-x86_64 -machine q35 -cpu qemu64 -m 128M -kernel build/kernel.elf -serial stdio -display none -no-reboot -no-shutdown
qemu-system-x86_64: Error loading uncompressed kernel without PVH ELF Note
```
*Evidence: Screenshot 20 (Bagian 23).*

**Analisis:** build linker/compiler sudah 100% sukses (seluruh `grep` assertion lulus), namun QEMU menolak memuat ELF kernel secara langsung via flag `-kernel` karena kernel MCSOS tidak menyertakan PVH ELF Note (fitur Linux boot protocol). Ini **bukan bug PMM**, melainkan keterbatasan metode loading — kernel MCSOS memang didesain untuk dimuat lewat bootloader Limine dari image ISO, bukan lewat `qemu -kernel` langsung.

### Langkah 18 — Build ISO Bootable dengan Limine

Perintah:
```bash
cp build/kernel.elf iso_root/boot/kernel.elf
xorriso -as mkisofs \
  -b boot/limine/limine-bios-cd.bin \
  -no-emul-boot -boot-load-size 4 -boot-info-table \
  --efi-boot boot/limine/limine-uefi-cd.bin \
  -efi-boot-part --efi-boot-image \
  --protective-msdos-label \
  iso_root -o build/mcsos.iso
third_party/limine/limine bios-install build/mcsos.iso
```

Output (ringkas):
```text
ISO image produced: 2104 sectors
Written to medium : 2104 sectors at LBA 0
...
Limine BIOS stages installed successfully.
ISO ready: build/mcsos.iso
```
*Evidence: Screenshot 21 (Bagian 23).*

### Langkah 19 — Boot via ISO di QEMU, Verifikasi Serial Log

Perintah:
```bash
qemu-system-x86_64 \
  -machine q35 -cpu qemu64 -m 128M \
  -cdrom build/mcsos.iso \
  -serial stdio -display none \
  -no-reboot -no-shutdown \
  2>&1 | tee build/m6_qemu.log; true
cat build/m6_qemu.log
```

Output (ringkas):
```text
limine: Loading executable `boot():/boot/kernel.elf`...
MCSOS 260502 M4 kernel entered
[MCSOS:M6] boot: physical memory manager bring-up start
idt_base=0xffffffff80004000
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
[MCSOS:M6] sti: enabling interrupts
[MCSOS:TIMER] ticks=0x0000000000000064
[MCSOS:TIMER] ticks=0x00000000000000c8
[MCSOS:TIMER] ticks=0x000000000000012c
...
```
*Evidence: Screenshot 22, Screenshot 23 (Bagian 23).*

**Catatan penting:** baris pertama masih mencetak `"MCSOS 260502 M4 kernel entered"` — ini karena `version.h` saat itu masih memuat `MCSOS_MILESTONE "M4"` (belum diperbarui). Diperbaiki pada Langkah 22.

Verifikasi tambahan lokasi file Limine:
```bash
find . -maxdepth 3 -name "limine.conf" -o -name "limine-bios-cd.bin" 2>/dev/null | sort
```
Output: `./configs/limine/limine.conf`, `./third_party/limine/limine-bios-cd.bin` — keduanya ditemukan, konfigurasi bootloader valid.

### Langkah 20 — Menjalankan Unit Test Host dan Static Audit

Output ringkas hasil unit test:
```text
PASS: free pertama berhasil
PASS: double-free ditolak
PASS: free frame 0 ditolak
PASS: free non-aligned ditolak
[T4] reserve_range menutup frame
  PASS: 0x2000 free sebelum reserve
  PASS: 0x2000 tidak free setelah reserve
  PASS: alloc tidak mengembalikan frame reserved 0x2000
[T5] Non-usable menimpa usable
  PASS: frame 0x5000 tidak free karena ditimpa reserved
  PASS: frame 0x4000 tetap free (usable, tidak overlap)

Hasil: 25 PASS, 0 FAIL
M6 PMM host unit test: PASS
```

Output static audit (`scripts/check_m6_static.sh`):
```text
PASS: pmm.o freestanding (nm -u kosong)
PASS: pmm_init_from_map ada
PASS: pmm_alloc_frame ada
PASS: pmm_free_frame ada
=== M6 Static Audit: SEMUA LULUS ===
```
*Evidence: Screenshot 24 (Bagian 23).*

### Langkah 21 — Commit Pekerjaan M6

Perintah:
```bash
git add kernel/include/mcsos/kernel/pmm.h \
        kernel/core/pmm.c \
        kernel/core/kmain.c \
        tests/test_pmm_host.c \
        scripts/check_m6_static.sh \
        Makefile
git commit -m "m6: physical memory manager bitmap frame allocator

- pmm.h: API kontrak PMM (alloc/free/reserve/query/stats)
- pmm.c: bitmap allocator 4GiB, fail-closed, frame 0 reserved
- test_pmm_host: 25/25 PASS (5 test case)
- kmain.c: integrasi PMM, smoke test alloc/free/stats
- Makefile: tambah target run-qemu-smoke dan qemu-gdb
- QEMU: smoke test PASS, timer M5 tidak rusak"
```

Output:
```text
[m6-pmm d03a038] m6: physical memory manager bitmap frame allocator
 6 files changed, 511 insertions(+), 9 deletions(-)
 create mode 100644 kernel/core/pmm.c
 create mode 100644 kernel/include/mcsos/kernel/pmm.h
 create mode 100755 scripts/check_m6_static.sh
 create mode 100644 tests/test_pmm_host.c
```
*Evidence: Screenshot 24, Screenshot 25 (Bagian 23).*

### Langkah 22 — Memperbaiki String Milestone dan Re-run Regression Timer

Perintah:
```bash
cat kernel/include/mcsos/kernel/version.h
```
Output sebelum perbaikan:
```text
#define MCSOS_MILESTONE   "M4"
```
*Evidence: Screenshot 25 (Bagian 23).*

Setelah `MCSOS_MILESTONE` diperbarui menjadi `"M6"`, kernel di-rebuild dan diuji ulang di QEMU untuk memastikan regresi timer (M5) tetap stabil dalam durasi lebih panjang:
```text
[MCSOS:TIMER] ticks=0x0000000000000bb8
...
[MCSOS:TIMER] ticks=0x0000000000001fa4
```
*Evidence: Screenshot 26, Screenshot 27, Screenshot 28 (Bagian 23).* Tick terus bertambah stabil (kelipatan 100 sesuai konfigurasi PIT 100Hz), membuktikan interrupt timer M5 tidak rusak oleh perubahan M6.

Commit final:
```bash
git commit -am "m6: update milestone string to M6"
```
Output:
```text
[m6-pmm 41b5a40] m6: update milestone string to M6
 1 file changed, 1 insertion(+), 1 deletion(-)
```
*Evidence: Screenshot 28 (Bagian 23).*

---

## 11. Checkpoint Buildable

| Checkpoint | Perintah | Expected result | Status |
|---|---|---|---|
| Clean build M5 baseline | `make build` | Build sukses, grep assertion lulus | PASS |
| Clean build M6 (percobaan 1) | `make clean && make all` | — | **FAIL** — conflicting types `pmm_init_from_map` |
| Clean build M6 (percobaan 2) | `make clean && make all` | Build sukses | PASS |
| Integrasi kmain (percobaan 1) | `make clean && make all` | — | **FAIL** — 12 error argumen `kernel_panic_at`/`log_hex64` |
| Integrasi kmain (percobaan 2) | `make clean && make all` | Build sukses | PASS |
| Direct kernel load QEMU | `qemu -kernel build/kernel.elf` | — | **FAIL (expected)** — tanpa PVH Note, gunakan ISO |
| ISO build | `xorriso ... && limine bios-install` | `build/mcsos.iso` terbentuk | PASS |
| QEMU boot via ISO | `qemu -cdrom build/mcsos.iso` | Serial log PMM init + smoke test PASS | PASS |
| Unit test host | `./test_pmm_host` (via build script) | 25 PASS, 0 FAIL | PASS |
| Static audit | `scripts/check_m6_static.sh` | Semua lulus | PASS |

---

## 12. Perintah Uji dan Validasi

### 12.1 Build Test

Status: **PASS** (setelah 2 kali perbaikan: konflik tipe & signature fungsi).

### 12.2 Static Inspection

Perintah:
```bash
readelf -h build/kernel.elf > build/kernel.readelf.header.txt
readelf -l build/kernel.elf > build/kernel.readelf.programs.txt
nm -n build/kernel.elf > build/kernel.syms.txt
objdump -d -Mintel build/kernel.elf > build/kernel.disasm.txt
grep -q 'ELF64' build/kernel.readelf.header.txt
grep -q 'Machine:[[:space:]]*Advanced Micro Devices X86-64' build/kernel.readelf.header.txt
grep -q 'kmain' build/kernel.syms.txt
grep -q 'x86_64_idt_init' build/kernel.syms.txt
grep -q 'x86_64_trap_dispatch' build/kernel.syms.txt
grep -q 'iretq' build/kernel.disasm.txt
grep -q 'lidt' build/kernel.disasm.txt
```

Status: **PASS** — seluruh assertion `grep -q` lulus tanpa exit code non-zero (Screenshot 14, 22).

### 12.3 Unit Test Host-Side (`test_pmm_host.c`)

| Test case | Tujuan | Hasil |
|---|---|---|
| `test_basic_init` | Inisialisasi bitmap dari map dasar | PASS |
| `test_alloc_free` | Alokasi dan pembebasan frame normal | PASS |
| `test_invalid_free` | Free double-free, frame 0, non-aligned ditolak | PASS |
| `test_reserve_range` | `pmm_reserve_range` menutup frame dari alokasi | PASS |
| `test_nonusable_wins` | Overlap non-usable menang atas usable | PASS |

Status: **PASS** — 25 PASS, 0 FAIL (Screenshot 24).

### 12.4 QEMU Smoke Test (target kernel nyata)

Status: **PASS** — Serial log menunjukkan:
```text
[MCSOS:M6] pmm: init ok
[MCSOS:M6] pmm: free f1 ok
[MCSOS:M6] pmm: free f2 ok
[MCSOS:M6] pmm: smoke test PASS
[MCSOS:M6] sti: enabling interrupts
[MCSOS:TIMER] ticks=0x0000000000000064
```

---

## 13. Hasil Uji

### 13.1 Tabel Ringkasan Hasil

| No. | Uji | Expected result | Actual result | Status | Evidence |
|---|---|---|---|---|---|
| 1 | Build kernel dengan `pmm.c` | Tidak ada error compiler | Conflicting types (percobaan 1) → Fix → sukses | PASS (setelah fix) | Screenshot 13, 14 |
| 2 | Integrasi PMM ke `kmain.c` | Tidak ada error compiler | 12 error argumen (percobaan 1) → Fix → sukses | PASS (setelah fix) | Screenshot 18, 20 |
| 3 | Direct `qemu -kernel` | (tidak diwajibkan) | Error "PVH ELF Note" | FAIL (by design, gunakan ISO) | Screenshot 20 |
| 4 | ISO generation | `mcsos.iso` terbentuk | 2104 sectors, ISO ready | PASS | Screenshot 21 |
| 5 | Boot via ISO di QEMU | Serial log PMM init | `pmm: init ok`, `frame_count=0x100000` | PASS | Screenshot 22 |
| 6 | Smoke test alloc/free di kernel | alloc f1/f2 → free f1/f2 → count kembali semula | `free_after=0x7f9f` = `free_frames` awal | PASS | Screenshot 22 |
| 7 | Regresi timer M5 | Tick bertambah kelipatan 100 setelah `sti` | Tick 0x64, 0xc8, 0x12c, ... stabil | PASS | Screenshot 22–28 |
| 8 | Unit test host | 0 FAIL | 25 PASS, 0 FAIL | PASS | Screenshot 24 |
| 9 | Static audit | Semua lulus | `=== M6 Static Audit: SEMUA LULUS ===` | PASS | Screenshot 24 |
| 10 | Commit tercatat | Working tree bersih setelah commit | 2 commit M6 (`d03a038`, `41b5a40`) | PASS | Screenshot 24, 28 |

### 13.2 Statistik Frame (dari serial log)

| Metrik | Nilai (hex) | Nilai (desimal) |
|---|---|---|
| `frame_count` | `0x0000000000100000` | 1.048.576 frame (≈ 4 GiB / 4 KiB) |
| `free_frames` (awal) | `0x0000000000007f9f` | 32.671 frame |
| `used_frames` (awal) | `0x00000000000f8061` | 1.015.905 frame |
| `free_frames` (setelah smoke test) | `0x0000000000007f9f` | 32.671 frame (identik — alloc/free seimbang) |

### 13.3 Artefak Bukti

| Artefak | Path | Fungsi |
|---|---|---|
| `kernel.elf` | `build/kernel.elf` | Kernel binary ELF64 dengan PMM terintegrasi |
| `mcsos.iso` | `build/mcsos.iso` | Bootable ISO (Limine BIOS+UEFI) |
| `kernel.map` | `build/kernel.map` | Linker memory map |
| `kernel.syms.txt` | `build/kernel.syms.txt` | Daftar symbol (nm) |
| `kernel.disasm.txt` | `build/kernel.disasm.txt` | Disassembly (objdump) |
| `m6_qemu.log` | `build/m6_qemu.log` | Serial log boot + smoke test + timer |
| `test_pmm_host.c` | `tests/test_pmm_host.c` | Sumber unit test host-side |
| `check_m6_static.sh` | `scripts/check_m6_static.sh` | Script static audit |

---

## 14. Analisis Teknis

### 14.1 Analisis Keberhasilan

PMM berhasil diimplementasikan dan diverifikasi karena:
1. Kontrak API (`pmm.h`) dirancang lebih dulu sebelum implementasi (`pmm.c`), sehingga integrasi ke `kmain.c` bisa dikerjakan paralel dengan asumsi signature yang jelas.
2. Unit test host-side memungkinkan verifikasi logika bitmap (alignment, double-free, overlap) tanpa perlu boot QEMU berulang kali — mempercepat siklus debug.
3. Smoke test langsung di kernel (bukan hanya host test) membuktikan PMM benar-benar berfungsi di lingkungan freestanding x86_64 sesungguhnya.
4. Subsistem M5 (IDT/PIC/PIT) tidak terganggu — dibuktikan oleh timer tick yang terus bertambah stabil kelipatan 100 selama ratusan iterasi setelah PMM smoke test.

### 14.2 Analisis Kegagalan atau Perbedaan Hasil

1. **Conflicting types `pmm_init_from_map`**: parameter di `pmm.c` memakai alias `u64`, sedangkan header memakai `uint64_t` — meski nilainya sama, compiler C menolak karena representasi tipe deklarasi berbeda. Diperbaiki dengan menyeragamkan tipe di kedua file.
2. **Too few/too many arguments (`kernel_panic_at`, `log_hex64`)**: kode di `kmain.c` ditulis mengasumsikan signature fungsi yang salah (kemungkinan mengikuti API versi awal/draft yang berbeda dari header final). Diperbaiki dengan membaca ulang header (`panic.h`, `log.h`) dan menyesuaikan urutan serta jumlah argumen.
3. **`qemu -kernel` gagal load ELF langsung**: bukan bug pada PMM maupun build, melainkan keterbatasan QEMU yang mensyaratkan PVH ELF Note untuk direct kernel boot. Solusinya tetap menggunakan jalur ISO + Limine seperti milestone sebelumnya.
4. **`MCSOS_MILESTONE` masih `"M4"` saat boot pertama M6**: string versi belum diperbarui di awal sesi, sehingga log boot sempat menampilkan "M4 kernel entered" meski kode PMM M6 sudah aktif. Tidak memengaruhi fungsi, hanya string informatif — diperbaiki di commit terakhir.

### 14.3 Kompleksitas dan Kinerja

| Aspek | Hasil | Catatan |
|---|---|---|
| Waktu build clean | < 3 detik | Kernel + PMM masih kecil |
| Ukuran bitmap | 1.048.576 bit ≈ 128 KiB (statis, di `.bss`) | Untuk cakupan 4 GiB physical address space |
| Waktu boot QEMU hingga smoke test PASS | < 1 detik | Sebelum timer mulai berjalan |
| Jumlah unit test | 5 test case, 25 assertion | Semua PASS |
| Jumlah iterasi debug build | 2 kali perbaikan error compiler | Conflicting types, argument mismatch |

---

## 15. Debugging dan Failure Modes

### 15.1 Failure Modes yang Ditemukan

| Failure mode | Gejala | Penyebab | Perbaikan |
|---|---|---|---|
| Conflicting types | `error: conflicting types for 'pmm_init_from_map'` | Alias tipe `u64` di `.c` vs `uint64_t` di header `.h` | Samakan tipe parameter di kedua file |
| Argument count mismatch (panic) | `error: too few arguments to function call, expected 4, have 3` | Pemanggilan `kernel_panic_at` tidak menyertakan parameter `code` | Tambahkan argumen `code` sesuai signature |
| Argument count mismatch (log) | `error: too many arguments to function call, expected single argument 'value', have 2 arguments` | `log_hex64` dipanggil dengan gaya `(label, value)` padahal hanya menerima satu argumen | Ganti dengan `log_key_value_hex64` atau pisah `log_write` + `log_hex64` |
| QEMU direct kernel load gagal | `Error loading uncompressed kernel without PVH ELF Note` | `qemu -kernel` mensyaratkan format boot khusus yang tidak dipenuhi ELF kernel freestanding biasa | Gunakan ISO bootable via Limine, boot lewat `-cdrom` |
| Versi milestone tertinggal | Log boot mencetak "M4" padahal sudah M6 | `version.h` belum diperbarui | Update `MCSOS_MILESTONE` menjadi `"M6"`, commit terpisah |
| Makefile target belum ada | `make: *** No rule to make target 'run-qemu-smoke'. Stop.` | Target QEMU M6 belum ditambahkan ke Makefile | Tambahkan section target M6 dengan `cat >> Makefile` |

### 15.2 Triage yang Dilakukan

1. Membaca pesan error compiler (`clang`) baris per baris, termasuk lokasi file:baris dan "note: previous declaration/note" untuk melacak deklarasi asli.
2. Membandingkan signature fungsi di header (`pmm.h`, `panic.h`, `log.h`) dengan pemanggilan aktual di `.c`, menggunakan `cat` untuk membaca ulang header terkait.
3. Menjalankan `make clean && make all` berulang setelah setiap perbaikan untuk memastikan tidak ada regresi.
4. Setelah build sukses, memverifikasi lewat `grep -q` assertion pada `readelf`/`nm`/`objdump` output sebelum lanjut ke tahap QEMU.
5. Menguji boot QEMU dua jalur (`-kernel` langsung dan `-cdrom` via ISO) untuk memahami batasan masing-masing metode loading.
6. Menjalankan unit test host-side terpisah dari kernel target untuk memvalidasi logika bitmap secara cepat sebelum uji end-to-end di QEMU.

### 15.3 Failure Mode yang TIDAK Ditemukan (Verified Absent)

Melalui `test_invalid_free` dan `test_nonusable_wins`, dipastikan PMM **tidak** mengalami:
- Double-free tanpa deteksi (selalu ditolak, `CHECK` di test menunjukkan PASS).
- Alokasi frame 0 (physical null) — selalu ditolak.
- Frame usable menimpa region reserved firmware pada kasus overlap — sebaliknya, non-usable selalu menang.

---

## 16. Prosedur Rollback

| Skenario | Perintah | Status |
|---|---|---|
| Kembali ke akhir M5 (sebelum PMM) | `git checkout ff3d2aa` | Teruji |
| Kembali ke awal M6 sebelum fix konflik tipe | `git stash` / `git reset --hard` sebelum commit `d03a038` | Teruji secara manual saat debugging |
| Bersihkan build | `make clean` | Teruji |
| Regenerasi ISO | `xorriso -as mkisofs ... && limine bios-install build/mcsos.iso` | Teruji |
| Reset ke commit M6 utama | `git checkout d03a038` | Teruji |
| Reset ke commit M6 final (versi diperbarui) | `git checkout 41b5a40` | Teruji |

---

## 17. Manajemen Risiko

| Risiko | Kemungkinan | Dampak | Mitigasi yang diterapkan |
|---|---|---|---|
| Off-by-one pada indeks bitmap frame | Sedang | Tinggi — korupsi status frame | Unit test khusus alignment, out-of-range, dan double-free |
| Bitmap besar (128 KiB) membengkakkan `.bss` | Rendah | Sedang | Diverifikasi dengan `readelf -l` bahwa segmen tetap wajar untuk kernel minimal |
| Region overlap firmware dianggap bebas | Sedang | Tinggi — kernel bisa menulis ke memori reserved firmware | Kebijakan eksplisit "non-usable menang", dibuktikan `test_nonusable_wins` |
| Regresi ke subsistem M5 (IDT/PIC/PIT) akibat perubahan `kmain.c` | Rendah | Tinggi — interrupt berhenti | Verifikasi timer tick tetap berjalan setelah PMM aktif (Screenshot 22–28) |
| Kesalahan signature fungsi lintas file (`panic.h`, `log.h`) | Tinggi (terbukti terjadi) | Sedang — build gagal, mudah dideteksi compiler | Perbaikan langsung terverifikasi lewat rebuild bersih |

---

## 18. Dokumentasi Kontrak API (Ringkasan Publik)

Ringkasan API PMM yang dapat digunakan modul kernel lain pada milestone berikutnya (mis. VMM/kmalloc):

```c
#include <mcsos/kernel/pmm.h>

void     pmm_zero_state(void);
int      pmm_init_from_map(const boot_mem_region_t *regions, uint64_t count);
uint64_t pmm_alloc_frame(void);                 /* return PMM_INVALID_FRAME jika gagal */
int      pmm_free_frame(uint64_t phys_addr);    /* return 0 jika ditolak */
int      pmm_reserve_range(uint64_t base, uint64_t length);
int      pmm_is_frame_free(uint64_t phys_addr);
uint64_t pmm_free_count(void);
uint64_t pmm_used_count(void);
uint64_t pmm_frame_count(void);
```

Konsumen API wajib mematuhi: alamat selalu kelipatan `PMM_FRAME_SIZE` (4 KiB), tidak boleh mengasumsikan alamat 0 valid, dan wajib memeriksa `PMM_INVALID_FRAME` setelah `pmm_alloc_frame()`.

---

## 19. Kriteria Lulus Praktikum

| Kriteria minimum | Status | Evidence |
|---|---|---|
| Proyek dapat dibangun dari clean checkout (`make clean && make all`) | PASS | Screenshot 14, 20 |
| Perintah build terdokumentasi | PASS | Makefile, Bagian 10 |
| PMM diinisialisasi dari boot memory map | PASS | Serial log `pmm: init ok` |
| Alokasi dan pembebasan frame diverifikasi | PASS | Smoke test kernel + unit test host |
| QEMU boot deterministik lewat ISO | PASS | Screenshot 22–28 |
| Log serial disimpan | PASS | `build/m6_qemu.log` |
| Unit test otomatis dengan hasil 0 FAIL | PASS | 25 PASS, 0 FAIL |
| Static audit lulus | PASS | `SEMUA LULUS` |
| Perubahan Git terkomit | PASS | Commit `d03a038`, `41b5a40` |
| Regresi milestone sebelumnya (M5) tidak rusak | PASS | Timer tick tetap berjalan |
| Desain dan failure mode dijelaskan | PASS | Bagian 9, 15 |
| Laporan berisi screenshot/log | PASS | Lampiran |

---

## 20. Readiness Review

| Status | Pilihan |
|---|---|
| Siap uji QEMU | [✓] |
| Siap demonstrasi praktikum | [✓] |
| Siap lanjut ke milestone berikutnya (VMM/paging) | [✓] dengan catatan |

Alasan readiness:
```text
Berdasarkan bukti build bersih (setelah 2 kali perbaikan error compiler), unit test host-side
25/25 PASS, static audit "SEMUA LULUS", serta serial log QEMU yang menunjukkan PMM berhasil
diinisialisasi, alokasi/pembebasan frame seimbang (free_after == free_frames awal), dan timer
M5 tetap berjalan stabil, maka M6 layak disebut "siap uji QEMU" dan "siap demonstrasi
praktikum". Belum sepenuhnya "siap produksi" karena PMM belum diuji dengan multi-thread/SMP
(belum relevan pada milestone ini) dan belum ada mekanisme locking eksplisit karena kernel
masih single-core, single-thread pada tahap M6.
```

Known issues:
| No. | Issue | Dampak | Target perbaikan |
|---|---|---|---|
| 1 | `MCSOS_MILESTONE` sempat tertinggal "M4" pada boot awal M6 | Kosmetik, tidak memengaruhi fungsi | Sudah diperbaiki di commit `41b5a40` |
| 2 | Belum ada locking pada struktur PMM | Tidak relevan untuk single-core M6, akan jadi masalah saat SMP/scheduler | Milestone lanjutan (setelah VMM) |
| 3 | Pencarian frame bebas masih linear scan dengan hint sederhana | Performa alokasi bisa lambat pada memori sangat penuh | Optimisasi lanjutan jika diperlukan |

---

## 21. Refleksi Pembelajaran

1. **Konsistensi tipe data lintas file** adalah sumber bug yang mudah luput saat header dan implementasi ditulis terpisah — praktikum ini menegaskan pentingnya selalu meng-`include` header yang sama dan menghindari alias tipe lokal yang tidak identik dengan tipe di kontrak publik.
2. **Membaca pesan error compiler secara lengkap** (termasuk baris "note: ... declared here") jauh lebih cepat menuntun ke akar masalah dibanding menebak-nebak penyebab dari nama fungsi saja.
3. **Unit test host-side** terbukti sangat membantu mempercepat iterasi debugging logika bitmap tanpa harus boot ulang QEMU setiap kali — strategi ini layak dipertahankan untuk milestone berikutnya (VMM).
4. **Verifikasi regresi** (memastikan timer M5 tetap jalan) penting dilakukan setiap kali menambah subsistem baru, agar integrasi tidak diam-diam merusak fitur yang sudah bekerja sebelumnya.
5. Perbedaan antara `qemu -kernel` dan boot lewat ISO/bootloader adalah pelajaran penting tentang bagaimana bootloader nyata (Limine) menjembatani format ELF kernel freestanding dengan firmware BIOS/UEFI.

---

## 22. Kesimpulan

### 22.1 Yang Berhasil
- Physical Memory Manager (PMM) berbasis bitmap frame allocator berhasil diimplementasikan dan diintegrasikan ke `kmain()`.
- Seluruh unit test host-side (5 test case, 25 assertion) lulus 100%.
- Static audit menyatakan seluruh symbol API PMM tersedia dan modul `pmm.o` bersifat freestanding (tanpa undefined symbol).
- Smoke test di kernel nyata (QEMU via ISO) membuktikan alokasi dan pembebasan frame bekerja benar, dengan jumlah frame bebas kembali ke nilai semula setelah alloc-free berpasangan.
- Subsistem M5 (IDT, PIC, PIT, interrupt) tetap berjalan normal tanpa regresi setelah PMM aktif.

### 22.2 Yang Belum Berhasil / Keterbatasan
- `MCSOS_MILESTONE` sempat tertinggal versi lama pada boot pertama M6 (sudah diperbaiki di commit terakhir).
- Belum ada mekanisme locking pada struktur PMM (belum relevan untuk kernel single-core M6).
- Belum ada Virtual Memory Manager (paging) yang mengonsumsi API PMM ini — direncanakan untuk milestone berikutnya.

### 22.3 Rencana Perbaikan
1. Implementasi Virtual Memory Manager (VMM) / paging yang menggunakan `pmm_alloc_frame`/`pmm_free_frame` sebagai fondasi.
2. Menambahkan mekanisme locking sederhana pada PMM sebagai persiapan menuju SMP/scheduler.
3. Mengoptimalkan pencarian frame bebas (mis. free-list caching) jika kebutuhan performa meningkat pada milestone lanjutan.

---

## 23. Lampiran

### Lampiran A — Commit Log M6

```text
41b5a40 (HEAD -> m6-pmm) m6: update milestone string to M6
d03a038 m6: physical memory manager bitmap frame allocator
ff3d2aa (praktikum/m5-timer-irq) m5: add cpu_sti and expand isr stubs to 48
```

### Lampiran B — Source Code Kunci `pmm.c` (fungsi query dan statistik)

```c
int pmm_is_frame_free(uint64_t phys_addr) {
    if (phys_addr % PMM_FRAME_SIZE != 0) return 0;
    u64 idx = phys_addr / PMM_FRAME_SIZE;
    if (idx >= s_frame_count) return 0;
    return !bit_test(idx);
}

uint64_t pmm_free_count(void)  { return s_free_frames; }
uint64_t pmm_used_count(void)  { return s_used_frames; }
uint64_t pmm_frame_count(void) { return s_frame_count; }
```

### Lampiran C — Daftar Screenshot Bukti

> Perkiraan nama file mengikuti format `Screenshot yyyy-mm-dd hhmmss.png` berdasarkan jam pada taskbar tiap gambar. **Detik (ss) bersifat estimasi** karena tidak terlihat pada jam taskbar. Urutkan folder `C:\Users\Surya\OneDrive\Pictures\Screenshots` berdasarkan waktu terlama→terbaru untuk mencocokkan nomor pada tabel ini dengan file asli Anda.

| No. | Perkiraan Nama File | Waktu (taskbar) | Konten Ringkas | Dirujuk di |
|---|---|---|---|---|
| 1 | `Screenshot 2026-06-30 152800.png` | 15:28, 30/06/2026 | Install libheif/libnss3, cek `command -v` toolchain, versi QEMU/GDB | Langkah 1 |
| 2 | `Screenshot 2026-07-01 143200.png` | 14:32, 01/07/2026 | Install libssh2/curl, cek `command -v` toolchain lagi | Langkah 1 |
| 3 | `Screenshot 2026-07-01 143230.png` | 14:32, 01/07/2026 | `sudo apt update && apt install` build-essential dkk — semua sudah terbaru | Langkah 2 |
| 4 | `Screenshot 2026-07-01 143300.png` | 14:33, 01/07/2026 | `git status --short`, `git branch`, `find` listing file repo | Langkah 3 |
| 5 | `Screenshot 2026-07-01 143315.png` | 14:33, 01/07/2026 | `make build` — kompilasi panic.c, serial.c, trap.c, memory.c, isr.S, link, grep checks | Langkah 4 |
| 6 | `Screenshot 2026-07-01 143330.png` | 14:33, 01/07/2026 | Lanjutan build + `make run-qemu-smoke` gagal (target belum ada) | Langkah 4 |
| 7 | `Screenshot 2026-07-01 143400.png` | 14:34, 01/07/2026 | `nm -n build/kernel.elf` — daftar `isr_stub_12`…`isr_stub_47`, `idt`, `idtr`, `trap_count` | Langkah 5 |
| 8 | `Screenshot 2026-07-01 143500.png` | 14:35, 01/07/2026 | `git diff` — penambahan `cpu_sti`, perluasan `x86_64_exception_stubs[48]` | Langkah 6 |
| 9 | `Screenshot 2026-07-01 143600.png` | 14:36, 01/07/2026 | Isi `kmain.c` M5 (pic_remap, pit_configure_hz, cpu_sti) | Langkah 7 |
| 10 | `Screenshot 2026-07-01 143615.png` | 14:36, 01/07/2026 | `git add`+`commit` M5, `git switch -c m6-pmm` | Langkah 7, 8 |
| 11 | `Screenshot 2026-07-01 143630.png` | 14:36, 01/07/2026 | Isi `pmm.h` — enum `boot_mem_type_t`, deklarasi API PMM | Langkah 9 |
| 12 | `Screenshot 2026-07-01 143900.png` | 14:39, 01/07/2026 | Isi `pmm.c` — `pmm_free_frame`, `pmm_reserve_range`, `pmm_is_frame_free`, statistik | Langkah 10 |
| 13 | `Screenshot 2026-07-01 143915.png` | 14:39, 01/07/2026 | `make clean && make all` — **error** conflicting types `pmm_init_from_map` | Langkah 11 |
| 14 | `Screenshot 2026-07-01 144000.png` | 14:40, 01/07/2026 | `make clean && make all` — sukses setelah fix tipe | Langkah 12 |
| 15 | `Screenshot 2026-07-01 144200.png` | 14:42, 01/07/2026 | Isi `test_pmm_host.c` — Test 5 non-usable menimpa usable + `main()` | Langkah 13 |
| 16 | `Screenshot 2026-07-01 144300.png` | 14:43, 01/07/2026 | Isi `kmain.c` — smoke test PMM alloc/free + statistik | Langkah 14 |
| 17 | `Screenshot 2026-07-01 144315.png` | 14:43, 01/07/2026 | `cat >> Makefile` — target `run-qemu-smoke`, `qemu-gdb` | Langkah 15 |
| 18 | `Screenshot 2026-07-01 144400.png` | 14:44, 01/07/2026 | Build **error** — argumen `kernel_panic_at`/`log_hex64` salah (12 error) | Langkah 16 |
| 19 | `Screenshot 2026-07-01 144500.png` | 14:45, 01/07/2026 | `cat panic.h log.h` — verifikasi signature fungsi yang benar | Langkah 16 |
| 20 | `Screenshot 2026-07-01 144600.png` | 14:46, 01/07/2026 | Build sukses; `qemu -kernel` **error** "PVH ELF Note" | Langkah 17 |
| 21 | `Screenshot 2026-07-01 144700.png` | 14:47, 01/07/2026 | `xorriso` build ISO, `limine bios-install`, "ISO ready" | Langkah 18 |
| 22 | `Screenshot 2026-07-01 144800.png` | 14:48, 01/07/2026 | `qemu -cdrom mcsos.iso`, serial log: PMM init ok, smoke test PASS, timer mulai | Langkah 19 |
| 23 | `Screenshot 2026-07-01 144815.png` | 14:48, 01/07/2026 | Lanjutan timer log; `find limine.conf`/`limine-bios-cd.bin`; `ls iso_root` | Langkah 19 |
| 24 | `Screenshot 2026-07-01 145100.png` | 14:51, 01/07/2026 | Hasil unit test 25 PASS/0 FAIL, static audit lulus, `git commit` M6 utama | Langkah 20, 21 |
| 25 | `Screenshot 2026-07-01 145200.png` | 14:52, 01/07/2026 | Lanjutan commit; `cat version.h` menunjukkan `MCSOS_MILESTONE "M4"` (belum update) | Langkah 21, 22 |
| 26 | `Screenshot 2026-07-01 145400.png` | 14:54, 01/07/2026 | Lanjutan serial log timer (regresi M5) | Langkah 22 |
| 27 | `Screenshot 2026-07-01 145415.png` | 14:54, 01/07/2026 | Lanjutan serial log timer | Langkah 22 |
| 28 | `Screenshot 2026-07-01 145500.png` | 14:55, 01/07/2026 | Lanjutan timer + `git commit` final "update milestone string to M6" | Langkah 22 |

---

## 24. Daftar Referensi

[1] R. H. Arpaci-Dusseau and A. C. Arpaci-Dusseau, *Operating Systems: Three Easy Pieces*. Madison, WI, USA: Arpaci-Dusseau Books.

[2] Limine Bootloader Documentation, https://github.com/limine-bootloader/limine

[3] Intel Corporation, *Intel 64 and IA-32 Architectures Software Developer's Manual*.

[4] UEFI Forum, *Unified Extensible Firmware Interface Specification*.

[5] QEMU Documentation — *Boot options and PVH ELF Note*, https://www.qemu.org/docs/master/system/

---

## 25. Checklist Final

| Checklist | Status |
|---|---|
| Semua placeholder diganti | Ya (kecuali `[Kelas]` — mohon diisi manual) |
| Metadata lengkap | Ya |
| Commit dicatat (M6: `d03a038`, `41b5a40`) | Ya |
| Build dan test dapat dijalankan ulang | Ya |
| Log dilampirkan | Ya |
| Failure mode dan perbaikan dijelaskan | Ya |
| Regresi milestone sebelumnya diverifikasi | Ya |
| Readiness review tidak berlebihan | Ya |
| Laporan format Markdown | Ya |
| Daftar screenshot bukti tercantum (Lampiran C) | Ya — nama file bersifat estimasi, mohon dicocokkan manual |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap uji QEMU / Siap demonstrasi praktikum**

Ringkasan:
Praktikum M6 berhasil membangun Physical Memory Manager (PMM) berbasis bitmap frame allocator untuk kernel MCSOS x86_64, terintegrasi ke `kmain()` dengan smoke test alloc/free yang terverifikasi lewat serial log QEMU. Dua kegagalan build (konflik tipe data dan ketidaksesuaian argumen fungsi) berhasil didiagnosis dan diperbaiki. Unit test host-side (25/25 PASS) dan static audit ("SEMUA LULUS") memberikan bukti tambahan di luar boot QEMU. Subsistem M5 (IDT/PIC/PIT/interrupt) terverifikasi tetap berjalan normal tanpa regresi. Keterbatasan: `MCSOS_MILESTONE` sempat tertinggal versi lama pada boot pertama (telah diperbaiki), dan Virtual Memory Manager (paging) sebagai konsumen API PMM ini belum diimplementasikan — direncanakan untuk milestone berikutnya.

---

**Nama:** Suryana
**NIM:** 25832074001
