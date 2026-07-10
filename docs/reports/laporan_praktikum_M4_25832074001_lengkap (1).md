# Laporan Praktikum M4
## Interrupt Descriptor Table, Exception Trap Path, Trap Frame, dan Fault Handling Awal

Disusun oleh:

| Nama | NIM | Kelas | Peran |
|---|---|---|---|
| Suryana | 25832074001 | PTI| Individu |

Dosen Pengampu: **Muhaemin Sidiq, S.Pd., M.Pd.**  
Program Studi Pendidikan Teknologi Informasi  
Institut Pendidikan Indonesia  
2025/2026

---

## 1. Identitas Laporan

| Item | Nilai |
|---|---|
| Judul | Laporan Praktikum M4 — IDT, Exception Stub, Trap Frame, dan Fault Handling Awal |
| Mata Kuliah / Praktikum | Praktikum Sistem Operasi |
| Milestone | M4 |
| Nama | Suryana |
| NIM | 25832074001 |
| Kelas | PTI |
| Dosen Pengampu | Muhaemin Sidiq, S.Pd., M.Pd. |
| Program Studi | Pendidikan Teknologi Informasi |
| Institusi | Institut Pendidikan Indonesia |
| Tahun Akademik | 2025/2026 |
| Branch Git | m4-idt-exception-path |
| Commit Terakhir | b329c80 |
| Tanggal Laporan | 27 Juni 2026 |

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
AI assistant (Claude) digunakan untuk membantu panduan langkah demi langkah implementasi M4.
Semua perintah dieksekusi secara mandiri di WSL2. Verifikasi dilakukan dengan menjalankan
ulang setiap perintah dan memeriksa output yang dihasilkan.
```

---

## 3. Tujuan Praktikum

1. Membangun Interrupt Descriptor Table (IDT) untuk kernel x86_64 freestanding
2. Mengimplementasikan stub assembly exception untuk vektor 0–31
3. Menormalisasi stack exception ke struktur trap frame yang seragam
4. Membuat dispatcher C `x86_64_trap_dispatch` untuk menangani exception
5. Menguji jalur exception recoverable melalui instruksi `int3` (#BP)
6. Membuktikan kernel dapat kembali dari handler menggunakan `iretq`

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Menjelaskan fungsi IDT, IDTR, gate descriptor, vektor exception | Struktur idt.h, komentar kode, analisis laporan |
| Membuat struct IDT entry 16 byte dengan packing yang benar | `sizeof(x86_64_idt_entry_t) == 16`, KERNEL_ASSERT, build log |
| Mengisi IDT untuk vektor 0–31 dengan handler assembly | Symbol `isr_stub_0` – `isr_stub_31`, nm output |
| Menulis stub assembly yang menormalisasi exception ke trap frame | Source isr.S, disassembly isr_common |
| Memanggil dispatcher C dari assembly dengan ABI yang benar | Disassembly `call x86_64_trap_dispatch`, GDB log |
| Menguji jalur `int3` dan memastikan `iretq` kembali | QEMU breakpoint log, `trap_vector=0x3` |
| Audit ELF, symbol, disassembly | Output readelf, nm, objdump |

---

## 5. Peta Milestone MCSOS

| Milestone | Fokus | Status dalam laporan |
|---|---|---|
| M0 | Requirements, governance, baseline arsitektur | [✓] selesai praktikum |
| M1 | Toolchain reproducible, Git, QEMU, GDB, metadata build | [✓] selesai praktikum |
| M2 | Boot image, kernel ELF64, early console | [✓] selesai praktikum |
| M3 | Panic path, linker map, GDB, observability awal | [✓] selesai praktikum |
| M4 | IDT, exception stub, trap frame, dispatcher awal | [✓] selesai praktikum |

Batas cakupan praktikum:

```text
Praktikum ini mencakup M4: IDT, stub exception vektor 0–31, trap frame, dan dispatcher C.
Tidak mencakup IRQ eksternal, PIC/APIC, timer interrupt, syscall, user mode, paging lanjut,
SMP, signal, dan scheduler. Hanya #BP yang diperlakukan recoverable; exception lain masuk
panic fail-closed path.
```

---

## 6. Dasar Teori Ringkas

### 6.1 Interrupt Descriptor Table (IDT)

CPU x86_64 menggunakan IDT untuk menemukan handler interrupt dan exception. Setiap entry IDT adalah **gate descriptor 16 byte** pada mode 64-bit. Alamat IDT aktif disimpan dalam register **IDTR** dan dimuat dengan instruksi `lidt`. Ketika exception terjadi, CPU menaruh state minimum pada stack: instruction pointer (RIP), code segment (CS), flags (RFLAGS), dan untuk sebagian exception juga **error code**.

### 6.2 Gate Descriptor

| Field | Ukuran | Fungsi |
|---|---|---|
| offset_low | 16 bit | Bit 0–15 alamat handler |
| selector | 16 bit | Code segment selector kernel |
| ist | 8 bit | Interrupt Stack Table index |
| type_attributes | 8 bit | Tipe gate (0x8E = interrupt, 0x8F = trap) |
| offset_mid | 16 bit | Bit 16–31 alamat handler |
| offset_high | 32 bit | Bit 32–63 alamat handler |
| reserved | 32 bit | Harus nol |

### 6.3 Perbedaan Interrupt Gate vs Trap Gate

| Aspek | Interrupt Gate (0x8E) | Trap Gate (0x8F) |
|---|---|---|
| IF flag | Di-clear saat masuk | Tidak diubah |
| Penggunaan M4 | Exception non-recoverable (0–31, kecuali #BP) | #BP (vector 3) — recoverable |
| Alasan #BP pakai trap gate | Memungkinkan debugger nested | — |

### 6.4 Trap Frame

Stub assembly M4 menambahkan nomor vektor dan menyimpan seluruh register umum agar dispatcher C menerima satu layout trap frame yang seragam. Untuk exception tanpa error code, stub menambahkan error code nol sebelum vektor.

```
Stack saat masuk isr_common (dari atas ke bawah):
  [CPU push] rflags, cs, rip
  [stub push] error_code (atau 0), vector
  [isr_common push] rax, rbx, rcx, rdx, rbp, rdi, rsi, r8–r15
