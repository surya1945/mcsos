# Laporan Praktikum M16
## MCSFS1J — Write-Ahead Journal, Crash Consistency, dan Recovery untuk MCSOS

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

Praktikum M16 melanjutkan M15 dengan memperkenalkan **MCSFS1J**, penyempurnaan filesystem MCSFS1 (superblock, bitmap inode/blok, inode table, root directory, direct block) dengan mekanisme **write-ahead journal** sederhana. Sebelum blok metadata/data kritis ditulis ke lokasi utama (*home location*), salinan blok target ditulis lebih dahulu ke area journal bersama descriptor dan checksum; setelah seluruh payload journal lengkap, kernel menulis *commit record*. Pada mount berikutnya, `m16_journal_recover` memeriksa commit record, descriptor, dan checksum — bila transaksi valid, replay menyalin payload journal ke lokasi utama secara *idempotent*, lalu journal dikosongkan. Bila descriptor journal yang sudah ter-commit ternyata korup, recovery wajib gagal secara terkendali (*fail-closed*) alih-alih menulis ke target yang tidak valid.

Implementasi dilakukan pada `kernel/fs/mcsfs1j/m16_mcsfs_journal.c` (704 baris) dan header publik `kernel/include/mcsos/fs/m16_mcsfs_journal.h`, diuji lewat host unit test (`tests/m16/m16_mcsfs_journal.c`, symlink ke source kernel) yang mencakup siklus format–fsck–write–read normal, skenario **crash setelah commit record tetapi sebelum home-location write** (replay berhasil memulihkan data), serta skenario **negatif** berupa descriptor journal yang sengaja dikorupsi (`M16_E_CORRUPT` harus dikembalikan, bukan menerapkan target yang tidak diketahui). Objek freestanding diaudit tanpa undefined symbol (`nm -u` kosong) dan valid sebagai ELF64 REL x86-64 (`readelf -h`). `m16_fs_bringup()` disambungkan ke `kmain.c` setelah `m14_block_bringup()`, dan build kernel penuh M0–M15 beserta pembuatan ISO bootable lewat Limine terverifikasi tidak mengalami regresi; log serial QEMU menunjukkan `[M16] journal: empty` → `[M16] fsck: clean` → `[M16] journal: replayed` → `[M16] fsck: clean after replay` → `[M16] mcsfs1j bringup ok` sebelum kernel melanjutkan ke scheduler M9.

Status akhir: **Siap uji QEMU dan host fault-injection terbatas** (commit akhir: `3a7401c` — implementasi MCSFS1J write-ahead journal dengan crash-consistency recovery, 11 files changed, 6130 insertions(+)).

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
secara teknis hasil kerja praktikum yang telah dijalankan sendiri di WSL2 Ubuntu, termasuk
sebagian penulisan/refactor rutin file header dan Makefile lewat skrip Python heredoc yang
dijalankan sendiri di terminal. Seluruh perintah preflight, penulisan implementasi
MCSFS1J, host test, audit objek freestanding, integrasi ke kmain.c, verifikasi regresi
build kernel penuh dan ISO, QEMU smoke test, serta commit dijalankan secara mandiri pada
sesi tanggal 10 Juli 2026 (16:18–16:46 WIB).
```

---

## 3. Tujuan Praktikum

1. Menjelaskan perbedaan clean shutdown, fsck-only recovery, journaling, commit record, checkpoint, replay, dan idempotence
2. Mendesain format journal sederhana (`struct m16_tx`, `struct m16_jrec`) yang memuat descriptor, payload block, target LBA, dan checksum
3. Mengimplementasikan `m16_format`, `m16_mount`, dan `m16_fsck` di atas kontrak `struct m16_blockdev`/`struct m16_super`
4. Mengimplementasikan `m16_journal_recover` yang mereplay transaksi ter-commit secara idempotent sebelum filesystem dipakai
5. Menguji skenario crash setelah commit record tetapi sebelum home-location write, dan memastikan replay memulihkan data dengan benar
6. Menguji skenario descriptor journal yang dikorupsi (`dev.blocks[M16_JOURNAL_START + 1][0] ^= 0x7fu`) agar recovery gagal secara terkendali (`M16_E_CORRUPT`), bukan menulis ke target tidak valid
7. Mengompilasi source menjadi host binary (`m16_host_test`) dan objek freestanding x86_64 (`m16_mcsfs_journal.o`) tanpa undefined symbol
8. Menyambungkan `m16_fs_bringup()` ke `kmain.c` setelah `m14_block_bringup()` dan memverifikasi urutan boot lewat log serial QEMU
9. Memverifikasi tidak ada regresi pada build kernel penuh M0–M15 dan pembuatan ISO bootable

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Menjelaskan state machine journal (`clean` → `journal_payload_only` → `journal_committed` → `replayed` / `corrupt`) | Bagian 6.2 dan 9.5 laporan ini |
| Mendesain format journal (descriptor + payload + checksum + target LBA) | Header `kernel/include/mcsos/fs/m16_mcsfs_journal.h` |
| Mengimplementasikan replay journal saat mount, sebelum filesystem dipakai | Fungsi `m16_journal_recover` dipanggil eksplisit di `m16_fs_bringup()` (`kmain.c`) |
| Menguji skenario crash setelah commit record | `tests/m16/m16_mcsfs_journal.c`, skenario "write crash transaction until commit record" + "journal replay after committed crash" |
| Menguji skenario descriptor journal korup, recovery fail-closed | Skenario "corrupt descriptor rejected" → `M16_E_CORRUPT` |
| Mengaudit objek freestanding tanpa undefined symbol | `evidence/m16/nm_undefined.txt` (kosong), `readelf_header.txt` (ELF64 REL x86-64) |
| Memverifikasi non-regresi build kernel penuh dan ISO | `make`, grep simbol kunci, `make iso` |
| Menjelaskan batas readiness: siap uji QEMU, belum siap produksi | Bagian 20 (Readiness Review) |

---

## 5. Peta Milestone MCSOS

| Milestone | Fokus | Status dalam laporan |
|---|---|---|
| M5 | IDT, PIC, PIT | [✓] baseline (dipakai ulang) |
| M6 | Physical Memory Manager (PMM) | [✓] baseline (dipakai ulang) |
| M7 | Virtual Memory Manager (VMM) core | [✓] baseline (dipakai ulang) |
| M8 | Kernel heap bootstrap (kmem) | [✓] baseline (dipakai ulang) |
| M9 | Kernel thread scheduler | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M10 | ABI syscall, dispatcher, entry `int 0x80` | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M11 | ELF64 user loader (validasi) | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M12 | Primitif sinkronisasi (spinlock, mutex, lockdep) | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M13 | VFS minimal, FD table, RAMFS, syscall file I/O | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M14 | Block device layer, RAM block driver, buffer cache | [✓] baseline (dipakai ulang, fondasi MCSFS1/MCSFS1J) |
| M15 | MCSFS1 — filesystem persisten minimal | [✓] baseline (dipakai ulang) |
| M16 | MCSFS1J — write-ahead journal, crash consistency, recovery | [✓] selesai praktikum |

Batas cakupan praktikum:

```text
Praktikum ini berfokus pada M16: menambahkan write-ahead journal sederhana di atas
MCSFS1 hasil M15. Model crash yang dijamin terbatas pada transaksi tunggal yang commit
record-nya sudah tertulis; crash sebelum commit record tidak dijanjikan menjadi durable.
Pengujian dilakukan penuh di level host (in-memory block device via array 2D) dan lewat
QEMU smoke test menggunakan m16_fs_bringup() yang dipanggil dari kmain.c dengan filesystem
yang masih host-RAM backed, belum ditautkan ke RAM block driver M14 sungguhan sebagai
backing device fisik. Non-goals mencakup kompatibilitas ext4/JBD2, ordered mode penuh,
multi-transaction concurrency, checkpoint daemon, dan production readiness.
```

---

## 6. Dasar Teori Ringkas

### 6.1 Konsep Sistem Operasi yang Diuji

Praktikum M16 mengimplementasikan:
1. **Write-ahead journaling**: salinan blok target ditulis ke area journal sebelum ditulis ke lokasi utama, mengikuti pola konseptual yang dipakai journaling layer seperti JBD2 pada Linux
2. **Commit record**: penanda bahwa seluruh payload journal untuk satu transaksi sudah lengkap dan aman untuk direplay
3. **Idempotent replay**: proses menyalin ulang payload journal ke lokasi utama yang aman dijalankan berulang kali tanpa merusak data, penting karena recovery bisa terpotong lagi oleh crash kedua
4. **Fail-closed recovery**: bila descriptor/checksum journal tidak valid, recovery harus berhenti dan melaporkan error, bukan menerka atau memaksakan penerapan pada target yang tidak diketahui

### 6.2 State Machine Journal

| State | Deskripsi | Transisi |
|---|---|---|
| `clean` | Journal kosong, tidak ada transaksi tertunda | Ditulis kembali setelah `format` atau setelah replay sukses |
| `journal_payload_only` | Descriptor + payload sudah ditulis, commit record belum ditulis | Bila crash di sini, transaksi **tidak dijamin durable** — recovery mengabaikannya |
| `journal_committed` | Commit record sudah ditulis, home-location belum tentu selesai | Bila crash di sini, recovery **wajib** mereplay transaksi ini |
| `replayed` | Payload journal sudah disalin ke home location, journal dikosongkan | Kembali ke `clean` |
| `corrupt` | Checksum/descriptor/target LBA tidak valid | Recovery gagal dengan `M16_E_CORRUPT` (fail-closed), filesystem tidak dipakai sebelum diperbaiki |

### 6.3 Konsep Desain yang Relevan

| Konsep | Relevansi pada praktikum | Bukti/verifikasi |
|---|---|---|
| Commit record sebagai garis batas durability | Hanya transaksi yang commit record-nya sudah tertulis yang dijamin direplay | Skenario "write crash transaction until commit record" → `m16_journal_recover` → `M16_E_OK`, data terbaca kembali |
| Checksum descriptor journal | Mendeteksi korupsi pada metadata journal, bukan hanya payload | Skenario "corrupt descriptor rejected": byte descriptor di-XOR (`^= 0x7fu`) → `m16_journal_recover` → `M16_E_CORRUPT` |
| Fsck tetap dijalankan setelah replay | Journal mempercepat recovery, fsck tetap wajib mendeteksi korupsi metadata lain (bitmap mismatch, dirent invalid) | `m16_fsck` dipanggil setelah `m16_journal_recover` pada seluruh skenario host test dan pada `m16_fs_bringup()` |
| Journal terpisah dari data area | Target LBA journal (`M16_JOURNAL_START`) tidak tumpang tindih dengan superblock/bitmap/inode table/root dir/data area | `struct m16_super` menyimpan `journal_start`, `journal_blocks` terpisah dari `data_start_lba` |

### 6.4 Konsep Implementasi Freestanding

| Aspek | Keputusan praktikum |
|---|---|
| Bahasa | C17 freestanding untuk `kernel/fs/mcsfs1j/m16_mcsfs_journal.c`; C17 hosted untuk host test |
| Runtime | Tanpa hosted libc pada build freestanding |
| ABI | x86_64 System V, `-mcmodel=kernel`, `-mno-red-zone` |
| Compiler flags kritis | `--target=x86_64-unknown-none-elf` (kernel penuh) / `x86_64-elf` (target triple test), `-ffreestanding`, `-fno-builtin`, `-fno-stack-protector`, `-fno-pic`, `-mno-mmx -mno-sse -mno-sse2` |
| Abstraksi device | `struct m16_blockdev` dengan array `blocks[M16_MAX_BLOCKS][M16_BLOCK_SIZE]` dan field `fail_after` untuk fault injection, memungkinkan host test disimulasikan tanpa driver fisik |
| Kompatibilitas ukuran | `_Static_assert(sizeof(struct m16_super) == M16_BLOCK_SIZE, ...)`, `_Static_assert(sizeof(struct m16_inode) == 128u, ...)` memastikan layout on-disk sesuai kontrak satu blok/128 byte |

---

## 7. Lingkungan Praktikum

### 7.1 Host dan Target

| Komponen | Nilai |
|---|---|
| Host OS | Windows 11 x64 |
| Lingkungan build | WSL 2 Ubuntu 26.04 LTS "resolute" (`suryana@MSI`) |
| Kernel WSL | Linux MSI 6.6.114.1-microsoft-standard-WSL2 |
| Target ISA | x86_64 |
| Target triple | `x86_64-unknown-none-elf` (kernel penuh) / `x86_64-elf` (Makefile test M16) |
| Emulator | QEMU system-x86_64 versi 10.2.1 |
| Bootloader | Limine (BIOS ISO hybrid, via `xorriso`) |
| Build system | GNU Make 4.4.1 |
| Bahasa utama | C17 (freestanding untuk kernel/filesystem, hosted untuk host test) |

### 7.2 Toolchain yang Digunakan

```text
clang       : Ubuntu clang version 21.1.8 (6ubuntu1), target default x86_64-pc-linux-gnu
GNU nm      : GNU Binutils for Ubuntu 2.46
GNU readelf : GNU Binutils for Ubuntu 2.46
GNU objdump : GNU Binutils for Ubuntu 2.46
sha256sum   : uutils coreutils 0.8.0
make        : GNU Make 4.4.1
QEMU        : QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1)
git         : version 2.53.0
git parent (baseline sebelum M16) : 0352e6a (M15: add MCSFS1 minimal persistent filesystem)
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 161800.png` (halaman 1 PDF `Screenshot_M16_712_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-10 161800.png`

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | ~/src/mcsos |
| Filesystem Linux WSL | Ya |
| Branch | praktikum-m16-journal-recovery |
| Commit hash akhir | 3a7401c |
| Commit parent (baseline sebelum M16) | 0352e6a (M15: add MCSFS1 minimal persistent filesystem) |

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 161930.png` (halaman 3 PDF `Screenshot_M16_712_.pdf`) — `git log --oneline`, `git checkout -b praktikum-m16-journal-recovery`, `git status`

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori Relevan M16

