# 1. Sampul

# Laporan Praktikum M9
## Kernel Thread dan Scheduler Kooperatif Round-Robin (x86_64)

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
AI assistant (Claude, Anthropic) digunakan untuk membantu merancang API scheduler
(mcsos_thread_t/mcsos_scheduler_t), menulis skeleton kode context switch x86_64
(assembly), trampoline thread, host unit test, mendiagnosis error heredoc/Makefile/
GDB, serta menyusun perintah verifikasi (Makefile target m9-all, preflight, audit
nm/readelf/objdump, boot QEMU, sesi debugging GDB remote). Semua perintah dieksekusi
secara mandiri di WSL2 pada mesin milik penulis (host: MSI, user: suryana). Verifikasi
dilakukan dengan menjalankan ulang setiap perintah dan memeriksa output aktual yang
dihasilkan (host unit test, build freestanding, audit nm/readelf/objdump, boot QEMU
sungguhan lewat ISO+Limine, dan sesi debugging GDB remote dengan breakpoint nyata).
Bukti visual dilampirkan dari dua kumpulan screenshot yang diunggah penulis:
png2pdf.pdf (20 halaman, disebut "PDF A") dan png2pdf__1_.pdf (19 halaman, disebut
"PDF B"), disitasi berurutan sesuai urutan kemunculannya pada masing-masing PDF —
lihat metodologi pencocokan nama file asli pada Lampiran D.
```

---

## 3. Tujuan Praktikum

1. Mengimplementasikan struktur kernel thread (`mcsos_thread_t`) dan scheduler (`mcsos_scheduler_t`) untuk mendukung banyak alur eksekusi kooperatif di dalam kernel.
2. Menyediakan API publik `mcsos_scheduler_init`, `mcsos_thread_prepare`, `mcsos_sched_enqueue`, `mcsos_sched_pick_next`, `mcsos_sched_yield`, `mcsos_sched_tick`, `mcsos_thread_block_current`, `mcsos_thread_mark_ready`, `mcsos_sched_validate`, `mcsos_sched_ready_count`.
3. Menulis rutin context switch x86_64 dalam bahasa assembly (`mcsos_context_switch`) yang menyimpan dan memulihkan register callee-saved (`rsp, rbp, rbx, r12-r15`) beserta continuation `rip`, sesuai konvensi SysV ABI.
4. Menulis trampoline thread (`mcsos_thread_trampoline`) yang memanggil fungsi entry thread sungguhan dengan argumennya, bukan sekadar `hlt` placeholder.
5. Membangun unit test host-side yang membuktikan logika scheduler (init, enqueue FIFO, yield round-robin, tick accounting, validasi invariant ready-queue) tanpa bergantung pada hardware.
6. Mengintegrasikan scheduler ke kernel nyata (`kmain.c`) dengan dua thread demo yang bergantian mencetak log, dibuktikan lewat boot QEMU sungguhan.
7. Memverifikasi context switch benar-benar berjalan pada CPU nyata lewat sesi debugging GDB remote (breakpoint pada `mcsos_context_switch`/`mcsos_sched_yield`, inspeksi register dan stack).
8. Memverifikasi seluruh hasil lewat audit statis (unresolved symbol, ELF header, disassembly) dan boot QEMU nyata yang menunjukkan pola round-robin FIFO.

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Memahami representasi thread kernel (TCB) dan context CPU | Struct `mcsos_thread_t`, `mcsos_context_t` pada `sched.h` |
| Memahami mekanisme context switch tingkat instruksi (register save/restore) | `mcsos_context_switch` (assembly), diverifikasi lewat `objdump` dan sesi GDB nyata |
| Memahami scheduler kooperatif FIFO round-robin | `mcsos_sched_enqueue`/`mcsos_sched_pick_next`/`mcsos_sched_yield` |
| Memahami trampoline thread dan konvensi ABI saat thread baru pertama kali berjalan | `mcsos_thread_trampoline` memakai `r12`/`r13` sebagai pembawa `entry`/`arg` |
| Memverifikasi objek freestanding tanpa dependency libc tersembunyi | `nm -u` kosong pada `m9_scheduler_combined.o` |
| Mengintegrasikan subsistem baru ke kernel tanpa merusak milestone sebelumnya (M5-M8) | Boot QEMU: seluruh marker M5-M8 tetap tercetak sebelum `[M9] scheduler initialized` |
| Melakukan debugging kernel level rendah dengan GDB remote (register, stack, breakpoint) | Sesi GDB: `info registers`, `x/16gx $rsp`, breakpoint pada `mcsos_sched_yield` |
| Menyusun dan memelihara sistem build (Makefile) tanpa merusak target milestone lama | Insiden overwrite Makefile ditemukan dan dipulihkan (Bagian 15.1) |

---

## 5. Peta Milestone MCSOS

| Milestone | Fokus | Status dalam laporan |
|---|---|---|
| M4 | IDT, exception dispatch | [✓] selesai praktikum (prasyarat) |
| M5 | PIC, PIT, IRQ0 timer | [✓] selesai praktikum (prasyarat) |
| M6 | Physical Memory Manager (PMM) bitmap allocator | [✓] selesai praktikum (prasyarat) |
| M7 | Virtual Memory Manager (VMM) core | [✓] selesai praktikum (prasyarat) |
| M8 | Early Kernel Heap Allocator (`kmem`) | [✓] selesai praktikum (prasyarat) |
| M9 | Kernel thread dan scheduler kooperatif round-robin, context switch x86_64 | [✓] selesai praktikum |

Batas cakupan praktikum:

```text
Praktikum ini mencakup M9 di atas fondasi M4-M8 yang sudah lulus sebelumnya. Fokus
utama: struktur thread kernel (TCB), scheduler FIFO round-robin KOOPERATIF (bukan
preemptive/timer-driven), context switch x86_64 di level assembly, dan integrasi ke
kmain.c dengan dua thread demo. Scheduler M9 SENGAJA belum preemptive -- belum ada
pemicu context switch otomatis dari interrupt timer PIT (M5); yield hanya terjadi
saat thread memanggil mcsos_sched_yield() secara eksplisit. Preemptive scheduling,
SMP (multi-core), thread exit/cleanup, dan priority scheduling berada di luar
cakupan M9 dan dicatat sebagai target M10+.
```

---

## 6. Dasar Teori Ringkas

### 6.1 Konsep Sistem Operasi yang Diuji

Praktikum M9 mengimplementasikan lapisan **manajemen thread kernel**: setiap thread direpresentasikan oleh sebuah *Thread Control Block* (TCB, `mcsos_thread_t`) yang menyimpan identitas, status, dan **context CPU** (`mcsos_context_t`) — kumpulan register yang harus disimpan/dipulihkan agar eksekusi dapat berpindah antar thread tanpa kehilangan progres. Scheduler memakai **ready-queue FIFO (linked list)** dan strategi **round-robin kooperatif**: thread berjalan sampai ia sendiri memanggil `yield()`, bukan dipotong paksa oleh timer.

### 6.2 Konsep Context Switch yang Relevan

| Konsep | Relevansi pada praktikum | Bukti/verifikasi |
|---|---|---|
| Callee-saved registers (SysV ABI) | Hanya `rsp, rbp, rbx, r12-r15` (dan `rip` continuation) yang perlu disimpan; register lain adalah tanggung jawab pemanggil | `mcsos_context_t` di `sched.h`, `mcsos_context_switch` di `context_switch.S` |
| Continuation via label lokal + `leaq` | Alamat "titik lanjut" disimpan lewat `leaq 1f(%rip), %rax` sebelum register lain ditimpa | Instruksi pertama `mcsos_context_switch` |
| Trampoline thread pertama kali berjalan | Thread baru tidak punya "titik lanjut" alami — perlu titik masuk buatan yang membaca `entry`/`arg` dari register yang sudah disiapkan `thread_prepare` | `mcsos_thread_trampoline` membaca `r12` (entry) dan `r13` (arg) |
| FIFO ready-queue | Thread yang di-yield masuk ke ekor antrean, thread berikutnya diambil dari kepala | `mcsos_sched_enqueue`/`mcsos_sched_pick_next` |
| Invariant konsistensi ready-queue | Mendeteksi korupsi linked-list (loop tak berujung, node ganda) | `mcsos_sched_validate()` |
| Magic number pada TCB | Deteksi pointer thread yang tidak valid/rusak | `MCSOS_THREAD_MAGIC`, `valid_thread_object()` |

### 6.3 Konsep Implementasi Freestanding

| Aspek | Keputusan praktikum |
|---|---|
| Bahasa | C17 freestanding untuk logika scheduler (`sched.c`), assembly murni GAS AT&T untuk context switch (`context_switch.S`) |
| Host testing | `sched.c` portable sepenuhnya untuk logika (tanpa instruksi privileged), dikompilasi dengan flag `-DMCSOS_HOST_TEST` agar `mcsos_context_switch` sungguhan (assembly) tidak dipanggil di host — hanya diuji logikanya |
| Compiler flags kritis | Sama dengan `COMMON_CFLAGS` M2-M8: `-ffreestanding -fno-stack-protector -mno-red-zone -mcmodel=kernel -mno-sse -mno-sse2` |
| Risiko utama | Scheduler belum preemptive (Bagian 14.2), thread belum punya mekanisme exit/cleanup (Bagian 14.3) |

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
| Bahasa utama | C17 freestanding + assembly x86_64 (GAS AT&T) |
| Compiler | Ubuntu clang 21.1.8 (6ubuntu1), Ubuntu LLD 21.1.8, GNU Binutils 2.46, GNU gdb 17.1 |

### 7.2 Versi Toolchain

Diverifikasi lewat preflight sebelum integrasi M9 (PDF A hal. 13):

```text
Ubuntu clang version 21.1.8 (6ubuntu1)
Target: x86_64-pc-linux-gnu
gcc (Ubuntu 15.2.0-16ubuntu1) 15.2.0
Ubuntu LLD 21.1.8 (compatible with GNU linkers)
GNU ld (GNU Binutils for Ubuntu) 2.46
GNU Make 4.4.1
QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1)
GNU gdb (Ubuntu 17.1-2ubuntu1) 17.1
```

Konsisten dengan versi yang dipakai pada M2-M8.

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | `~/src/mcsos` |
| Filesystem Linux WSL | Ya |
| Branch | `praktikum-m8-kernel-heap` (M9 dikerjakan di branch yang sama, lihat catatan Bagian 9.2) |
| Commit dasar (akhir M8) | `d51b605` |
| Commit akhir M9 | `d7aa3a5` (M9: kernel thread, runqueue round-robin kooperatif, context switch x86_64, integrasi scheduler awal) |

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori (relevan M9, final setelah reorganisasi)

```
mcsos/
├── kernel/
│   ├── core/
│   │   ├── kmain.c              (diubah: integrasi scheduler + 2 thread demo)
│   │   └── sched.c              (baru: implementasi scheduler + TCB, 232 baris)
│   ├── include/mcsos/kernel/
│   │   └── sched.h               (baru: API + struct mcsos_thread_t/mcsos_scheduler_t)
│   └── arch/x86_64/
│       └── context_switch.S      (baru: mcsos_context_switch + mcsos_thread_trampoline)
├── tests/
│   └── test_scheduler.c          (baru: host unit test)
├── evidence/m9/
│   ├── preflight_m9.log
│   ├── qemu_m9.log
│   ├── kernel_syms.txt
│   ├── readelf_header.log
│   ├── objdump_key.log
│   ├── nm_undefined.log
│   ├── sha256.log
│   └── test_scheduler.log
└── Makefile                      (diubah: target m9-clean, m9-host-test,
                                    m9-freestanding, m9-audit, m9-all)
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan | Risiko |
|---|---|---|---|
| `kernel/include/mcsos/kernel/sched.h` | Baru | API publik scheduler, struct `mcsos_thread_t`, `mcsos_context_t`, `mcsos_scheduler_t` | Rendah — deklarasi murni; awalnya salah tempat di `include/mcsos_thread.h`, dipindah agar konsisten konvensi repo (Bagian 15.2) |
| `kernel/core/sched.c` | Baru | Implementasi logika scheduler: init, thread_prepare, enqueue/pick_next FIFO, yield, tick, block/mark_ready, validate | Sedang — logika pointer linked-list; awalnya di `kernel/mcsos_thread.c`, dipindah dan dipatch dua kali (integrasi awal + perbaikan trampoline) |
| `kernel/arch/x86_64/context_switch.S` | Baru | `mcsos_context_switch` (register save/restore + jmp) dan `mcsos_thread_trampoline` (memanggil entry/arg sungguhan) | Sedang — assembly murni, kesalahan di sini fatal (crash/hang) |
| `tests/test_scheduler.c` | Baru | Unit test host: init, prepare, enqueue, yield round-robin A→B→A, tick, validate | Rendah — kode uji |
| `kernel/core/kmain.c` | Diubah | Tambah 2 thread demo (`demo_thread_a`, `demo_thread_b`) + scheduler bring-up dipanggil setelah heap M8 siap | Sedang — dipatch lewat script Python berbasis anchor (dua kali: struct+demo, lalu integrasi ke akhir `kmain`) |
| `Makefile` | Diubah | Target `m9-clean`, `m9-host-test`, `m9-freestanding`, `m9-audit`, `m9-all` | **Tinggi pada percobaan pertama** — sempat menimpa seluruh isi Makefile lama (Bagian 15.1), dipulihkan dengan `git restore` lalu ditambahkan ulang dengan `>>` (append) |

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