```

### 6.5 Instruksi Kunci

| Instruksi | Fungsi |
|---|---|
| `lidt` | Memuat IDTR dengan base dan limit IDT |
| `iretq` | Kembali dari interrupt/exception 64-bit, memulihkan RIP/CS/RFLAGS dari stack |
| `int3` | Memicu exception #BP (breakpoint) untuk pengujian |

---

## 7. Lingkungan Praktikum

### 7.1 Host dan Target

| Komponen | Nilai |
|---|---|
| Host OS | Windows 11 x64 |
| Lingkungan build | WSL 2 Ubuntu |
| Target ISA | x86_64 long mode |
| Target ABI | x86_64-unknown-none-elf |
| Emulator | QEMU qemu-system-x86_64 |
| Firmware boot | Limine (BIOS + UEFI) |
| Build system | GNU Make |
| Bahasa utama | C17 freestanding + assembly x86_64 |
| ABI kernel | x86_64 System V, `-mno-red-zone` |

### 7.2 Versi Toolchain

```text
clang=Ubuntu clang version 21.1.8 (6ubuntu1)
lld=Ubuntu LLD 21.1.8 (compatible with GNU linkers)
qemu=QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1)
readelf=GNU readelf (GNU Binutils for Ubuntu) 2.46
```

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | ~/src/mcsos |
| Branch M4 | m4-idt-exception-path |
| Commit hash M4 pertama | 533a4fd |
| Commit hash M4 final | b329c80 |
| Commit hash M3 (base) | c5475c9 |

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori Setelah M4

```
mcsos/
├── Makefile
├── linker.ld
├── kernel/
│   ├── arch/x86_64/
│   │   ├── idt.c
│   │   ├── isr.S
│   │   └── include/mcsos/arch/
│   │       ├── cpu.h
│   │       ├── idt.h
│   │       ├── io.h
│   │       └── isr.h
│   ├── core/
│   │   ├── kmain.c
│   │   ├── log.c
│   │   ├── panic.c
│   │   ├── serial.c
│   │   └── trap.c
│   ├── include/mcsos/kernel/
│   │   ├── log.h
│   │   ├── panic.h
│   │   └── version.h
│   └── lib/
│       └── memory.c
├── tools/
│   ├── gdb_m4.gdb
│   └── scripts/
│       ├── m4_audit_elf.sh
│       ├── m4_collect_evidence.sh
│       ├── m4_preflight.sh
│       ├── m4_qemu_run.sh
│       └── grade_m4.sh
└── evidence/M4/
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan |
|---|---|---|
| `kernel/arch/x86_64/include/mcsos/arch/idt.h` | Baru | Definisi struct IDT entry, IDTR, trap frame |
| `kernel/arch/x86_64/include/mcsos/arch/isr.h` | Baru | Deklarasi array pointer stub exception |
| `kernel/arch/x86_64/idt.c` | Baru | Implementasi `x86_64_idt_init`, `x86_64_idt_set_gate`, `lidt` |
| `kernel/arch/x86_64/isr.S` | Baru | Stub assembly exception 0–31 dan `isr_common` |
| `kernel/core/trap.c` | Baru | Dispatcher C `x86_64_trap_dispatch` |
| `kernel/core/kmain.c` | Diubah | Tambah `x86_64_idt_init`, `m4_selftest`, varian breakpoint/panic |
| `kernel/include/mcsos/kernel/version.h` | Diubah | MCSOS_MILESTONE dari "M3" ke "M4" |
| `Makefile` | Diubah | Tambah SRC_S, rule `.S`, target breakpoint, panic, audit M4 |

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

