# Laporan Praktikum M15
## MCSFS1 — Filesystem Persisten Minimal Berbasis Block Device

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

Praktikum M15 membangun **MCSFS1**, sebuah filesystem persisten minimal untuk MCSOS yang bekerja di atas lapisan block device (`mcsfs1_blkdev`) hasil M14. MCSFS1 mengimplementasikan superblock, bitmap inode/blok, direktori datar (root-only), inode dengan direct block pointer (maksimum 8 blok × 512 byte = 4096 byte per file), serta operasi `format`, `mount`, `fsck`, `create`, `write`, `read`, dan `unlink`. Seluruh lapisan diuji lewat host unit test yang mencakup skenario baca/tulis normal, batas ukuran file, file hilang, unlink, serta **fault injection** (superblock dikorupsi secara sengaja) untuk memverifikasi bahwa `mcsfs1_fsck` mampu mendeteksi kerusakan data. Objek freestanding diaudit tanpa undefined symbol, dan build kernel penuh (M0–M14) beserta pembuatan ISO bootable diverifikasi tidak mengalami regresi meskipun MCSFS1 belum diintegrasikan ke `kmain.c`.

Status akhir: **Siap demonstrasi praktikum** (satu commit: `0352e6a` — implementasi MCSFS1 minimal beserta seluruh bukti evidence).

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
secara teknis hasil kerja praktikum yang telah dijalankan sendiri di WSL2 Ubuntu. Seluruh
perintah preflight, penulisan header/implementasi MCSFS1, host test, audit objek freestanding,
verifikasi regresi build kernel penuh dan ISO, serta commit dijalankan secara mandiri pada
sesi tanggal 10 Juli 2026.
```

---

## 3. Tujuan Praktikum

1. Mendesain kontrak MCSFS1 (`fs/mcsfs1/mcsfs1.h`): `struct mcsfs1_blkdev`, `struct mcsfs1_mount`, dan kode status (`MCSFS1_ERR_IO`, `MCSFS1_ERR_NOSPC`, `MCSFS1_ERR_EXIST`, `MCSFS1_ERR_NOENT`, `MCSFS1_ERR_NAMETOOLONG`, `MCSFS1_ERR_CORRUPT`, `MCSFS1_ERR_ISDIR`, `MCSFS1_ERR_RANGE`)
2. Mengimplementasikan `mcsfs1_format` dan `mcsfs1_mount` di atas antarmuka block device abstrak (`read/write/flush` per-512-byte block)
3. Mengimplementasikan `mcsfs1_fsck` yang memvalidasi superblock, root directory, bitmap inode/blok, serta konsistensi setiap inode dan direct block sebelum filesystem dianggap sehat
4. Mengimplementasikan `mcsfs1_create`, `mcsfs1_write`, `mcsfs1_read`, dan `mcsfs1_unlink` dengan direktori datar (root-only) dan batas ukuran file 8 direct block × 512 byte
5. Menguji seluruh lapisan lewat host unit test: baca dasar, tulis-baca besar (1400 byte), batas ukuran file (`MCSFS1_ERR_RANGE`), buffer baca terlalu kecil, file hilang, unlink, serta **fault injection korupsi superblock**
6. Memverifikasi objek freestanding (`mcsfs1.o`/`mcsfs1.rel.o`) bebas undefined symbol lewat `nm -u` dan valid sebagai ELF64 REL lewat `readelf -h`
7. Memverifikasi tidak ada regresi pada build kernel penuh M0–M14 dan proses pembuatan ISO bootable, meskipun MCSFS1 pada tahap ini masih berdiri sendiri (belum dipanggil dari `kmain.c`)

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Mendesain kontrak filesystem persisten minimal di atas block device | Header `fs/mcsfs1/mcsfs1.h` |
| Mengimplementasikan format/mount/fsck untuk filesystem berbasis blok | Source `fs/mcsfs1/mcsfs1.c` |
| Mengimplementasikan operasi file dasar (create/write/read/unlink) dengan batas kapasitas eksplisit | Fungsi `mcsfs1_create/write/read/unlink` |
| Menguji integritas filesystem lewat fsck dan fault injection | `tests/m15/test_mcsfs1.c`, skenario `corrupt-super` |
| Menguji filesystem lewat host unit test | `artifacts/m15/host_test.txt` ("M15 host test passed") |
| Mengaudit objek freestanding tanpa undefined symbol | `artifacts/m15/nm_undefined.txt`, `readelf_header.txt` |
| Memverifikasi non-regresi pada build kernel penuh dan pembuatan ISO | `make inspect`, `make iso` |
| Mengelola risiko lewat preflight script dan pencatatan hash artefak | `scripts/m15_preflight.sh`, `artifacts/m15/SHA256SUMS.txt` |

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
| M14 | Block device layer, RAM block driver, buffer cache | [✓] baseline (dipakai ulang, menjadi fondasi MCSFS1) |
| M15 | MCSFS1 — filesystem persisten minimal | [✓] selesai praktikum |

Batas cakupan praktikum:

```text
Praktikum ini berfokus pada M15: membangun filesystem persisten minimal (MCSFS1) di atas
antarmuka block device generik hasil M14. MCSFS1 memakai direktori datar (root-only, tanpa
subdirektori), inode dengan direct block pointer saja (tanpa indirect block), dan ukuran
file dibatasi 8 blok x 512 byte = 4096 byte. Pengujian dilakukan penuh di level host (in-memory
block device simulasi lewat array 2D), sedangkan integrasi MCSFS1 ke kmain.c/boot sequence
serta pemasangan RAM block driver sungguhan dari M14 sebagai backing device belum dilakukan
pada tahap ini dan direncanakan pada milestone lanjutan.
```

---

## 6. Dasar Teori Ringkas

### 6.1 Konsep Sistem Operasi yang Diuji

Praktikum M15 mengimplementasikan:
1. **Filesystem persisten sederhana (mirip FAT/ext-minimal)**: data disimpan di block device 512-byte, bukan hanya di RAM, sehingga secara desain dapat bertahan lintas boot bila backing device fisik tersedia
2. **Superblock**: blok pertama (LBA 0) menyimpan metadata filesystem; korupsi pada blok ini harus terdeteksi oleh fsck
3. **Bitmap inode dan blok**: struktur bit untuk melacak inode dan blok data mana yang sedang dipakai, dicek konsistensinya oleh `mcsfs1_fsck`
4. **Inode dengan direct block pointer**: setiap file memiliki daftar tetap (`direct[8]`) yang menunjuk langsung ke LBA data, pendekatan paling sederhana sebelum indirect/double-indirect block dikenal di filesystem produksi

### 6.2 Konsep Desain yang Relevan

| Konsep | Relevansi pada praktikum | Bukti/verifikasi |
|---|---|---|
| Validasi superblock & root dir pada fsck | `mcsfs1_fsck` menolak filesystem bila `root.mode != MCSFS1_MODE_DIR` atau `root.direct[0] != MCSFS1_ROOT_DIR_LBA` | Uji `corrupt-super`: byte pertama superblock di-XOR, fsck mengembalikan `MCSFS1_ERR_CORRUPT` |
| Validasi silang dirent ↔ inode ↔ bitmap | Setiap entri direktori diverifikasi: `ino` dalam rentang valid, bit di inode-bitmap ter-set, mode `MCSFS1_MODE_FILE` | Loop `for (i < MCSFS1_DIRENT_COUNT)` pada `mcsfs1_fsck` |
| Validasi direct block terhadap rentang data area & block-bitmap | Setiap `inode.direct[j]` harus berada di antara `MCSFS1_DATA_START_LBA` dan `dev->block_count`, serta bit-nya ter-set di block-bitmap | Loop `for (j < needed)` pada `mcsfs1_fsck` |
| Batas ukuran file eksplisit (`MCSFS1_DIRECT_BLOCKS * MCSFS1_BLOCK_SIZE`) | Menolak file yang melebihi kapasitas direct block, baik saat write maupun saat fsck menemukan inode korup | Uji `write-toolarge` (4097 byte) → `MCSFS1_ERR_RANGE` |
| Buffer baca yang lebih kecil dari data | Mencegah *buffer overrun* pembaca dengan mengembalikan error alih-alih memotong data secara diam-diam | Uji `read-small-cap` (cap=8 byte) → `MCSFS1_ERR_RANGE` |
| Flush eksplisit ke block device | Memastikan operasi tulis benar-benar diteruskan ke `dev->flush`, bukan hanya tersimpan di buffer sementara | Uji akhir: `flush_count != 0` (hasil aktual `flush_count=5`) |

### 6.3 Konsep Implementasi Freestanding

| Aspek | Keputusan praktikum |
|---|---|
| Bahasa | C17 freestanding untuk `fs/mcsfs1/mcsfs1.c`; C17 hosted untuk host test |
| Runtime | Tanpa hosted libc pada build freestanding |
| ABI | x86_64 System V, `-mcmodel=kernel`, `-mno-red-zone` |
| Compiler flags kritis | `--target=x86_64-unknown-none-elf`, `-ffreestanding`, `-fno-builtin`, `-fno-stack-protector`, `-fno-stack-check`, `-fno-pic`, `-fno-pie`, `-fno-lto`, `-mno-mmx -mno-sse -mno-sse2` |
| Abstraksi device | `struct mcsfs1_blkdev` dengan pointer fungsi `read/write/flush` per-512-byte block, memungkinkan host test memakai simulasi array 2D tanpa driver fisik |

---

## 7. Lingkungan Praktikum

### 7.1 Host dan Target

| Komponen | Nilai |
|---|---|
| Host OS | Windows 11 x64 |
| Lingkungan build | WSL 2 Ubuntu (`suryana@MSI`) |
| Target ISA | x86_64 |
| Target ABI | x86_64-unknown-none-elf |
| Emulator | QEMU system-x86_64 |
| Bootloader | Limine (BIOS ISO hybrid, via `xorriso`) |
| Build system | Make |
| Bahasa utama | C17 (freestanding untuk kernel/filesystem, hosted untuk host test) |

### 7.2 Toolchain yang Digunakan

```text
clang    : Ubuntu clang version 21.1.8 (6ubuntu1)
GNU ld   : GNU Binutils for Ubuntu 2.46
GNU nm   : GNU Binutils for Ubuntu 2.46
GNU readelf : GNU Binutils for Ubuntu 2.46
GNU objdump : GNU Binutils for Ubuntu 2.46
make     : GNU Make 4.4.1
git parent (baseline sebelum M15) : ed41fc1 (M14: sertakan log evidence preflight, build, dan QEMU smoke test)
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 153900.png` (halaman 1 PDF `Screenshot_M15_694_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-10 153900.png`

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | ~/src/mcsos |
| Filesystem Linux WSL | Ya |
| Branch | praktikum-m15-mcsfs1 |
| Commit hash akhir | 0352e6a |
| Commit parent (baseline sebelum M15) | ed41fc1 (M14: sertakan log evidence preflight, build, dan QEMU smoke test) |

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori Relevan M15

```
mcsos/
├── fs/
│   └── mcsfs1/
│       └── mcsfs1.h                    <-- baru M15
│       └── mcsfs1.c                    <-- baru M15 (654 baris)
├── tests/
│   └── m15/
│       └── test_mcsfs1.c               <-- baru M15 (105 baris, setelah fault injection #2)
├── scripts/
│   └── m15_preflight.sh                <-- baru M15
├── artifacts/
│   └── m15/
│       ├── test_mcsfs1                 <-- binary host test
│       ├── mcsfs1.o, mcsfs1.rel.o      <-- objek freestanding
│       ├── host_test.txt               <-- log host test
│       ├── nm_undefined.txt            <-- audit undefined symbol (kosong)
│       ├── readelf_header.txt          <-- audit ELF header
│       ├── objdump.txt                 <-- disassembly objek
│       ├── preflight.txt               <-- log preflight
│       ├── host_info.txt, tool_versions.txt
│       └── SHA256SUMS.txt              <-- hash seluruh artefak
└── Makefile                            <-- diubah (tambah section m15-*)
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan | Risiko |
|---|---|---|---|
| fs/mcsfs1/mcsfs1.h | Baru | Kontrak tipe block device, mount, dan kode status MCSFS1 | Rendah - deklarasi murni |
| fs/mcsfs1/mcsfs1.c | Baru | Implementasi format/mount/fsck/create/write/read/unlink (654 baris) | Sedang - logic bitmap & validasi inode |
| tests/m15/test_mcsfs1.c | Baru | Host test: baca dasar, tulis-baca besar, batas ukuran, error, fault injection korupsi superblock (105 baris) | Rendah |
| scripts/m15_preflight.sh | Baru | Script pemeriksaan otomatis: git status, versi toolchain, keberadaan artefak milestone sebelumnya | Rendah |
| Makefile | Diubah | Tambah section `m15-clean/m15-host-test/m15-freestanding/m15-audit/m15-all` | Rendah - penambahan target baru, tidak mengubah target lama |

Total commit `0352e6a` (implementasi MCSFS1 minimal): **14 files changed, 2840 insertions(+)**.

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

Kernel hingga M14 belum memiliki:
1. Filesystem yang benar-benar menulis dan membaca data lewat antarmuka block device (M13/RAMFS masih murni in-memory tanpa persistensi)
2. Struktur metadata (superblock, bitmap, inode) yang dapat diverifikasi integritasnya lewat mekanisme fsck
3. Cara memvalidasi bahwa filesystem yang "dimuat" benar-benar konsisten sebelum dipakai (mendeteksi korupsi metadata)

### 9.2 Keputusan Desain

| Keputusan | Alternatif | Alasan | Konsekuensi |
|---|---|---|---|
| Direktori datar (root-only, tanpa subdirektori) | Direktori bertingkat penuh | Cukup untuk membuktikan siklus format/create/write/read/unlink/fsck bekerja di atas block device, lebih sederhana diuji | Semua file berada langsung di bawah root; belum ada namespace bertingkat |
| Inode dengan direct block saja (`direct[8]`, maks 4096 byte/file) | Indirect/double-indirect block seperti ext2 | Cukup untuk membuktikan pemetaan file→blok bekerja, jauh lebih sederhana diaudit fsck-nya | Ukuran file dibatasi keras 4096 byte, `MCSFS1_ERR_RANGE` untuk file lebih besar |
| Abstraksi block device via pointer fungsi (`read/write/flush`) | Akses langsung ke driver RAM block M14 | Memungkinkan host test memakai simulasi array 2D tanpa perlu freestanding runtime penuh | Perlu adapter terpisah untuk menyambungkan ke driver M14 sungguhan pada milestone lanjutan |
| `mcsfs1_fsck` memvalidasi superblock, dirent, inode, dan direct block secara berlapis | Fsck minimal yang hanya cek superblock | Mendeteksi lebih banyak kelas korupsi (dirent menunjuk inode invalid, inode menunjuk blok di luar data area) | Fsck lebih kompleks (bagian terbesar dari 654 baris `mcsfs1.c`) namun lebih andal |
| Fault injection eksplisit (`disk[0][0] ^= 0x55u`) di host test | Hanya menguji jalur happy-path | Membuktikan fsck benar-benar mendeteksi korupsi nyata, bukan asumsi | Menambah satu skenario uji khusus (`corrupt-super`) |

### 9.3 Arsitektur Ringkas

```
[mcsfs1_blkdev]  read(ctx,lba,buf512) / write(ctx,lba,buf512) / flush(ctx)
                 --> antarmuka abstrak 512-byte block, diimplementasikan host test via array 2D

[mcsfs1_format(dev)]      --> inisialisasi superblock, bitmap inode/blok, root directory kosong
[mcsfs1_mount(mnt,dev)]   --> baca superblock, isi struct mcsfs1_mount (dev, block_count, data_start)
[mcsfs1_fsck(dev)]        --> validasi superblock -> root dir -> tiap dirent -> tiap inode -> tiap direct block
[mcsfs1_create(mnt,name)] --> alokasi inode & dirent baru di root
[mcsfs1_write(mnt,name,buf,len)]  --> alokasi/pakai direct block sesuai kebutuhan, tolak jika len > 4096
[mcsfs1_read(mnt,name,buf,cap,&out_len)] --> baca direct block, tolak jika cap < ukuran data
[mcsfs1_unlink(mnt,name)] --> bebaskan inode & blok, hapus dirent
```

### 9.4 Kontrak Antarmuka

| Antarmuka | Pemanggil | Penerima | Precondition | Postcondition | Error path |
|---|---|---|---|---|---|
| `mcsfs1_format(dev)` | Setup awal / host test | mcsfs1.c | `dev` valid, sudah diisi callback read/write/flush | Superblock, bitmap, root dir kosong tertulis ke block device | `MCSFS1_ERR_IO` |
| `mcsfs1_mount(mnt, dev)` | Setelah format atau saat boot | mcsfs1.c | Block device berisi filesystem MCSFS1 valid | `mnt->block_count`, `mnt->data_start` terisi | `MCSFS1_ERR_CORRUPT` bila superblock tidak valid |
| `mcsfs1_fsck(dev)` | Sebelum dipakai / sebagai alat diagnosis | mcsfs1.c | `dev` terhubung ke media yang sudah/diduga berisi MCSFS1 | Mengembalikan `MCSFS1_ERR_OK` bila konsisten | `MCSFS1_ERR_CORRUPT` pada berbagai kelas ketidakkonsistenan |
| `mcsfs1_create(mnt, name)` | Pemanggil level atas | mcsfs1.c | `name` valid, tidak melebihi panjang maksimum, belum ada | Inode & dirent baru dialokasikan | `MCSFS1_ERR_EXIST`, `MCSFS1_ERR_NAMETOOLONG`, `MCSFS1_ERR_NOSPC` |
| `mcsfs1_write(mnt, name, buf, len)` | Pemanggil level atas | mcsfs1.c | File sudah ada (via `create`) | Data tertulis ke direct block, `dev->flush` dipanggil | `MCSFS1_ERR_RANGE` bila `len` > kapasitas direct block |
| `mcsfs1_read(mnt, name, buf, cap, &out_len)` | Pemanggil level atas | mcsfs1.c | File ada | `out_len` diisi, data disalin ke `buf` | `MCSFS1_ERR_NOENT`, `MCSFS1_ERR_RANGE` bila `cap` < ukuran data |
| `mcsfs1_unlink(mnt, name)` | Pemanggil level atas | mcsfs1.c | File ada | Inode & blok dibebaskan, dirent dihapus | `MCSFS1_ERR_NOENT` |

### 9.5 Invariants

1. Setiap inode file valid harus memiliki `mode == MCSFS1_MODE_FILE` dan `size <= MCSFS1_DIRECT_BLOCKS * MCSFS1_BLOCK_SIZE` (4096 byte); pelanggaran selalu terdeteksi sebagai `MCSFS1_ERR_CORRUPT` oleh fsck
2. Setiap LBA pada `inode.direct[j]` yang dipakai harus berada pada rentang `[MCSFS1_DATA_START_LBA, dev->block_count)` dan bit-nya ter-set di block-bitmap
3. Operasi `read` tidak pernah menyalin data melebihi kapasitas buffer pemanggil; bila `cap` tidak cukup, operasi ditolak dengan `MCSFS1_ERR_RANGE`, bukan memotong data secara diam-diam
4. Setiap operasi `write` yang berhasil selalu diikuti pemanggilan `dev->flush`, sehingga perubahan tidak pernah tertinggal hanya di buffer sementara

---

## 10. Langkah Kerja Implementasi

### Langkah 1 — Preflight: Verifikasi Toolchain dan Artefak Milestone Sebelumnya

Maksud: Memastikan lingkungan siap dan mengetahui milestone mana saja yang sudah punya artefak sebelum mulai M15.

Perintah (`scripts/m15_preflight.sh`, ringkas):
```bash
{
  echo "== git =="
  git status --short
  git rev-parse --short HEAD
  echo "== toolchain =="
  clang --version | head -n1
  ld --version | head -n1; nm --version | head -n1
  readelf --version | head -n1; objdump --version | head -n1
  make --version | head -n1
  echo "== prior artifacts =="
  for d in m0 m1 m2 m3 m4 m5 m6 m7 m8 m9 m10 m11 m12 m13 m14; do
    if [ -d "artifacts/$d" ]; then echo "artifacts/$d: present"; else echo "artifacts/$d: missing"; fi
  done
} | tee artifacts/m15/preflight.txt
```

Output kunci:
```text
== git ==
?? artifacts/m15/
?? scripts/m15_preflight.sh
ed41fc1
== toolchain ==
Ubuntu clang version 21.1.8 (6ubuntu1)
GNU ld (GNU Binutils for Ubuntu) 2.46
GNU nm (GNU Binutils for Ubuntu) 2.46
GNU readelf (GNU Binutils for Ubuntu) 2.46
GNU objdump (GNU Binutils for Ubuntu) 2.46
GNU Make 4.4.1
== prior artifacts ==
artifacts/m0: missing ... artifacts/m13: missing
artifacts/m14: present
```

Hasil menunjukkan hanya artefak M14 yang tersisa di working tree (artefak milestone lain sudah dibersihkan/tidak disimpan ulang), dan baseline commit sebelum M15 adalah `ed41fc1`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 153900.png` (halaman 1 PDF `Screenshot_M15_694_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-10 153900.png`

---

### Langkah 2 — Membuat Branch dan Direktori Kerja M15

Maksud: Membuat branch kerja `praktikum-m15-mcsfs1` dan menyiapkan struktur direktori `fs/mcsfs1`, `tests/m15`, `artifacts/m15`.

```bash
git switch -c praktikum-m15-mcsfs1
mkdir -p fs/mcsfs1 tests/m15 artifacts/m15
```

Output:
```text
Switched to a new branch 'praktikum-m15-mcsfs1'
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154000.png` (halaman 2 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 3 — Mendesain Header `fs/mcsfs1/mcsfs1.h`

Maksud: Mendefinisikan seluruh kode status, kontrak `struct mcsfs1_blkdev` (abstraksi block device 512-byte), `struct mcsfs1_mount`, dan deklarasi fungsi utama MCSFS1.

Isi header (ringkas):
```c
#define MCSFS1_ERR_IO          -2
#define MCSFS1_ERR_NOSPC       -3
#define MCSFS1_ERR_EXIST       -4
#define MCSFS1_ERR_NOENT       -5
#define MCSFS1_ERR_NAMETOOLONG -6
#define MCSFS1_ERR_CORRUPT     -7
#define MCSFS1_ERR_ISDIR       -8
#define MCSFS1_ERR_RANGE       -9

struct mcsfs1_blkdev {
    void *ctx;
    uint32_t block_count;
    int (*read)(void *ctx, uint32_t lba, void *buf512);
    int (*write)(void *ctx, uint32_t lba, const void *buf512);
    int (*flush)(void *ctx);
};

struct mcsfs1_mount {
    struct mcsfs1_blkdev *dev;
    uint32_t block_count;
    uint32_t data_start;
};

int mcsfs1_format(struct mcsfs1_blkdev *dev);
int mcsfs1_mount(struct mcsfs1_mount *mnt, struct mcsfs1_blkdev *dev);
int mcsfs1_fsck(struct mcsfs1_blkdev *dev);
int mcsfs1_create(struct mcsfs1_mount *mnt, const char *name);
int mcsfs1_write(struct mcsfs1_mount *mnt, const char *name, const uint8_t *buf, uint32_t len);
int mcsfs1_read(struct mcsfs1_mount *mnt, const char *name, uint8_t *buf, uint32_t cap, uint32_t *out_len);
int mcsfs1_unlink(struct mcsfs1_mount *mnt, const char *name);
```

Verifikasi: `ls -la fs/mcsfs1/` menunjukkan `mcsfs1.h` berukuran **1472 byte**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154100.png` (halaman 3-4 PDF `Screenshot_M15_694_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-10 154100.png`

---

### Langkah 4 — Implementasi `mcsfs1_fsck` (`fs/mcsfs1/mcsfs1.c`)

Maksud: Mengimplementasikan validasi berlapis: superblock/root dir → setiap entri direktori → setiap inode → setiap direct block, sebelum filesystem dianggap sehat.

Cuplikan implementasi:
```c
if (root.mode != MCSFS1_MODE_DIR || root.direct[0] != MCSFS1_ROOT_DIR_LBA) {
    return MCSFS1_ERR_CORRUPT;
}
uint8_t dir_block[MCSFS1_BLOCK_SIZE];
rc = dev_read(dev, MCSFS1_ROOT_DIR_LBA, dir_block);
if (rc != 0) { return rc; }

struct mcsfs1_dirent_disk *de = (struct mcsfs1_dirent_disk *)dir_block;
for (uint32_t i = 0; i < MCSFS1_DIRENT_COUNT; i++) {
    if (de[i].ino == 0u) { continue; }
    if (de[i].ino > MCSFS1_MAX_INODES || de[i].type != MCSFS1_MODE_FILE || !bit_test(ib, de[i].ino)) {
        return MCSFS1_ERR_CORRUPT;
    }
    struct mcsfs1_inode_disk inode;
    rc = read_inode(dev, de[i].ino, &inode);
    if (rc != 0) { return rc; }
    if (inode.mode != MCSFS1_MODE_FILE || inode.size > MCSFS1_DIRECT_BLOCKS * MCSFS1_BLOCK_SIZE) {
        return MCSFS1_ERR_CORRUPT;
    }
    uint32_t needed = (inode.size + MCSFS1_BLOCK_SIZE - 1u) / MCSFS1_BLOCK_SIZE;
    if (needed == 0u) { needed = 1u; }
    for (uint32_t j = 0; j < needed; j++) {
        uint32_t lba = inode.direct[j];
        if (lba < MCSFS1_DATA_START_LBA || lba >= dev->block_count || !bit_test(bb, lba)) {
            return MCSFS1_ERR_CORRUPT;
        }
    }
}
return MCSFS1_ERR_OK;
```

Verifikasi jumlah baris: `wc -l fs/mcsfs1/mcsfs1.c` → **654 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154300.png` (halaman 5 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 5 — Menulis Host Unit Test (`tests/m15/test_mcsfs1.c`) — Versi Awal

Maksud: Menguji siklus format → mount → create → write → read, batas kapasitas buffer, file hilang, unlink, fsck sebelum/sesudah operasi, dan fault injection korupsi superblock.

Cuplikan:
```c
fails += expect_int("read-alpha", mcsfs1_read(&mnt, "alpha.txt", out, sizeof(out), &out_len), MCSFS1_ERR_OK);

uint8_t big[1400];
for (unsigned i = 0; i < sizeof(big); i++) big[i] = (uint8_t)(i & 0xffu);
fails += expect_int("write-big", mcsfs1_write(&mnt, "alpha.txt", big, sizeof(big)), MCSFS1_ERR_OK);
fails += expect_int("read-big", mcsfs1_read(&mnt, "alpha.txt", out, sizeof(out), &out_len), MCSFS1_ERR_OK);

fails += expect_int("read-small-cap", mcsfs1_read(&mnt, "alpha.txt", out, 8, &out_len), MCSFS1_ERR_RANGE);
fails += expect_int("missing", mcsfs1_read(&mnt, "missing", out, sizeof(out), &out_len), MCSFS1_ERR_NOENT);
fails += expect_int("fsck-populated", mcsfs1_fsck(&dev), MCSFS1_ERR_OK);
fails += expect_int("unlink", mcsfs1_unlink(&mnt, "alpha.txt"), MCSFS1_ERR_OK);
fails += expect_int("read-after-unlink", mcsfs1_read(&mnt, "alpha.txt", out, sizeof(out), &out_len), MCSFS1_ERR_NOENT);
fails += expect_int("fsck-after-unlink", mcsfs1_fsck(&dev), MCSFS1_ERR_OK);

disk[0][0] ^= 0x55u;
fails += expect_int("corrupt-super", mcsfs1_fsck(&dev), MCSFS1_ERR_CORRUPT);

if (flush_count == 0) { printf("FAIL flush-count zero\n"); fails++; }
```

Verifikasi jumlah baris (versi awal): `wc -l tests/m15/test_mcsfs1.c` → **97 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154400.png` (halaman 6 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 6 — Meninjau Pola Section Makefile Milestone Sebelumnya (M9/M10)

Maksud: Meninjau struktur section `m9-*`/`m10-*` yang sudah ada pada `Makefile` sebagai referensi pola sebelum menambahkan section `m15-*` yang konsisten (target `-clean`, `-host-test`, `-freestanding`, `-audit`, `-all`).

Cuplikan pola yang ditinjau:
```make
m10-audit: m10-freestanding
>$(NM) -u $(M10_OBJ) | tee $(M10_BUILD)/nm_undefined.log
>test ! -s $(M10_BUILD)/nm_undefined.log
>$(READELF) -h $(M10_OBJ) | tee $(M10_BUILD)/readelf_header.log
>sha256sum $(M10_HOST_BIN) $(M10_OBJ) | tee $(M10_BUILD)/sha256.log

m10-all: m10-host-test m10-audit
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154500.png` (halaman 7 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 7 — Menambahkan Section `m15-*` ke `Makefile`

Maksud: Menyediakan target `m15-clean`, `m15-host-test`, `m15-freestanding`, `m15-audit`, dan `m15-all` mengikuti pola milestone sebelumnya, dengan artefak diarahkan ke `artifacts/m15/`.

```make
M15_HOST_BIN := artifacts/m15/test_mcsfs1
M15_OBJ      := artifacts/m15/mcsfs1.o
M15_REL_OBJ  := artifacts/m15/mcsfs1.rel.o

.PHONY: m15-clean m15-host-test m15-freestanding m15-audit m15-all

m15-clean:
	rm -rf artifacts/m15/test_mcsfs1 artifacts/m15/mcsfs1.o artifacts/m15/mcsfs1.rel.o \
	  artifacts/m15/host_test.txt artifacts/m15/nm_undefined.txt artifacts/m15/readelf_header.txt \
	  artifacts/m15/objdump.txt artifacts/m15/SHA256SUMS.txt

m15-host-test:
	mkdir -p artifacts/m15
	$(HOSTCC) -std=c17 -Wall -Wextra -Werror -O2 -g \
	  tests/m15/test_mcsfs1.c fs/mcsfs1/mcsfs1.c \
	  -o $(M15_HOST_BIN)
	$(M15_HOST_BIN) | tee artifacts/m15/host_test.txt

m15-freestanding:
	mkdir -p artifacts/m15
	$(CC) $(COMMON_CFLAGS) -c fs/mcsfs1/mcsfs1.c -o $(M15_OBJ)
	$(LD) -r $(M15_OBJ) -o $(M15_REL_OBJ)

m15-audit: m15-freestanding
	$(NM) -u $(M15_REL_OBJ) | tee artifacts/m15/nm_undefined.txt
	test ! -s artifacts/m15/nm_undefined.txt
	$(READELF) -h $(M15_REL_OBJ) | tee artifacts/m15/readelf_header.txt
	$(OBJDUMP) -dr $(M15_REL_OBJ) | tee artifacts/m15/objdump.txt >/dev/null
	sha256sum $(M15_HOST_BIN) $(M15_OBJ) $(M15_REL_OBJ) artifacts/m15/host_test.txt \
	  artifacts/m15/nm_undefined.txt artifacts/m15/readelf_header.txt artifacts/m15/objdump.txt \
	  | tee artifacts/m15/SHA256SUMS.txt

m15-all: m15-host-test m15-audit
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154600.png` (halaman 8 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 8 — Menjalankan `m15-host-test`, `m15-freestanding`, dan `m15-audit`

Output kunci:
```text
artifacts/m15/test_mcsfs1 | tee artifacts/m15/host_test.txt
M15 host test passed: flush_count=5

clang --target=x86_64-unknown-none-elf -std=c17 -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-stack-check -fno-pic -fno-pie -fno-lto -m64 -march=x86-64 -mabi=sysv -mno-red-zone \
  -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel -Wall -Wextra -Werror \
  -Ikernel/arch/x86_64/include -Ikernel/include -Iinclude -c fs/mcsfs1/mcsfs1.c -o artifacts/m15/mcsfs1.o
ld.lld -r artifacts/m15/mcsfs1.o -o artifacts/m15/mcsfs1.rel.o
nm -u artifacts/m15/mcsfs1.rel.o | tee artifacts/m15/nm_undefined.txt
test ! -s artifacts/m15/nm_undefined.txt
readelf -h artifacts/m15/mcsfs1.rel.o | tee artifacts/m15/readelf_header.txt
```

`readelf -h` menunjukkan:
```text
Class:                             ELF64
Data:                              2's complement, little endian
Type:                              REL (Relocatable file)
Machine:                           Advanced Micro Devices X86-64
Number of section headers:        8
```

`nm -u` kosong (tanpa undefined symbol) dan `test ! -s` lolos — objek MCSFS1 sepenuhnya berdiri sendiri secara freestanding.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154600.png` (halaman 9 PDF `Screenshot_M15_694_.pdf`)
- File: `Screenshot 2026-07-10 154700.png` (halaman 10 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 9 — Verifikasi Non-Regresi: Build Kernel Penuh M0–M14

Maksud: Memastikan penambahan struktur M15 (yang belum dipanggil dari `kmain.c`) tidak merusak build kernel penuh milestone-milestone sebelumnya.

```bash
make
```

Output (ringkas): seluruh unit lama berhasil dikompilasi ulang — `kernel/sync/{lockdep,mutex,spinlock}.c`, `kernel/user/m11_elf_loader.c`, `kernel/vfs/{fd,ramfs,sys_vfs}.c`, `kernel/arch/x86_64/{context_switch.S,isr.S}` — lalu di-link menjadi `build/kernel.elf` lewat `ld.lld -nostdlib -static`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154800.png` (halaman 11 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 10 — `make inspect`: Audit ELF dan Grep Regresi Simbol Kunci

```bash
make inspect
```

Perintah di dalamnya:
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

Seluruh `grep -q` lolos tanpa error (exit code 0 untuk setiap pemeriksaan), membuktikan simbol-simbol kunci M5/M9/M10 masih ada di kernel hasil build setelah struktur M15 ditambahkan.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154800.png` (halaman 12 PDF `Screenshot_M15_694_.pdf`)
- File: `Screenshot 2026-07-10 154900.png` (halaman 13 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 11 — Percobaan QEMU Smoke Test Langsung (`-kernel`) dan Diagnosis

```bash
mkdir -p artifacts/m15
make run-qemu-smoke
```

Output:
```text
qemu-system-x86_64 -machine q35 -cpu qemu64 -m 128M -kernel build/kernel.elf -serial stdio \
  -display none -no-reboot -no-shutdown 2>&1 | tee build/m6_qemu.log; true
qemu-system-x86_64: Error loading uncompressed kernel without PVH ELF Note
```

Diagnosis: `build/kernel.elf` dibangun untuk dijalankan lewat bootloader Limine (via ISO), bukan dimuat langsung oleh flag `-kernel` QEMU yang mensyaratkan Linux boot protocol/PVH ELF Note. Ini **bukan regresi M15**, melainkan cara boot yang memang sudah dipakai sejak M2 (dikonfirmasi lewat `linker.ld` yang hanya berisi `ENTRY(kmain)` tanpa multiboot header, dan `git log` menunjukkan komit `efb0dd7 M2: add bootable kernel ELF and early serial console`). Verifikasi boot yang valid dilakukan lewat pembuatan ISO pada Langkah 12.

```bash
grep -n "multiboot\|MULTIBOOT\|ENTRY\|.note" linker.ld
git log --oneline -n 5
```

Output:
```text
2:ENTRY(kmain)
c5475c9 M3: panic path logging gdb dan disassembly audit
efb0dd7 M2: add bootable kernel ELF and early serial console
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 154900.png` (halaman 13-14 PDF `Screenshot_M15_694_.pdf`)
- File: `Screenshot 2026-07-10 155000.png` (halaman 14 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 12 — Verifikasi Non-Regresi Lewat Pembuatan ISO Bootable

```bash
make iso
```

Output kunci:
```text
cp build/kernel.elf iso_root/boot/kernel.elf
xorriso -as mkisofs \
  -b boot/limine/limine-bios-cd.bin \
  -no-emul-boot -boot-load-size 4 -boot-info-table \
  --efi-boot boot/limine/limine-uefi-cd.bin \
  --efi-boot-part --efi-boot-image \
  --protective-msdos-label \
  iso_root -o build/mcsos.iso
...
ISO image produced: 2124 sectors
Writing to 'stdio:build/mcsos.iso' completed successfully.

third_party/limine/limine bios-install build/mcsos.iso
...
Limine BIOS stages installed successfully.
ISO ready: build/mcsos.iso
```

ISO bootable berhasil dibangun tanpa error, mengonfirmasi bahwa jalur boot Limine (satu-satunya jalur boot valid untuk kernel ini) tidak terpengaruh oleh penambahan struktur M15.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 155000.png` (halaman 15 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 13 — Fault Injection Tambahan #2: Batas Ukuran File (`write-toolarge`)

Maksud: Menambah satu skenario uji lagi untuk memastikan `mcsfs1_write` menolak data yang melebihi kapasitas 8 direct block × 512 byte (4096 byte), melengkapi skenario `corrupt-super` yang sudah ada.

```c
/* Fault injection tambahan #2: file terlalu besar (>4096 byte, batas 8 direct block x 512). */
static uint8_t too_big[4097];
fails += expect_int("write-toolarge", mcsfs1_write(&mnt, "alpha.txt", too_big, sizeof(too_big)), MCSFS1_ERR_RANGE);
```

Verifikasi jumlah baris (versi akhir): `wc -l tests/m15/test_mcsfs1.c` → **105 baris** (bertambah 8 baris dari versi awal).

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 155400.png` (halaman 16 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 14 — Menjalankan Ulang `m15-host-test`/`m15-audit` Setelah Penambahan Test (Regresi Check)

```bash
make m15-host-test
make m15-audit
```

Output:
```text
M15 host test passed: flush_count=5
```

Hash SHA-256 objek freestanding (`mcsfs1.o`, `mcsfs1.rel.o`) **identik** dengan hasil Langkah 8, membuktikan penambahan skenario `write-toolarge` hanya mengubah file test, bukan implementasi `mcsfs1.c`:

```text
60a71bfb4e00d078309ec7bb92a896c50ea8fdcc556b29f364b273705eb75436  artifacts/m15/mcsfs1.o
51398b24103c7f24b278a4e19012702cd40ff7a1bba5227b1bce55e48cd96017  artifacts/m15/mcsfs1.rel.o
```

Sementara hash `test_mcsfs1` (binary host test) berubah karena bertambah satu skenario uji:
```text
sebelum : d9cf17eef7ab423b9b54116153194b71580557571e54957b099b154661b0b8a4
sesudah : e75f5cca7415e7d1e8951984f866949ffe2744ff065580a74110153f26336ba5
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 155400.png` (halaman 17 PDF `Screenshot_M15_694_.pdf`)

---

### Langkah 15 — Commit Akhir Implementasi MCSFS1

```bash
git add fs/mcsfs1 tests/m15 artifacts/m15 scripts/m15_preflight.sh Makefile
git status --short
git commit -m "M15: add MCSFS1 minimal persistent filesystem"
git log --oneline -n 5
```

Output:
```text
[praktikum-m15-mcsfs1 0352e6a] M15: add MCSFS1 minimal persistent filesystem
 14 files changed, 2840 insertions(+)
 create mode 100644 artifacts/m15/SHA256SUMS.txt
 create mode 100644 artifacts/m15/host_info.txt
 create mode 100644 artifacts/m15/host_test.txt
 create mode 100644 artifacts/m15/nm_undefined.txt
 create mode 100644 artifacts/m15/objdump.txt
 create mode 100644 artifacts/m15/preflight.txt
 create mode 100644 artifacts/m15/readelf_header.txt
 create mode 100755 artifacts/m15/test_mcsfs1
 create mode 100644 artifacts/m15/tool_versions.txt
 create mode 100644 fs/mcsfs1/mcsfs1.c
 create mode 100644 fs/mcsfs1/mcsfs1.h
 create mode 100755 scripts/m15_preflight.sh
 create mode 100644 tests/m15/test_mcsfs1.c

0352e6a (HEAD -> praktikum-m15-mcsfs1) M15: add MCSFS1 minimal persistent filesystem
ed41fc1 (praktikum-m14-block-device) M14: sertakan log evidence preflight, build, dan QEMU smoke test
5e730c5 M14: block device layer, RAM block driver, buffer cache minimal + kernel integration
37aaa12 (praktikum-m13-vfs-ramfs) M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher
7e29e09 M13: VFS minimal, FD table, RAMFS, syscall file I/O awal (host+freestanding verified)
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-10 155500.png` (halaman 18 PDF `Screenshot_M15_694_.pdf`)

---

## 11. Kode Sumber Lengkap (Ringkasan)

| File | Baris | Fungsi utama |
|---|---|---|
| `fs/mcsfs1/mcsfs1.h` | ~55 (1472 byte) | Kontrak `mcsfs1_blkdev`/`mcsfs1_mount`, kode status, deklarasi fungsi |
| `fs/mcsfs1/mcsfs1.c` | 654 | `mcsfs1_format/mount/fsck/create/write/read/unlink`, validasi bitmap & inode |
| `tests/m15/test_mcsfs1.c` | 105 | Skenario baca/tulis, batas ukuran, error, fault injection korupsi superblock |
| `scripts/m15_preflight.sh` | ~15 | Cek git status, versi toolchain, keberadaan artefak milestone sebelumnya |
| `Makefile` (section M15) | ~35 | Target `m15-clean/host-test/freestanding/audit/all` |

---

## 12. Hasil Pengujian

### 12.1 Host Unit Test

```text
M15 host test passed: flush_count=5
```

Mencakup:
1. `read-alpha` — membaca file yang sudah ada dari mount awal
2. `write-big` / `read-big` — menulis dan membaca kembali 1400 byte data, memverifikasi isi persis sama (`memcmp`)
3. `write-toolarge` — menolak tulis 4097 byte dengan `MCSFS1_ERR_RANGE` (melebihi 8×512 byte)
4. `read-small-cap` — menolak baca dengan buffer cap 8 byte (`MCSFS1_ERR_RANGE`)
5. `missing` — membaca file yang tidak ada mengembalikan `MCSFS1_ERR_NOENT`
6. `fsck-populated` / `fsck-after-unlink` — fsck mengembalikan `MCSFS1_ERR_OK` pada filesystem yang sehat, baik saat berisi data maupun setelah unlink
7. `unlink` / `read-after-unlink` — unlink berhasil, pembacaan setelahnya mengembalikan `MCSFS1_ERR_NOENT`
8. `corrupt-super` — setelah byte pertama superblock di-XOR (`disk[0][0] ^= 0x55u`), fsck mendeteksi `MCSFS1_ERR_CORRUPT`
9. Verifikasi akhir `flush_count != 0` (`flush_count=5`) — memastikan `dev->flush` benar-benar dipanggil selama pengujian

### 12.2 Audit Objek Freestanding

```text
nm -u artifacts/m15/mcsfs1.rel.o        -> (kosong, tidak ada undefined symbol)
readelf -h artifacts/m15/mcsfs1.rel.o   -> Class: ELF64, Type: REL, Machine: Advanced Micro Devices X86-64
```

### 12.3 Verifikasi Non-Regresi Build Kernel dan ISO

```text
make            -> build/kernel.elf berhasil dibuat, seluruh unit M9-M14 dikompilasi ulang tanpa error
make inspect    -> seluruh grep -q (ELF64, kmain, x86_64_idt_init, x86_64_trap_dispatch, iretq, lidt) lolos
make iso        -> ISO ready: build/mcsos.iso (Limine BIOS stages installed successfully)
```

QEMU `-kernel` langsung gagal dengan pesan PVH ELF Note (bukan regresi, lihat Langkah 11), sedangkan jalur boot resmi via ISO tetap berhasil dibangun.

---

## 13. Analisis Hasil

| Aspek | Hasil | Interpretasi |
|---|---|---|
| Batas ukuran file (4096 byte) | `MCSFS1_ERR_RANGE` konsisten pada `write-toolarge` | Kontrak "direct block saja" dihormati, tidak ada overflow ke luar `direct[8]` |
| Buffer baca lebih kecil dari data | `MCSFS1_ERR_RANGE` pada `read-small-cap` | Mencegah pemotongan data secara diam-diam yang dapat menyesatkan pemanggil |
| Fsck terhadap korupsi superblock | `MCSFS1_ERR_CORRUPT` terdeteksi tepat setelah byte pertama diubah | Validasi berlapis (superblock → root dir → dirent → inode → direct block) efektif menangkap korupsi paling dasar |
| Siklus unlink | Data tidak lagi terbaca (`MCSFS1_ERR_NOENT`), fsck tetap `OK` setelahnya | Pembebasan inode/blok tidak meninggalkan metadata yang tidak konsisten |
| `flush_count` | Selalu > 0 (`flush_count=5`) | Perubahan benar-benar diteruskan ke block device, bukan hanya tersimpan di buffer sementara |
| Regresi kernel M9-M14 | `make`, `make inspect`, `make iso` seluruhnya lolos | Penambahan MCSFS1 (yang belum dipanggil dari `kmain.c`) tidak mengganggu build/link/boot pipeline yang sudah ada |

---

## 14. Perbandingan dengan Target Rencana

| Rencana Awal | Realisasi | Keterangan |
|---|---|---|
| Format/mount/fsck di atas block device abstrak | Tercapai | `mcsfs1_format/mount/fsck` diuji lewat host test dan objek freestanding |
| Operasi file dasar (create/write/read/unlink) | Tercapai | Seluruh skenario host test lulus, termasuk batas ukuran |
| Fsck mendeteksi korupsi data nyata | Tercapai | Skenario `corrupt-super` membuktikan deteksi bekerja, bukan asumsi |
| Regresi kernel penuh & ISO tetap aman | Tercapai | `make`, `make inspect`, `make iso` seluruhnya lolos |
| Direktori bertingkat penuh | Belum | Di luar cakupan M15, baru root-only |
| Integrasi MCSFS1 ke `kmain.c` dan RAM block driver M14 sungguhan | Belum | MCSFS1 masih diuji berdiri sendiri di level host; integrasi runtime direncanakan pada milestone lanjutan |

---

## 15. Debugging dan Mitigasi Risiko

### 15.1 Isu 1 — QEMU `-kernel` Gagal dengan "Error loading uncompressed kernel without PVH ELF Note"

Saat menjalankan `make run-qemu-smoke`, QEMU menolak memuat `build/kernel.elf` langsung lewat flag `-kernel` karena kernel tidak memiliki PVH ELF Note maupun header multiboot. Didiagnosis dengan memeriksa `linker.ld` (`grep -n "multiboot\|MULTIBOOT\|ENTRY\|.note" linker.ld`, hanya menemukan `ENTRY(kmain)`) dan `git log` yang mengonfirmasi kernel memang didesain untuk boot lewat Limine sejak `efb0dd7 M2: add bootable kernel ELF and early serial console`. Ditegaskan sebagai keterbatasan cara pemanggilan QEMU untuk pengujian cepat, bukan regresi M15, dan diverifikasi ulang lewat jalur boot resmi (`make iso`) yang berhasil tanpa error.

### 15.2 Isu 2 — Memastikan Perubahan Test Tidak Mengubah Implementasi

Setelah menambahkan skenario `write-toolarge` pada Langkah 13, dilakukan verifikasi eksplisit bahwa hash SHA-256 `mcsfs1.o`/`mcsfs1.rel.o` tidak berubah dibanding sebelum penambahan test, membuktikan perubahan murni terbatas pada file test dan tidak menyentuh implementasi MCSFS1 yang sudah diaudit sebelumnya.

### 15.3 Isu 3 — Belum Ada Integrasi Runtime ke Block Device Fisik

MCSFS1 pada tahap M15 diuji sepenuhnya lewat simulasi block device berbasis array 2D di level host, sedangkan RAM block driver sungguhan dari M14 belum disambungkan sebagai backing device. Risiko ini dicatat secara eksplisit sebagai batasan (Bagian 19) dan direncanakan sebagai pekerjaan integrasi pada milestone lanjutan, bukan diklaim selesai secara prematur.

---

## 16. Refleksi Pembelajaran

Praktikum M15 memperkuat pemahaman tentang **desain filesystem berlapis** (superblock → bitmap → inode → data block) dan pentingnya **fsck sebagai mekanisme deteksi dini korupsi**, bukan sekadar fitur tambahan. Fault injection eksplisit (mengubah satu byte superblock lalu memverifikasi fsck menangkapnya) mengajarkan bahwa pengujian "happy path" saja tidak cukup untuk komponen yang menyentuh persistensi data — filesystem produksi seperti ext4 atau ZFS dirancang dengan asumsi bahwa korupsi *akan* terjadi suatu saat, sehingga mekanisme validasi harus diuji secara aktif, bukan hanya diasumsikan bekerja.

---

## 17. Kontribusi Individu

Seluruh pekerjaan M15 (preflight, desain header, implementasi format/mount/fsck/create/write/read/unlink, host test termasuk fault injection, audit objek freestanding, verifikasi regresi build kernel & ISO, commit) dikerjakan secara individu oleh Suryana (25832074001) sesuai catatan pada Bagian 1.

---

## 18. Waktu Pengerjaan

| Tahap | Perkiraan waktu (WIB, 10 Juli 2026) |
|---|---|
| Preflight & verifikasi toolchain/artefak sebelumnya | 15:39 – 15:40 |
| Branch baru & struktur direktori | 15:40 – 15:41 |
| Desain header `mcsfs1.h` | 15:41 – 15:43 |
| Implementasi `mcsfs1.c` (format/mount/fsck/create/write/read/unlink) | 15:43 – 15:44 |
| Host test versi awal (`test_mcsfs1.c`, 97 baris) | 15:44 – 15:45 |
| Penambahan section `m15-*` ke Makefile | 15:45 – 15:46 |
| Host test, freestanding build, audit objek | 15:46 – 15:47 |
| Build kernel penuh & `make inspect` (regresi M9-M14) | 15:47 – 15:49 |
| Diagnosis QEMU `-kernel` & verifikasi `linker.ld`/`git log` | 15:49 – 15:50 |
| `make iso` (verifikasi boot resmi via Limine) | 15:50 |
| Fault injection tambahan #2 (`write-toolarge`, 105 baris) | 15:54 |
| Regresi host test/audit setelah penambahan test | 15:54 |
| Commit akhir (`0352e6a`) | 15:55 |

---

## 19. Risiko dan Batasan yang Diketahui Sejak Awal

1. Direktori masih datar (root-only), belum mendukung subdirektori bertingkat
2. Ukuran file dibatasi keras 4096 byte (8 direct block × 512 byte), belum ada indirect block
3. Pengujian dilakukan sepenuhnya di level host dengan simulasi block device (array 2D), belum tersambung ke RAM block driver sungguhan dari M14
4. MCSFS1 belum dipanggil/diinisialisasi dari `kmain.c`, sehingga belum terverifikasi lewat QEMU smoke test end-to-end seperti M13
5. Belum ada mekanisme permission/ACL pada file

---

## 20. Readiness Review

| Status | Pilihan |
|---|---|
| Siap uji host (unit test) | [✓] |
| Siap audit objek freestanding | [✓] |
| Siap demonstrasi praktikum | [✓] |
| Siap integrasi runtime penuh ke kmain/block device fisik | [ ] (direncanakan milestone lanjutan) |

Alasan readiness:
```text
Berdasarkan bukti host unit test yang lulus penuh (baca/tulis normal, batas ukuran file,
buffer baca kecil, file hilang, unlink, dan fault injection korupsi superblock), audit objek
freestanding tanpa undefined symbol dengan ELF header valid (ELF64/REL/x86-64), serta
verifikasi non-regresi lewat build kernel penuh (make), pemeriksaan simbol kunci (make inspect),
dan pembuatan ISO bootable (make iso), praktikum M15 layak disebut "siap demonstrasi praktikum".
Batasan eksplisit yang perlu dicatat: direktori masih datar, ukuran file dibatasi 4096 byte,
dan MCSFS1 belum diintegrasikan ke boot sequence/block device fisik sungguhan.
```

Known issues:
| No. | Issue | Dampak | Target perbaikan |
|---|---|---|---|
| 1 | Direktori masih datar (root-only) | Tidak ada namespace bertingkat untuk file | Tambah dukungan subdirektori pada milestone lanjutan filesystem |
| 2 | MCSFS1 belum diintegrasikan ke `kmain.c`/RAM block driver M14 sungguhan | Belum ada bukti QEMU end-to-end untuk MCSFS1 | Integrasi runtime pada milestone lanjutan |
| 3 | Ukuran file dibatasi 4096 byte (direct block saja) | File besar tidak dapat disimpan | Tambah indirect block pada milestone lanjutan bila diperlukan |

---

## 21. Ringkasan Artefak dan Evidence

| Artefak | Path | Isi/Kegunaan |
|---|---|---|
| Script preflight | `scripts/m15_preflight.sh` | Cek git status, versi toolchain, artefak milestone sebelumnya |
| Log preflight | `artifacts/m15/preflight.txt` | Hasil eksekusi script preflight |
| Header MCSFS1 | `fs/mcsfs1/mcsfs1.h` | Kontrak tipe & kode status (1472 byte) |
| Implementasi MCSFS1 | `fs/mcsfs1/mcsfs1.c` | 654 baris: format/mount/fsck/create/write/read/unlink |
| Host test | `tests/m15/test_mcsfs1.c` | 105 baris: seluruh skenario uji termasuk fault injection |
| Binary host test | `artifacts/m15/test_mcsfs1` | Hasil kompilasi host test |
| Log host test | `artifacts/m15/host_test.txt` | "M15 host test passed: flush_count=5" |
| Objek freestanding | `artifacts/m15/mcsfs1.o`, `mcsfs1.rel.o` | Hasil kompilasi/link freestanding untuk audit |
| Audit undefined symbol | `artifacts/m15/nm_undefined.txt` | Kosong (tidak ada undefined symbol) |
| Audit ELF header | `artifacts/m15/readelf_header.txt` | ELF64/REL/Advanced Micro Devices X86-64 |
| Disassembly | `artifacts/m15/objdump.txt` | Hasil `objdump -dr` objek MCSFS1 |
| Hash seluruh artefak | `artifacts/m15/SHA256SUMS.txt` | Jejak integritas seluruh file di atas |
| Info toolchain | `artifacts/m15/tool_versions.txt`, `host_info.txt` | Versi clang/binutils/make dan info host |

---

## 22. Kesimpulan

### 22.1 Yang Berhasil
- Kontrak MCSFS1 (`mcsfs1_blkdev`, `mcsfs1_mount`, kode status) berhasil didefinisikan
- `mcsfs1_format/mount/fsck/create/write/read/unlink` berhasil diimplementasikan dan diuji lewat host test (654 baris implementasi, 105 baris test)
- Fsck berhasil memvalidasi filesystem sehat maupun mendeteksi korupsi superblock lewat fault injection eksplisit
- Batas ukuran file dan batas kapasitas buffer baca berhasil ditegakkan (`MCSFS1_ERR_RANGE`)
- Objek freestanding berhasil diaudit tanpa undefined symbol dan valid sebagai ELF64 REL
- Build kernel penuh M0-M14 dan pembuatan ISO bootable terverifikasi tidak mengalami regresi meskipun struktur M15 ditambahkan

### 22.2 Yang Belum Berhasil
- MCSFS1 belum diintegrasikan ke `kmain.c` atau ke RAM block driver M14 sungguhan
- Direktori masih datar (root-only), belum mendukung subdirektori
- Ukuran file masih dibatasi keras 4096 byte (direct block saja, tanpa indirect block)

### 22.3 Rencana Perbaikan
1. Menyambungkan `mcsfs1_blkdev` ke RAM block driver M14 sungguhan dan memanggil MCSFS1 dari `kmain.c` untuk verifikasi QEMU end-to-end
2. Menambahkan dukungan subdirektori bertingkat pada MCSFS1
3. Mengevaluasi kebutuhan indirect block bila file berukuran lebih besar diperlukan pada milestone lanjutan

---

## 23. Lampiran

### Lampiran A — Commit Log

```text
0352e6a (HEAD -> praktikum-m15-mcsfs1) M15: add MCSFS1 minimal persistent filesystem
ed41fc1 (praktikum-m14-block-device) M14: sertakan log evidence preflight, build, dan QEMU smoke test
5e730c5 M14: block device layer, RAM block driver, buffer cache minimal + kernel integration
37aaa12 (praktikum-m13-vfs-ramfs) M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher
7e29e09 M13: VFS minimal, FD table, RAMFS, syscall file I/O awal (host+freestanding verified)
```

### Lampiran B — Kode Status MCSFS1

```c
#define MCSFS1_ERR_IO          -2
#define MCSFS1_ERR_NOSPC       -3
#define MCSFS1_ERR_EXIST       -4
#define MCSFS1_ERR_NOENT       -5
#define MCSFS1_ERR_NAMETOOLONG -6
#define MCSFS1_ERR_CORRUPT     -7
#define MCSFS1_ERR_ISDIR       -8
#define MCSFS1_ERR_RANGE       -9
```

### Lampiran C — Hasil Host Test Lengkap

```text
M15 host test passed: flush_count=5
```

(mencakup `read-alpha`, `write-big`/`read-big`, `write-toolarge`, `read-small-cap`, `missing`, `fsck-populated`, `unlink`, `read-after-unlink`, `fsck-after-unlink`, `corrupt-super` sebagaimana dirinci pada Bagian 10 Langkah 5 & 13 dan Bagian 12.1)

### Lampiran D — Hash SHA-256 Artefak Akhir

```text
e75f5cca7415e7d1e8951984f866949ffe2744ff065580a74110153f26336ba5  artifacts/m15/test_mcsfs1
60a71bfb4e00d078309ec7bb92a896c50ea8fdcc556b29f364b273705eb75436  artifacts/m15/mcsfs1.o
51398b24103c7f24b278a4e19012702cd40ff7a1bba5227b1bce55e48cd96017  artifacts/m15/mcsfs1.rel.o
```

---

## 24. Daftar Referensi

[1] R. H. Arpaci-Dusseau and A. C. Arpaci-Dusseau, *Operating Systems: Three Easy Pieces*, Chapter "File System Implementation" dan "Crash Consistency: FSCK and Journaling". Madison, WI, USA: Arpaci-Dusseau Books.

[2] Linux Kernel Documentation, *ext2 Filesystem*, https://docs.kernel.org/filesystems/ext2.html

[3] The Open Group, *POSIX.1-2017: fsck() concepts and on-disk filesystem consistency*.

[4] GNU Make Manual, https://www.gnu.org/software/make/manual/

[5] QEMU Documentation, *Booting a kernel directly with -kernel*, https://www.qemu.org/docs/master/system/invocation.html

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
| Isu QEMU `-kernel` dan mitigasi (verifikasi via ISO) dicatat | Ya |
| Evidence collection terdokumentasi | Ya |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap demonstrasi praktikum**

Ringkasan:
Praktikum M15 berhasil membangun MCSFS1, filesystem persisten minimal untuk MCSOS di atas
antarmuka block device abstrak hasil M14: superblock, bitmap inode/blok, direktori datar,
dan inode dengan direct block pointer (maksimum 4096 byte/file). Seluruh lapisan diuji lewat
host unit test yang mencakup baca/tulis normal, batas ukuran file, buffer baca kecil, file
hilang, unlink, serta fault injection korupsi superblock yang berhasil dideteksi oleh
`mcsfs1_fsck` (`MCSFS1_ERR_CORRUPT`). Objek freestanding diaudit tanpa undefined symbol dan
valid sebagai ELF64 REL, sementara build kernel penuh M0-M14 dan pembuatan ISO bootable lewat
Limine terverifikasi tidak mengalami regresi. Commit akhir tercatat pada hash `0352e6a`
("M15: add MCSFS1 minimal persistent filesystem", 14 files changed, 2840 insertions) dengan
batasan implementasi yang dicantumkan secara eksplisit: direktori masih datar, ukuran file
dibatasi 4096 byte, dan MCSFS1 belum diintegrasikan ke `kmain.c`/RAM block driver M14
sungguhan — direncanakan sebagai pekerjaan milestone lanjutan.

---

**Nama:** Suryana
**NIM:** 25832074001

---

## Catatan Penting Mengenai Nama File Screenshot

Nama file screenshot pada laporan ini (misalnya `Screenshot 2026-07-10 154600.png`) disusun
berdasarkan **jam yang terlihat di pojok kanan-bawah taskbar** pada tiap halaman screenshot
di file PDF yang Anda unggah (`Screenshot_M15_694_.pdf`, 18 halaman), mengikuti format
penamaan yang Anda contohkan (`Screenshot YYYY-MM-DD HHMMSS.png`). Karena detik tidak selalu
terbaca jelas dari taskbar dan beberapa halaman menunjukkan menit yang sama (indikasi Anda
men-scroll cepat meninjau riwayat terminal, bukan mengetik ulang setiap perintah), detik
ditulis `00` sebagai perkiraan dan beberapa halaman dengan menit yang sama dikelompokkan pada
rentang jam yang sama.

Karena saya tidak memiliki akses langsung ke folder `C:\Users\Surya\OneDrive\Pictures\Screenshots\`,
**silakan cocokkan/ganti nomor halaman dan nama file di atas dengan yang sebenarnya tersimpan
di folder tersebut** sebelum laporan ini dikumpulkan, khususnya untuk memastikan detik dan
urutan pastinya sesuai dengan file asli Anda.