Kernel sampai dengan M8 hanya punya satu alur eksekusi tunggal (`kmain()` linear). Praktikum M9 menyelesaikan ini dengan:
1. Struktur TCB (`mcsos_thread_t`) yang menyimpan context CPU minimal (8 register: `rsp, rbp, rbx, r12-r15, rip`).
2. Scheduler FIFO round-robin kooperatif dengan ready-queue linked-list bertaut (`ready_head`/`ready_tail`).
3. Context switch x86_64 tingkat instruksi yang benar-benar memindahkan eksekusi CPU antar stack terpisah.
4. Trampoline yang menjembatani "titik masuk buatan" (saat thread pertama kali dijalankan) dengan fungsi `entry(arg)` sungguhan sesuai konvensi SysV ABI.

### 9.2 Keputusan Desain

| Keputusan | Alternatif | Alasan | Konsekuensi |
|---|---|---|---|
| Scheduler kooperatif (yield eksplisit) | Preemptive via interrupt timer PIT (M5) | Menyederhanakan pembuktian invariant tanpa race condition antara ISR dan scheduler; cukup untuk menunjukkan context switch bekerja | Thread yang tidak pernah `yield()` akan memonopoli CPU selamanya — dicatat sebagai keterbatasan (Bagian 14.2) |
| FIFO round-robin, bukan priority-based | Multilevel feedback queue / priority scheduling | Implementasi lebih sederhana dan cukup untuk membuktikan mekanisme context switch dasar | Tidak ada jaminan fairness berbasis prioritas |
| Context switch murni assembly (bukan `ucontext`/setjmp-longjmp) | `setjmp`/`longjmp` dari libc | Kernel freestanding tidak punya libc hosted; kontrol penuh atas register mana yang disimpan (hemat, hanya callee-saved) | Perlu ditulis dan diverifikasi manual lewat disassembly + GDB |
| Trampoline membawa `entry`/`arg` lewat `r12`/`r13` | Menyimpan `entry`/`arg` di stack thread | `r12`/`r13` adalah bagian dari context yang sudah disimpan/dipulihkan `mcsos_context_switch`, sehingga tidak perlu mekanisme tambahan | Trampoline harus tahu konvensi ini secara eksplisit (didokumentasikan di komentar kode) |
| Integrasi `kmain.c` dan `sched.c` lewat script Python berbasis anchor + assert unik | Edit manual dengan editor teks | Mencegah kesalahan penimpaan baris pada file besar; assert eksplisit (`assert anchor in src`) memastikan patch tidak diam-diam gagal | Sedikit lebih rumit disiapkan, tapi presisi dan dapat diulang |
| Thread demo dibatasi 3 tick lalu idle-yield (bukan `for(;;)` tak berhingga) | Loop cetak tanpa henti | Scheduler kooperatif + PIT 100Hz aktif bersamaan berpotensi membanjiri log serial ribuan baris/detik jika thread saling yield tanpa henti | Bukti round-robin tetap jelas terbaca (A,B,A,B,A,B) tanpa mengubah kontrak scheduler |

### 9.3 Arsitektur Ringkas

```
[kmain()] → (M5-M8 tetap seperti sebelumnya, termasuk kmem heap bootstrap)
          → mcsos_scheduler_init(&g_sched, &g_boot_thread)
          → mcsos_thread_prepare(thread_a, "demo-a", demo_thread_a, ...)
          → mcsos_thread_prepare(thread_b, "demo-b", demo_thread_b, ...)
          → mcsos_sched_enqueue(thread_a); mcsos_sched_enqueue(thread_b)
          → mcsos_sched_yield(&g_sched)   ← context switch pertama terjadi di sini
                → thread A: log "tick" x3, lalu idle-yield selamanya
                → thread B: log "tick" x3, lalu idle-yield selamanya
          → cpu_sti() (M5 PIT tetap jalan normal)
          → idle loop hlt selamanya (boot_thread)
```

### 9.4 Kontrak Antarmuka

| Antarmuka | Pemanggil | Penerima | Precondition | Postcondition | Error path |
|---|---|---|---|---|---|
| `mcsos_scheduler_init(sched, boot)` | `kmain` | `sched.c` | `sched`/`boot` non-NULL | `boot` jadi current+idle thread, ready-queue kosong | `MCSOS_SCHED_EINVAL` |
| `mcsos_thread_prepare(thread, name, entry, arg, stack, size, id)` | `kmain`, host test | `sched.c` | `stack_size >= MCSOS_MIN_KERNEL_STACK (4096)`, `entry` non-NULL | `context.rsp` di dalam rentang stack (align 16), `context.rip` = trampoline, `r12`=entry, `r13`=arg | `MCSOS_SCHED_ESTACK`/`EINVAL` |
| `mcsos_sched_enqueue(sched, thread)` | `kmain`, `sched_yield` internal | `sched.c` | `thread` state `NEW`/`READY`/`BLOCKED` | Thread masuk ekor ready-queue, state jadi `READY` | `MCSOS_SCHED_ESTATE`/`EINVAL` |
| `mcsos_sched_yield(sched)` | `kmain`, thread demo A/B | `sched.c` + `context_switch.S` | `sched->current` valid | Thread lama di-enqueue ulang, thread baru jadi `RUNNING`, **context switch CPU sungguhan terjadi** (kecuali `MCSOS_HOST_TEST`) | `MCSOS_SCHED_ECORRUPT`/`EINVAL` |
| `mcsos_sched_validate(sched)` | Diagnostik, host test | `sched.c` | — | 0 jika ready-queue konsisten | `MCSOS_SCHED_ECORRUPT` |
| `mcsos_context_switch(old, new)` | `sched_yield` internal | `context_switch.S` | `old`/`new` non-NULL, `new->rsp` valid | Eksekusi CPU berpindah ke stack/rip thread baru | — (assembly, tidak ada error path) |