Kernel M3 tidak memiliki mekanisme penanganan exception. Jika CPU mengalami exception (divide by zero, page fault, breakpoint, dll), tidak ada handler yang terdaftar sehingga CPU akan melakukan **triple fault** dan reboot. M4 menyelesaikan ini dengan memasang IDT lengkap.

### 9.2 Arsitektur M4

```
kmain()
  │
  ├── log_init()
  ├── x86_64_idt_init()        ← isi IDT, muat IDTR dengan lidt
  ├── m4_selftest()            ← assert sizeof IDT entry == 16, limit == 4095
  │
  │   [jika MCSOS_M4_TRIGGER_BREAKPOINT]
  ├── x86_64_trigger_breakpoint_for_test()   ← int3
  │     │
  │     └── [CPU exception #BP]
  │           │
  │           └── isr_stub_3              ← push $0; push $3; jmp isr_common
  │                 │
  │                 └── isr_common        ← push semua register; mov rsp,rdi
  │                       │
  │                       └── x86_64_trap_dispatch(frame)
  │                             │
  │                             ├── log trap frame
  │                             └── return (vector==3)
  │                       │
  │                       └── pop semua register; addq $16,%rsp; iretq
  │
  └── cpu_halt_forever()
```

### 9.3 Keputusan Desain

| Keputusan | Alternatif | Alasan |
|---|---|---|
| `#BP` sebagai uji recoverable | `#DE`, `#PF` | `int3` dapat kembali langsung dengan `iretq` tanpa perbaikan state |
| Interrupt gate untuk vektor non-#BP | Trap gate semua | Menonaktifkan IF saat masuk handler, mencegah re-entrant exception |
| Error code nol untuk exception tanpa error code | Dua layout frame berbeda | Dispatcher C menerima satu layout seragam |
| `fail-closed` untuk exception selain #BP | Recovery kompleks | M4 belum punya virtual memory, tidak bisa recovery page fault |
| `-mno-red-zone` | Default ABI | Interrupt handler dapat memodifikasi area di bawah RSP |

### 9.4 Invariants M4

| Invariant | Verifikasi |
|---|---|
| `sizeof(x86_64_idt_entry_t) == 16` | `KERNEL_ASSERT` di `x86_64_idt_init` + serial log |
| `idtr.limit == 4095` | `KERNEL_ASSERT` + serial log `idt_limit=0xfff` |
| Setiap vektor 0–31 punya handler non-null | Symbol `x86_64_exception_stubs`, audit nm |
| Exception dengan/tanpa error code dinormalisasi ke frame seragam | Review isr.S, uji int3 |
| Stub memulihkan register sebelum `iretq` | Disassembly `isr_common` — push/pop simetris |
| `nm -u` kosong | Audit `nm -u build/kernel.elf` |

---

## 10. Langkah Kerja Implementasi

### Langkah 1 — Buat Branch M4

```bash
git switch -c m4-idt-exception-path
git branch --show-current
```

Output: `m4-idt-exception-path`

### Langkah 2 — Jalankan Preflight

```bash
tools/scripts/m4_preflight.sh
```

Output:
```text
[M4][PASS] QEMU tersedia: QEMU emulator version 10.2.1
[M4][PASS] clang: Ubuntu clang version 21.1.8 (6ubuntu1)
[M4][PASS] ld.lld: Ubuntu LLD 21.1.8 (compatible with GNU linkers)
[M4][PASS] readelf: GNU readelf (GNU Binutils for Ubuntu) 2.46
[M4][PASS] M0/M1/M2/M3 readiness minimum untuk M4 terpenuhi.
```

![Preflight M4](C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-06-27 192200.png)

### Langkah 3–5 — Buat Header, idt.c, isr.S

File `idt.h`, `isr.h`, `idt.c`, dan `isr.S` dibuat sesuai panduan. Verifikasi:

```bash
ls -la kernel/arch/x86_64/
ls -la kernel/arch/x86_64/include/mcsos/arch/
```

Output:
```text
-rw-r--r-- 1 suryana suryana 1921 Jun 27 19:27 idt.c
-rw-r--r-- 1 suryana suryana 2289 Jun 27 19:28 isr.S
-rw-r--r-- 1 suryana suryana 1132 Jun 27 19:26 idt.h
-rw-r--r-- 1 suryana suryana  178 Jun 27 19:26 isr.h
```

### Langkah 6–7 — Buat trap.c dan Update kmain.c

`trap.c` berisi dispatcher dengan nama exception dan log trap frame. `kmain.c` diupdate dengan urutan: `log_init → x86_64_idt_init → m4_selftest → [optional int3] → halt`.

### Langkah 8 — Update Makefile

Makefile M3 diupdate untuk menambahkan:
- `SRC_S` — menemukan file `.S`
- Rule kompilasi `%.S` untuk tiga varian (normal, breakpoint, panic)
- Target `breakpoint`, `panic`, `audit` dengan pengecekan `lidt` dan `iretq`