```
mcsos/
├── kernel/
│   ├── fs/
│   │   └── mcsfs1j/
│   │       └── m16_mcsfs_journal.c        <-- baru M16 (704 baris)
│   ├── include/
│   │   └── mcsos/
│   │       └── fs/
│   │           └── m16_mcsfs_journal.h    <-- baru M16 (header publik)
│   └── core/
│       └── kmain.c                        <-- diubah M16 (tambah m16_fs_bringup())
├── tests/
│   └── m16/
│       ├── Makefile                       <-- baru M16 (host/freestanding/audit/clean)
│       ├── m16_mcsfs_journal.c             <-- symlink -> ../../kernel/fs/mcsfs1j/m16_mcsfs_journal.c
│       └── m16_host_test                  <-- binary host test (tidak ikut staged, lihat .gitignore)
├── scripts/
│   └── m16_preflight.sh                   <-- baru M16
├── evidence/
│   └── m16/
│       ├── nm_undefined.txt               <-- audit undefined symbol (kosong, 0 byte)
│       ├── readelf_header.txt             <-- audit ELF header (952 byte)
│       ├── objdump_disasm.txt             <-- disassembly objek (273303 byte)
│       ├── sha256sum.txt                  <-- hash objek freestanding (86 byte)
│       └── qemu_serial.log                <-- log boot QEMU dengan m16_fs_bringup aktif
├── logs/
│   └── m16/
│       ├── kernel_build_wired.log
│       └── qemu_serial_wired.log
├── build/
│   ├── kernel.elf, kernel.map, kernel.disasm.txt, kernel.syms.txt
│   ├── m16/
│   │   └── m16_mcsfs_journal.o            <-- objek freestanding (29888 byte)
│   └── mcsos.iso                          <-- ISO bootable (4360192 byte)
└── Makefile                                <-- tidak diubah untuk M16 (section m16-* memakai Makefile lokal di tests/m16)
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan | Risiko |
|---|---|---|---|
| kernel/fs/mcsfs1j/m16_mcsfs_journal.c | Baru | Implementasi write-ahead journal: format, mount, fsck, journal_recover, write_file/write_file_ex, read_file (704 baris) | Sedang – logic descriptor/checksum/replay/fail-closed |
| kernel/include/mcsos/fs/m16_mcsfs_journal.h | Baru | Kontrak tipe (`m16_blockdev`, `m16_super`, `m16_tx`, `m16_inode`, `m16_dirent`) dan kode status | Rendah – deklarasi murni |
| kernel/core/kmain.c | Diubah | Menambahkan `m16_fs_bringup()` yang memanggil format/mount, demo write/read, `m16_journal_recover` eksplisit, `m16_fsck`, dipanggil setelah `m14_block_bringup()` | Sedang – menyentuh urutan boot, diverifikasi lewat log serial |
| tests/m16/Makefile | Baru | Target `host`, `freestanding`, `audit`, `clean` untuk MCSFS1J | Rendah |
| tests/m16/m16_mcsfs_journal.c | Baru (symlink) | Menautkan source kernel ke direktori test tanpa duplikasi kode | Rendah |
| scripts/m16_preflight.sh | Baru | Script pemeriksaan otomatis sebelum mulai M16 (git status, versi toolchain) | Rendah |

Total commit `3a7401c` (implementasi MCSFS1J write-ahead journal dengan crash-consistency recovery): **11 files changed, 6130 insertions(+)**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162000.png` (halaman 4 PDF `Screenshot_M16_712_.pdf`) — grep milestone marker M0–M15 pada `kernel`
- File: `Screenshot 2026-07-10 162100.png` (halaman 5 PDF `Screenshot_M16_712_.pdf`) — daftar seluruh source `kernel/**` sebelum M16 ditambahkan

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

MCSFS1 hasil M15 belum memiliki:
1. Mekanisme yang menjamin konsistensi metadata bila sistem berhenti di tengah pembaruan beberapa blok (bitmap sudah berubah, inode belum; dirent menunjuk inode belum lengkap; blok data dialokasikan tapi tidak terjangkau)
2. Cara mempercepat recovery setelah crash pada transaksi yang sudah "hampir selesai" tanpa menjalankan fsck penuh dari nol
3. Cara membedakan transaksi yang aman direplay (sudah commit) dari transaksi yang belum aman (baru payload, belum commit)

### 9.2 Keputusan Desain

| Keputusan | Alternatif | Alasan | Konsekuensi |
|---|---|---|---|
| Write-ahead journal minimal (descriptor + payload + commit record + checksum) | Ordered mode / full journal ala ext4 | Cukup untuk membuktikan siklus commit → replay → fail-closed bekerja, jauh lebih sederhana diaudit | Tidak ada delayed allocation, checkpoint daemon, atau multi-transaction concurrency |
| Journal area terpisah dari data area (`journal_start`, `journal_blocks` pada superblock) | Journal dicampur di data area | Menyederhanakan validasi target LBA saat replay dan saat fsck | Kapasitas journal tetap (`M16_JOURNAL_MAX_RECORDS`), belum elastis |
| Recovery dipanggil eksplisit sebelum filesystem dipakai (`m16_journal_recover` sebelum operasi file lain) | Recovery lazy saat akses pertama | Mengikuti pola mount-time replay filesystem jurnal nyata, lebih mudah diverifikasi lewat host test dan log QEMU | Menambah satu tahap eksplisit pada `m16_fs_bringup()` |
| Fail-closed saat descriptor journal korup (`M16_E_CORRUPT`, bukan menerapkan target tak diketahui) | Best-effort replay (abaikan record rusak, lanjutkan) | Mencegah penulisan ke LBA yang tidak tervalidasi, konsisten dengan threat model M16 | Filesystem yang journal-nya korup tidak dapat dipakai sampai diperbaiki manual |
| Fault injection eksplisit (`stop_after_commit_record`, XOR byte descriptor) pada host test | Hanya menguji jalur happy-path | Membuktikan replay dan fail-closed benar-benar bekerja pada crash nyata, bukan asumsi | Menambah dua skenario uji khusus pada host test |