### 9.6 Invariants

1. Setiap thread pada ready-queue harus memiliki `magic == MCSOS_THREAD_MAGIC`; jika tidak, `mcsos_sched_validate()` mengembalikan `MCSOS_SCHED_ECORRUPT`.
2. Thread yang sedang `current` tidak boleh muncul di ready-queue pada saat bersamaan.
3. Jumlah node hasil traversal ready-queue harus sama persis dengan `runnable_count`.
4. `context.rsp` hasil `mcsos_thread_prepare` harus berada di dalam rentang `[stack_base, stack_base+stack_size)` — **dibuktikan ulang secara empiris lewat GDB** (`rsp` menunjuk ke `<g_stack_b+8080>`, Bagian 13.1 No. 9).
5. Objek `sched.o` + `context_switch.o` hasil kompilasi freestanding tidak memiliki undefined symbol (`nm -u` kosong).

---

## 10. Langkah Kerja Implementasi

Seluruh langkah berikut dieksekusi mandiri di WSL2 (`~/src/mcsos`). Bukti visual disitasi ke dua PDF: **PDF A** = `png2pdf.pdf` (20 halaman) dan **PDF B** = `png2pdf__1_.pdf` (19 halaman), disitasi berurutan sesuai urutan screenshot diambil (lihat metodologi pencocokan nama file asli di Lampiran D).

### Langkah 1 — Membuat Header `sched.h` (Percobaan Pertama Gagal)

Maksud: Mendefinisikan kontrak API scheduler (TCB, context, enum state/error) sebelum implementasi.

**Insiden**: Percobaan pertama menuliskan isi header langsung setelah `mkdir -p include kernel arch/x86_64 ...` tanpa redirect heredoc, sehingga shell mengeksekusi setiap baris kode C sebagai perintah shell. Muncul galat berantai: `typedef: command not found`, belasan `uint64_t: command not found`, `Command 'const'/'void' not found`, serta `bash: syntax error near unexpected token '}'/'('` berulang. Percobaan `clang -fsyntax-only include/mcsos_thread.h` juga gagal (`no such file or directory`) karena file memang belum pernah terbentuk.

Perbaikan: File dibuat ulang dengan heredoc eksplisit `cat > include/mcsos_thread.h << 'EOF' ... EOF`, lalu diverifikasi dengan `clang -std=c17 -Wall -Wextra -Werror -Iinclude -fsyntax-only` — lulus tanpa output sama sekali (nol warning/error).

Isi kunci header (final, setelah dipindah ke `kernel/include/mcsos/kernel/sched.h` pada Langkah 7):
```c
typedef struct mcsos_context {
    uint64_t rsp, rbp, rbx, r12, r13, r14, r15, rip;
} mcsos_context_t;

typedef struct mcsos_thread {
    uint64_t magic; uint64_t id; const char *name;
    mcsos_thread_state_t state; mcsos_context_t context;
    mcsos_thread_entry_t entry; void *arg;
    uint8_t *stack_base; size_t stack_size;
    struct mcsos_thread *next;
    uint64_t switches; uint64_t ticks; int exit_code;
} mcsos_thread_t;
```

Bukti insiden: PDF A hal. 1-2.
Bukti perbaikan (heredoc sukses, isi final): PDF A hal. 3-4.

### Langkah 2 — Implementasi `sched.c`: Logika Scheduler

Maksud: Menulis fungsi statis internal (`align_down_uintptr`, `valid_thread_object`, `zero_context`) dan fungsi publik (`mcsos_scheduler_init`, `mcsos_thread_prepare`, `mcsos_sched_enqueue`, `mcsos_sched_pick_next`, `mcsos_sched_yield`, `mcsos_sched_tick`, `mcsos_thread_block_current`, `mcsos_thread_mark_ready`, `mcsos_sched_ready_count`, `mcsos_sched_validate`).

`mcsos_sched_validate()` melakukan traversal ready-queue, memverifikasi magic number tiap node, memastikan `current` tidak ikut muncul di ready-queue, dan mencocokkan jumlah traversal dengan `runnable_count` serta `ready_tail`.

Verifikasi checkpoint (nol output = lulus):
```bash
clang -std=c17 -Wall -Wextra -Werror -DMCSOS_HOST_TEST -Iinclude -fsyntax-only kernel/mcsos_thread.c
```

Bukti: PDF A hal. 5.

### Langkah 3 — Assembly Context Switch (`context_switch.S`)

Maksud: Menulis `mcsos_context_switch(old, new)` yang menyimpan 7 register (`rsp,rbp,rbx,r12-r15`) plus continuation `rip` (via `leaq 1f(%rip), %rax`) ke `old`, lalu memulihkan register yang sama dari `new` dan `jmp *56(%rsi)` ke `rip` baru.

Perintah assemble + audit:
```bash
clang -target x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -mno-red-zone \
  -c arch/x86_64/context_switch.S -o build/m9/context_switch.o
objdump -d build/m9/context_switch.o
```

Hasil: object ELF64 x86-64 terbentuk; disassembly menunjukkan symbol `mcsos_context_switch` lengkap dengan urutan `mov %rsp,(%rdi)` ... `jmp *0x38(%rsi)` sesuai rencana.

Bukti: PDF A hal. 6-7.

### Langkah 4 — Host Unit Test (`test_scheduler.c`)

Maksud: Membuktikan logika scheduler di proses host Linux: init, validate awal, prepare dua thread (memverifikasi `rsp & 0xf == 8` sesuai alignment stack sebelum call), enqueue keduanya, `ready_count==2`, yield pertama (A jadi current), tick (A.ticks==1), yield kedua (B jadi current), yield ketiga (A jadi current lagi — membuktikan round-robin), `context_switches==3`, validate akhir.

Perintah:
```bash
clang -std=c17 -Wall -Wextra -Werror -DMCSOS_HOST_TEST -Iinclude \
  kernel/mcsos_thread.c tests/test_scheduler.c -o build/m9/m9_host_test
./build/m9/m9_host_test
```

Hasil: `M9 scheduler host unit test PASS`.

Bukti: PDF A hal. 8-9.

### Langkah 5 — Menambahkan Target Makefile M9 (Insiden Overwrite)

**Insiden**: Ditulis Makefile standalone baru (`cat > Makefile << 'EOF' ...`) berisi target `m9-all`, tanpa menyadari repository sudah punya Makefile lama berisi seluruh target M0-M8 (`.RECIPEPREFIX := >`, `COMMON_CFLAGS`, target `build/inspect/audit/iso/m7-check/m8-all`, dll). Perintah `cat >` (bukan `>>`) **menimpa habis** seluruh isi Makefile lama. Insiden ini baru terdeteksi beberapa langkah kemudian lewat `git status --short` yang menunjukkan `M Makefile` (bukan `??`, menandakan file lama yang dimodifikasi, bukan file baru) — dijelaskan detail di Bagian 15.1.

Pada tahap ini, `make m9-clean && make m9-all` (dengan Makefile yang sudah tertimpa) sempat berhasil dijalankan dan lulus audit (`nm -u` kosong, ELF64 valid, symbol `mcsos_context_switch` ditemukan) — namun ini "PASS palsu" dalam artian mengorbankan seluruh target M0-M8 tanpa disadari.

Bukti (Makefile standalone + hasil `make m9-all` versi ini): PDF A hal. 10-11.

### Langkah 6 — Preflight Check dan Deteksi Insiden

Maksud: Merekam status Git, versi toolchain, dan artefak M0-M8 sebelum melangkah lebih jauh — praktik ini yang **membongkar** insiden Langkah 5.

Perintah:
```bash
mkdir -p evidence/m9
{ echo "== git =="; git rev-parse --show-toplevel; git rev-parse --short HEAD; git status --short;
  echo "== tools =="; clang --version; qemu-system-x86_64 --version; gdb --version;
  echo "== previous artifacts =="; find build evidence -maxdepth 3 -type f | sort | grep -E 'kernel|iso|log|elf'; } \
  | tee evidence/m9/preflight_m9.log
```

Hasil kunci: `git status --short` menunjukkan `M Makefile` — bendera bahaya yang memicu investigasi lebih lanjut. Artefak lama M3-M5 (`evidence/M3/`, `evidence/M4/`, `evidence/m5/`) masih terdaftar di riwayat direktori meski Makefile untuk membangunnya sudah tertimpa.

Bukti: PDF A hal. 12-13.

### Langkah 7 — Investigasi dan Pemulihan Makefile

Perintah investigasi:
```bash
git diff Makefile   # menampilkan seluruh 211 baris lama yang terhapus (target build/audit/iso/m7-check/m8-all)
git restore Makefile
git status --short  # Makefile tidak lagi termodifikasi
cat Makefile        # konfirmasi isi asli utuh kembali
```

Temuan penting dari `git diff`: Makefile asli memakai konvensi berbeda dari asumsi awal — `.RECIPEPREFIX := >` (bukan TAB), source di-glob otomatis dari `kernel/` (`SRC_C := $(shell find kernel -name '*.c' ...)`), header di `kernel/include/mcsos/kernel/*.h` (bukan `include/*.h` generik), source arch di `kernel/arch/x86_64/`.

Bukti: PDF A hal. 14 (`git diff` lengkap), PDF A hal. 14-15 (`cat Makefile` asli, lanjut ke PDF B hal. 1).

### Langkah 8 — Reorganisasi File Sesuai Konvensi Repo Nyata

