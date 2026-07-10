# Laporan Praktikum M13
## Virtual File System Minimal — RAMFS, File Descriptor Table, dan Integrasi Syscall File I/O

Disusun oleh:

| Nama | NIM | Prodi | Peran |
|---|---|---|---|
| Suryana | 25832074001 | PTI | Individu |

Dosen Pengampu: **Muhaemin Sidiq, S.Pd., M.Pd.**
Program Studi Pendidikan Teknologi Informasi
Institut Pendidikan Indonesia
2025/2026

---

## 1. Identitas dan Ringkasan Eksekutif

Praktikum M13 membangun lapisan **Virtual File System (VFS)** minimal untuk MCSOS: sebuah filesystem in-memory (RAMFS), tabel file descriptor (FD table) per-proses, dan jalur syscall file I/O (`open`, `read`, `write`, `close`, `lseek`) yang dihubungkan ke dispatcher syscall (M10) tanpa membuat lapisan syscall bergantung langsung pada header VFS. Seluruh primitif diuji lewat host unit test, diaudit sebagai objek freestanding, lalu diintegrasikan ke `kmain.c` dan diverifikasi lewat smoke test QEMU tanpa regresi M9–M12.

Status akhir: **Siap demonstrasi praktikum** (dua commit: `7e29e09` implementasi VFS minimal, `37aaa12` integrasi ke kmain dan syscall dispatcher).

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
AI assistant (Claude) digunakan untuk membantu menyusun struktur laporan dan menjelaskan
secara teknis hasil kerja praktikum yang telah dijalankan sendiri di WSL2 Ubuntu 26.04.
Seluruh perintah build, host test, audit objek, patch integrasi kmain/syscall via script
Python, serta commit dijalankan secara mandiri pada sesi tanggal 08 Juli 2026.
```

---

## 3. Tujuan Praktikum

1. Mendesain kontrak VFS (`include/mcs_vfs.h`): tipe `mcs_vnode_t`, `mcs_ramfs_t`, `mcs_file_t`, `mcs_fd_table_t`, `mcs_process_t`, beserta kode status (`MCS_OK`, `MCS_EINVAL`, `MCS_ENOENT`, `MCS_EISDIR`, `MCS_ENOTDIR`, `MCS_ENOSPC`, `MCS_ENFILE`, `MCS_EBADF`)
2. Mengimplementasikan RAMFS sederhana (`kernel/vfs/ramfs.c`): lookup path, pemisahan parent/leaf, alokasi vnode, dan penyemaian file awal (`mcs_ramfs_seed_file`)
3. Mengimplementasikan tabel file descriptor per-proses (`kernel/vfs/fd.c`): `open/read/write/lseek/close/dup` dengan batas jumlah FD terbuka (`MCS_MAX_OPEN_FILES`)
4. Mengimplementasikan lapisan syscall-facing (`kernel/vfs/sys_vfs.c`) yang membungkus operasi FD table per-proses (`mcs_sys_open/read/write/close/lseek`)
5. Menguji seluruh lapisan lewat host unit test: baca dasar, buat-tulis-baca, serta batas error (path relatif, file tidak ada, FD table penuh, reuse slot setelah close)
6. Mengintegrasikan VFS ke `kmain.c` (`m13_vfs_bringup()`) dan ke dispatcher syscall M10 tanpa membuat `syscall.c` bergantung langsung ke header VFS (memakai `void *` opaque context)
7. Memverifikasi integrasi lewat smoke test QEMU tanpa regresi M9–M12, serta menghasilkan rollback/integration diff patch sebagai jejak audit

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Mendesain kontrak VFS minimal (vnode, ramfs, fd table) | Header `include/mcs_vfs.h` |
| Mengimplementasikan filesystem in-memory (RAMFS) | Source `kernel/vfs/ramfs.c` |
| Mengimplementasikan tabel file descriptor per-proses | Source `kernel/vfs/fd.c` |
| Menjembatani proses ke FD table tanpa expose detail VFS ke syscall layer | Source `kernel/vfs/sys_vfs.c` |
| Menguji filesystem dan FD table lewat host unit test | `tests/m13_vfs_host_test.c` |
| Mengintegrasikan VFS ke boot sequence dan syscall dispatcher | `m13_vfs_bringup()` di `kernel/core/kmain.c`, perubahan `kernel/core/syscall.c` |
| Menjaga decoupling arsitektur (syscall layer tidak depend langsung ke VFS) | `mcsos_syscall_set_vfs_context(void *, void *)` opaque |
| Mengelola risiko integrasi lewat backup file dan diff patch | Bagian 15 — Debugging & Mitigasi Risiko |

---

## 5. Peta Milestone MCSOS

| Milestone | Fokus | Status dalam laporan |
|---|---|---|
| M5 | IDT, PIC, PIT | [✓] baseline (dipakai ulang) |
| M6 | Physical Memory Manager (PMM) | [✓] baseline (dipakai ulang) |
| M7 | Virtual Memory Manager (VMM) core | [✓] baseline (dipakai ulang) |
| M8 | Kernel heap bootstrap (kmem) | [✓] baseline (dipakai ulang) |
| M9 | Kernel thread scheduler | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M10 | ABI syscall, dispatcher, entry `int 0x80` | [✓] baseline (dipakai ulang, diperluas dengan syscall file I/O) |
| M11 | ELF64 user loader (validasi) | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M12 | Primitif sinkronisasi (spinlock, mutex, lockdep) | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M13 | VFS minimal, FD table, RAMFS, syscall file I/O | [✓] selesai praktikum |

Batas cakupan praktikum:

```text
Praktikum ini berfokus pada M13: membangun filesystem in-memory sederhana (RAMFS) beserta
tabel file descriptor per-proses, lalu menghubungkannya ke jalur syscall lewat lapisan
pembungkus yang menjaga syscall.c tidak bergantung langsung pada header VFS. Belum ada
direktori bertingkat penuh (hanya root + file datar dengan dukungan parent/leaf split),
belum ada write-back ke storage fisik (masih murni in-memory), belum ada permission/ACL,
dan belum terhubung ke lapisan block device (baru hadir di M14).
```

---

## 6. Dasar Teori Ringkas

### 6.1 Konsep Sistem Operasi yang Diuji

Praktikum M13 mengimplementasikan:
1. **Virtual File System (VFS)**: lapisan abstraksi yang menyeragamkan akses ke berbagai jenis filesystem lewat antarmuka `open/read/write/lseek/close` yang seragam
2. **RAMFS**: filesystem sederhana yang menyimpan seluruh data di memori (tanpa persistensi), cocok sebagai filesystem awal sebelum ada driver storage nyata
3. **File Descriptor Table**: struktur per-proses yang memetakan integer kecil (fd) ke objek file terbuka, termasuk offset baca/tulis saat ini
4. **Opaque context pattern**: teknik memisahkan lapisan syscall dari detail implementasi VFS memakai `void *` sehingga `syscall.c` tidak perlu `#include` header VFS secara langsung

### 6.2 Konsep Desain yang Relevan