### Langkah 9 — Build Varian Normal

```bash
make clean && make build
```

Output (ringkasan):
```text
clang ... -c kernel/arch/x86_64/idt.c -o build/normal/kernel/arch/x86_64/idt.o
clang ... -c kernel/arch/x86_64/isr.S -o build/normal/kernel/arch/x86_64/isr.o
ld.lld ... -o build/kernel.elf ...
```

![Build Normal](C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-06-27 193300.png)

### Langkah 10 — Audit ELF

```bash
make audit
```

Semua cek lulus:
- ELF64 x86_64 terdeteksi
- `x86_64_idt_init`, `x86_64_trap_dispatch`, `x86_64_exception_stubs`, `isr_stub_14` ada
- `lidt` dan `iretq` ada di disassembly
- `nm -u` kosong (tidak ada undefined symbol)

![Make Audit](C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-06-27 194000.png)

### Langkah 11 — QEMU Smoke Test Normal

```bash
tools/scripts/m4_qemu_run.sh build/mcsos.iso build/m4-qemu-serial.log
```

Output:
```text
[M4][PASS] QEMU smoke test lulus. Log: build/m4-qemu-serial.log
```

![QEMU Normal](C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-06-27 194200.png)

### Langkah 12 — QEMU Smoke Test Varian Breakpoint

```bash
cp build/kernel.breakpoint.elf build/kernel.elf
bash tools/scripts/make_iso.sh
tools/scripts/m4_qemu_run.sh build/mcsos.iso build/m4-qemu-breakpoint.log || true
cat build/m4-qemu-breakpoint.log
```

![QEMU Breakpoint](C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-06-27 195300.png)

### Langkah 13 — GDB Debug

Terminal 1 (QEMU dengan GDB stub):
```bash
qemu-system-x86_64 -machine q35 -cpu max -m 256M \
  -cdrom build/mcsos.iso -boot d \
  -serial stdio -display none -no-reboot -no-shutdown -S -s
```

Terminal 2 (GDB):
```bash
gdb -q -x tools/gdb_m4.gdb
```

GDB berhasil berhenti di:
- `Breakpoint 1: 0xffffffff80000200 in kmain`
- `Breakpoint 2: 0xffffffff800000c0 in x86_64_idt_init`
- `Breakpoint 3: 0xffffffff80000950 in x86_64_trap_dispatch`

![GDB Session](C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-06-27 195300.png)

---

## 11. Checkpoint Buildable

| No. | Checkpoint | Perintah | Kriteria lulus | Status |
|---|---|---|---|---|
| C1 | Preflight M0–M3 | `m4_preflight.sh` | Semua PASS | ✅ PASS |
| C2 | Build normal | `make clean && make build` | `build/kernel.elf` ada | ✅ PASS |
| C3 | Build breakpoint+panic | `make breakpoint && make panic` | Dua varian ELF ada | ✅ PASS |
| C4 | Inspect | `make inspect` | Header, symbol, disassembly dibuat | ✅ PASS |
| C5 | Audit ELF | `m4_audit_elf.sh build/kernel.elf` | lidt, iretq, stub terdeteksi | ✅ PASS |
| C6 | QEMU normal | `m4_qemu_run.sh` | Log IDT loaded + M4 ready | ✅ PASS |
| C7 | QEMU breakpoint | Manual run | `trap_vector=3`, returned from handler | ✅ PASS |
| C8 | GDB | `gdb -x tools/gdb_m4.gdb` | Berhenti di idt_init + trap_dispatch | ✅ PASS |
| C9 | Evidence | `m4_collect_evidence.sh` | 8 file evidence tersimpan | ✅ PASS |
| — | Skor lokal | `grade_m4.sh` | — | **90/100** |

---

## 12. Hasil Uji

### 12.1 Serial Log QEMU Normal

```text
limine: Loading executable `boot():/boot/kernel.elf`...
MCSOS 260502 M4 kernel entered
kernel_start=0xffffffff80000000
kernel_end=0xffffffff80004018
rflags_before_idt=0x0000000000000082
idt_base=0xffffffff80003000
idt_limit=0x0000000000000fff
[M4] IDT loaded
[M4] selftest: IDT invariants passed
[M4] IDT and exception dispatch path installed
[M4] ready for QEMU smoke test and GDB audit
```

### 12.2 Serial Log QEMU Breakpoint

```text
limine: Loading executable `boot():/boot/kernel.elf`...
MCSOS 260502 M4 kernel entered
kernel_start=0xffffffff80000000
kernel_end=0xffffffff80004018
rflags_before_idt=0x0000000000000082
idt_base=0xffffffff80003000
idt_limit=0x0000000000000fff
[M4] IDT loaded
[M4] selftest: IDT invariants passed
[M4] triggering intentional breakpoint exception
[M4] trap dispatch: #BP Breakpoint
trap_vector=0x0000000000000003
trap_error=0x0000000000000000
trap_rip=0xffffffff800001f5
trap_cs=0x0000000000000028
trap_rflags=0x0000000000000082
trap_rax=0x000000000000000a
trap_rbx=0x0000000000000000
trap_rcx=0xffffffff800003f8
trap_rdx=0x00000000000003f8
[M4] breakpoint handled; returning with iretq
[M4] returned from breakpoint handler
[M4] IDT and exception dispatch path installed
[M4] ready for QEMU smoke test and GDB audit
```