Maksud: Memindahkan file M9 yang salah tempat (`include/mcsos_thread.h`, `kernel/mcsos_thread.c`, `arch/x86_64/context_switch.S`) ke lokasi yang konsisten dengan konvensi repo (`kernel/include/mcsos/kernel/sched.h`, `kernel/core/sched.c`, `kernel/arch/x86_64/context_switch.S`), setelah memeriksa struktur nyata dengan `find kernel -type f`.

Perintah:
```bash
mv include/mcsos_thread.h kernel/include/mcsos/kernel/sched.h
mv kernel/mcsos_thread.c kernel/core/sched.c
mv arch/x86_64/context_switch.S kernel/arch/x86_64/context_switch.S
rmdir include arch/x86_64 arch 2>/dev/null
sed -i 's/#include "mcsos_thread.h"/#include "mcsos\/kernel\/sched.h"/' kernel/core/sched.c tests/test_scheduler.c
rm -rf build/m9 && mkdir -p build/m9
clang -std=c17 -Wall -Wextra -Werror -DMCSOS_HOST_TEST -Ikernel/include \
  tests/test_scheduler.c kernel/core/sched.c -o build/m9/m9_host_test
build/m9/m9_host_test
```

Hasil: `M9 scheduler host unit test PASS` — host test tetap lulus setelah reorganisasi path include.

Bukti: PDF A hal. 15-20 (`find` percobaan pertama dengan warning `-maxdepth` salah posisi, percobaan kedua benar, lalu `mv`/`sed`/host test).

### Langkah 9 — Build Kernel Penuh dengan Flags Freestanding Asli

Maksud: Memverifikasi `sched.c` dan `context_switch.S` kompatibel dengan flags freestanding ketat milik repo asli (`-mcmodel=kernel -mno-mmx -mno-sse -mno-sse2`, dll — lebih ketat dari flag generik yang dipakai Langkah 3).

Perintah:
```bash
make clean
make build
make inspect
```

Hasil: **Sukses total** — `kernel.elf` ter-link dengan seluruh objek M2-M9 (`idt.o, pic.o, pit.o, kmain.o, log.o, panic.o, pmm.o, sched.o, serial.o, trap.o, vmm.o, vmm_arch.o, memory.o, kmem.o, context_switch.o, isr.o`); `make inspect` (grep `ELF64`, `Advanced Micro Devices X86-64`, `kmain`, `x86_64_idt_init`, dll) keluar dengan exit code 0.

Bukti: PDF B hal. 1 (bagian akhir), PDF B hal. 2-3 (`kmain.c` dan `log.h` asli sebelum dipatch).

### Langkah 10 — Perbaikan Trampoline (Bug Ditemukan Sebelum Integrasi)

**Insiden desain**: Disadari bahwa `mcsos_thread_trampoline` versi awal (loop `hlt` murni) **tidak pernah memanggil `entry(arg)`** — thread baru akan langsung `hlt` selamanya begitu context switch pertama terjadi, tanpa pernah mengeksekusi kode thread sungguhan. Ini adalah gap desain di kontrak awal, ditemukan dan diperbaiki sebelum integrasi ke `kmain.c` (bukan lewat trial-error di QEMU).

Perbaikan (dua bagian):
1. `sched.c` dipatch (via script Python dengan `assert anchor in src`) agar `mcsos_thread_prepare` menyimpan `entry` ke `r12` dan `arg` ke `r13`:
```c
thread->context.r12 = (uint64_t)(uintptr_t)entry;
thread->context.r13 = (uint64_t)(uintptr_t)arg;
```
2. `context_switch.S` ditambah trampoline versi assembly (append, bukan timpa):
```asm
mcsos_thread_trampoline:
    movq %r13, %rdi
    subq $8, %rsp
    call *%r12
    addq $8, %rsp
1:  hlt
    jmp 1b
```

Verifikasi: `make clean && make build && make inspect` tetap exit 0 setelah patch.

Bukti: PDF B hal. 4-6.

### Langkah 11 — Integrasi Scheduler dan Dua Thread Demo ke `kmain.c`

Maksud: Menambahkan struct scheduler global, dua fungsi thread demo (`demo_thread_a`/`demo_thread_b`, masing-masing mencetak 3x tick lalu idle-yield selamanya — keputusan desain di Bagian 9.2), dan pemanggilan scheduler setelah heap M8 siap, sebelum `cpu_sti()`.

Dipatch lewat script Python dengan dua `assert` anchor terpisah (struct+demo sebelum `kmain()`; pemanggilan scheduler sebelum blok `sti()`/idle loop lama), memastikan tidak menimpa bagian M5-M8 yang sudah ada.

Verifikasi: `make clean && make build && make inspect` — exit 0.

Bukti: PDF B hal. 7-8.

### Langkah 12 — Percobaan Boot QEMU Pertama (Gagal, Salah Target)

**Insiden**: `make run-qemu-smoke` (target lama di Makefile, memakai `-kernel build/kernel.elf` langsung) gagal dengan `qemu-system-x86_64: Error loading uncompressed kernel without PVH ELF Note`. Investigasi log lama (`build/m8/qemu_m8.log` kosong, `evidence/m5/m5-qemu.log` dan `evidence/M4/m4-qemu-serial.log` justru diawali baris `limine: Loading executable boot():/boot/kernel.elf...`) membuktikan target `run-qemu-smoke` **tidak pernah benar-benar tervalidasi** sejak M4-M8 — kernel memang didesain untuk boot lewat Limine+ISO, bukan `-kernel` mentah QEMU.

Bukti: PDF B hal. 9.

### Langkah 13 — Boot QEMU Lewat Jalur Limine + ISO (Berhasil)

Perintah:
```bash
make iso
qemu-system-x86_64 -m 256M -machine q35 -serial file:evidence/m9/qemu_m9.log \
  -display none -no-reboot -no-shutdown -cdrom build/mcsos.iso &
sleep 5; kill $!
```

Hasil (`evidence/m9/qemu_m9.log`, **bukti utama** keberhasilan M9):
```text
limine: Loading executable `boot():/boot/kernel.elf`...
MCSOS 260502 M6 kernel entered
...
[MCSOS:M8] kmem: heap initialized
m8_total_bytes=0x0000000000010000
...
[M9] scheduler initialized
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
```

Urutan **A,B,A,B,A,B** membuktikan round-robin FIFO kooperatif bekerja pada kernel nyata, bukan hanya di host test.

Bukti: PDF B hal. 10-14 (`linker.ld`, `make iso`, perintah QEMU, isi log lengkap).

### Langkah 14 — Debugging GDB Remote (Beberapa Percobaan Gagal, Akhirnya Berhasil)

Maksud: Membuktikan context switch benar-benar terjadi di level CPU nyata lewat breakpoint pada `mcsos_context_switch` dan `mcsos_sched_yield`.

**Insiden 1**: `gdb build/kernel.elf` dijalankan dari direktori home (`~`), bukan `~/src/mcsos`, sehingga file tidak ditemukan; sesi berlanjut dengan GDB tanpa symbol table.
**Insiden 2**: Empat baris perintah (`target remote`, dua `break`, `continue`) dipaste sekaligus ke prompt GDB, menyebabkan GDB menggabungkannya jadi satu argumen (`cannot resolve name: Servname not supported`) — breakpoint sempat berstatus `<PENDING>` tanpa pernah resolve.
**Insiden 3**: Perintah GDB `file build/kernel.elf` dijalankan sebelum `cd` ke direktori repo yang benar (working directory GDB masih `/home/suryana`, bukan `/home/suryana/src/mcsos`), sehingga gagal lagi.

Perbaikan bertahap: `Ctrl+C` untuk interupsi `continue` yang menggantung → `shell pwd`/`shell ls -la` untuk verifikasi path → `cd /home/suryana/src/mcsos` (perintah `cd` bawaan GDB, terpisah dari shell) → `file build/kernel.elf` (konfirmasi `y` untuk load ulang) → `info breakpoints` menunjukkan kedua breakpoint sudah resolve ke alamat nyata (`0xffffffff80003e9c <mcsos_context_switch>`, `0xffffffff80001de8 <mcsos_sched_yield+8>`).

Hasil akhir (`continue` → breakpoint tertangkap):
```text
Breakpoint 2, 0xffffffff80001de8 in mcsos_sched_yield ()
rsp  0xffffffff8000d1e0  <g_stack_b+8080>
rbp  0xffffffff8000d210  <g_stack_b+8128>
rip  0xffffffff80001de8  <mcsos_sched_yield+8>
r12  0xffffffff80000c40
```

`rsp` terverifikasi berada **di dalam rentang stack milik thread B** (`g_stack_b+8080`, sesuai invariant Bagian 9.6 No. 4), dan `rip` menunjuk continuation yang valid.

Bukti insiden: PDF B hal. 15-17. Bukti keberhasilan (register + stack dump): PDF B hal. 15 (bagian akhir tab kedua).

### Langkah 15 — Menambahkan Kembali Target Makefile M9 (Perbaikan, Append Bukan Timpa)

Maksud: Menambahkan target `m9-clean/m9-host-test/m9-freestanding/m9-audit/m9-all` yang **hilang akibat `git restore`** pada Langkah 7 — kali ini dengan `cat >> Makefile` (append) dan path yang sudah disesuaikan (`kernel/core/sched.c`, bukan `kernel/mcsos_thread.c`).

Perintah:
```bash
cat >> Makefile << 'EOF'
M9_BUILD := $(BUILD_DIR)/m9
...
m9-all: m9-host-test m9-audit
EOF
make m9-clean
make m9-all
```

Hasil: exit 0. `nm -u` kosong, ELF64 valid, `objdump` menunjukkan `mcsos_context_switch` (offset `0x9c0`) dan `mcsos_thread_trampoline` (offset `0xa05`), `sha256sum` tercatat untuk `m9_host_test` dan `m9_scheduler_combined.o`.