### 9.3 Arsitektur Ringkas

```
[m16_blockdev]  blocks[M16_MAX_BLOCKS][M16_BLOCK_SIZE], total_blocks, writes, fail_after
                --> antarmuka block device simulasi (array 2D) untuk host test

[m16_format(dev)]          --> inisialisasi superblock, bitmap, inode table, root dir, journal kosong
[m16_mount(dev,sb)]        --> baca superblock ke struct m16_super
[m16_journal_recover(dev)] --> baca commit record -> validasi descriptor & checksum -> replay payload ke home location -> kosongkan journal
[m16_write_file(dev,...)]  --> tulis payload+descriptor ke journal -> commit record -> replay ke home location -> flush
[m16_write_file_ex(dev,...,stop_after_commit_record)] --> versi uji: berhenti tepat setelah commit record untuk simulasi crash
[m16_read_file(dev,...)]   --> baca data dari home location (inode + direct block)
[m16_fsck(dev)]            --> validasi superblock, root dir, bitmap, inode, direct block (dipanggil setelah replay)
```

### 9.4 Kontrak Antarmuka

| Antarmuka | Pemanggil | Penerima | Precondition | Postcondition | Error path |
|---|---|---|---|---|---|
| `m16_format(dev)` | Setup awal / host test / `m16_fs_bringup` | m16_mcsfs_journal.c | `dev` valid | Superblock, bitmap, journal kosong tertulis | `M16_E_IO` |
| `m16_journal_recover(dev)` | Sebelum operasi file lain (mount-time) | m16_mcsfs_journal.c | Journal mungkin berisi transaksi ter-commit atau kosong | Transaksi ter-commit direplay ke home location; journal kosong bila sudah bersih | `M16_E_CORRUPT` bila descriptor/checksum tidak valid |
| `m16_write_file_ex(dev, name, data, size, stop_after_commit_record)` | Host test (simulasi crash) | m16_mcsfs_journal.c | File belum ada / valid untuk ditulis | Bila `stop_after_commit_record=1`: berhenti setelah commit record, home-location belum tertulis | `M16_E_NOSPC`, `M16_E_TOOLONG` |
| `m16_read_file(dev, name, out, cap, &out_size)` | Pemanggil level atas / `m16_fs_bringup` | m16_mcsfs_journal.c | File ada di home location | `out_size` terisi, data tersalin ke `out` | `M16_E_NOENT` |
| `m16_fsck(dev)` | Setelah replay / sebagai alat diagnosis | m16_mcsfs_journal.c | `dev` terhubung ke media yang diduga MCSFS1J | Mengembalikan `M16_E_OK` bila konsisten | `M16_E_CORRUPT` |

### 9.5 Invariants

1. Payload dan descriptor journal harus tertulis lengkap **sebelum** commit record ditulis (write-ahead)
2. Recovery hanya boleh mereplay transaksi yang commit record-nya valid; transaksi yang baru sampai `journal_payload_only` tidak direplay
3. Replay bersifat idempotent: menjalankan `m16_journal_recover` dua kali berturut-turut tidak boleh merusak data yang sudah direplay
4. Bila descriptor/checksum journal tidak valid pada transaksi yang ter-commit, recovery mengembalikan `M16_E_CORRUPT` dan **tidak** menulis ke target mana pun (fail-closed)
5. `m16_fsck` tetap wajib dijalankan setelah replay untuk mendeteksi kelas korupsi lain (bitmap mismatch, dirent invalid) yang tidak tercakup oleh journal

---

## 10. Langkah Kerja Implementasi

### Langkah 1 — Preflight: Verifikasi Toolchain dan Baseline M15

Maksud: Memastikan lingkungan siap dan commit baseline M15 (`0352e6a`) tersedia sebelum mulai M16.

```bash
uname -a
lsb_release -a || cat /etc/os-release
clang --version
make --version
qemu-system-x86_64 --version
nm --version | head -n 1
readelf --version | head -n 1
objdump --version | head -n 1
sha256sum --version
git --version
```