| Konsep | Relevansi pada praktikum | Bukti/verifikasi |
|---|---|---|
| Path splitting (parent/leaf) | `mcs_split_parent_leaf` memisahkan komponen direktori induk dan nama file sebelum alokasi vnode | Dipakai di `mcs_ramfs_create_file` |
| Path absolut wajib | Path relatif ditolak dengan `MCS_EINVAL` sebelum menyentuh RAMFS | Uji `mcs_sys_open(..., "relative", ...)` → `MCS_EINVAL` |
| Batas resource FD table | Mencegah proses membuka file melebihi kapasitas tabel | Uji `MCS_MAX_OPEN_FILES` kali open → `MCS_ENFILE` pada percobaan berikutnya |
| Reuse slot FD setelah close | Slot yang telah ditutup dapat dipakai ulang oleh open berikutnya | Uji: setelah `close(fds[0])`, open baru mengembalikan fd yang sama |
| EBADF pada use-after-close | Operasi pada fd yang sudah ditutup harus ditolak | `kmain.c`: `mcs_sys_read` setelah `close` → `MCS_EBADF` |
| Decoupling syscall ↔ VFS | Syscall layer tidak `#include` header VFS; hanya menyimpan pointer opaque | `mcsos_syscall_set_vfs_context(void *process, void *ramfs)` di `syscall.h`/`syscall.c` |

### 6.3 Konsep Implementasi Freestanding

| Aspek | Keputusan praktikum |
|---|---|
| Bahasa | C17 freestanding untuk `kernel/vfs/*.c`; C17 hosted untuk host test |
| Runtime | Tanpa hosted libc pada build freestanding |
| ABI | x86_64 System V |
| Compiler flags kritis | `--target=x86_64-elf`, `-ffreestanding`, `-fno-builtin`, `-fno-stack-protector`, `-fno-pic`, `-mno-red-zone` |
| Decoupling desain | `sys_vfs.c` sebagai satu-satunya titik yang tahu tentang `mcs_process_t`/`mcs_ramfs_t`; `syscall.c` hanya memegang `void *` |

---

## 7. Lingkungan Praktikum

### 7.1 Host dan Target

| Komponen | Nilai |
|---|---|
| Host OS | Windows 11 x64 |
| Lingkungan build | WSL 2 Ubuntu 26.04 LTS (`suryana@MSI`) |
| Target ISA | x86_64 |
| Target ABI | x86_64-unknown-none-elf |
| Emulator | QEMU system-x86_64 |
| Bootloader | Limine (BIOS ISO hybrid, via `xorriso`) |
| Build system | Make |
| Bahasa utama | C17 (freestanding untuk kernel, hosted untuk host test) |

### 7.2 Toolchain yang Digunakan