Bukti: PDF B hal. 18-19.

### Langkah 16 — Pengumpulan Bukti dan Commit Git

Perintah:
```bash
cp build/m9/{test_scheduler,readelf_header,objdump_key,nm_undefined,sha256}.log evidence/m9/
cp build/kernel.syms.txt evidence/m9/kernel_syms.txt
git add -A
git commit -m "M9: kernel thread, runqueue round-robin kooperatif, context switch x86_64, integrasi scheduler awal"
```

Hasil: commit `d7aa3a5`, 7 file changed, 698 insertions(+).

Bukti: PDF B hal. 19 (bagian akhir).

---

## 11. Checkpoint Buildable

| Checkpoint | Kriteria | Status |
|---|---|---|
| Host unit test | `M9 scheduler host unit test PASS` | PASS |
| Compile freestanding `sched.c` + `context_switch.S` | Tanpa error dengan flags kernel asli | PASS |
| Link kernel penuh (`make build`) | `kernel.elf` terbentuk, seluruh objek M2-M9 tertaut | PASS |
| `make inspect` | exit code 0 (ELF64, symbol M4-M6 ditemukan) | PASS |
| `make m9-all` (host-test + audit) | exit code 0 | PASS |
| Boot QEMU (ISO+Limine) | Marker `[M9] scheduler initialized` + pola A,B,A,B,A,B | PASS |
| Sesi GDB remote | Breakpoint tertangkap, register/stack valid | PASS |

---

## 12. Perintah Uji dan Validasi

### 12.1 Build Test

Status: **PASS** — `make build` sukses tanpa warning/error pada seluruh objek termasuk `sched.o` dan `context_switch.o` baru.

### 12.2 Host Unit Test

Perintah:
```bash
make m9-host-test
```
Hasil:
```text
M9 scheduler host unit test PASS
```
Status: **PASS**.

### 12.3 Audit Statis Gabungan

Perintah:
```bash
make m9-audit
```
Hasil (ringkas): `nm -u` kosong, `readelf -h` ELF64 x86-64, `objdump -d` menampilkan `mcsos_context_switch`/`mcsos_thread_trampoline`/`jmp`/`ret`/`hlt`, `sha256sum` tercatat.

Status: **PASS**.

### 12.4 QEMU Boot Smoke Test

Status: **PASS** (via `make iso` + `-cdrom`, **bukan** `run-qemu-smoke` yang gagal — Bagian 15.4) — lihat log lengkap di Lampiran C.

### 12.5 GDB Remote Debugging

Status: **PASS** (setelah tiga insiden operasional diperbaiki — Bagian 15.2) — breakpoint pada `mcsos_context_switch` dan `mcsos_sched_yield` berhasil tertangkap, register dan stack diverifikasi konsisten dengan invariant desain.

---

## 13. Hasil Uji

### 13.1 Tabel Ringkasan Hasil

| No. | Uji | Expected result | Actual result | Status | Evidence |
|---|---|---|---|---|---|
| 1 | Compile `sched.h` (`-fsyntax-only`) | Tanpa error/warning | Sukses (nol output) | PASS | PDF A hal. 4 |
| 2 | Compile `sched.c` (`-fsyntax-only`, host mode) | Tanpa error/warning | Sukses (nol output) | PASS | PDF A hal. 5 |
| 3 | Assemble `context_switch.S` + disassembly | Symbol `mcsos_context_switch` valid | Sesuai, urutan instruksi benar | PASS | PDF A hal. 6-7 |
| 4 | Host unit test (init, prepare, enqueue, yield x3, tick, validate) | `M9 scheduler host unit test PASS` | Sesuai | PASS | PDF A hal. 8-9 |
| 5 | Round-robin FIFO di host test (A→B→A, `context_switches==3`) | Urutan sesuai | Sesuai | PASS | `tests/test_scheduler.c` |
| 6 | `nm -u` objek gabungan `m9_scheduler_combined.o` | Kosong | Kosong | PASS | PDF B hal. 18-19 |
| 7 | `readelf -h` objek gabungan | ELF64, x86-64 | Sesuai | PASS | PDF B hal. 18 |
| 8 | `make build` kernel penuh (M2-M9) | Tanpa error, `kernel.elf` terbentuk | Sukses | PASS | PDF B hal. 1, 6, 8 |
| 9 | `make inspect` | exit 0 | exit 0 | PASS | PDF B hal. 1, 6, 8 |
| 10 | Boot QEMU: `run-qemu-smoke` (`-kernel` langsung) | Boot sukses | **Gagal** (`Error loading uncompressed kernel without PVH ELF Note`) | **FAIL (known issue diwariskan M2-M8)** | PDF B hal. 9 |
| 11 | Boot QEMU: jalur Limine+ISO | `[M9] scheduler initialized` muncul | Muncul, diikuti A,B,A,B,A,B | PASS | PDF B hal. 14 |
| 12 | Trampoline memanggil `entry(arg)` sungguhan | Log "tick" tercetak dari dalam thread | Tercetak 3x per thread | PASS | PDF B hal. 14 |
| 13 | GDB: breakpoint `mcsos_context_switch`/`mcsos_sched_yield` resolve | Alamat nyata, bukan `<PENDING>` | Resolve ke `0xffffffff80003e9c`/`0xffffffff80001de8` | PASS | PDF B hal. 18 (`info breakpoints`) |
| 14 | GDB: `rsp` thread yang di-breakpoint berada dalam stack miliknya | `rsp` dalam rentang `g_stack_b` | `<g_stack_b+8080>` | PASS | PDF B hal. 15 |
| 15 | Regresi M5-M8 tidak rusak | Marker M5-M8 tetap tercetak sebelum M9 | Tetap tercetak lengkap | PASS | PDF B hal. 14 |

### 13.3 Artefak Bukti

| Artefak | Path | Fungsi |
|---|---|---|
| `kernel.elf` | `build/kernel.elf` | Kernel binary ELF64 dengan scheduler M9 tertaut |
| `m9_scheduler_combined.o` | `build/m9/m9_scheduler_combined.o` | Objek freestanding gabungan (`sched.o`+`context_switch.o`) untuk audit |
| `m9_host_test` | `build/m9/m9_host_test` | Binary host unit test |
| `mcsos.iso` | `build/mcsos.iso` | Bootable ISO (Limine) berisi kernel M9 |
| `qemu_m9.log` | `evidence/m9/qemu_m9.log` | Log serial boot QEMU membuktikan round-robin |
| `kernel_syms.txt` | `evidence/m9/kernel_syms.txt` | Symbol table kernel final (`nm -n`) |

---

## 14. Analisis Teknis

### 14.1 Analisis Keberhasilan

1. Context switch assembly ditulis dengan hemat register (hanya callee-saved), sehingga verifikasi lewat `objdump` dan GDB menjadi sederhana dan meyakinkan — jumlah instruksi kecil (18 instruksi untuk `mcsos_context_switch`) memudahkan audit manual.
2. Bug trampoline (tidak pernah memanggil `entry`) ditemukan **sebelum** integrasi ke kernel nyata, lewat peninjauan kontrak, bukan lewat trial-error QEMU yang lebih mahal waktu.
3. Praktik preflight (Langkah 6) berhasil membongkar insiden overwrite Makefile sebelum menjalar lebih jauh — `git status --short` yang menunjukkan `M` alih-alih `??` menjadi sinyal kunci.
4. Desain FIFO round-robin sederhana terbukti cukup untuk memvalidasi seluruh mekanisme context switch tanpa perlu preemption yang jauh lebih kompleks untuk dibuktikan benar.

### 14.2 Analisis Keterbatasan Desain — Belum Preemptive

Scheduler M9 **sepenuhnya kooperatif** — context switch hanya terjadi saat thread memanggil `mcsos_sched_yield()` secara eksplisit. Interrupt timer PIT (M5, 100Hz) tetap berjalan di latar belakang tetapi **belum terhubung** ke scheduler (tidak ada `mcsos_sched_tick()` dipanggil dari ISR). Konsekuensinya: thread yang tidak pernah `yield()` (mis. bug infinite loop tanpa yield) akan memonopoli CPU selamanya tanpa ada mekanisme paksa untuk mengambil alih. Ini adalah keterbatasan desain yang disengaja sesuai batas cakupan M9 (Bagian 5), dicatat sebagai target M10+: menghubungkan ISR PIT ke `mcsos_sched_yield()` untuk preemptive scheduling.

### 14.3 Analisis Keterbatasan Desain — Tidak Ada Thread Exit

Trampoline (`mcsos_thread_trampoline`) memanggil `entry(arg)`, namun jika `entry` kembali (return), eksekusi jatuh ke `hlt` selamanya — **tidak ada mekanisme thread exit/cleanup** (tidak ada pembebasan stack, tidak ada notifikasi ke scheduler bahwa thread selesai). Thread demo M9 sengaja dirancang tidak pernah return (loop idle-yield tak berhingga) untuk menghindari skenario ini. Dicatat sebagai target M10+: `mcsos_thread_exit()` yang mengubah state jadi `MCSOS_THREAD_ZOMBIE` dan memicu yield ke thread lain.

### 14.4 Kompleksitas dan Kinerja

| Aspek | Hasil | Catatan |
|---|---|---|
| Ukuran `mcsos_context_switch` | 18 instruksi, ~0x45 byte | Hemat, hanya callee-saved registers |
| Waktu `make m9-all` | < 5 detik | Host test + audit freestanding |
| Waktu boot QEMU sampai 6 baris tick tercetak | < 1 detik (dalam window 5 detik `sleep`) | Scheduler kooperatif tidak menambah overhead signifikan pada boot |
| Ukuran tambahan kode | ~230 baris (`sched.c`) + header + ~35 baris assembly | Tanpa dependency eksternal |