### 12.3 Output nm -n (Symbol Penting)

```text
ffffffff80000000 T x86_64_idt_set_gate
ffffffff800000c0 T x86_64_idt_init
ffffffff80000940 T x86_64_trap_dispatch
ffffffff80000d0c T isr_stub_0
ffffffff80000d27 T isr_stub_3
ffffffff80000d80 T isr_stub_14
ffffffff80000e0f T isr_stub_31
ffffffff80003000 b idt
```

### 12.4 Disassembly isr_common (Ringkasan)

```text
ffffffff80000ce0 <isr_common>:
  push   rax
  push   rbx
  ...
  push   r15
  mov    rdi,rsp
  call   x86_64_trap_dispatch
  pop    r15
  ...
  pop    rax
  add    rsp,0x10
  iretq
```

### 12.5 Output GDB

```text
Breakpoint 1, 0xffffffff80000200 in kmain ()
(gdb) continue
Breakpoint 2, 0xffffffff800000c0 in x86_64_idt_init ()
rip  0xffffffff800000c0  <x86_64_idt_init>
rsp  0xffff80000ff9cfe8
(gdb) continue
Breakpoint 3, 0xffffffff80000950 in x86_64_trap_dispatch ()
rip  0xffffffff80000950  <x86_64_trap_dispatch>
rsp  0xffff80000ff9cf28
```

### 12.6 Artefak Bukti

| Artefak | Path | Fungsi |
|---|---|---|
| `kernel.elf` | `build/kernel.elf` | Kernel binary ELF64 varian normal |
| `kernel.breakpoint.elf` | `build/kernel.breakpoint.elf` | Varian dengan int3 |
| `kernel.panic.elf` | `build/kernel.panic.elf` | Varian dengan intentional panic |
| `kernel.map` | `build/kernel.map` | Linker memory map |
| `kernel.syms.txt` | `build/kernel.syms.txt` | Symbol table |
| `kernel.disasm.txt` | `build/kernel.disasm.txt` | Disassembly lengkap |
| `m4-qemu-serial.log` | `build/m4-qemu-serial.log` | Serial log QEMU normal |
| `manifest.txt` | `evidence/M4/manifest.txt` | Manifest evidence M4 |

---

## 13. Analisis Teknis

### 13.1 Analisis Keberhasilan

Build berhasil tanpa error karena:
1. Struct `x86_64_idt_entry_t` menggunakan `__attribute__((packed))` sehingga ukurannya tepat 16 byte
2. Makefile ditambah `SRC_S` dan rule `.S` sehingga `isr.S` dikompilasi
3. Selector kode kernel `0x28` sesuai dengan GDT yang disiapkan Limine
4. Stack push di `isr_common` simetris dengan field `x86_64_trap_frame_t`
5. Flag `-mno-red-zone` mencegah compiler menggunakan area di bawah RSP yang dapat ditimpa interrupt

### 13.2 Analisis Hasil Uji Breakpoint

Log `trap_vector=0x0000000000000003` membuktikan bahwa:
- IDT entry vector 3 terisi dengan alamat `isr_stub_3` yang benar
- Stub assembly menormalisasi frame (push $0 sebagai error code nol, push $3 sebagai vector)
- `isr_common` menyimpan semua register dan memanggil `x86_64_trap_dispatch`
- Dispatcher mengidentifikasi vector 3 sebagai `#BP` dan melakukan `return` (bukan panic)
- Stack dibersihkan dengan `addq $16, %rsp` (membuang vector dan error_code)
- `iretq` berhasil mengembalikan eksekusi ke instruksi setelah `int3`

### 13.3 Analisis cs=0x28

Nilai `trap_cs=0x0000000000000028` pada log breakpoint membuktikan bahwa:
- CPU sedang berjalan di ring 0 (bit 0–1 = 00)
- Selector kode kernel yang dipakai adalah `0x28`, sesuai konfigurasi di `X86_64_KERNEL_CODE_SELECTOR`
- Gate descriptor IDT menggunakan selector yang benar

### 13.4 Analisis Failure Modes

Tidak ditemukan failure mode besar selama implementasi. Satu situasi yang perlu perhatian: ketika ISO tidak diregenerasi setelah `make clean`, file `build/mcsos.iso` hilang dan QEMU tidak dapat dijalankan.

---

## 14. Pertanyaan Analisis