```text
clang : Ubuntu clang version 21.1.8 (6ubuntu1)
cc    : cc (Ubuntu 15.2.0-16ubuntu1) 15.2.0
make  : GNU Make 4.4.1
git parent (baseline sebelum M13) : f1e5a20 (M12: spinlock atomic, mutex owner-aware, lockdep validator)
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 163200.png` (halaman 3 PDF `Screenshot_M13_625_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-08 163200.png`

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | ~/src/mcsos |
| Filesystem Linux WSL | Ya |
| Branch | praktikum-m13-vfs-ramfs |
| Commit hash akhir | 37aaa12 |
| Commit awal implementasi VFS | 7e29e09 |
| Commit parent (baseline sebelum M13) | f1e5a20 (M12: sinkronisasi kernel) |

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori Relevan M13

```
mcsos/
├── include/
│   └── mcs_vfs.h                      <-- baru M13
├── kernel/
│   ├── core/
│   │   ├── kmain.c                    <-- diubah (m13_vfs_bringup)
│   │   └── syscall.c                  <-- diubah (sys_vfs_open/read/write/close/lseek)
│   ├── include/mcsos/kernel/
│   │   └── syscall.h                  <-- diubah (mcsos_syscall_set_vfs_context, status codes)
│   └── vfs/
│       ├── ramfs.c                     <-- baru M13
│       ├── fd.c                        <-- baru M13
│       └── sys_vfs.c                   <-- baru M13
├── tests/
│   └── m13_vfs_host_test.c             <-- baru M13
├── build/m13/
│   ├── ramfs.o, fd.o, sys_vfs.o, vfs.o
│   ├── m13_vfs_host_test, host-test.log
│   ├── nm-undefined.txt, readelf-vfs.txt, objdump-vfs.txt, sha256sums.txt
│   ├── m13-rollback-diff.patch, m13-integration-diff.patch
└── evidence/M13/
    ├── host-test.log, nm-undefined.txt, readelf-vfs.txt
    ├── objdump-vfs.txt, sha256sums.txt
    └── (backup) kmain.c.bak_before_m13, syscall.c.bak_before_m13, syscall.h.bak_before_m13
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan | Risiko |
|---|---|---|---|
| include/mcs_vfs.h | Baru | Kontrak tipe VFS + kode status | Rendah - deklarasi murni |
| kernel/vfs/ramfs.c | Baru | Filesystem in-memory: lookup, split parent/leaf, alokasi node, seed file | Sedang - logic path resolution |
| kernel/vfs/fd.c | Baru | Tabel file descriptor per-proses: open/read/write/lseek/close/dup | Sedang - manajemen state per-fd |
| kernel/vfs/sys_vfs.c | Baru | Pembungkus level-proses (`mcs_sys_*`) di atas fd table | Rendah |
| tests/m13_vfs_host_test.c | Baru | Host test: baca dasar, create-write-read, error & batas FD | Rendah |
| kernel/core/kmain.c | Diubah | Tambah `m13_vfs_bringup()` dipanggil setelah `m12_sync_selftest()` | Sedang - integrasi runtime |
| kernel/core/syscall.c | Diubah | Tambah `sys_vfs_open/read/write/close/lseek` dan pendaftaran ke tabel dispatch | Sedang - jalur syscall baru |
| kernel/include/mcsos/kernel/syscall.h | Diubah | Tambah `mcsos_syscall_set_vfs_context(void *, void *)` dan enum syscall baru | Rendah - deklarasi |

Total commit `7e29e09` (implementasi VFS minimal): **11 files changed, 2323 insertions(+)**.
Total commit `37aaa12` (integrasi ke kmain & syscall): **18 files changed, 1015 insertions(+), 2 deletions(-)**.

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

Kernel M12 belum memiliki:
1. Cara apa pun bagi proses (atau kode kernel demo) untuk membuka, membaca, atau menulis "file"
2. Struktur data untuk memetakan fd (integer kecil) ke objek file yang sedang terbuka
3. Jalur syscall yang menghubungkan operasi file ke dispatcher M10 tanpa mencemari `syscall.c` dengan detail implementasi filesystem

### 9.2 Keputusan Desain

| Keputusan | Alternatif | Alasan | Konsekuensi |
|---|---|---|---|
| RAMFS datar (root + file, tanpa direktori bertingkat penuh) | Filesystem hierarkis penuh dengan banyak direktori | Cukup untuk membuktikan jalur open/read/write/close bekerja, lebih sederhana diuji | Path harus absolut dan cakupan direktori terbatas |
| FD table per-proses dengan slot tetap (`MCS_MAX_OPEN_FILES`) | FD table dinamis (linked list) | Deterministik, mudah diaudit ukuran memorinya | Proses dibatasi jumlah file terbuka bersamaan |
| `sys_vfs.c` sebagai satu-satunya titik yang tahu `mcs_process_t`/`mcs_ramfs_t` | `syscall.c` langsung memanggil fungsi VFS | Menjaga `syscall.c` tetap independen dari detail filesystem (mengikuti pola M10) | Perlu binding eksplisit lewat `mcsos_syscall_set_vfs_context` sebelum syscall file dipanggil |
| Context VFS disimpan sebagai `void *` di `syscall.c` | Menyimpan pointer bertipe konkret di `syscall.c` | `syscall.c` tidak perlu `#include mcs_vfs.h`; cast ke tipe konkret hanya terjadi di `sys_vfs.c` | Perlu disiplin cast yang benar di titik pemakaian |
| Backup file (`*.bak_before_m13`) sebelum patch `kmain.c`/`syscall.c`/`syscall.h` | Langsung mengedit tanpa backup | Mitigasi risiko integrasi (pelajaran dari kegagalan heredoc M12) | Menambah beberapa file backup pada commit |

### 9.3 Arsitektur Ringkas

```
[mcs_ramfs_t]  --lookup(path)-->  cari vnode existing (lewat root)
               --create_file(path)--> split_parent_leaf -> alloc_node(FILE)
               --seed_file(path,data,len)--> create_file lalu copy data awal

[mcs_fd_table_t]  --open(fs,path,flags)--> cari slot kosong, panggil ramfs lookup/create
                   --read/write(fd,buf,len)--> validasi fd used, delegasikan ke node data + offset
                   --lseek(fd,offset,whence)--> update offset
                   --close(fd)--> tandai slot used=0

[sys_vfs.c]  mcs_sys_open/read/write/close/lseek(mcs_process_t *proc, ...)
             --> delegasikan ke &proc->fd_table

[syscall.c]  g_vfs_proc (void* di-set via mcsos_syscall_set_vfs_context)
             sys_vfs_open/read/write/close/lseek --> cast g_vfs_proc, panggil mcs_sys_*
             g_table[MCSOS_SYS_...] = sys_vfs_*  (terdaftar di array dispatch M10)
```

### 9.4 Kontrak Antarmuka

| Antarmuka | Pemanggil | Penerima | Precondition | Postcondition | Error path |
|---|---|---|---|---|---|
| `mcs_ramfs_seed_file(fs, path, data, len)` | Boot/demo | ramfs.c | `fs` sudah di-init | File baru berisi `data` | `MCS_EINVAL`/`MCS_ENOSPC` |
| `mcs_sys_open(proc, fs, path, flags)` | syscall layer / kmain demo | sys_vfs.c → fd.c → ramfs.c | `proc`, `fs`, `path` valid | Fd baru dialokasikan | `MCS_EINVAL` (path relatif), `MCS_ENOENT`, `MCS_ENFILE` |
| `mcs_sys_read(proc, fd, buf, len)` | syscall layer | sys_vfs.c → fd.c | `fd` valid & terbuka | Data disalin ke `buf`, offset maju | `MCS_EBADF` bila fd tidak valid/tertutup |
| `mcs_sys_close(proc, fd)` | syscall layer | sys_vfs.c → fd.c | `fd` valid & terbuka | Slot fd dibebaskan | `MCS_EINVAL` bila `proc` null |
| `mcsos_syscall_set_vfs_context(process, ramfs)` | Boot sequence (`kmain.c`) | syscall.c | Dipanggil sebelum syscall file pertama | `g_vfs_proc`/`g_vfs_fs` tersimpan | — |
| `mcsos_syscall_dispatch(nr, ...)` | Trap handler `int 0x80` (M10) | syscall.c | `nr` valid | Memanggil `g_table[nr]` | `MCSOS_ENOSYS` bila `nr` di luar rentang atau slot kosong |

### 9.5 Invariants

1. Path yang diterima `mcs_sys_open` selalu harus absolut (diawali `/`); path relatif selalu ditolak dengan `MCS_EINVAL`
2. FD table tidak pernah mengizinkan lebih dari `MCS_MAX_OPEN_FILES` file terbuka bersamaan per proses (`MCS_ENFILE`)
3. Operasi pada fd yang sudah di-`close` selalu ditolak dengan `MCS_EBADF`, tidak pernah silently succeed
4. `syscall.c` tidak pernah melakukan `#include` terhadap `mcs_vfs.h`; satu-satunya jembatan adalah pointer opaque `void *`

---

## 10. Langkah Kerja Implementasi

### Langkah 1 — Preflight dan Verifikasi Baseline M12

Maksud: Memastikan lingkungan dan baseline hasil M12 masih dapat dibangun sebelum mulai menambah kode M13.

Perintah (ringkas):
```bash
cd ~/src/mcsos
git status --short
find . -type f | LC_ALL=C sort   # inventarisasi awal repo
make -f Makefile.m12 clean
make -f Makefile.m12 m12-all      # target salah, untuk verifikasi nama target
```

Output (ringkas):
```text
make: *** No rule to make target 'm12-all'. Stop.
```

Ditindaklanjuti dengan menemukan nama target yang benar:
```bash
grep -nE '^[a-zA-Z0-9_.-]+:' Makefile.m12
# all clean host-test freestanding audit
make -f Makefile.m12 all
```

Hasil: `host-test` lulus (`[PASS] M12 synchronization host tests passed`), namun target `freestanding` gagal dengan pesan `cc: unrecognized command-line option '-target'`. Ini terjadi karena variabel `$(CC)` pada `Makefile.m12` sempat mengarah ke `cc` (gcc) alih-alih `clang` saat dijalankan dari shell environment tersebut. Diagnosis dilakukan dengan memeriksa toolchain yang tersedia:

```bash
which cc; which gcc; which clang
clang --version
```

Temuan ini dicatat sebagai isu pra-eksisting pada `Makefile.m12` (bukan bug M13), dan tidak menghambat pekerjaan M13 karena M13 menggunakan `Makefile.m13` terpisah dengan `CC ?= clang` yang eksplisit.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 163000.png` (halaman 1 PDF `Screenshot_M13_625_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-08 163000.png`
- File: `Screenshot 2026-07-08 163100.png` (halaman 2 PDF `Screenshot_M13_625_.pdf`)
- File: `Screenshot 2026-07-08 163200.png` (halaman 3-4 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 2 — Membuat Branch dan Mendesain Header `mcs_vfs.h`

Maksud: Membuat branch kerja `praktikum-m13-vfs-ramfs` dan mendefinisikan seluruh tipe serta deklarasi fungsi VFS sebelum implementasi.

Perintah:
```bash
git checkout -b praktikum-m13-vfs-ramfs
mkdir -p include kernel/vfs tests build/m13
```

Isi header (ringkas):
```c
#ifndef MCS_VFS_H
#define MCS_VFS_H
#include <stddef.h>
#include <stdint.h>

typedef struct mcs_file {
    uint32_t used;
    uint32_t flags;
    size_t offset;
    mcs_vnode_t *node;
    mcs_ramfs_t *fs;
} mcs_file_t;

typedef struct mcs_fd_table {
    mcs_file_t files[MCS_MAX_OPEN_FILES];
} mcs_fd_table_t;

typedef struct mcs_process {
    uint32_t pid;
    mcs_fd_table_t fd_table;
} mcs_process_t;

void mcs_ramfs_init(mcs_ramfs_t *fs);
int  mcs_ramfs_seed_file(mcs_ramfs_t *fs, const char *path, const uint8_t *data, size_t len);
int  mcs_ramfs_lookup(mcs_ramfs_t *fs, const char *path, mcs_vnode_t **out_node);
int  mcs_ramfs_create_file(mcs_ramfs_t *fs, const char *path, mcs_vnode_t **out_node);

void mcs_fd_table_init(mcs_fd_table_t *table);
int  mcs_vfs_open(mcs_fd_table_t *table, mcs_ramfs_t *fs, const char *path, uint32_t flags);
mcs_ssize_t mcs_vfs_read(mcs_fd_table_t *table, int fd, void *buf, size_t len);
mcs_ssize_t mcs_vfs_write(mcs_fd_table_t *table, int fd, const void *buf, size_t len);
int  mcs_vfs_lseek(mcs_fd_table_t *table, int fd, long offset, int whence);
int  mcs_vfs_close(mcs_fd_table_t *table, int fd);
int  mcs_vfs_dup(mcs_fd_table_t *table, int fd);

int  mcs_sys_open(mcs_process_t *proc, mcs_ramfs_t *fs, const char *user_path, uint32_t flags);
mcs_ssize_t mcs_sys_read(mcs_process_t *proc, int fd, void *user_buf, size_t len);
mcs_ssize_t mcs_sys_write(mcs_process_t *proc, int fd, const void *user_buf, size_t len);
int  mcs_sys_close(mcs_process_t *proc, int fd);
int  mcs_sys_lseek(mcs_process_t *proc, int fd, long offset, int whence);
#endif
```

Verifikasi kompilasi header berdiri sendiri:
```bash
echo '#include "mcs_vfs.h"' > /tmp/check_header.c
clang -std=c17 -Wall -Wextra -Werror -Iinclude --target=x86_64-elf -ffreestanding -fsyntax-only /tmp/check_header.c
echo "exit code: $?"
# exit code: 0
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 163500.png` (halaman 6-10 PDF `Screenshot_M13_625_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-08 163500.png`

---

### Langkah 3 — Implementasi RAMFS (`kernel/vfs/ramfs.c`)

Maksud: Mengimplementasikan `mcs_ramfs_lookup`, `mcs_split_parent_leaf`, `mcs_alloc_node`, `mcs_ramfs_create_file`, dan `mcs_ramfs_seed_file`.

Cuplikan implementasi:
```c
int mcs_ramfs_create_file(mcs_ramfs_t *fs, const char *path, mcs_vnode_t **out_node) {
    mcs_vnode_t *existing;
    mcs_vnode_t *parent;
    const char *leaf;
    size_t leaf_len;
    int rc;

    if (!fs || !path || !out_node) {
        return MCS_EINVAL;
    }
    rc = mcs_ramfs_lookup(fs, path, &existing);
    if (rc == MCS_OK) {
        if (existing->type != MCS_VNODE_FILE) {
            return MCS_EISDIR;
        }
        *out_node = existing;
        return MCS_OK;
    }
    rc = mcs_split_parent_leaf(fs, path, &parent, &leaf, &leaf_len);
    if (rc != MCS_OK) {
        return rc;
    }
    if (parent->type != MCS_VNODE_DIR) {
        return MCS_ENOTDIR;
    }
    return mcs_alloc_node(fs, parent->id, MCS_VNODE_FILE, leaf, leaf_len, 256u, out_node);
}

int mcs_ramfs_seed_file(mcs_ramfs_t *fs, const char *path, const uint8_t *data, size_t len) {
    mcs_vnode_t *node;
    int rc;

    if (!fs || !path || (data == 0 && len != 0u)) {
        return MCS_EINVAL;
    }
    rc = mcs_ramfs_create_file(fs, path, &node);
    if (rc != MCS_OK) {
        return rc;
    }
    if (len > node->data_capacity) {
        return MCS_ENOSPC;
    }
    mcs_copy_bytes(&fs->data[node->data_offset], data, len);
    node->size = len;
    return MCS_OK;
}
```

Verifikasi syntax-only freestanding:
```bash
clang -std=c17 -Wall -Wextra -Werror -Iinclude --target=x86_64-elf -ffreestanding \
  -fno-builtin -fno-stack-protector -fno-pic -mno-red-zone -O2 -fsyntax-only kernel/vfs/ramfs.c
echo "exit code: $?"   # 0
wc -l kernel/vfs/ramfs.c   # 248
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 164000.png` (halaman 11-12 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 4 — Implementasi FD Table (`kernel/vfs/fd.c`)

Maksud: Mengimplementasikan tabel file descriptor per-proses: alokasi slot, `read`/`write` dengan offset otomatis, `lseek`, `close`, dan `dup`.

```bash
clang -std=c17 -Wall -Wextra -Werror -Iinclude --target=x86_64-elf -ffreestanding \
  -fno-builtin -fno-stack-protector -fno-pic -mno-red-zone -O2 -fsyntax-only kernel/vfs/fd.c
echo "exit code: $?"   # 0
wc -l kernel/vfs/fd.c   # 272
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 164300.png` (halaman 13-14 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 5 — Implementasi Lapisan Level-Proses (`kernel/vfs/sys_vfs.c`)

Maksud: Membungkus operasi FD table ke level `mcs_process_t`, sehingga syscall layer cukup memanggil `mcs_sys_*` tanpa perlu tahu detail `mcs_fd_table_t`.

```c
int mcs_sys_open(mcs_process_t *proc, mcs_ramfs_t *fs, const char *user_path, uint32_t flags) {
    if (!proc || !fs || !user_path) {
        return MCS_EINVAL;
    }
    return mcs_vfs_open(&proc->fd_table, fs, user_path, flags);
}

mcs_ssize_t mcs_sys_read(mcs_process_t *proc, int fd, void *user_buf, size_t len) {
    if (!proc || (!user_buf && len != 0u)) {
        return MCS_EINVAL;
    }
    return mcs_vfs_read(&proc->fd_table, fd, user_buf, len);
}

int mcs_sys_close(mcs_process_t *proc, int fd) {
    if (!proc) {
        return MCS_EINVAL;
    }
    return mcs_vfs_close(&proc->fd_table, fd);
}
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 164500.png` (halaman 12-13 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 6 — Menulis Host Unit Test (`tests/m13_vfs_host_test.c`)

Maksud: Menguji tiga skenario utama: baca dasar dari file yang di-seed, buat-tulis-baca file baru, dan penanganan error/batas FD table.

```c
static void test_errors_and_fd_limit(void) {
    mcs_ramfs_t fs;
    mcs_process_t proc;
    int fds[MCS_MAX_OPEN_FILES];
    size_t i;

    mcs_ramfs_init(&fs);
    assert(mcs_ramfs_seed_file(&fs, "/x", (const uint8_t *)"x", 1) == MCS_OK);
    proc.pid = 3;
    mcs_fd_table_init(&proc.fd_table);

    assert(mcs_sys_open(&proc, &fs, "relative", MCS_O_RDONLY) == MCS_EINVAL);
    assert(mcs_sys_open(&proc, &fs, "/missing", MCS_O_RDONLY) == MCS_ENOENT);
    for (i = 0; i < MCS_MAX_OPEN_FILES; i++) {
        fds[i] = mcs_sys_open(&proc, &fs, "/x", MCS_O_RDONLY);
        assert(fds[i] == (int)i);
    }
    assert(mcs_sys_open(&proc, &fs, "/x", MCS_O_RDONLY) == MCS_ENFILE);
    assert(mcs_sys_close(&proc, fds[0]) == MCS_OK);
    assert(mcs_sys_open(&proc, &fs, "/x", MCS_O_RDONLY) == 0);
}

int main(void) {
    test_basic_read();
    test_create_write_read();
    test_errors_and_fd_limit();
    puts("M13 VFS/FD/RAMFS host tests: PASS");
    return 0;
}
```

Jumlah baris: `wc -l tests/m13_vfs_host_test.c` → **83 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 164400.png` (halaman 15 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 7 — Menulis `Makefile.m13`

Maksud: Menyediakan target `m13-host-test`, `m13-objects`, `m13-audit`, dan `m13-all`.

```make
VFS_SRCS := kernel/vfs/ramfs.c kernel/vfs/fd.c kernel/vfs/sys_vfs.c
.PHONY: m13-all m13-host-test m13-objects m13-audit clean
m13-all: m13-host-test m13-objects m13-audit

m13-host-test: $(BUILD)/m13_vfs_host_test
	./$(BUILD)/m13_vfs_host_test | tee $(BUILD)/host-test.log

$(BUILD)/m13_vfs_host_test: tests/m13_vfs_host_test.c $(VFS_SRCS) include/mcs_vfs.h
	mkdir -p $(BUILD)
	$(CC) $(HOST_CFLAGS) tests/m13_vfs_host_test.c $(VFS_SRCS) -o $@

m13-objects: $(BUILD)/ramfs.o $(BUILD)/fd.o $(BUILD)/sys_vfs.o

m13-audit: m13-objects
	$(LD) -r -m elf_x86_64 $(BUILD)/ramfs.o $(BUILD)/fd.o $(BUILD)/sys_vfs.o -o $(BUILD)/vfs.o
	$(NM) -u $(BUILD)/vfs.o > $(BUILD)/nm-undefined.txt
	$(READELF) -h $(BUILD)/vfs.o > $(BUILD)/readelf-vfs.txt
	$(OBJDUMP) -dr $(BUILD)/vfs.o > $(BUILD)/objdump-vfs.txt
	$(SHA256SUM) $(BUILD)/ramfs.o $(BUILD)/fd.o $(BUILD)/sys_vfs.o $(BUILD)/vfs.o $(BUILD)/m13_vfs_host_test > $(BUILD)/sha256sums.txt
	test ! -s $(BUILD)/nm-undefined.txt

clean:
	rm -rf $(BUILD)
```

`wc -l Makefile.m13` → **49 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 164600.png` (halaman 16-18 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 8 — Menjalankan `make -f Makefile.m13 clean && make -f Makefile.m13 m13-all`

Output kunci:
```text
cc -std=c17 -Wall -Wextra -Werror -O2 -Iinclude tests/m13_vfs_host_test.c \
   kernel/vfs/ramfs.c kernel/vfs/fd.c kernel/vfs/sys_vfs.c -o build/m13/m13_vfs_host_test
./build/m13/m13_vfs_host_test | tee build/m13/host-test.log
M13 VFS/FD/RAMFS host tests: PASS

clang --target=x86_64-elf -std=c17 -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-pic -mno-red-zone -Wall -Wextra -Werror -O2 -Iinclude -c kernel/vfs/ramfs.c -o build/m13/ramfs.o
clang ... -c kernel/vfs/fd.c -o build/m13/fd.o
clang ... -c kernel/vfs/sys_vfs.c -o build/m13/sys_vfs.o
ld -r -m elf_x86_64 build/m13/ramfs.o build/m13/fd.o build/m13/sys_vfs.o -o build/m13/vfs.o
nm -u build/m13/vfs.o > build/m13/nm-undefined.txt
readelf -h build/m13/vfs.o > build/m13/readelf-vfs.txt
objdump -dr build/m13/vfs.o > build/m13/objdump-vfs.txt
sha256sum build/m13/ramfs.o build/m13/fd.o build/m13/sys_vfs.o build/m13/vfs.o build/m13/m13_vfs_host_test > build/m13/sha256sums.txt
test ! -s build/m13/nm-undefined.txt
```

`readelf -h build/m13/vfs.o` menunjukkan `Class: ELF64`, `Type: REL (Relocatable file)`, `Machine: Advanced Micro Devices X86-64` — objek freestanding valid tanpa dependensi runtime OS.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 164700.png` (halaman 18-19 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 9 — Mengumpulkan Evidence dan Commit Implementasi VFS Minimal

```bash
mkdir -p evidence/M13
cp build/m13/host-test.log evidence/M13/
cp build/m13/readelf-vfs.txt evidence/M13/
cp build/m13/objdump-vfs.txt evidence/M13/
cp build/m13/nm-undefined.txt evidence/M13/
cp build/m13/sha256sums.txt evidence/M13/
git add include/mcs_vfs.h kernel/vfs/ramfs.c kernel/vfs/fd.c kernel/vfs/sys_vfs.c \
        tests/m13_vfs_host_test.c Makefile.m13 evidence/M13/
git commit -m "M13: VFS minimal, FD table, RAMFS, syscall file I/O awal (host+freestanding verified)"
```

Output:
```text
[praktikum-m13-vfs-ramfs 7e29e09] M13: VFS minimal, FD table, RAMFS, syscall file I/O awal (host+freestanding verified)
 11 files changed, 2323 insertions(+)
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 164900.png` (halaman 20-21 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 10 — Backup File Sebelum Patch Integrasi

Maksud: Sebagai mitigasi risiko (belajar dari kegagalan heredoc di M12), file yang akan dipatch di-backup lebih dulu.

```bash
cp kernel/include/mcsos/kernel/syscall.h kernel/include/mcsos/kernel/syscall.h.bak_before_m13
cp kernel/core/syscall.c kernel/core/syscall.c.bak_before_m13
cp kernel/core/kmain.c kernel/core/kmain.c.bak_before_m13
ls -la kernel/include/mcsos/kernel/syscall.h.bak_before_m13 \
       kernel/core/syscall.c.bak_before_m13 kernel/core/kmain.c.bak_before_m13
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165100.png` (halaman 26 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 11 — Menambah `mcsos_syscall_set_vfs_context` ke `syscall.h`

```c
/* M13: binding VFS process/ramfs context. Tipe disengaja opaque (void *)
 * agar syscall.c tidak pernah depend langsung ke mcs_vfs.h;
 * cast ke tipe konkret dilakukan di dalam syscall.c. */
void mcsos_syscall_set_vfs_context(void *process, void *ramfs);
```

Kode status syscall yang tersedia (konvensi errno-negatif, mengikuti pola M10):

```c
typedef enum mcsos_syscall_status {
    MCSOS_OK      = 0,
    MCSOS_EPERM   = -1,
    MCSOS_EFAULT  = -14,
    MCSOS_EBUSY   = -16,
    MCSOS_EINVAL  = -22,
    MCSOS_ENOSYS  = -38
} mcsos_syscall_status_t;
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165200.png` (halaman 23, 27 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 12 — Menambah `sys_vfs_*` dan Mendaftarkan ke Tabel Dispatch (`syscall.c`)

```c
static int64_t sys_vfs_close(uint64_t fd, uint64_t a1, uint64_t a2,
                              uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    if (g_vfs_proc == 0) return MCSOS_EBUSY;
    return (int64_t)mcs_sys_close(g_vfs_proc, (int)fd);
}

static int64_t sys_vfs_lseek(uint64_t fd, uint64_t offset, uint64_t whence,
                              uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a3; (void)a4; (void)a5;
    if (g_vfs_proc == 0) return MCSOS_EBUSY;
    return (int64_t)mcs_sys_lseek(g_vfs_proc, (int)fd, (long)offset, (int)whence);
}

static syscall_fn_t g_table[MCSOS_SYS_MAX] = {
    sys_ping,
    sys_get_ticks,
    sys_write_serial,
    sys_yield,
    sys_exit_thread,
    sys_vfs_open,
    sys_vfs_read,
    sys_vfs_write,
    sys_vfs_close,
    sys_vfs_lseek
};

int64_t mcsos_syscall_dispatch(uint64_t nr, uint64_t arg0, uint64_t arg1,
                                uint64_t arg2, uint64_t arg3, uint64_t arg4,
                                uint64_t arg5) {
    if (nr >= (uint64_t)MCSOS_SYS_MAX) return MCSOS_ENOSYS;
    syscall_fn_t fn = g_table[nr];
    if (fn == 0) return MCSOS_ENOSYS;
    return fn(arg0, arg1, arg2, arg3, arg4, arg5);
}
```

Poin desain penting: `g_vfs_proc` disimpan sebagai `void *` di dalam `syscall.c`, sehingga file ini **tidak pernah** melakukan `#include "mcs_vfs.h"`. Cast ke `mcs_process_t *` hanya terjadi tepat sebelum memanggil `mcs_sys_*`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165200.png` (halaman 28 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 13 — Menambah `m13_vfs_bringup()` ke `kmain.c`

```c
static mcs_ramfs_t g_kernel_ramfs;
static mcs_process_t g_kernel_process;

static void m13_vfs_bringup(void) {
    mcs_ssize_t n;
    int fd;
    char buf[16];
    size_t i;

    mcs_ramfs_init(&g_kernel_ramfs);
    if (mcs_ramfs_seed_file(&g_kernel_ramfs, "/m13_demo.txt",
            (const uint8_t *)"mcsos-m13-ramfs", 15) != MCS_OK) {
        KERNEL_PANIC("M13: seed file failed", 0);
    }
    g_kernel_process.pid = 1u;
    mcs_fd_table_init(&g_kernel_process.fd_table);
    mcsos_syscall_set_vfs_context(&g_kernel_process, &g_kernel_ramfs);

    fd = mcs_sys_open(&g_kernel_process, &g_kernel_ramfs, "/m13_demo.txt", MCS_O_RDONLY);
    if (fd < 0) {
        KERNEL_PANIC("M13: sys_open demo file failed", (uint64_t)(int64_t)fd);
    }
    for (i = 0; i < sizeof(buf); i++) { buf[i] = 0; }
    n = mcs_sys_read(&g_kernel_process, fd, buf, 15);
    if (n != 15) {
        KERNEL_PANIC("M13: sys_read demo file failed", (uint64_t)(int64_t)n);
    }
    if (mcs_sys_close(&g_kernel_process, fd) != MCS_OK) {
        KERNEL_PANIC("M13: sys_close demo file failed", 0);
    }
    if (mcs_sys_read(&g_kernel_process, fd, buf, 1) != MCS_EBADF) {
        KERNEL_PANIC("M13: use-after-close should return EBADF", 0);
    }
    log_key_value_hex64("m13_demo_bytes_read", (uint64_t)n);
    log_writeln("[M13] vfs/fd/ramfs selftest passed");
}
```

Pemanggilan disisipkan tepat setelah `m12_sync_selftest();` di dalam `kmain()`, sebelum `mcsos_sched_yield(&g_sched);`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165200.png` (halaman 29-30 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 14 — Build Kernel Terintegrasi (Normal, Breakpoint, Panic Variant)

```bash
make clean
make all
```

Output kunci (ringkas):
```text
clang --target=x86_64-unknown-none-elf -std=c17 -ffreestanding -fno-builtin \
  -fno-stack-protector -fno-stack-check -fno-pic -fno-pie -fno-lto -m64 -march=x86-64 \
  -mabi=sysv -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel \
  -Wall -Wextra -Werror -c kernel/vfs/ramfs.c -o build/normal/kernel/vfs/ramfs.o
clang ... -c kernel/vfs/fd.c -o build/normal/kernel/vfs/fd.o
clang ... -c kernel/vfs/sys_vfs.c -o build/normal/kernel/vfs/sys_vfs.o
ld.lld -nostdlib -static -z max-page-size=0x1000 -T linker.ld -Map=build/kernel.map \
  -o build/kernel.elf build/normal/kernel/.../vfs/fd.o build/normal/kernel/.../vfs/ramfs.o \
  build/normal/kernel/.../vfs/sys_vfs.o ...
readelf -h build/kernel.elf > build/kernel.readelf.header.txt
grep -q 'ELF64' build/kernel.readelf.header.txt
nm -n build/kernel.elf > build/kernel.syms.txt
```

Build juga menghasilkan varian `breakpoint` (dengan `-DMCSOS_M4_TRIGGER_BREAKPOINT=1`) dan `panic` (dengan `-DMCSOS_M4_TRIGGER_PANIC=1`) untuk pengujian jalur debug/panic M4, memastikan objek VFS baru tetap kompatibel dengan seluruh varian build yang sudah ada sejak M4-M9.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165300.png` (halaman 31-32 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 15 — Membangun ISO dan Menjalankan QEMU Smoke Test

```bash
cp build/kernel.elf iso_root/boot/kernel.elf
xorriso -as mkisofs -b boot/limine/limine-bios-cd.bin \
  -no-emul-boot -boot-load-size 4 -boot-info-table \
  --efi-boot boot/limine/limine-uefi-cd.bin --efi-boot-part --efi-boot-image \
  --protective-msdos-label iso_root -o build/mcsos.iso
third_party/limine/limine bios-install build/mcsos.iso
qemu-system-x86_64 -cdrom build/mcsos.iso -serial stdio -display none
```

Cuplikan log serial QEMU (tanpa regresi M6–M12, ditutup dengan hasil M13):
```text
[MCSOS:M6] pmm: smoke test PASS
[MCSOS:M7] vmm: core initialized
[MCSOS:M8] kmem: heap initialized
[M9] scheduler initialized
[M10] syscall init ... [M10] syscall int80 ok
[M11] user image plan ready
m12_boot_counter=0x0000000000000001
[M12] sync selftest passed
m13_demo_bytes_read=0x000000000000000f
[M13] vfs/fd/ramfs selftest passed
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
```

`m13_demo_bytes_read=0x0f` (15 desimal) sesuai jumlah byte string `"mcsos-m13-ramfs"` yang dibaca kembali dari RAMFS, membuktikan siklus *seed → open → read → close → use-after-close ditolak* berjalan benar di lingkungan freestanding sungguhan (bukan hanya host test).

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165300.png` (halaman 33-35 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 16 — Menjalankan Ulang `Makefile.m13` Setelah Integrasi (Regresi Check)

```bash
make -f Makefile.m13 clean
make -f Makefile.m13 m13-all
```

Output: `M13 VFS/FD/RAMFS host tests: PASS`, seluruh objek dikompilasi ulang, `nm -u build/m13/vfs.o` kosong (tidak ada undefined symbol), `readelf -h` mengonfirmasi `ELF64`/`REL`/`Advanced Micro Devices X86-64`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165300.png` (halaman 36-37 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 17 — Menghasilkan Diff Patch (Rollback & Integration) Sebagai Jejak Audit

```bash
git diff -- include/mcs_vfs.h kernel/vfs tests Makefile.m13 \
           kernel/core/kmain.c kernel/core/syscall.c kernel/include/mcsos/kernel/syscall.h \
  > build/m13/m13-rollback-diff.patch
wc -l build/m13/m13-rollback-diff.patch   # 189

git diff kernel/core/kmain.c kernel/core/syscall.c kernel/include/mcsos/kernel/syscall.h \
  > build/m13/m13-integration-diff.patch
```

Tujuan: menyediakan patch terpisah yang dapat dipakai untuk **rollback penuh** (seluruh perubahan VFS) maupun **rollback sebagian** (hanya titik integrasi kmain/syscall) apabila diperlukan pada milestone berikutnya.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165300.png` (halaman 38-39 PDF `Screenshot_M13_625_.pdf`)

---

### Langkah 18 — Commit Akhir Integrasi

```bash
git add -A
git commit -m "M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher"
```

Output:
```text
[praktikum-m13-vfs-ramfs 37aaa12] M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher
 18 files changed, 1015 insertions(+), 2 deletions(-)
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165300.png` (halaman 39 PDF `Screenshot_M13_625_.pdf`)

---

## 11. Kode Sumber Lengkap (Ringkasan)

| File | Baris | Fungsi utama |
|---|---|---|
| `include/mcs_vfs.h` | ~65 | Kontrak tipe & deklarasi VFS |
| `kernel/vfs/ramfs.c` | 248 | `mcs_ramfs_init/lookup/create_file/seed_file`, split parent/leaf |
| `kernel/vfs/fd.c` | 272 | `mcs_vfs_open/read/write/lseek/close/dup`, `mcs_fd_table_init` |
| `kernel/vfs/sys_vfs.c` | ~30-an | `mcs_sys_open/read/write/close/lseek` (pembungkus level proses) |
| `tests/m13_vfs_host_test.c` | 83 | 3 fungsi test + `main()` |
| `Makefile.m13` | 49 | Target host-test, objects, audit, clean |

---

## 12. Hasil Pengujian

### 12.1 Host Unit Test

```text
M13 VFS/FD/RAMFS host tests: PASS
```

Mencakup:
1. `test_basic_read` — membaca file yang di-seed langsung dari RAMFS
2. `test_create_write_read` — membuat file baru, menulis, `lseek` ke offset 0, membaca kembali, memverifikasi isi (`strcmp` cocok)
3. `test_errors_and_fd_limit` — path relatif ditolak (`MCS_EINVAL`), file tidak ada (`MCS_ENOENT`), FD table penuh (`MCS_ENFILE`), reuse slot setelah `close`

### 12.2 Audit Objek Freestanding

```text
nm -u build/m13/vfs.o        -> (kosong, tidak ada undefined symbol)
readelf -h build/m13/vfs.o   -> Class: ELF64, Type: REL, Machine: Advanced Micro Devices X86-64
```

### 12.3 QEMU Smoke Test (Integrasi Penuh)

```text
m13_demo_bytes_read=0x000000000000000f
[M13] vfs/fd/ramfs selftest passed
```

Tanpa regresi pada log M6–M12 sebelumnya, dan scheduler M9 (`thread A/B tick`) tetap berjalan normal setelah `m13_vfs_bringup()` selesai dieksekusi.

---

## 13. Analisis Hasil

| Aspek | Hasil | Interpretasi |
|---|---|---|
| Path relatif | Selalu `MCS_EINVAL` | Kontrak "path harus absolut" konsisten host maupun freestanding |
| FD table penuh | `MCS_ENFILE` pada percobaan ke-(N+1) | Batas resource dihormati, tidak ada buffer overflow slot |
| Use-after-close | `MCS_EBADF` | Mencegah akses ke fd yang sudah tidak valid |
| Decoupling syscall↔VFS | `syscall.c` tanpa `#include mcs_vfs.h` | Arsitektur tetap modular seperti M10 |
| QEMU vs host test | Hasil konsisten (byte count 15 di kedua lingkungan) | Implementasi tidak bergantung pada asumsi lingkungan hosted |

---

## 14. Perbandingan dengan Target Rencana

| Rencana Awal | Realisasi | Keterangan |
|---|---|---|
| RAMFS dengan seed file awal | Tercapai | `/m13_demo.txt` berhasil di-seed dan dibaca ulang |
| FD table dengan batas jumlah slot | Tercapai | `MCS_MAX_OPEN_FILES` diverifikasi via host test |
| Syscall file I/O tanpa coupling ke VFS | Tercapai | `void *` opaque context di `syscall.c` |
| Direktori bertingkat penuh | Belum | Di luar cakupan M13, baru root + file datar |
| Persistensi ke storage fisik | Belum | Baru hadir pada M14 (block device layer) |

---

## 15. Debugging dan Mitigasi Risiko

### 15.1 Isu 1 — Target Makefile.m12 Salah Nama

Saat memverifikasi baseline sebelum mulai M13, perintah `make -f Makefile.m12 m12-all` gagal karena nama target sebenarnya adalah `all`, bukan `m12-all`. Ditemukan lewat `grep -nE '^[a-zA-Z0-9_.-]+:' Makefile.m12` yang menampilkan daftar target valid. Isu ini tidak menghambat M13 karena `Makefile.m13` dibuat baru dan independen.

### 15.2 Isu 2 — `cc: unrecognized command-line option '-target'`

Target `freestanding` pada `Makefile.m12` gagal karena `$(CC)` pada shell tersebut sempat resolve ke `cc` (gcc), yang tidak mendukung sintaks `-target` ala Clang. Didiagnosis dengan `which cc; which gcc; which clang` dan `clang --version`. Dicatat sebagai isu pra-eksisting di baseline M12, di luar cakupan perbaikan M13, namun diverifikasi tidak mempengaruhi build `Makefile.m13` karena `CC` di-set eksplisit ke `clang` di file tersebut.

### 15.3 Isu 3 — Risiko Patch Langsung ke `kmain.c`/`syscall.c`

Belajar dari kegagalan heredoc shell pada M12, seluruh file yang akan dipatch (`kmain.c`, `syscall.c`, `syscall.h`) di-backup terlebih dahulu (`*.bak_before_m13`) sebelum modifikasi dilakukan, dan hasil akhirnya diverifikasi lewat `git diff` yang disimpan sebagai patch (`m13-rollback-diff.patch`, `m13-integration-diff.patch`) sebagai jejak audit sekaligus jalur rollback cepat bila diperlukan.

---

## 16. Refleksi Pembelajaran

Praktikum M13 memperkuat pemahaman tentang **pola opaque pointer** sebagai teknik decoupling antar-lapisan kernel — sebuah prinsip yang juga dipakai Linux (`struct file_operations` dan `void *private_data`) untuk menjaga lapisan syscall tetap independen dari implementasi filesystem konkret. Pengalaman menemukan bug `Makefile.m12` sebelum mulai bekerja juga menegaskan pentingnya **memverifikasi baseline** sebelum menambah fitur baru, alih-alih berasumsi kondisi awal selalu sehat.

---

## 17. Kontribusi Individu

Seluruh pekerjaan M13 (desain header, implementasi RAMFS/FD table/sys_vfs, host test, integrasi kmain/syscall, patch diff, commit) dikerjakan secara individu oleh Suryana (25832074001) sesuai catatan pada Bagian 1.

---

## 18. Waktu Pengerjaan

| Tahap | Perkiraan waktu (WIB, 08 Juli 2026) |
|---|---|
| Preflight & verifikasi baseline M12 | 16:30 – 16:35 |
| Desain header & implementasi RAMFS/FD/sys_vfs | 16:35 – 16:47 |
| Host test & Makefile.m13 | 16:44 – 16:49 |
| Commit implementasi VFS minimal (7e29e09) | 16:49 – 16:51 |
| Backup file & integrasi kmain/syscall | 16:51 – 16:52 |
| Build kernel terintegrasi & QEMU smoke test | 16:52 – 16:53 |
| Diff patch & commit integrasi (37aaa12) | 16:53 |

---

## 19. Risiko dan Batasan yang Diketahui Sejak Awal

1. RAMFS masih datar (root + file), belum mendukung direktori bertingkat penuh
2. Belum ada write-back ke storage fisik — seluruh data VFS hilang saat reboot
3. Belum ada mekanisme permission/ACL pada file
4. FD table berukuran tetap (`MCS_MAX_OPEN_FILES`), belum dinamis
5. Belum terhubung ke lapisan block device (baru direalisasikan di M14)

---

## 20. Readiness Review

| Status | Pilihan |
|---|---|
| Siap uji QEMU | [✓] |
| Siap demonstrasi praktikum | [✓] |

Alasan readiness:
```text
Berdasarkan bukti host unit test yang lulus penuh (baca dasar, create-write-read, error &
batas FD table), audit objek freestanding tanpa undefined symbol, serta QEMU serial log
yang menunjukkan m13_demo_bytes_read=0xf dan "[M13] vfs/fd/ramfs selftest passed" tanpa
regresi M9-M12, praktikum M13 layak disebut "siap demonstrasi praktikum". Batasan eksplisit
yang perlu dicatat: RAMFS masih datar (belum direktori bertingkat), belum ada persistensi
storage fisik, dan FD table berukuran tetap.
```

Known issues:
| No. | Issue | Dampak | Target perbaikan |
|---|---|---|---|
| 1 | RAMFS belum mendukung direktori bertingkat penuh | Path hanya root + file datar | Tambah dukungan direktori pada milestone lanjutan filesystem |
| 2 | Belum ada write-back ke storage fisik | Data VFS hilang setiap reboot | Integrasi dengan block device layer (M14) dan lapisan penyimpanan persisten |
| 3 | FD table berukuran tetap | Proses dibatasi jumlah file terbuka bersamaan | FD table dinamis pada milestone lanjutan |

---

## 22. Kesimpulan

### 22.1 Yang Berhasil
- Kontrak VFS (`mcs_vnode_t`, `mcs_ramfs_t`, `mcs_file_t`, `mcs_fd_table_t`, `mcs_process_t`) berhasil didefinisikan
- RAMFS berhasil menyimpan dan membaca kembali file yang di-seed maupun dibuat baru
- FD table berhasil menangani seluruh skenario batas (path relatif, file tidak ada, table penuh, reuse slot, use-after-close)
- Decoupling `syscall.c` ↔ VFS berhasil dijaga lewat pointer opaque `void *`
- Integrasi ke `kmain.c` berhasil diverifikasi lewat QEMU smoke test tanpa regresi M9–M12
- Diff patch rollback/integration berhasil dihasilkan sebagai jejak audit tambahan

### 22.2 Yang Belum Berhasil
- RAMFS belum mendukung direktori bertingkat penuh
- Belum ada persistensi data ke storage fisik
- FD table masih berukuran tetap, belum dinamis

### 22.3 Rencana Perbaikan
1. Menambahkan dukungan direktori bertingkat pada RAMFS
2. Menghubungkan VFS dengan lapisan block device (direncanakan pada M14) untuk persistensi data
3. Mengevaluasi kebutuhan FD table dinamis bila jumlah proses/file bertambah signifikan

---

## 23. Lampiran

### Lampiran A — Commit Log

```text
37aaa12 (HEAD -> praktikum-m13-vfs-ramfs) M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher
7e29e09 M13: VFS minimal, FD table, RAMFS, syscall file I/O awal (host+freestanding verified)
f1e5a20 (praktikum/m12-sync) M12: spinlock atomic, mutex owner-aware, lockdep validator, host+freestanding+QEMU verified
```

### Lampiran B — Kode Status VFS

```c
enum {
    MCS_OK       = 0,
    MCS_EINVAL   = 1,
    MCS_ENOENT   = 2,
    MCS_EISDIR   = 3,
    MCS_ENOTDIR  = 4,
    MCS_ENOSPC   = 5,
    MCS_ENFILE   = 6,
    MCS_EBADF    = 7
};
```

### Lampiran C — Hasil Host Test Lengkap

```text
M13 VFS/FD/RAMFS host tests: PASS
```

(mencakup `test_basic_read`, `test_create_write_read`, `test_errors_and_fd_limit` sebagaimana dirinci pada Bagian 10 Langkah 6 dan Bagian 12.1)

---

## 24. Daftar Referensi

[1] R. H. Arpaci-Dusseau and A. C. Arpaci-Dusseau, *Operating Systems: Three Easy Pieces*, Chapter "File Systems" dan "File System Implementation". Madison, WI, USA: Arpaci-Dusseau Books.

[2] Linux Kernel Documentation, *Virtual File System (VFS)*, https://docs.kernel.org/filesystems/vfs.html

[3] The Open Group, *POSIX.1-2017: open(), read(), write(), lseek(), close()*.

[4] GNU Make Manual, https://www.gnu.org/software/make/manual/

---

## 25. Checklist Final

| Checklist | Status |
|---|---|
| Semua placeholder diganti | Ya |
| Metadata lengkap | Ya |
| Commit dicatat (dua commit) | Ya |
| Build dan test dapat dijalankan ulang | Ya |
| Log dilampirkan | Ya |
| Artefak diberi hash | Ya |
| Desain dan failure modes dijelaskan | Ya |
| Readiness review tidak berlebihan | Ya |
| Laporan Markdown | Ya |
| Isu Makefile.m12 dan mitigasi backup file dicatat | Ya |
| Evidence collection terdokumentasi | Ya |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap demonstrasi praktikum**

Ringkasan:
Praktikum M13 berhasil membangun lapisan Virtual File System minimal untuk MCSOS: RAMFS
in-memory, tabel file descriptor per-proses, dan jalur syscall file I/O yang dihubungkan ke
dispatcher M10 lewat pola opaque pointer sehingga `syscall.c` tidak pernah bergantung
langsung pada header VFS. Seluruh lapisan diuji lewat host unit test (baca dasar, create-write-read,
error & batas FD table), diaudit sebagai objek freestanding tanpa undefined symbol, dan
diintegrasikan ke `kmain.c` lewat `m13_vfs_bringup()` yang terverifikasi lolos QEMU smoke test
(`m13_demo_bytes_read=0xf`, "[M13] vfs/fd/ramfs selftest passed") tanpa regresi M9-M12. Sebagai
mitigasi risiko integrasi, seluruh file yang dipatch di-backup terlebih dahulu dan diff
rollback/integration disimpan sebagai jejak audit. Commit akhir tercatat pada hash `37aaa12`
(setelah commit awal implementasi `7e29e09`) dengan batasan implementasi yang dicantumkan
secara eksplisit (RAMFS datar, belum ada persistensi storage fisik, FD table berukuran tetap).

---

**Nama:** Suryana
**NIM:** 25832074001

---

## Catatan Penting Mengenai Nama File Screenshot

Nama file screenshot pada laporan ini (misalnya `Screenshot 2026-07-08 163000.png`) disusun
berdasarkan **jam yang terlihat di pojok kanan-bawah taskbar** pada tiap halaman screenshot
di file PDF yang Anda unggah (`Screenshot_M13_625_.pdf`, 39 halaman), mengikuti format
penamaan yang Anda contohkan (`Screenshot YYYY-MM-DD HHMMSS.png`). Karena detik tidak selalu
terbaca jelas dari taskbar dan beberapa halaman menunjukkan jam yang sangat berdekatan
(indikasi Anda men-scroll cepat meninjau riwayat terminal, bukan mengetik ulang setiap
perintah), detik ditulis `00` sebagai perkiraan dan beberapa halaman dengan menit yang
sama dikelompokkan pada rentang jam yang sama.

Karena saya tidak memiliki akses langsung ke folder `C:\Users\Surya\OneDrive\Pictures\Screenshots\`,
**silakan cocokkan/ganti nomor halaman dan nama file di atas dengan yang sebenarnya tersimpan
di folder tersebut** sebelum laporan ini dikumpulkan, khususnya untuk memastikan detik dan
urutan pastinya sesuai dengan file asli Anda.