---

## 15. Debugging dan Failure Modes

### 15.1 Failure Modes yang Ditemukan

| Failure mode | Gejala | Penyebab | Perbaikan |
|---|---|---|---|
| Heredoc lupa dibuka saat membuat `sched.h` | `typedef: command not found`, belasan `uint64_t: command not found`, `syntax error near unexpected token` | Isi header C ditulis langsung di prompt bash tanpa `cat > file <<'EOF'` | Ulangi dengan heredoc eksplisit, verifikasi `clang -fsyntax-only` |
| **Makefile lama tertimpa habis** | `git status --short` menunjukkan `M Makefile` (bukan file baru) | Perintah `cat > Makefile` (bukan `>>`) dijalankan tanpa memeriksa apakah file sudah ada; asumsi keliru bahwa repo belum punya Makefile | `git restore Makefile` untuk memulihkan; tinjau `git diff` untuk memahami konvensi asli; tambahkan target M9 dengan `cat >>` (append) |
| Trampoline tidak memanggil `entry` | Ditemukan lewat peninjauan kontrak sebelum QEMU, bukan lewat gejala runtime | Contoh kode trampoline generik hanya berisi `hlt` loop, tidak membaca `entry`/`arg` | Simpan `entry`/`arg` ke `r12`/`r13` saat `thread_prepare`, tulis trampoline assembly yang memanggilnya |
| File M9 salah tempat (tidak ikut ter-glob Makefile) | Header/source di `include/`, `arch/x86_64/` generik, bukan `kernel/include/mcsos/kernel/`, `kernel/arch/x86_64/` | Asumsi struktur direktori tanpa memeriksa struktur nyata repo lebih dulu | `mv` ke lokasi yang konsisten konvensi repo + `sed` perbaikan path `#include` |
| `qemu -kernel` gagal boot | `Error loading uncompressed kernel without PVH ELF Note` | Known issue diwariskan dari M2-M8: `linker.ld` tidak punya Multiboot/PVH header, target `run-qemu-smoke` tidak kompatibel `-kernel` langsung | Gunakan jalur boot yang benar: `make iso` (Limine) + `qemu-system-x86_64 -cdrom build/mcsos.iso` |
| GDB gagal memuat file kernel (3 insiden berurutan) | `No such file or directory`, breakpoint `<PENDING>`, `cannot resolve name` | (1) GDB dijalankan dari direktori salah; (2) banyak baris perintah dipaste sekaligus ke prompt interaktif; (3) `file` dijalankan sebelum `cd` ke path benar | `Ctrl+C` untuk interupsi, `shell pwd`/`shell ls`, `cd` (perintah GDB, bukan shell), lalu `file` satu per satu, satu baris per Enter |

### 15.3 Triage yang Dilakukan

1. Setiap kali heredoc/edit file gagal, segera verifikasi ulang dengan `cat`/`clang -fsyntax-only` sebelum melanjutkan ke langkah berikutnya.
2. Praktik preflight (`git status --short`, daftar artefak lama) dijalankan sebelum integrasi lanjutan — inilah yang membongkar insiden Makefile tertimpa sebelum menjalar ke tahap build/QEMU.
3. Saat `git status` menunjukkan `M Makefile` yang mencurigakan, segera `git diff` untuk melihat cakupan kerusakan sebelum mengambil tindakan pemulihan (`git restore`).
4. Bug desain trampoline dianalisis lewat pembacaan kontrak kode (bukan menunggu gejala di QEMU), sehingga diperbaiki lebih murah sebelum integrasi kernel.
5. Saat GDB berulang kali gagal, dilakukan isolasi masalah bertahap: cek working directory dulu (`shell pwd`), baru cek keberadaan file (`shell ls`), baru ganti direktori GDB (`cd`), baru muat ulang symbol (`file`) — satu variabel diuji per langkah.

---

## 16. Prosedur Rollback

| Skenario | Perintah | Status |
|---|---|---|
| Kembali ke M8 (sebelum M9) | `git checkout d51b605` | Tersedia, tidak perlu dipakai |
| Pulihkan Makefile setelah insiden overwrite | `git restore Makefile` | **Teruji nyata** (Bagian 15.1) |
| Bersihkan build M9 | `make m9-clean` | Teruji |
| Rebuild dari clean checkout | `make clean && make build && make m9-all` | Teruji |
| Rollback file M9 spesifik | `git restore kernel/core/sched.c kernel/include/mcsos/kernel/sched.h kernel/arch/x86_64/context_switch.S tests/test_scheduler.c` | Tersedia, tidak perlu dipakai untuk kegagalan fatal |

---

## 17. Integrasi dengan Milestone Sebelumnya (M5-M8)

Scheduler M9 dipanggil di `kmain.c` **setelah** `m8_heap_bootstrap()` selesai (log `[MCSOS:M8] kmem: heap initialized`) dan **sebelum** `cpu_sti()` diaktifkan kembali. Ketergantungan terhadap M5-M8:
- **M5 (PIT/PIC)**: tidak dipakai langsung oleh scheduler M9 (belum preemptive, Bagian 14.2), namun tetap aktif berdampingan tanpa konflik (timer PIT terus berjalan setelah `cpu_sti()`, dibuktikan pada milestone sebelumnya).
- **M6/M7 (PMM/VMM)**: tidak dipakai — stack thread demo memakai array statis `.bss` (`g_stack_a`/`g_stack_b`), sama seperti pola arena statis M8.
- **M8 (kmem)**: tidak dipakai langsung oleh scheduler (TCB dan stack keduanya statis, bukan hasil `kmem_alloc`) — namun urutan panggilan sengaja diletakkan setelah heap M8 siap untuk konsistensi urutan boot log.

Keputusan menjaga TCB dan stack statis (bukan dialokasikan dinamis lewat `kmem_alloc`) konsisten dengan pola M8 (arena statis) dan mengurangi permukaan kegagalan pada milestone yang masih baru diverifikasi.

---

## 18. Statistik Scheduler dan Diagnostik

Setelah `mcsos_sched_yield()` dipanggil pertama kali di `kmain`, statistik berikut dapat diamati lewat GDB (Bagian 10 Langkah 14) dan logika host test (Bagian 10 Langkah 4):

```text
sched.context_switches == 3   (setelah 3x yield pada host test: A→B→A)
sched.runnable_count          (berkurang saat pick_next, bertambah saat enqueue)
thread.switches               (dihitung per-thread, naik di setiap yield yang melibatkannya)
thread.ticks                  (naik lewat mcsos_sched_tick(), diverifikasi ==1 pada host test)
```

Hasil boot nyata (Lampiran C): pola log `[M9] thread A tick` / `[M9] thread B tick` muncul bergantian tepat 3 kali masing-masing (total 6 baris), sesuai batas iterasi yang didesain pada `demo_thread_a`/`demo_thread_b` (Bagian 9.2), membuktikan `context_switches` bertambah konsisten pada kernel nyata sebagaimana pada host test.

Bukti kode terpasang: PDF B hal. 7 (`kmain.c` terpatch, fungsi demo dan integrasi scheduler terlihat lengkap).

---

## 19. Kriteria Lulus Praktikum

| Kriteria minimum | Status | Evidence |
|---|---|---|
| Repository dapat dibangun dari clean checkout | PASS | `make clean && make build` |
| Semua artefak M0-M8 tetap tersedia dan tidak rusak (setelah insiden Makefile diperbaiki) | PASS | `make inspect` tetap PASS, marker M5-M8 tetap tercetak di boot QEMU |
| `make m9-host-test` lulus | PASS | `M9 scheduler host unit test PASS` |
| `nm -u` kosong pada objek gabungan scheduler | PASS | PDF B hal. 18-19 |
| Context switch x86_64 terbukti benar via disassembly | PASS | PDF A hal. 7 |
| Context switch x86_64 terbukti benar via GDB pada kernel nyata | PASS | PDF B hal. 15, `rsp` di dalam `g_stack_b` |
| Integrasi kernel mencetak `[M9] scheduler initialized` diikuti pola round-robin pada QEMU | PASS | PDF B hal. 14 |
| Round-robin FIFO terbukti (A,B,A,B,A,B, bukan A,A,A lalu B,B,B) | PASS | `evidence/m9/qemu_m9.log` |
| Insiden operasional (Makefile, trampoline, GDB) ditemukan dan diperbaiki, bukan disembunyikan | PASS | Bagian 15 |

---

## 20. Readiness Review

| Status | Pilihan |
|---|---|
| Siap uji QEMU | [✓] |

Alasan readiness:
```text
Berdasarkan bukti host unit test PASS (init, prepare, enqueue, yield round-robin
tiga kali A-B-A, tick, validate), audit statis (nm -u kosong, ELF64/x86-64
terverifikasi pada objek freestanding gabungan), boot QEMU nyata yang menampilkan
'[M9] scheduler initialized' diikuti pola round-robin A,B,A,B,A,B yang konsisten,
dan sesi debugging GDB remote yang membuktikan rsp/rip context thread berada pada
alamat yang valid dan sesuai desain, praktikum M9 layak disebut "siap uji QEMU".
Belum "siap demonstrasi praktikum penuh" karena: (1) scheduler masih kooperatif,
belum preemptive lewat timer PIT, (2) belum ada mekanisme thread exit/cleanup,
dan (3) target run-qemu-smoke masih rusak (known issue diwariskan sejak M2-M8,
belum diperbaiki pada M9).
```