Output kunci menunjukkan Ubuntu 26.04 LTS "resolute" pada WSL2, `Ubuntu clang version 21.1.8 (6ubuntu1)`, `GNU Make 4.4.1`, `QEMU emulator version 10.2.1`, binutils 2.46, dan `git version 2.53.0`. `git log --oneline` mengonfirmasi commit teratas `0352e6a (HEAD -> praktikum-m15-mcsfs1) M15: add MCSFS1 minimal persistent filesystem`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 161800.png` (halaman 1 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 2 — Meninjau Struktur Repository Sebelum M16

Maksud: Meninjau seluruh direktori `build/`, `evidence/`, `kernel/`, `logs/`, `scripts/`, `tests/` yang sudah ada agar penambahan struktur M16 konsisten dengan pola milestone sebelumnya.

```bash
ls -la
```

Output menunjukkan direktori `evidence/M12`, `evidence/M13`, `evidence/m16` (belum ada saat ini), `kernel/fs/mcsfs1j` (baru dibuat), `kernel/include/mcsos/kernel`, `logs/m16` (baru dibuat), `tests/host`, `tests/m11`, `tests/m15`, `tests/m16` (baru dibuat), `tests/toolchain`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 161900.png` (halaman 2 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 3 — Membuat Branch dan Direktori Kerja M16

Maksud: Membuat branch kerja `praktikum-m16-journal-recovery` dan menyiapkan struktur direktori `kernel/fs/mcsfs1j`, `tests/m16`, `scripts`, `build/m16`, `logs/m16`, `evidence/m16`.

```bash
cd ~/src/mcsos
mkdir -p kernel/fs/mcsfs1j tests/m16 scripts build/m16 logs/m16 evidence/m16
git checkout -b praktikum-m16-journal-recovery
git status
```

Output:
```text
Switched to a new branch 'praktikum-m16-journal-recovery'
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 161930.png` (halaman 3 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 4 — Audit Referensi Milestone Sebelumnya (M0–M15)

Maksud: Meninjau seluruh referensi `mcsfs` dan penanda milestone (`== M0: struktur repo ==` s.d. `== M15: MCSFS1 persistent FS ==`) di source kernel yang sudah ada agar implementasi M16 konsisten dengan pola penamaan dan lokasi milestone sebelumnya.

```bash
grep -R "mcsfs" -n kernel | head -n 5
```

Output menampilkan penanda milestone `M0` s.d. `M15` (idt/pic/pit baseline, scheduler/thread M9, locking primitives M12, VFS/file descriptor M13, block device/buffer cache M14, MCSFS1 persistent FS M15) beserta lokasi baris pada `kernel/core/kmain.c`, `kernel/core/panic.c`, `kernel/block/ramblk.c`, dan lain-lain.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162000.png` (halaman 4 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 5 — Meninjau Seluruh Source Kernel Sebelum Penambahan M16

Maksud: Mengambil daftar lengkap `kernel/**` (arch, block, core, include, lib, mm, sync, user, vfs) sebagai baseline sebelum file M16 ditambahkan, untuk memudahkan verifikasi non-regresi pada Langkah 15/16.

```bash
git log --oneline -1
```

Output menunjukkan commit `0352e6a` dan daftar lengkap subsystem probe: `kernel/arch/x86_64/{context_switch.S,idt.c,isr.S,pic.c,pit.c}`, `kernel/block/{bcache.c,block.c,ramblk.c}`, `kernel/core/{kmain.c,log.c,panic.c,pmm.c,sched.c,serial.c,syscall.c,trap.c,vmm.c,vmm_arch.c}`, `kernel/include/mcsos/kernel/*.h`, `kernel/lib/memory.c`, `kernel/mm/kmem.c`, `kernel/sync/{lockdep.c,mutex.c,spinlock.c}`, `kernel/user/m11_elf_loader.c`, `kernel/vfs/{fd.c,ramfs.c,sys_vfs.c}`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162100.png` (halaman 5 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 6 — Menulis Header `kernel/include/mcsos/fs/m16_mcsfs_journal.h`

Maksud: Mendefinisikan kode status, kontrak `struct m16_blockdev` (device simulasi array 2D), `struct m16_super` (satu blok penuh, `_Static_assert`-ed), `struct m16_tx`/`struct m16_jrec` (record journal), `struct m16_inode` (128 byte, `_Static_assert`-ed), `struct m16_dirent`, dan deklarasi fungsi utama.

Isi header (ringkas):
```c
#define M16_E_IO      -2
#define M16_E_NOSPC   -3
#define M16_E_EXISTS  -4
#define M16_E_NOENT   -5
#define M16_E_CORRUPT -6
#define M16_E_TOOLONG -7

struct m16_blockdev {
    uint8_t blocks[M16_MAX_BLOCKS][M16_BLOCK_SIZE];
    uint32_t total_blocks;
    uint64_t writes;
    int fail_after; /* negative disables fault injection */
};

struct m16_super {
    uint64_t magic;
    uint32_t version;
    uint32_t block_size;
    uint32_t total_blocks;
    uint32_t journal_start;
    uint32_t journal_blocks;
    uint32_t inode_bitmap_lba;
    uint32_t block_bitmap_lba;
    uint32_t inode_table_lba;
    uint32_t inode_table_blocks;
    uint32_t root_dir_lba;
    uint32_t data_start_lba;
    uint32_t clean_generation;
    uint32_t reserved[114];
};

void m16_dev_init(struct m16_blockdev *dev);
int  m16_format(struct m16_blockdev *dev);
int  m16_mount(struct m16_blockdev *dev, struct m16_super *sb);
int  m16_journal_recover(struct m16_blockdev *dev);
int  m16_write_file(struct m16_blockdev *dev, const char *name, const uint8_t *data, uint32_t size);
int  m16_write_file_ex(struct m16_blockdev *dev, const char *name, const uint8_t *data, uint32_t size, int stop_after_commit_record);
int  m16_read_file(struct m16_blockdev *dev, const char *name, uint8_t *out, uint32_t out_cap, uint32_t *out_size);
int  m16_fsck(struct m16_blockdev *dev);
```

`_Static_assert(sizeof(struct m16_super) == M16_BLOCK_SIZE, "m16_super must occupy one block");`
`_Static_assert(sizeof(struct m16_inode) == 128u, "m16_inode must be 128 bytes");`

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 163600.png` (halaman 21 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 163630.png` (halaman 22 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 7 — Implementasi `m16_journal_recover` dan `m16_fsck` (`m16_mcsfs_journal.c`)

Maksud: Mengimplementasikan pembacaan commit record, validasi descriptor & checksum, replay payload ke home location secara idempotent, serta fsck berlapis (superblock → root dir → dirent → inode → direct block) yang dijalankan setelah replay.

Cuplikan header source:
```c
/*
 * MCSOS M16 - MCSFS1J crash-consistency teaching journal
 * Target: host unit test and x86_64-elf freestanding object.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include <mcsos/fs/m16_mcsfs_journal.h>

struct m16_inode {
    uint32_t used;
    uint32_t kind; /* 1=file, 2=dir */
    uint32_t size;
    uint32_t direct[M16_DIRECT_BLOCKS];
    uint32_t reserved[25];
};
```

Verifikasi jumlah baris: `wc -l kernel/fs/mcsfs1j/m16_mcsfs_journal.c` → **704 baris** (setelah penambahan skenario fault-injection kedua pada Langkah 8); versi awal sebelum penambahan tercatat **653 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 163600.png` (halaman 21 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 8 — Menulis Host Unit Test (`tests/m16/m16_mcsfs_journal.c`) Termasuk Fault Injection

Maksud: Menguji siklus format → fsck → write → read normal, skenario **crash setelah commit record sebelum home-location write**, dan skenario **descriptor journal korup** (fail-closed).

Cuplikan `int main(void)`:
```c
int main(void) {
    int fails = 0;
    struct m16_blockdev dev;
    ...
    m16_dev_init(&dev);
    fails += m16_expect(m16_format(&dev) == M16_E_OK, "format");
    fails += m16_expect(m16_fsck(&dev) == M16_E_OK, "fsck after format");
    fails += m16_expect(m16_write_file(&dev, "hello.txt", hello, sizeof(hello)) == M16_E_OK, "write hello");
    fails += m16_expect(m16_read_file(&dev, "hello.txt", out, sizeof(out), &out_size) == M16_E_OK, "read hello");
    fails += m16_expect(out_size == sizeof(hello), "hello size");
    fails += m16_expect(out[0] == 'h' && out[8] == '6', "hello content");
    fails += m16_expect(m16_fsck(&dev) == M16_E_OK, "fsck after hello");

    /* Simulate power loss after the second transaction commit record but before home-location writes. */
    fails += m16_expect(m16_write_file_ex(&dev, "crash.txt", crashy, (uint32_t)sizeof(crashy), 1) == M16_E_OK,
                         "write crash transaction until commit record");
    fails += m16_expect(m16_journal_recover(&dev) == M16_E_OK, "journal replay after committed crash");
    fails += m16_expect(m16_read_file(&dev, "crash.txt", out, sizeof(out), &out_size) == M16_E_OK, "read crash after replay");
    fails += m16_expect(out_size == sizeof(crashy), "crash size after replay");
    fails += m16_expect(out[0] == 'c' && out[11] == 'y', "crash content after replay");
    fails += m16_expect(m16_fsck(&dev) == M16_E_OK, "fsck after replay");

    /* Corrupt committed journal descriptor: recovery must fail closed instead of applying unknown target. */
    m16_dev_init(&dev);
    fails += m16_expect(m16_format(&dev) == M16_E_OK, "format for corrupt test");
    fails += m16_expect(m16_write_file_ex(&dev, "bad.txt", crashy, (uint32_t)sizeof(crashy), 1) == M16_E_OK, "commit bad transaction");
    dev.blocks[M16_JOURNAL_START + 1u][0] ^= 0x7fu;
    fails += m16_expect(m16_journal_recover(&dev) == M16_E_CORRUPT, "corrupt descriptor rejected");

    if (fails == 0) { printf("M16 host tests PASS\n"); }
    return fails == 0 ? 0 : 1;
}
```

Verifikasi jumlah baris file lengkap (setelah symlink ke source kernel): `wc -l kernel/fs/mcsfs1j/m16_mcsfs_journal.c` → **704 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162300.png` (halaman 6 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 162330.png` (halaman 7 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 9 — Membuat `tests/m16/Makefile`

Maksud: Menyediakan target `host`, `freestanding`, `audit`, dan `clean` mengikuti pola Makefile milestone sebelumnya, dengan artefak audit diarahkan ke direktori kerja `tests/m16/`.

```make
CLANG ?= clang
TARGET_TRIPLE ?= x86_64-elf
CFLAGS_COMMON := -std=c17 -Wall -Wextra -Werror -O2
HOST_BIN := m16_host_test
FREESTANDING_OBJ := m16_mcsfs_journal.o

.PHONY: all host freestanding audit clean
all: host freestanding audit

host: $(HOST_BIN)
	./$(HOST_BIN)

$(HOST_BIN): m16_mcsfs_journal.c
	$(CLANG) $(CFLAGS_COMMON) -DMCSOS_M16_HOST_TEST $< -o $@

freestanding: $(FREESTANDING_OBJ)

$(FREESTANDING_OBJ): m16_mcsfs_journal.c
	$(CLANG) $(CFLAGS_COMMON) -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -mno-red-zone -target $(TARGET_TRIPLE) -c $< -o $@

audit: $(FREESTANDING_OBJ)
	nm -u $(FREESTANDING_OBJ) > nm_undefined.txt
	readelf -h $(FREESTANDING_OBJ) > readelf_header.txt
	objdump -dr $(FREESTANDING_OBJ) > objdump_disasm.txt
	sha256sum $(FREESTANDING_OBJ) > sha256sum.txt
	test ! -s nm_undefined.txt
	grep -q 'ELF64' readelf_header.txt
	grep -q 'Advanced Micro Devices X86-64' readelf_header.txt

clean:
	rm -f $(HOST_BIN) $(FREESTANDING_OBJ) nm_undefined.txt readelf_header.txt objdump_disasm.txt sha256sum.txt
```

Setelah dibuat, source kernel ditautkan ke direktori test lewat symlink agar tidak ada duplikasi kode:
```bash
ln -sf ../../kernel/fs/mcsfs1j/m16_mcsfs_journal.c tests/m16/m16_mcsfs_journal.c
ls -la tests/m16/
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162400.png` (halaman 8 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 162430.png` (halaman 9 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 10 — Menjalankan `make clean host` dan `make clean all` (Iterasi Pertama)

```bash
cd tests/m16
make clean host
cd ../..
make clean all
```

Output kunci:
```text
clang -std=c17 -Wall -Wextra -Werror -O2 -DMCSOS_M16_HOST_TEST m16_mcsfs_journal.c -o m16_host_test
./m16_host_test
M16 host tests PASS
```

Iterasi kedua (`make clean all`) menambahkan salinan artefak ke `build/m16/` dan `evidence/m16/`, lalu mengulang kompilasi freestanding dan audit.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162500.png` (halaman 10 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 11 — Audit Objek Freestanding: `nm -u`, `readelf -h`, `sha256sum`

```bash
echo "=== nm undefined (harus kosong) ==="
cat evidence/m16/nm_undefined.txt; echo "(end, kosong = OK)"
```

Output kunci:
```text
=== readelf header ===
ELF Header:
  Magic:   7f 45 4c 46 02 01 01 00 00 00 00 00 00 00 00 00
  Class:                             ELF64
  Data:                              2's complement, little endian
  OS/ABI:                            UNIX - System V
  Type:                              REL (Relocatable file)
  Machine:                           Advanced Micro Devices X86-64
  Number of section headers:         10

=== sha256sum ===
92158bc74bdf23c0a693dd3d7d11dd89926b83ef11f6975c09cea6def374fd6b  m16_mcsfs_journal.o

=== nm undefined (harus kosong) ===
(end, kosong = OK)
```

`ls -la build/m16/ evidence/m16/` menunjukkan `m16_mcsfs_journal.o` berukuran **29888 byte**, `nm_undefined.txt` **0 byte**, `objdump_disasm.txt` **273303 byte**, `readelf_header.txt` **952 byte**, `sha256sum.txt` **86 byte**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162600.png` (halaman 11 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 12 — Menjalankan Ulang `make` di Direktori `tests/m16` dan Verifikasi Git Status

```bash
cd tests/m16
make clean host   # rm -f, clang compile, ./m16_host_test -> M16 host tests PASS
make clean all     # kompilasi freestanding + nm -u + readelf -h + objdump -dr + test !-s + grep -q ELF64/Advanced Micro Devices X86-64
git status --short
```

Output `git status --short` pada tahap ini menampilkan file baru yang belum di-*stage*: `evidence/m16/`, `kernel/fs/`, `scripts/m16_preflight.sh`, `tests/m16/`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162630.png` (halaman 12 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 13 — Memastikan ISO Bootable Sebelumnya Masih Ada (Baseline Sebelum Rebuild)

```bash
cd ~/src/mcsos
find . -iname "*.iso" -maxdepth 3
ls -la build/
```

Output menunjukkan `./build/mcsos.iso` sudah ada dari sesi sebelumnya, beserta `kernel.disasm.txt`, `kernel.elf`, `kernel.map`, `kernel.readelf.header.txt`, `kernel.readelf.programs.txt`, `kernel.syms.txt`, `m6_qemu.log`, dan direktori `m16/`, `normal/`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162700.png` (halaman 13 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 14 — QEMU Smoke Test Awal (Sebelum `m16_fs_bringup` Disambungkan)

Maksud: Menjalankan ISO lama (belum memuat M16) sebagai baseline log serial sebelum integrasi, untuk perbandingan pada Langkah 19.

Output log serial kunci: `[MCSOS:M6] pmm: smoke test PASS`, `[MCSOS:M7] vmm: core initialized`, `[MCSOS:M8] kmem: heap initialized`, `[M9] scheduler initialized`, `[M10] syscall smoke done`, `[M11] user image plan ready`, `[M12] sync selftest passed`, `[M13] vfs/fd/ramfs selftest passed`, `[M14] ramblk read/write selftest passed`, diikuti `[M9] thread A tick` / `[M9] thread B tick` berulang, lalu QEMU keluar (`[1]+ Done`). Log ini **belum** memuat baris `[M16]` karena `m16_fs_bringup()` belum dipanggil dari `kmain.c` pada tahap ini.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162800.png` (halaman 14 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 15 — Meninjau `kmain.c`: Titik Penyisipan `m16_fs_bringup()`

Maksud: Meninjau urutan bring-up yang sudah ada (`vmm_space_init` → `m8_heap_bootstrap` → `mcsos_scheduler_init`/`thread_prepare` A/B/`sched_enqueue` → `m10_syscall_bringup` → `m11_run_boot_smoke` → `m12_sync_selftest` → `m13_vfs_bringup` → `m14_block_bringup` → `mcsos_sched_yield` → `cpu_sti` → idle loop) untuk menentukan lokasi pemanggilan `m16_fs_bringup()` yang tepat, yaitu **setelah** `m14_block_bringup()` dan **sebelum** `mcsos_sched_yield(&g_sched)`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 162900.png` (halaman 15 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 16 — Meninjau Header dan Deklarasi `kmain.c` (Kontrak Panic/Include)

Maksud: Memastikan header yang dibutuhkan (`mcsos/kernel/log.h`, `panic.h`, `pmm.h`, `vmm.h`, `version.h`, `kmem.h`, `kernel/sched.h`, `kernel/syscall.h`, `user/m11_elf_loader.h`, `mcs_sync.h`, `mcs_vfs.h`, `mcsos/block.h`) sudah tersedia sebelum menambahkan include `mcsos/fs/m16_mcsfs_journal.h`, dan meninjau makro `KERNEL_PANIC`/`KERNEL_ASSERT` yang dipakai `m16_fs_bringup()` untuk menghentikan boot bila demo write/read/journal_recover/fsck gagal.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 163000.png` (halaman 16 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 17 — Meninjau `mcsos/block.h` dan Include Path Makefile Utama

Maksud: Meninjau kontrak `struct mcsos_bcache_t` dan fungsi block layer M14 (`mcsos_blk_register/get/count/read/write/flush`, `mcsos_ramblk_init`, `mcsos_bcache_init/read/write/flush_all`) sebagai referensi bahwa MCSFS1J pada tahap ini **belum** memakai block device fisik M14, melainkan tetap host-RAM backed, serta memverifikasi include path (`-Ikernel/include -Ikernel/arch/x86_64/include -Iinclude`) pada Makefile utama sudah konsisten di seluruh target build (baris 27, 34, 174, 197, 228, 262).

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 163030.png` (halaman 17 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 18 — Meninjau Daftar Object Kernel dan `version.h`

Maksud: Memastikan pola `$(patsubst %.c,...)` pada Makefile utama otomatis mencakup file baru `kernel/fs/mcsfs1j/m16_mcsfs_journal.c` tanpa perlu menambah baris manual, serta meninjau `kernel/include/mcsos/kernel/version.h` (`MCSOS_VERSION "260502"`, `MCSOS_MILESTONE "M6"`, `MCSOS_BUILD_PROFILE "teaching-qemu-x86_64"`) sebagai metadata versi kernel yang dipakai.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 163200.png` (halaman 18 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 19 — Meninjau `COMMON_CFLAGS`/`COMMON_ASFLAGS` dan Menjalankan Build Kernel Penuh

```bash
make
```

Flag kompilasi kunci: `--target=x86_64-unknown-none-elf -std=c17 -ffreestanding -fno-builtin -fno-stack-protector -fno-stack-check -fno-pic -fno-pie -fno-lto -m64 -march=x86-64 -mabi=sysv -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel -Wall -Wextra -Werror -Ikernel/arch/x86_64/include -Ikernel/include -Iinclude`.

Output menunjukkan `kernel/fs/mcsfs1j/m16_mcsfs_journal.c` berhasil dikompilasi menjadi `build/normal/kernel/fs/mcsfs1j/m16_mcsfs_journal.o` bersama seluruh unit lama (`lib/memory.c`, `mm/kmem.c`, `sync/{lockdep,mutex,spinlock}.c`, `user/m11_elf_loader.c`, `vfs/{fd,ramfs,sys_vfs}.c`, `arch/x86_64/{context_switch.S,isr.S}`), lalu di-link lewat `ld.lld -nostdlib -static -z max-page-size=0x1000 -T linker.ld` menjadi `build/kernel.elf`, dengan `build/kernel.elf` memuat `build/normal/kernel/fs/mcsfs1j/m16_mcsfs_journal.o` pada daftar objek link.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 163300.png` (halaman 19 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 163330.png` (halaman 20 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 20 — Menyusun Ulang Header Lengkap dan Implementasi via Skrip Python Heredoc

Maksud: Menyisipkan/menyusun ulang bagian tertentu file `m16_mcsfs_journal.h` dan `m16_mcsfs_journal.c` (mis. penambahan `struct m16_tx`, `_Static_assert`, dan struktur `m16_inode`/`m16_dirent`) memakai skrip Python heredoc singkat (`content = content[:start_idx] + replacement + content[end_idx:]`) yang dijalankan sendiri di terminal WSL, kemudian memverifikasi hasil lewat `wc -l` dan `head -n 20`.

Output verifikasi: `OK, refactored kernel/fs/mcsfs1j/m16_mcsfs_journal.c`, `653 kernel/fs/mcsfs1j/m16_mcsfs_journal.c` (sebelum penambahan fault-injection kedua pada Langkah 8, menjadi 704 baris setelahnya).

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 163600.png` (halaman 21 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 163630.png` (halaman 22 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 21 — Memperbaiki Include Path `tests/m16/Makefile` dan Mengulang Host Test

Maksud: Menambahkan include path `-I../../kernel/include -I../../include` pada `CFLAGS_COMMON` di `tests/m16/Makefile` lewat `sed -i` agar header `mcsos/fs/m16_mcsfs_journal.h` dapat ditemukan dari direktori `tests/m16/`, lalu mengulang `make clean host`.

```bash
sed -i 's|CFLAGS_COMMON := -std=c17 -Wall -Wextra -Werror -O2|CFLAGS_COMMON := -std=c17 -Wall -Wextra -Werror -O2 -I../../kernel/include -I../../include|' tests/m16/Makefile
cd tests/m16
make clean host
```

Output:
```text
clang -std=c17 -Wall -Wextra -Werror -O2 -I../../kernel/include -I../../include -DMCSOS_M16_HOST_TEST m16_mcsfs_journal.c -o m16_host_test
./m16_host_test
M16 host tests PASS
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 164000.png` (halaman 23 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 164030.png` (halaman 24 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 22 — Menyisipkan `m16_fs_bringup()` ke `kmain.c` via Skrip Python Heredoc

Maksud: Menyisipkan fungsi `m16_fs_bringup()` (format → mount demo → tulis `m16_demo.txt` → baca ulang & verifikasi konten → panggil `m16_journal_recover` secara eksplisit sebagai simulasi mount-time replay → `m16_fsck` → log status) dan memanggilnya dari titik yang ditentukan pada Langkah 15.

Cuplikan isi fungsi:
```c
/* Re-run recovery explicitly to demonstrate the mount-time replay path,
 * mirroring m16_journal_recover being exercised before the filesystem
 * is exposed to VFS (see panduan Langkah 7 / GDB breakpoint guidance). */
if (m16_journal_recover(&g_m16_dev) != M16_E_OK) {
    KERNEL_PANIC("M16: explicit journal_recover failed", 0);
}
log_writeln("[M16] journal: replayed");

if (m16_fsck(&g_m16_dev) != M16_E_OK) {
    KERNEL_PANIC("M16: fsck failed after replay", 0);
}
log_writeln("[M16] fsck: clean after replay");
log_writeln("[M16] mcsfs1j bringup ok (host-RAM backed, not yet wired to M14 block device)");
```

Verifikasi penyisipan:
```bash
grep -n "m16_fs_bringup\|m14_block_bringup" kernel/core/kmain.c
```

Output:
```text
276:static void m16_fs_bringup(void) {
328:static void m14_block_bringup(void) {
489:    m14_block_bringup();
```

(Baris pemanggilan `m16_fs_bringup();` berada tepat setelah baris pemanggilan `m14_block_bringup();`, konsisten dengan urutan log serial pada Langkah 24.)

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 164200.png` (halaman 25 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 23 — Rebuild Kernel Penuh dan Audit ELF Setelah Integrasi

```bash
make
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

Output: `=== exit status: 0 ===` — seluruh `grep -q` lolos, membuktikan simbol kunci M5/M9/M10 masih ada di kernel hasil build setelah `m16_fs_bringup()` ditambahkan.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 164200.png` (halaman 25 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 164230.png` (halaman 26 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 24 — Verifikasi Target ISO pada Makefile dan Pembuatan ISO Bootable

```bash
cd ~/src/mcsos
ls -la build/*.iso 2>/dev/null
grep -n "\.iso\|iso:" Makefile | head -20
```

Output:
```text
127:ISO      := $(BUILD_DIR)/mcsos.iso
131:iso: $(KERNEL)
```

```bash
make iso 2>&1 | tee -a logs/m16/kernel_build_wired.log
```

Output kunci:
```text
cp build/kernel.elf iso_root/boot/kernel.elf
xorriso -as mkisofs -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
  --efi-boot boot/limine/limine-uefi-cd.bin --efi-boot-part --efi-boot-image --protective-msdos-label \
  iso_root -o build/mcsos.iso
ISO image produced: 2129 sectors
third_party/limine/limine bios-install build/mcsos.iso
Limine BIOS stages installed successfully.
ISO ready: build/mcsos.iso
-rw-r--r-- 1 suryana suryana 4360192 Jul 10 16:44 build/mcsos.iso
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 164300.png` (halaman 27 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 164400.png` (halaman 28 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 25 — QEMU Smoke Test Akhir (Dengan `m16_fs_bringup` Aktif)

```bash
qemu-system-x86_64 -machine q35 -m 512M -serial file:logs/m16/qemu_serial_wired.log \
  -display none -no-reboot -no-shutdown -cdrom build/mcsos.iso
```

Output log serial kunci (urutan penuh):
```text
[MCSOS:M6] pmm: smoke test PASS
[MCSOS:M7] vmm: core initialized
[MCSOS:M8] kmem: heap initialized
[M9] scheduler initialized
[M10] syscall smoke done
[M11] user image plan ready
[M12] sync selftest passed
[M13] vfs/fd/ramfs selftest passed
[M14] block layer initialized
[M14] ramblk read/write selftest passed
[M16] journal: empty
[M16] fsck: clean
[M16] journal: replayed
[M16] fsck: clean after replay
[M16] mcsfs1j bringup ok (host-RAM backed, not yet wired to M14 block device)
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
[1]+ Done   qemu-system-x86_64 ... -serial file:logs/m16/qemu_serial_wired.log -display none -no-reboot -no-shutdown -cdrom build/mcsos.iso
```

Kernel tidak panik dan boot berlanjut normal ke scheduler M9 setelah `m16_fs_bringup()` selesai — membuktikan integrasi format/demo-write/demo-read/`m16_journal_recover`/`m16_fsck` berhasil dijalankan end-to-end di dalam QEMU, meskipun filesystem masih host-RAM backed (belum ditautkan ke RAM block driver M14 sungguhan).

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 164430.png` (halaman 29 PDF `Screenshot_M16_712_.pdf`)

---

### Langkah 26 — Menyalin Evidence, Staging, dan Commit Akhir

```bash
cd ~/src/mcsos
cp logs/m16/qemu_serial_wired.log evidence/m16/qemu_serial.log
git add kernel/fs/mcsfs1j/m16_mcsfs_journal.c \
        kernel/include/mcsos/fs/m16_mcsfs_journal.h \
        kernel/core/kmain.c \
        tests/m16/Makefile \
        tests/m16/m16_mcsfs_journal.c \
        scripts/m16_preflight.sh \
        evidence/m16/ \
        logs/m16/
git status --short
```

Verifikasi binary host test **tidak** ikut ter-*stage* (sesuai `.gitignore`: `*.o`, `*.log`, dengan pengecualian eksplisit `!evidence/**/*.log` untuk evidence laporan):
```bash
cat .gitignore | grep -i "log\|\.o$\|host_test"
git status --short | grep m16_host_test
```
Output: `?? tests/m16/m16_host_test` (untracked, tidak masuk commit — sesuai kebijakan hanya source dan evidence log/map yang wajib disimpan).

Commit akhir:
```bash
git commit -m "M16: implement MCSFS1J write-ahead journal with crash-consistency recovery

- Add kernel/fs/mcsfs1j/m16_mcsfs_journal.c: write-ahead journal filesystem
  with commit record, descriptor+payload journaling, checksum validation,
  idempotent replay, and fail-closed corrupt-journal handling.
- Add kernel/include/mcsos/fs/m16_mcsfs_journal.h: public API/types shared
  between kernel and host test build.
- Wire m16_fs_bringup() into kmain.c after m14_block_bringup(): format,
  mount, write/read demo file, explicit journal_recover, fsck again.
  Verified end-to-end in QEMU serial log (no panic, boot continues to M9).
- Add tests/m16/Makefile: host unit test target + x86_64-elf freestanding
  object + nm/readelf/objdump/sha256sum audit.
  Host unit test PASS: format, fsck, write/read, crash-after-commit replay,
  corrupt descriptor rejected (fail-closed).
- Freestanding object audit PASS: nm -u empty, ELF64 x86_64 relocatable.
- Evidence stored in evidence/m16/ (nm/readelf/objdump/sha256sum/qemu_serial.log).

Status: siap uji QEMU dan host fault-injection terbatas, belum siap
produksi/storage nyata (M16 RAM-backed, belum ditautkan ke block device M14)."
git log --oneline -3
```

Output:
```text
[praktikum-m16-journal-recovery 3a7401c] M16: implement MCSFS1J write-ahead journal with crash-consistency recovery
 11 files changed, 6130 insertions(+)
3a7401c (HEAD -> praktikum-m16-journal-recovery) M16: implement MCSFS1J write-ahead journal with crash-consistency recovery
0352e6a (praktikum-m15-mcsfs1) M15: add MCSFS1 minimal persistent filesystem
ed41fc1 (praktikum-m14-block-device) M14: sertakan log evidence preflight, build, dan QEMU smoke test
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 164500.png` (halaman 30 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 164600.png` (halaman 31 PDF `Screenshot_M16_712_.pdf`)
- File: `Screenshot 2026-07-10 164630.png` (halaman 32 PDF `Screenshot_M16_712_.pdf`)

---

## 11. Verifikasi Checklist Penyelesaian M16

| No. | Item | Status | Bukti |
|---|---|---|---|
| 1 | Repository dibangun dari clean checkout (`make clean all` exit 0) | [✓] | Langkah 10, 12 |
| 2 | `m16_preflight.sh` berjalan | [✓] | Langkah 1, 3 |
| 3 | `make -C tests/m16 clean all` lulus | [✓] | Langkah 10, 12, 21 |
| 4 | `M16 host tests PASS` | [✓] | Langkah 8, 10, 21 |
| 5 | `nm_undefined.txt` kosong | [✓] | Langkah 11 |
| 6 | `readelf` ELF64 x86-64 | [✓] | Langkah 11 |
| 7 | `objdump_disasm.txt` & `sha256sum.txt` tersimpan | [✓] | Langkah 11 |
| 8 | Menjelaskan state machine journal | [✓] | Bagian 6.2 |
| 9 | Menjelaskan crash sebelum commit record tidak wajib durable | [✓] | Bagian 6.2, 9.5 |
| 10 | Menjelaskan mengapa recovery fail-closed | [✓] | Bagian 6.3, 9.2, 9.5 |
| 11 | QEMU smoke test dijalankan (dua kali: baseline & wired) | [✓] | Langkah 14, 25 |
| 12 | Semua perubahan Git dikomit (`3a7401c`) | [✓] | Langkah 26 |

---

## 12. Hasil Pengujian

### 12.1 Host Unit Test (`m16_host_test`)

```text
M16 host tests PASS
```

Skenario yang tercakup:
1. `format` / `fsck after format` — inisialisasi bersih lulus
2. `write hello` / `read hello` / `hello size` / `hello content` — siklus normal tanpa crash
3. `fsck after hello` — filesystem tetap konsisten setelah operasi normal
4. `write crash transaction until commit record` — simulasi *power loss* tepat setelah commit record ditulis, sebelum home-location write
5. `journal replay after committed crash` — `m16_journal_recover` mengembalikan `M16_E_OK`
6. `read crash after replay` / `crash size after replay` / `crash content after replay` — data yang "hilang" akibat simulasi crash berhasil dipulihkan lewat replay
7. `fsck after replay` — filesystem tetap konsisten pasca-recovery
8. `commit bad transaction` + korupsi byte descriptor (`dev.blocks[M16_JOURNAL_START+1][0] ^= 0x7fu`) → `corrupt descriptor rejected`: `m16_journal_recover` mengembalikan `M16_E_CORRUPT` (fail-closed, bukan menerapkan target tidak valid)

### 12.2 Audit Objek Freestanding

```text
nm -u m16_mcsfs_journal.o        -> (kosong, tidak ada undefined symbol)
readelf -h m16_mcsfs_journal.o   -> Class: ELF64, Type: REL, Machine: Advanced Micro Devices X86-64
sha256sum m16_mcsfs_journal.o    -> 92158bc74bdf23c0a693dd3d7d11dd89926b83ef11f6975c09cea6def374fd6b
```

### 12.3 Verifikasi Non-Regresi Build Kernel, ISO, dan QEMU

```text
make        -> build/kernel.elf berhasil dibuat, m16_mcsfs_journal.o ikut ter-link
grep -q ...  -> seluruh pemeriksaan simbol (ELF64, Machine, kmain, x86_64_idt_init,
                x86_64_trap_dispatch, iretq, lidt) lolos (exit status: 0)
make iso    -> ISO ready: build/mcsos.iso (4360192 byte), Limine BIOS stages installed successfully
QEMU        -> [M16] journal: empty -> fsck: clean -> journal: replayed -> fsck: clean after replay
               -> mcsfs1j bringup ok; boot berlanjut normal ke scheduler M9, tidak ada panic
```

---

## 13. Analisis Hasil

| Aspek | Hasil | Interpretasi |
|---|---|---|
| Crash setelah commit record | `m16_journal_recover` mengembalikan `M16_E_OK`, data terbaca kembali sesuai isi asli | Write-ahead journal bekerja sesuai kontrak: transaksi yang commit record-nya sudah tertulis dijamin dapat direplay |
| Descriptor journal korup pada transaksi ter-commit | `m16_journal_recover` mengembalikan `M16_E_CORRUPT`, bukan sukses semu | Recovery bersifat fail-closed — tidak menulis ke target yang tidak tervalidasi |
| Fsck setelah replay | `M16_E_OK` pada seluruh skenario replay sukses | Journal dan fsck saling melengkapi: journal mempercepat recovery, fsck tetap memverifikasi konsistensi metadata menyeluruh |
| Integrasi `m16_fs_bringup()` ke `kmain.c` | Boot QEMU tidak panik, log `[M16]` lengkap muncul sebelum scheduler M9 berjalan | `m16_fs_bringup()` berhasil dipanggil pada urutan yang tepat (setelah `m14_block_bringup()`) tanpa mengganggu boot sequence |
| Objek freestanding | `nm -u` kosong, `readelf -h` menunjukkan ELF64 REL x86-64 | Implementasi MCSFS1J sepenuhnya berdiri sendiri secara freestanding, siap diaudit lebih lanjut |
| Regresi kernel M0-M15 | `make`, grep simbol kunci, `make iso` seluruhnya lolos | Penambahan MCSFS1J tidak mengganggu build/link/boot pipeline yang sudah ada |

---

## 14. Perbandingan dengan Target Rencana

| Rencana Awal | Realisasi | Keterangan |
|---|---|---|
| Write-ahead journal dengan commit record dan checksum | Tercapai | `m16_write_file_ex`/`m16_journal_recover` diuji lewat host test |
| Replay idempotent pada mount | Tercapai | Dipanggil eksplisit di `m16_fs_bringup()`, diverifikasi lewat QEMU log |
| Fail-closed pada descriptor journal korup | Tercapai | Skenario "corrupt descriptor rejected" → `M16_E_CORRUPT` |
| Fsck tetap dijalankan setelah replay | Tercapai | Seluruh skenario host test dan `m16_fs_bringup()` memanggil `m16_fsck` setelah recovery |
| Audit objek freestanding tanpa undefined symbol | Tercapai | `nm -u` kosong, `readelf -h` ELF64 REL x86-64 |
| Regresi kernel penuh & ISO tetap aman | Tercapai | `make`, grep simbol kunci, `make iso` seluruhnya lolos |
| Integrasi ke RAM block driver M14 sungguhan sebagai backing device fisik | Belum | MCSFS1J pada `m16_fs_bringup()` masih host-RAM backed; adapter ke `mcsos_ramblk_init`/`mcsos_bcache_*` direncanakan pada milestone lanjutan |
| Multi-transaction concurrency / lock eksternal M12 | Belum | Di luar cakupan M16, dicatat sebagai non-goal |

---

## 15. Debugging dan Mitigasi Risiko

### 15.1 Isu 1 — Header Tidak Ditemukan Saat Kompilasi Host Test dari `tests/m16/`

Setelah `tests/m16/Makefile` dibuat, kompilasi awal `make clean host` gagal menemukan `mcsos/fs/m16_mcsfs_journal.h` karena include path hanya relatif terhadap direktori `tests/m16/`. Diperbaiki dengan `sed -i` menambahkan `-I../../kernel/include -I../../include` pada `CFLAGS_COMMON`, kemudian diverifikasi ulang lewat `make clean host` yang menghasilkan `M16 host tests PASS` (Langkah 21).

### 15.2 Isu 2 — Menentukan Titik Penyisipan `m16_fs_bringup()` yang Tepat pada `kmain.c`

Sebelum menyisipkan `m16_fs_bringup()`, dilakukan tinjauan eksplisit terhadap urutan bring-up M9–M14 yang sudah ada (Langkah 15) untuk memastikan filesystem journal diinisialisasi **setelah** block layer M14 siap (`m14_block_bringup()`) dan **sebelum** scheduler mulai menjalankan thread demo (`mcsos_sched_yield`), sehingga log `[M16]` konsisten muncul sebelum `[M9] thread A/B tick` pada log serial QEMU (Langkah 25).

### 15.3 Isu 3 — Belum Ada Integrasi ke Block Device Fisik M14

MCSFS1J pada tahap M16 diuji sepenuhnya lewat `struct m16_blockdev` (simulasi array 2D) baik di host test maupun di dalam `m16_fs_bringup()` pada kernel, sedangkan RAM block driver sungguhan dari M14 (`mcsos_ramblk_init`, `mcsos_bcache_*`) belum disambungkan sebagai backing device. Risiko ini dicatat secara eksplisit sebagai batasan (Bagian 19) dan direncanakan sebagai pekerjaan integrasi pada milestone lanjutan.

---

## 16. Refleksi Pembelajaran

Praktikum M16 memperkuat pemahaman tentang **crash consistency** sebagai masalah yang berbeda dari sekadar "menulis data ke disk". Journal mengajarkan bahwa ketertiban penulisan (*ordering*) — payload dan descriptor sebelum commit record, commit record sebelum home-location write — jauh lebih penting daripada kecepatan penulisan itu sendiri, karena hanya urutan yang benar yang memungkinkan recovery membedakan transaksi yang aman direplay dari yang tidak. Skenario **fail-closed** pada descriptor journal yang korup juga mengajarkan prinsip keamanan penting: ketika sistem tidak yakin apakah suatu data aman diterapkan, pilihan yang benar adalah menolak dan melaporkan error, bukan menebak atau memaksakan penerapan pada target yang tidak tervalidasi — sebuah prinsip yang sama relevannya di luar konteks filesystem, misalnya pada validasi input dan penanganan data korup secara umum.

---

## 17. Kontribusi Individu

Seluruh pekerjaan M16 (preflight, desain header/state journal, implementasi `m16_format/mount/journal_recover/write_file/write_file_ex/read_file/fsck`, host test termasuk dua skenario fault injection, audit objek freestanding, integrasi `m16_fs_bringup()` ke `kmain.c`, verifikasi regresi build kernel & ISO, QEMU smoke test, dan commit) dikerjakan secara individu oleh Suryana (25832074001) sesuai catatan pada Bagian 1.

---

## 18. Waktu Pengerjaan

| Tahap | Perkiraan waktu (WIB, 10 Juli 2026) |
|---|---|
| Preflight & verifikasi toolchain/baseline M15 | 16:18 – 16:19 |
| Peninjauan struktur repo, branch, direktori kerja M16 | 16:19 |
| Audit referensi milestone M0–M15 dan source kernel | 16:20 – 16:21 |
| Penulisan host test awal termasuk skenario fault injection | 16:23 |
| Pembuatan `tests/m16/Makefile` dan symlink source | 16:24 |
| Iterasi `make clean host`/`make clean all` pertama | 16:25 |
| Audit objek freestanding (`nm`/`readelf`/`sha256sum`) | 16:26 |
| Verifikasi baseline ISO lama & QEMU smoke test awal | 16:27 – 16:28 |
| Peninjauan `kmain.c`, `block.h`, include path Makefile utama | 16:29 – 16:32 |
| Build kernel penuh dengan objek M16 ter-link | 16:33 |
| Penyusunan ulang header/implementasi via skrip Python | 16:36 |
| Perbaikan include path `tests/m16/Makefile` | 16:40 |
| Penyisipan `m16_fs_bringup()` ke `kmain.c` & rebuild + audit ELF | 16:42 |
| Verifikasi target ISO & `make iso` | 16:43 – 16:44 |
| QEMU smoke test akhir (dengan `m16_fs_bringup` aktif) | 16:44 |
| Staging, verifikasi `.gitignore`, commit akhir (`3a7401c`) | 16:45 – 16:46 |

---

## 19. Risiko dan Batasan yang Diketahui Sejak Awal

1. MCSFS1J pada `m16_fs_bringup()` masih host-RAM backed, belum ditautkan ke RAM block driver M14 sungguhan sebagai backing device fisik
2. Model crash yang dijamin terbatas pada transaksi tunggal yang commit record-nya sudah tertulis; crash sebelum commit record tidak dijanjikan menjadi durable
3. Belum ada multi-transaction concurrency; locking eksternal dari M12 diperlukan bila filesystem dipakai bersama scheduler/thread M9 secara paralel, dan belum diuji pada tahap ini
4. Kapasitas journal tetap (`M16_JOURNAL_MAX_RECORDS`), belum elastis/checkpoint daemon
5. Belum ada dukungan ordered mode penuh, delayed allocation, atau kompatibilitas ext4/JBD2

---

## 20. Readiness Review

| Status | Pilihan |
|---|---|
| Siap uji host (unit test) | [✓] |
| Siap host fault-injection terbatas | [✓] |
| Siap audit objek freestanding | [✓] |
| Siap uji QEMU (boot tidak panik, log `[M16]` lengkap) | [✓] |
| Siap produksi / storage nyata | [ ] (belum, lihat Bagian 19) |

Alasan readiness:
```text
Berdasarkan bukti host unit test yang lulus penuh (format/fsck/write/read normal, crash setelah
commit record dengan replay berhasil, dan descriptor journal korup yang ditolak secara fail-closed),
audit objek freestanding tanpa undefined symbol dengan ELF header valid (ELF64/REL/x86-64), integrasi
m16_fs_bringup() ke kmain.c yang terverifikasi tidak menyebabkan panic pada QEMU (log [M16] lengkap
sebelum scheduler M9 berjalan), serta verifikasi non-regresi lewat build kernel penuh dan pembuatan
ISO bootable, praktikum M16 layak disebut "siap uji QEMU dan host fault-injection terbatas". Batasan
eksplisit yang perlu dicatat: filesystem masih host-RAM backed, model crash terbatas pada transaksi
tunggal ter-commit, dan belum ada bukti multi-transaction concurrency maupun storage fisik nyata.
```

Known issues:
| No. | Issue | Dampak | Target perbaikan |
|---|---|---|---|
| 1 | MCSFS1J belum ditautkan ke RAM block driver M14 sungguhan | Belum ada bukti durability di atas storage fisik nyata | Adapter `m16_blockdev` -> `mcsos_ramblk`/`mcsos_bcache` pada milestone lanjutan |
| 2 | Belum ada multi-transaction concurrency / locking eksternal M12 | Risiko race condition bila dipakai bersama scheduler paralel | Uji stress dengan lock M12 pada milestone lanjutan |
| 3 | Kapasitas journal tetap (`M16_JOURNAL_MAX_RECORDS`) | Transaksi besar/berturut-turut dapat melampaui kapasitas journal | Evaluasi checkpoint daemon/journal elastis bila diperlukan |

---

## 21. Ringkasan Artefak dan Evidence

| Artefak | Path | Isi/Kegunaan |
|---|---|---|
| Script preflight | `scripts/m16_preflight.sh` | Cek git status, versi toolchain sebelum mulai M16 |
| Header MCSFS1J | `kernel/include/mcsos/fs/m16_mcsfs_journal.h` | Kontrak tipe (`m16_blockdev`, `m16_super`, `m16_tx`, `m16_inode`, `m16_dirent`) & kode status |
| Implementasi MCSFS1J | `kernel/fs/mcsfs1j/m16_mcsfs_journal.c` | 704 baris: format/mount/journal_recover/write_file/write_file_ex/read_file/fsck |
| Host test | `tests/m16/m16_mcsfs_journal.c` (symlink) | Seluruh skenario uji termasuk dua fault injection |
| Binary host test | `tests/m16/m16_host_test` | Hasil kompilasi host test (tidak ikut commit, sesuai `.gitignore`) |
| Objek freestanding | `build/m16/m16_mcsfs_journal.o` | 29888 byte, hasil kompilasi freestanding untuk audit |
| Audit undefined symbol | `evidence/m16/nm_undefined.txt` | Kosong/0 byte (tidak ada undefined symbol) |
| Audit ELF header | `evidence/m16/readelf_header.txt` | 952 byte, ELF64/REL/Advanced Micro Devices X86-64 |
| Disassembly | `evidence/m16/objdump_disasm.txt` | 273303 byte, hasil `objdump -dr` objek MCSFS1J |
| Hash artefak | `evidence/m16/sha256sum.txt` | 86 byte, `92158bc7...` untuk `m16_mcsfs_journal.o` |
| Log QEMU (wired) | `evidence/m16/qemu_serial.log`, `logs/m16/qemu_serial_wired.log` | Log serial boot dengan `m16_fs_bringup()` aktif |
| Log build kernel | `logs/m16/kernel_build_wired.log` | Log `make iso` lengkap |
| ISO bootable | `build/mcsos.iso` | 4360192 byte, hasil `make iso` via Limine |
| Info toolchain | Bagian 7.2 laporan ini | Versi clang/binutils/make/QEMU/git |

---

## 22. Kesimpulan

### 22.1 Yang Berhasil
- Kontrak MCSFS1J (`m16_blockdev`, `m16_super`, `m16_tx`, kode status) berhasil didefinisikan dengan `_Static_assert` untuk memastikan layout satu blok/128 byte
- `m16_format/mount/journal_recover/write_file/write_file_ex/read_file/fsck` berhasil diimplementasikan dan diuji lewat host test (704 baris implementasi)
- Replay journal berhasil memulihkan data pada skenario crash setelah commit record, dan berhasil menolak secara fail-closed pada skenario descriptor journal korup
- `m16_fs_bringup()` berhasil disambungkan ke `kmain.c` setelah `m14_block_bringup()` dan diverifikasi tidak menyebabkan panic pada QEMU
- Objek freestanding berhasil diaudit tanpa undefined symbol dan valid sebagai ELF64 REL
- Build kernel penuh M0-M15 dan pembuatan ISO bootable terverifikasi tidak mengalami regresi meskipun struktur M16 ditambahkan

### 22.2 Yang Belum Berhasil
- MCSFS1J belum ditautkan ke RAM block driver M14 sungguhan sebagai backing device fisik (masih host-RAM backed)
- Belum ada pengujian multi-transaction concurrency dengan locking eksternal M12
- Kapasitas journal masih tetap, belum ada checkpoint daemon/journal elastis

### 22.3 Rencana Perbaikan
1. Menyambungkan `m16_blockdev` ke RAM block driver M14 sungguhan (`mcsos_ramblk_init`/`mcsos_bcache_*`) sebagai backing device fisik
2. Menguji MCSFS1J bersama scheduler M9 dan locking M12 dalam skenario akses paralel
3. Mengevaluasi kebutuhan checkpoint daemon/journal elastis bila transaksi besar/berturut-turut diperlukan pada milestone lanjutan

---

## 23. Lampiran

### Lampiran A — Commit Log

```text
3a7401c (HEAD -> praktikum-m16-journal-recovery) M16: implement MCSFS1J write-ahead journal with crash-consistency recovery
0352e6a (praktikum-m15-mcsfs1) M15: add MCSFS1 minimal persistent filesystem
ed41fc1 (praktikum-m14-block-device) M14: sertakan log evidence preflight, build, dan QEMU smoke test
5e730c5 M14: block device layer, RAM block driver, buffer cache minimal + kernel integration
37aaa12 (praktikum-m13-vfs-ramfs) M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher
```

### Lampiran B — Kode Status MCSFS1J

```c
#define M16_E_IO      -2
#define M16_E_NOSPC   -3
#define M16_E_EXISTS  -4
#define M16_E_NOENT   -5
#define M16_E_CORRUPT -6
#define M16_E_TOOLONG -7
```

### Lampiran C — Hasil Host Test Lengkap

```text
M16 host tests PASS
```

(mencakup `format`, `fsck after format`, `write hello`, `read hello`, `hello size`, `hello content`,
`fsck after hello`, `write crash transaction until commit record`, `journal replay after committed crash`,
`read crash after replay`, `crash size after replay`, `crash content after replay`, `fsck after replay`,
`commit bad transaction`, `corrupt descriptor rejected` sebagaimana dirinci pada Bagian 10 Langkah 8 dan Bagian 12.1)

### Lampiran D — Hash SHA-256 Artefak Akhir

```text
92158bc74bdf23c0a693dd3d7d11dd89926b83ef11f6975c09cea6def374fd6b  m16_mcsfs_journal.o
```

---

## 24. Daftar Referensi

[1] The Linux Kernel Documentation, "The Linux Journalling API," accessed May 2026. [Online]. Available: https://www.kernel.org/doc/html/v5.17/filesystems/journalling.html

[2] The Linux Kernel Documentation, "3.6. Journal (jbd2)," accessed May 2026. [Online]. Available: https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html

[3] The Linux Kernel Documentation, "Ext4 Data Mode," accessed May 2026. [Online]. Available: https://www.kernel.org/doc/html/v4.19/filesystems/ext4/ext4.html

[4] QEMU Project, "GDB usage," QEMU System Emulation Documentation, accessed May 2026. [Online]. Available: https://www.qemu.org/docs/master/system/gdb.html

[5] LLVM Project, "Clang command line argument reference," accessed May 2026. [Online]. Available: https://clang.llvm.org/docs/ClangCommandLineReference.html

[6] Free Software Foundation, "GNU Binutils," accessed May 2026. [Online]. Available: https://www.gnu.org/software/binutils/binutils.html

[7] Free Software Foundation, "GNU make," GNU Make Manual, accessed May 2026. [Online]. Available: https://www.gnu.org/software/make/manual/make.html

---

## 25. Checklist Final

| Checklist | Status |
|---|---|
| Semua placeholder diganti | Ya |
| Metadata lengkap | Ya |
| Commit dicatat | Ya |
| Build dan test dapat dijalankan ulang | Ya |
| Log dilampirkan | Ya |
| Artefak diberi hash | Ya |
| Desain dan failure modes dijelaskan | Ya |
| Readiness review tidak berlebihan | Ya |
| Laporan Markdown | Ya |
| State machine journal & fail-closed dijelaskan | Ya |
| Evidence collection terdokumentasi | Ya |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap uji QEMU dan host fault-injection terbatas**

Ringkasan:
Praktikum M16 berhasil membangun MCSFS1J, penyempurnaan MCSFS1 hasil M15 dengan write-ahead
journal sederhana: commit record, descriptor+payload journaling, checksum, replay idempotent,
dan recovery fail-closed. Seluruh lapisan diuji lewat host unit test yang mencakup siklus
format/fsck/write/read normal, simulasi crash setelah commit record (replay berhasil memulihkan
data), dan simulasi descriptor journal korup (recovery ditolak secara fail-closed, `M16_E_CORRUPT`).
`m16_fs_bringup()` berhasil disambungkan ke `kmain.c` setelah `m14_block_bringup()` dan diverifikasi
tidak menyebabkan panic pada QEMU — log serial menunjukkan `[M16] journal: empty` hingga
`[M16] mcsfs1j bringup ok` sebelum scheduler M9 berjalan. Objek freestanding diaudit tanpa undefined
symbol dan valid sebagai ELF64 REL, sementara build kernel penuh M0-M15 dan pembuatan ISO bootable
lewat Limine terverifikasi tidak mengalami regresi. Commit akhir tercatat pada hash `3a7401c`
("M16: implement MCSFS1J write-ahead journal with crash-consistency recovery", 11 files changed,
6130 insertions) dengan batasan implementasi yang dicantumkan secara eksplisit: filesystem masih
host-RAM backed dan belum ditautkan ke RAM block driver M14 sungguhan, model crash terbatas pada
transaksi tunggal yang sudah commit, dan belum ada pengujian multi-transaction concurrency —
seluruhnya direncanakan sebagai pekerjaan milestone lanjutan.

---

**Nama:** Suryana
**NIM:** 25832074001

---

## Catatan Penting Mengenai Nama File Screenshot

Nama file screenshot pada laporan ini (misalnya `Screenshot 2026-07-10 161800.png`) disusun
berdasarkan **jam yang terlihat di pojok kanan-bawah taskbar** pada tiap halaman screenshot
di file PDF yang Anda unggah (`Screenshot_M16_712_.pdf`), mengikuti format penamaan yang Anda
contohkan (`Screenshot YYYY-MM-DD HHMMSS.png`). Karena detik tidak selalu terbaca jelas dari
taskbar dan beberapa halaman menunjukkan menit yang sama (indikasi Anda men-scroll cepat
meninjau riwayat terminal, bukan mengetik ulang setiap perintah), detik ditulis sebagai
perkiraan (`00`/`30`) dan nomor halaman PDF dicocokkan berdasarkan urutan tampilan konten
pada dokumen yang diunggah.

Karena saya tidak memiliki akses langsung ke folder `C:\Users\Surya\OneDrive\Pictures\Screenshots\`,
**silakan cocokkan/ganti nomor halaman dan nama file di atas dengan yang sebenarnya tersimpan
di folder tersebut** sebelum laporan ini dikumpulkan, khususnya untuk memastikan detik dan
urutan pastinya sesuai dengan file asli Anda.