**1. Mengapa entry IDT 64-bit harus 16 byte?**  
Karena pada mode 64-bit, alamat handler adalah 64 bit sehingga harus dipecah menjadi tiga field (offset_low 16 bit, offset_mid 16 bit, offset_high 32 bit). Ditambah field selector, ist, type_attributes, dan reserved, total menjadi 16 byte.

**2. Mengapa IDTR limit berisi ukuran tabel dikurangi satu?**  
Limit pada IDTR menyatakan offset byte terakhir yang valid (inklusif), bukan ukuran. Untuk 256 entry × 16 byte = 4096 byte, limit = 4096 − 1 = 4095 = `0xFFF`.

**3. Mengapa beberapa exception memiliki error code dan sebagian lain tidak?**  
Ini adalah desain arsitektur Intel. Exception yang berkaitan dengan segmen atau page (seperti #GP, #PF, #DF) membutuhkan informasi tambahan tentang *apa* yang menyebabkan fault, sehingga CPU mendorong error code ke stack. Exception sederhana seperti #DE (divide error) tidak membutuhkan informasi tambahan.

**4. Mengapa M4 menormalisasi error code ke nol untuk exception tanpa error code?**  
Agar dispatcher C hanya perlu membaca satu layout `x86_64_trap_frame_t` yang seragam tanpa harus mengetahui apakah exception ini punya error code atau tidak.

**5. Mengapa #BP dipilih sebagai uji recoverable?**  
`int3` adalah instruksi satu byte yang hanya memicu #BP. Setelah handler selesai, `iretq` mengembalikan eksekusi ke instruksi *setelah* `int3`, sehingga kernel dapat melanjutkan eksekusi normal. Ini berbeda dengan #DE (divide by zero) yang akan fault lagi jika di-return tanpa perbaikan.

**6. Mengapa page fault tidak boleh langsung dikembalikan pada M4?**  
Karena M4 belum memiliki mekanisme paging/virtual memory. Jika page fault di-return tanpa perbaikan, CPU akan mengeksekusi instruksi yang sama dan terjadi fault lagi secara tak terbatas (infinite fault loop).

**7. Apa risiko jika urutan push register di assembly tidak sama dengan urutan field x86_64_trap_frame_t?**  
Dispatcher C akan membaca nilai yang salah untuk setiap register. Misalnya jika urutan push salah, nilai `frame->rip` mungkin berisi nilai `rax`, menyebabkan log yang salah dan analisis yang tidak dapat dipercaya.

**8. Apa akibat jika selector kode kernel pada IDT gate salah?**  
CPU akan mengalami **General Protection Fault (#GP)** saat mencoba memanggil handler, karena selector tidak valid. Jika #GP handler juga tidak terdaftar dengan benar, terjadi **triple fault** dan sistem reboot.

**9. Mengapa kernel memakai -mno-red-zone?**  
Red zone adalah area 128 byte di bawah RSP yang pada ABI normal boleh dipakai tanpa menggeser stack pointer. Namun, ketika interrupt terjadi, CPU menulis ke area ini, sehingga data kernel dapat tertimpa. `-mno-red-zone` menonaktifkan optimasi ini untuk keamanan kernel.

**10. Mengapa nm -u harus kosong untuk kernel freestanding?**  
`nm -u` menampilkan simbol yang tidak terdefinisi (undefined). Untuk kernel freestanding, tidak boleh ada referensi ke fungsi libc atau runtime library karena kernel berjalan tanpa hosted environment. Jika ada undefined symbol, link akan gagal atau kernel bergantung pada library yang tidak ada.

**11. Bagaimana cara membedakan boot failure, triple fault, dan exception handler bug dari log QEMU/GDB?**

| Gejala | Kemungkinan penyebab |
|---|---|
| QEMU reboot tanpa log apapun | Triple fault sebelum serial init |
| Log berhenti tepat setelah `kernel entered` | Triple fault setelah `lidt` (selector salah) |
| Log ada `IDT loaded` tapi `trap dispatch` muncul berulang | Infinite fault loop |
| `trap_vector` bukan yang diharapkan | Urutan push assembly tidak cocok struct |
| Serial log kosong sama sekali | Serial tidak terinisialisasi atau QEMU salah konfigurasi |

**12. Apa bukti minimum sebelum M4 boleh disebut siap uji QEMU?**  
Build bersih, `nm -u` kosong, `lidt` dan `iretq` ada di disassembly, symbol `x86_64_idt_init` dan `x86_64_trap_dispatch` terdaftar, dan serial log menunjukkan `[M4] IDT loaded`.

---

## 15. Debugging dan Failure Modes

### 15.1 Failure Modes yang Ditemukan

| Failure mode | Gejala | Penyebab | Perbaikan |
|---|---|---|---|
| ISO hilang setelah make clean | `[M4][FAIL] ISO tidak ditemukan` | `make clean` menghapus `build/` termasuk ISO | Rebuild dengan `make build && bash make_iso.sh` |
| Log di-ignore gitignore | `The following paths are ignored` | `.gitignore` mengecualikan `*.log` | Gunakan `git add -f` untuk force add |
| GDB error `rflags` | `Invalid register 'rflags'` | Nama register GDB yang benar adalah `eflags` | Gunakan `info registers` tanpa nama spesifik |

### 15.2 Prosedur Rollback

```bash
# Rollback source M4 saja
git restore kernel/arch/x86_64/idt.c kernel/arch/x86_64/isr.S kernel/core/trap.c
git restore kernel/core/kmain.c Makefile
make clean && make build
```

---

## 16. Keamanan dan Reliability

### 16.1 Fail-Closed Policy

M4 mengimplementasikan kebijakan **fail-closed**: hanya exception #BP (vector 3) yang diperlakukan recoverable untuk tujuan pengujian. Semua exception lain memanggil `KERNEL_PANIC` dengan log register minimum. Ini mencegah kernel kembali ke state yang tidak dapat dibuktikan aman.

### 16.2 Risiko yang Teridentifikasi

| Risiko | Mitigasi di M4 |
|---|---|
| Selector gate salah → triple fault | `X86_64_KERNEL_CODE_SELECTOR = 0x28` sesuai Limine GDT |
| Stack frame tidak cocok → nilai register salah | Urutan push/pop simetris, diverifikasi dengan disassembly |
| Infinite fault loop | Exception non-recoverable selalu masuk panic |
| Log membocorkan pointer | Diterima untuk tujuan observability di tahap praktikum |
| `nm -u` tidak kosong → ketergantungan libc | Flag `-nostdlib`, `-ffreestanding`, `-fno-builtin` |

---

## 19. Kriteria Lulus Praktikum

| Kriteria minimum | Status | Evidence |
|---|---|---|
| Repository dapat dibangun dari clean checkout | PASS | Build log |
| `m4_preflight.sh` lulus | PASS | Preflight output |
| `make clean && make audit` lulus | PASS | Audit log |
| `build/kernel.elf`, `kernel.map`, `kernel.syms.txt`, `kernel.disasm.txt` ada | PASS | `ls build/` |
| `nm -u build/kernel.elf` kosong | PASS | nm output |
| `objdump` menunjukkan `lidt` dan `iretq` | PASS | Disassembly |
| Symbol `x86_64_idt_init`, `x86_64_trap_dispatch`, `x86_64_exception_stubs`, `isr_stub_14` ada | PASS | nm output |
| QEMU normal boot → `[M4] IDT loaded` | PASS | Serial log |
| QEMU breakpoint → `trap_vector=3` | PASS | Breakpoint log |
| Panic path M3 tetap terbaca | PASS | kernel.panic.elf berhasil dibangun |
| Perubahan Git dikomit | PASS | 3 commit M4 |

---

## 20. Readiness Review Akhir M4

| Aspek | Status yang diklaim |
|---|---|
| Build dan link | ✅ Siap audit toolchain M4 |
| ELF dan disassembly | ✅ Siap review IDT/trap assembly |
| QEMU normal | ✅ Siap uji QEMU — serial log menunjukkan IDT loaded |
| Breakpoint exception | ✅ Siap demonstrasi — #BP masuk dispatcher dan kembali |
| Exception non-recoverable | ✅ Siap uji panic fail-closed |
| Hardware nyata | ❌ Belum siap — perlu GDT/IDT/IST/APIC review lebih lanjut |
| Production readiness | ❌ Tidak diklaim |

**Kesimpulan konservatif:** M4 menghasilkan kandidat siap uji QEMU untuk IDT dan exception path awal. M4 belum memenuhi syarat untuk hardware bring-up umum, IRQ eksternal, scheduler preemption, syscall, user mode, atau recovery page fault.

---

## 22. Kesimpulan

### 19.1 Yang Berhasil
- IDT x86_64 64-bit berhasil dibangun dengan 256 entry, dimuat dengan `lidt`
- Stub assembly exception untuk vektor 0–31 tersedia dan terverifikasi dengan `nm`
- Trap frame dinormalisasi dengan benar — exception dengan dan tanpa error code menghasilkan layout yang seragam
- Dispatcher C `x86_64_trap_dispatch` berhasil menangani #BP dan mengembalikan eksekusi via `iretq`
- Varian kernel normal, breakpoint, dan panic berhasil dibangun
- GDB berhasil berhenti di `x86_64_idt_init` dan `x86_64_trap_dispatch`
- Skor lokal: **90/100**

### 19.2 Batasan M4
- Belum ada IRQ eksternal, PIC/APIC, timer
- Belum ada recovery untuk page fault
- Belum ada IST (Interrupt Stack Table) untuk double fault
- Hardware nyata belum diuji

### 19.3 Rencana M5 dan Seterusnya
1. Konfigurasi PIC/APIC untuk IRQ eksternal
2. Implementasi page fault handler dengan paging
3. Tambah IST untuk double fault stack terpisah
4. Implementasi syscall interface untuk userspace

---

## 23. Lampiran

### Lampiran A — Commit Log M4

```text
b329c80 (HEAD -> m4-idt-exception-path) M4 update qemu serial log evidence
379cdd1 M4 add complete evidence collection
533a4fd M4 add x86_64 IDT and exception trap path
c5475c9 (praktikum/m3-panic-debug-audit) M3 panic path logging gdb and disassembly audit
14b8cdd (master) M2 bootable early serial baseline
```

### Lampiran B — Evidence Manifest

```text
MCSOS M4 evidence manifest
timestamp_utc=2026-06-27T12:54:38Z
commit=c5475c9b4f7d277da8e02d27ecbd7ae335c5ca7a
clang=Ubuntu clang version 21.1.8 (6ubuntu1)
lld=Ubuntu LLD 21.1.8 (compatible with GNU linkers)
qemu=QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1)
kernel.elf
kernel.disasm.txt
kernel.map
kernel.readelf.header.txt
kernel.readelf.programs.txt
kernel.syms.txt
m4-qemu-serial.log
manifest.txt
```

### Lampiran C — Source Code Kunci

#### idt.h (ringkasan struct)
```c
typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attributes;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t reserved;
} x86_64_idt_entry_t;  // sizeof == 16

typedef struct __attribute__((packed)) {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rsi, rdi, rbp, rdx, rcx, rbx, rax;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip, cs, rflags;
} x86_64_trap_frame_t;
```

#### isr.S (macro ISR_NOERR dan ISR_ERR)
```asm
.macro ISR_NOERR vector
isr_stub_\vector:
    pushq $0          /* error code nol */
    pushq $\vector    /* nomor vektor */
    jmp isr_common
.endm

.macro ISR_ERR vector
isr_stub_\vector:
    pushq $\vector    /* nomor vektor (error code sudah di stack dari CPU) */
    jmp isr_common
.endm
```

#### trap.c (dispatcher)
```c
void x86_64_trap_dispatch(x86_64_trap_frame_t *frame) {
    KERNEL_ASSERT(frame != (x86_64_trap_frame_t *)0);
    ++trap_count;
    log_write("[M4] trap dispatch: ");
    log_writeln(trap_name(frame->vector));
    log_trap_frame(frame);
    if (frame->vector == 3u) {
        log_writeln("[M4] breakpoint handled; returning with iretq");
        return;  /* satu-satunya path return */
    }
    KERNEL_PANIC("unrecoverable CPU exception", frame->vector);
}
```

---

## 24. Daftar Referensi

[1] Intel Corporation, "Intel® 64 and IA-32 Architectures Software Developer Manuals," Intel, 2026. [Online]. Available: https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html

[2] QEMU Project, "QEMU System Emulation Invocation," QEMU Documentation, 2026. [Online]. Available: https://www.qemu.org/docs/master/system/invocation.html

[3] QEMU Project, "GDB usage / gdbstub," QEMU Documentation, 2026. [Online]. Available: https://www.qemu.org/docs/master/system/gdb.html

[4] Free Software Foundation, "GNU ld Linker Scripts," GNU Binutils Documentation, 2026. [Online]. Available: https://sourceware.org/binutils/docs/ld/Scripts.html

[5] LLVM Project, "Clang Command Guide and Driver Documentation," LLVM Documentation, 2026. [Online]. Available: https://clang.llvm.org/docs/

[6] LLVM Project, "LLD ELF Linker," LLVM Documentation, 2026. [Online]. Available: https://lld.llvm.org/ELF/

[7] Limine Project, "Limine Documentation," Limine, 2026. [Online]. Available: https://github.com/limine-bootloader/limine

[8] Microsoft, "Install WSL," Microsoft Learn, 2026. [Online]. Available: https://learn.microsoft.com/en-us/windows/wsl/install

---

## 25. Checklist Final

| Checklist | Status |
|---|---|
| Semua placeholder diganti | Ya |
| Metadata lengkap (nama, NIM, dosen) | Ya |
| Commit dicatat | Ya |
| Build dan test dapat dijalankan ulang | Ya |
| Log serial dilampirkan | Ya |
| Symbol table dan disassembly dilampirkan | Ya |
| Pertanyaan analisis dijawab | Ya |
| Failure modes dianalisis | Ya |
| Readiness review tidak berlebihan | Ya |
| Laporan Markdown | Ya |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap uji QEMU untuk IDT dan exception path awal**

Ringkasan:
Praktikum M4 berhasil membangun IDT x86_64 dengan 256 entry, stub assembly exception untuk vektor 0–31, normalisasi trap frame, dan dispatcher C dengan kebijakan fail-closed. Jalur #BP berhasil diuji: `int3` memicu handler, dispatcher mencatat trap frame, dan `iretq` mengembalikan eksekusi ke kernel. Keterbatasan: belum ada IRQ eksternal, PIC/APIC, recovery page fault, atau IST.

---

**Nama:** Suryana  
**NIM:** 25832074001