Known issues:
| No. | Issue | Dampak | Target perbaikan |
|---|---|---|---|
| 1 | Scheduler kooperatif, belum preemptive | Thread yang tidak pernah `yield()` memonopoli CPU selamanya | M10+: hubungkan ISR PIT (M5) ke `mcsos_sched_tick`/`mcsos_sched_yield` |
| 2 | Tidak ada `mcsos_thread_exit()` | Thread yang `return` dari `entry` jatuh ke `hlt` permanen tanpa cleanup | M10+: state `MCSOS_THREAD_ZOMBIE` + yield otomatis saat exit |
| 3 | Target `run-qemu-smoke` di Makefile tidak kompatibel dengan `-kernel` langsung (diwariskan sejak M2) | Perlu selalu pakai jalur `make iso` + `-cdrom` | Perbaikan Makefile (di luar cakupan M9, tercatat sejak M7/M8) |
| 4 | TCB dan stack thread masih statis (`.bss`), bukan dialokasikan dinamis via `kmem_alloc` | Jumlah thread maksimum tetap (hard-coded), tidak fleksibel | M10+: alokasi TCB/stack dinamis via `kmem_alloc` (M8) |
| 5 | Insiden overwrite Makefile sempat terjadi dan baru terdeteksi beberapa langkah kemudian | Berpotensi kehilangan riwayat kerja M0-M8 jika tidak di-track Git | Sudah dipulihkan penuh via `git restore`; disiplin `cat >>` untuk Makefile bersama harus dijaga ke depan |

---

## 21. Workflow QEMU dan GDB

Boot production dipakai lewat jalur ISO+Limine (`run-qemu-smoke` **tidak** dipakai karena rusak — Bagian 15/20):

```bash
make iso
qemu-system-x86_64 -machine q35 -cpu qemu64 -m 256M -serial file:evidence/m9/qemu_m9.log \
  -display none -no-reboot -no-shutdown -cdrom build/mcsos.iso &
sleep 5; kill $!
```

Workflow GDB (dieksekusi nyata pada sesi ini, Bagian 10 Langkah 14):

```bash
# Terminal 1
qemu-system-x86_64 -m 256M -machine q35 -serial stdio -display none \
  -no-reboot -no-shutdown -s -S -cdrom build/mcsos.iso

# Terminal 2
cd ~/src/mcsos
gdb build/kernel.elf
(gdb) target remote localhost:1234
(gdb) break mcsos_context_switch
(gdb) break mcsos_sched_yield
(gdb) continue
(gdb) info registers rsp rbp rip rbx r12 r13 r14 r15
(gdb) x/16gx $rsp
```

dengan breakpoint yang relevan: `mcsos_context_switch`, `mcsos_sched_yield`. **Catatan penting** (dipelajari dari insiden Langkah 14): jalankan perintah GDB satu baris per Enter, jangan paste banyak baris sekaligus; pastikan working directory GDB benar (`cd` bawaan GDB) sebelum `file build/kernel.elf`.

---

## 22. Kesimpulan

### 22.1 Yang Berhasil
- Struktur TCB (`mcsos_thread_t`) dan scheduler (`mcsos_scheduler_t`) berhasil diimplementasikan dengan ready-queue FIFO round-robin kooperatif, diuji lewat host unit test yang membuktikan urutan A→B→A dan `context_switches==3`.
- Context switch x86_64 di level assembly (`mcsos_context_switch`) terbukti benar lewat dua jalur independen: disassembly statis dan sesi debugging GDB pada kernel nyata (register `rsp` terverifikasi berada dalam stack thread yang benar).
- Bug desain pada trampoline (tidak memanggil `entry` sungguhan) ditemukan dan diperbaiki **sebelum** integrasi kernel, mencegah kegagalan yang lebih sulit didiagnosis di QEMU.
- Integrasi ke `kmain.c` terbukti bekerja pada boot QEMU nyata: pola round-robin `A,B,A,B,A,B` tercetak persis sesuai desain FIFO.
- Insiden overwrite Makefile (kesalahan operasional serius, berpotensi menghapus riwayat kerja M0-M8) terdeteksi lewat praktik preflight dan dipulihkan penuh tanpa kehilangan data (berkat Git).
- Seluruh artefak M4-M8 tetap utuh dan berfungsi bersamaan dengan M9.

### 22.2 Yang Belum Berhasil / Belum Diuji
- Scheduler masih kooperatif — belum terhubung ke interrupt timer PIT untuk preemptive scheduling.
- Belum ada mekanisme `thread_exit`/cleanup; thread didesain tidak pernah `return` dari `entry`.
- Target `run-qemu-smoke` di Makefile masih rusak (known issue diwariskan sejak M2-M8, belum diperbaiki pada M9).
- TCB dan stack thread masih statis (`.bss`), belum memakai `kmem_alloc` (M8) untuk alokasi dinamis.
- Belum diuji dengan lebih dari 2 thread atau pola blocking/mark_ready (`mcsos_thread_block_current`/`mcsos_thread_mark_ready` sudah diimplementasikan tapi belum dipakai di kernel nyata, hanya tersedia sebagai API).

### 22.3 Rencana Perbaikan
1. Hubungkan ISR PIT (M5) ke `mcsos_sched_tick()` dan pemicu `mcsos_sched_yield()` otomatis untuk preemptive round-robin (M10+).
2. Implementasi `mcsos_thread_exit()` dengan state `ZOMBIE` dan pembersihan sumber daya thread.
3. Perbaiki atau hapus target `run-qemu-smoke` yang sudah tidak relevan dengan metode boot ISO+Limine.
4. Migrasi TCB dan stack thread dari arena statis ke alokasi dinamis via `kmem_alloc` (M8), memungkinkan jumlah thread yang fleksibel.
5. Uji skenario blocking/wake (`mcsos_thread_block_current`/`mcsos_thread_mark_ready`) dengan thread ketiga yang menunggu kondisi tertentu.

---

## 23. Lampiran

### Lampiran A — Commit Log

```text
d7aa3a5 (HEAD -> praktikum-m8-kernel-heap) M9: kernel thread, runqueue
round-robin kooperatif, context switch x86_64, integrasi scheduler awal

    kernel/include/mcsos/kernel/sched.h: API + struct mcsos_thread_t,
    mcsos_context_t, mcsos_scheduler_t
    kernel/core/sched.c: implementasi scheduler (init, thread_prepare,
    enqueue/pick_next FIFO, yield, tick, block/mark_ready, validate)
    kernel/arch/x86_64/context_switch.S: mcsos_context_switch +
    mcsos_thread_trampoline (memanggil entry/arg sungguhan via r12/r13)
    tests/test_scheduler.c: host unit test (init, prepare, enqueue,
    yield round-robin A-B-A, tick, validate) - PASS
    kernel/core/kmain.c: integrasi 2 thread demo (demo_thread_a/b)
    + scheduler bring-up setelah heap M8, sebelum cpu_sti()
    Makefile: target m9-clean, m9-host-test, m9-freestanding,
    m9-audit, m9-all (ditambahkan ulang setelah insiden overwrite
    dipulihkan via git restore)

    Evidence: host test PASS, nm -u kosong, readelf ELF64 x86-64,
    QEMU serial log menunjukkan "[M9] scheduler initialized" diikuti
    pola round-robin "[M9] thread A tick"/"[M9] thread B tick" x3
    bergantian, sesi GDB remote membuktikan rsp berada dalam stack
    thread yang benar (<g_stack_b+8080>), make inspect tetap PASS
    (M5-M8 tidak rusak).

d51b605 M8: add early kernel heap allocator (kmem)
```

7 file changed, 698 insertions(+):
```text
 Makefile                                  | +30
 evidence/m9/kernel_syms.txt               | (baru)
 kernel/arch/x86_64/context_switch.S       | (baru)
 kernel/core/kmain.c                       | +~50
 kernel/core/sched.c                       | (baru, ~230 baris)
 kernel/include/mcsos/kernel/sched.h       | (baru)
 tests/test_scheduler.c                    | (baru)
```

### Lampiran B — Source Code `kernel/include/mcsos/kernel/sched.h` (ringkas)

```c
#ifndef MCSOS_THREAD_H
#define MCSOS_THREAD_H
#include <stddef.h>
#include <stdint.h>

#define MCSOS_THREAD_MAGIC UINT64_C(0x4d43534f53544852)
#define MCSOS_MIN_KERNEL_STACK 4096u

typedef enum mcsos_thread_state {
    MCSOS_THREAD_NEW = 0, MCSOS_THREAD_READY = 1, MCSOS_THREAD_RUNNING = 2,
    MCSOS_THREAD_BLOCKED = 3, MCSOS_THREAD_ZOMBIE = 4
} mcsos_thread_state_t;

typedef struct mcsos_context {
    uint64_t rsp, rbp, rbx, r12, r13, r14, r15, rip;
} mcsos_context_t;

typedef struct mcsos_thread {
    uint64_t magic, id; const char *name;
    mcsos_thread_state_t state; mcsos_context_t context;
    mcsos_thread_entry_t entry; void *arg;
    uint8_t *stack_base; size_t stack_size;
    struct mcsos_thread *next;
    uint64_t switches, ticks; int exit_code;
} mcsos_thread_t;

void mcsos_context_switch(mcsos_context_t *old_context, const mcsos_context_t *new_context);
void mcsos_thread_trampoline(void);
int mcsos_scheduler_init(mcsos_scheduler_t *sched, mcsos_thread_t *boot_thread);
int mcsos_thread_prepare(mcsos_thread_t *thread, const char *name,
                         mcsos_thread_entry_t entry, void *arg,
                         void *stack_base, size_t stack_size, uint64_t id);
int mcsos_sched_enqueue(mcsos_scheduler_t *sched, mcsos_thread_t *thread);
mcsos_thread_t *mcsos_sched_pick_next(mcsos_scheduler_t *sched);
int mcsos_sched_yield(mcsos_scheduler_t *sched);
int mcsos_sched_validate(const mcsos_scheduler_t *sched);
#endif
```

### Lampiran C — Log QEMU M9 Lengkap (`evidence/m9/qemu_m9.log`)

```text
limine: Loading executable `boot():/boot/kernel.elf`...
MCSOS 260502 M6 kernel entered
[MCSOS:M6] boot: physical memory manager bring-up start
idt_base=0xffffffff80007000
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
[MCSOS:M8] boot: kernel heap bring-up start
[MCSOS:M8] kmem: heap initialized
m8_total_bytes=0x0000000000010000
m8_free_bytes=0x000000000000ffd0
m8_largest_free=0x000000000000ffd0
m8_block_count=0x0000000000000001
[M9] scheduler initialized
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
```

### Lampiran D — Catatan Metodologi Bukti Screenshot

```text
Dua file PDF diunggah penulis, masing-masing hasil penggabungan (png2pdf) dari
tangkapan layar WSL2 Ubuntu di dalam Windows Terminal (1920x1080 per halaman):
- PDF A = png2pdf.pdf       (20 halaman, jam taskbar 14:46 - 15:22)
- PDF B = png2pdf__1_.pdf   (19 halaman, jam taskbar 15:22 - 15:59, tanggal 03/07/2026)

Nomor halaman pada laporan ini merujuk pada nomor urut halaman tiap PDF (PDF A:
1-20, PDF B: 1-19), bukan nama file screenshot asli di folder Windows
(C:\Users\Surya\OneDrive\Pictures\Screenshots), karena PDF hasil unggahan tidak
menyimpan metadata nama file asli maupun timestamp detik (taskbar Windows pada
screenshot hanya menampilkan jam:menit, bukan detik, sehingga nama file presisi
seperti "Screenshot 2026-07-03 144600.png" tidak dapat direkonstruksi dengan
pasti dari isi gambar saja -- format nama tersebut hanyalah CONTOH pola penamaan
default Windows, bukan nama file aktual yang terverifikasi).

Cara mencocokkan nomor halaman PDF ke file screenshot asli:
1. Buka folder Screenshots, urutkan berdasarkan "Date modified" menaik (ascending).
2. Cari kelompok file dengan timestamp pada 03/07/2026 pukul 14:46 s.d. 15:59 --
   itulah rentang waktu sesi kerja M9 ini berlangsung.
3. Jika seluruh screenshot pada rentang waktu tersebut disusun berurutan ke dalam
   dua PDF ini tanpa ada yang dilewati, maka file ke-N pada folder (dalam rentang
   waktu tsb, setelah diurutkan) berkorespondensi dengan: halaman ke-N pada PDF A
   untuk N=1..20, dan halaman ke-(N-20) pada PDF B untuk N=21..39.
4. Jam pada taskbar tiap halaman berjalan maju secara konsisten dari 14:46
   (PDF A hal. 1) hingga 15:59 (PDF B hal. 19) -- cocokkan dengan timestamp file
   di folder Screenshots pada rentang waktu tersebut sebagai verifikasi tambahan.

Ringkasan pemetaan kasar (untuk memudahkan pencarian manual di folder Screenshots):

PDF A (png2pdf.pdf, 20 halaman):
- Hal. 1-2   : insiden heredoc lupa dibuka pada sched.h (14:46)
- Hal. 3-4   : heredoc sched.h berhasil + syntax check lulus (14:47)
- Hal. 5     : implementasi sched.c (fungsi akhir: validate/ready_count) (14:50)
- Hal. 6-7   : context_switch.S ditulis, assemble, disassembly (14:51-14:57)
- Hal. 8-9   : test_scheduler.c ditulis, host test PASS (14:59)
- Hal. 10-11 : Makefile standalone (INSIDEN overwrite) + make m9-all versi ini (15:00)
- Hal. 12-13 : preflight check, "M Makefile" terdeteksi (15:04)
- Hal. 14-15 : git diff Makefile (kerusakan terlihat) + git restore + cat Makefile asli (15:07-15:10)
- Hal. 16-20 : find struktur kernel/, mv reorganisasi file, sed include, host test ulang PASS, mulai make build (15:10-15:22)

PDF B (png2pdf__1_.pdf, 19 halaman):
- Hal. 1     : lanjutan make build (ld.lld) + make inspect exit 0 (15:22)
- Hal. 2-3   : kmain.c dan log.h sebelum dipatch (15:23)
- Hal. 4-6   : patch trampoline (python) + append assembly + verifikasi build (15:28)
- Hal. 7-8   : patch integrasi kmain.c (thread demo) + verifikasi build (15:33)
- Hal. 9     : percobaan run-qemu-smoke GAGAL (PVH ELF Note) + log lama M4/M5/M8 (15:33-15:36)
- Hal. 10-13 : linker.ld, make iso, perintah QEMU -cdrom (15:36-15:37)
- Hal. 14    : ISI LOG QEMU LENGKAP - bukti utama round-robin A,B,A,B,A,B (15:37)
- Hal. 15-17 : sesi GDB (3 tab, termasuk insiden path/paste, hingga breakpoint tertangkap) (15:56-15:57)
- Hal. 18-19 : penambahan ulang target Makefile m9-all (append), make m9-all,
               pengumpulan evidence, git commit d7aa3a5 (15:58-15:59)

Metodologi ini identik dengan yang dipakai pada laporan M8 (Lampiran D), diulang
di sini agar konsisten antar-laporan milestone.
```

---

## 24. Daftar Referensi

[1] R. H. Arpaci-Dusseau and A. C. Arpaci-Dusseau, *Operating Systems: Three Easy Pieces*, Bab Scheduling dan Concurrency (context switch, cooperative vs preemptive scheduling). Madison, WI, USA: Arpaci-Dusseau Books.

[2] M. Russinovich, D. A. Solomon, and A. Ionescu, *Windows Internals*, Bab Processes and Threads — konsep thread control block dan context switch (referensi konseptual lintas-OS).

[3] AMD64 Architecture Programmer's Manual, Volume 1: Application Programming — konvensi register callee-saved/caller-saved (SysV ABI).

[4] Limine Bootloader Documentation, https://github.com/limine-bootloader/limine

[5] GDB Remote Serial Protocol Documentation, https://sourceware.org/gdb/onlinedocs/gdb/Remote-Protocol.html

---

## 25. Checklist Final

| Checklist | Status |
|---|---|
| Semua placeholder diganti | Ya |
| Metadata lengkap | Ya |
| Commit dicatat | Ya (`d7aa3a5`) |
| Build dan test dapat dijalankan ulang | Ya (`make clean && make build && make m9-all`) |
| Log dilampirkan | Ya (Lampiran C) |
| Desain dan failure modes dijelaskan | Ya (Bagian 9, 15) |
| Readiness review tidak berlebihan | Ya (belum preemptive dan belum ada thread exit dicatat jujur, bukan disembunyikan) |
| Laporan Markdown | Ya |
| Bukti screenshot disitasi per halaman PDF (2 PDF: A dan B) | Ya (Bagian 10, Lampiran D) |
| Gap bukti dicatat jujur (bukan diklaim ada padahal tidak) | Ya (`run-qemu-smoke` gagal, insiden Makefile overwrite, insiden GDB 3x, bug trampoline) |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap uji QEMU**

Ringkasan:
Praktikum M9 berhasil mengimplementasikan kernel thread (TCB) dan scheduler round-robin kooperatif untuk kernel `mcsos`: struktur `mcsos_thread_t`/`mcsos_scheduler_t`, ready-queue FIFO, context switch x86_64 di level assembly (`mcsos_context_switch`), dan trampoline thread yang memanggil fungsi entry sungguhan lewat register `r12`/`r13`. Seluruh hasil terverifikasi lewat host unit test (round-robin A→B→A, `context_switches==3`, seluruhnya PASS), audit statis (unresolved symbol kosong, ELF64 x86-64 valid), boot QEMU nyata yang menunjukkan `[M9] scheduler initialized` diikuti pola round-robin `A,B,A,B,A,B` yang konsisten, dan — sebagai bukti paling kuat — sesi debugging GDB remote pada kernel nyata yang membuktikan register `rsp` berada tepat di dalam rentang stack thread yang benar (`<g_stack_b+8080>`) saat breakpoint pada `mcsos_sched_yield` tertangkap. Selama proses ditemukan dan diperbaiki lima insiden nyata: heredoc lupa dibuka, **Makefile lama tertimpa habis** (insiden paling serius, dipulihkan penuh lewat `git restore` setelah terdeteksi oleh praktik preflight), bug desain trampoline yang tidak memanggil `entry` sungguhan, file M9 salah tempat relatif konvensi repo, dan tiga kegagalan berurutan pada sesi GDB (direktori kerja salah, paste multi-baris tertafsir keliru, urutan perintah `file`/`cd` terbalik) — seluruhnya didokumentasikan secara jujur di Bagian 15. Keterbatasan: scheduler masih kooperatif (belum terhubung ke timer PIT untuk preemption), belum ada mekanisme thread exit/cleanup, TCB dan stack masih statis (belum memakai heap `kmem` M8), dan target `run-qemu-smoke` masih rusak (known issue diwariskan dari M2-M8) — keempatnya dicatat sebagai target M10+.

---

**Nama:** Suryana
**NIM:** 25832074001
