# Laporan Praktikum M14
## Lapisan Block Device — RAM Block Driver dan Buffer Cache Minimal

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

Praktikum M14 membangun **lapisan block device** untuk MCSOS: antarmuka generik `mcsos_blk_device_t`/`mcsos_blk_ops_t` yang dapat didukung oleh berbagai driver, sebuah driver RAM block (`ramblk`) sebagai implementasi konkret pertama, dan buffer cache minimal (`bcache`) dengan kebijakan write-back sederhana. Seluruh lapisan diuji lewat host unit test, diaudit sebagai objek freestanding (link relokatabel tunggal `m14_block_layer.o` tanpa undefined symbol), lalu diintegrasikan ke `kmain.c` lewat `m14_block_bringup()` dan diverifikasi lolos QEMU smoke test tanpa regresi M6–M13.

Status akhir: **Siap demonstrasi praktikum** (dua commit: `5e730c5` implementasi & integrasi block layer, `ed41fc1` pelengkap evidence log build/QEMU).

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
Seluruh perintah preflight, build (host test, freestanding, audit), patch integrasi kmain.c
via script Python, serta commit dijalankan secara mandiri pada sesi tanggal 08 Juli 2026.
```

---

## 3. Tujuan Praktikum

1. Mendesain kontrak block device generik (`include/mcsos/block.h`): `mcsos_blk_device_t`, `mcsos_blk_ops_t`, `mcsos_blk_status_t`, `mcsos_ramblk_t`, `mcsos_bcache_entry_t`, `mcsos_bcache_t`
2. Mengimplementasikan registry perangkat block (`kernel/block/block.c`): register/get/count device, dispatch `read/write/flush` lewat pointer fungsi (`dev->ops`) dengan validasi rentang LBA
3. Mengimplementasikan driver RAM block pertama (`kernel/block/ramblk.c`): backing store berbasis memori, validasi ukuran blok (pangkat dua, kelipatan sektor default) dan ukuran storage (habis dibagi ukuran blok)
4. Mengimplementasikan buffer cache minimal (`kernel/block/bcache.c`) dengan kebijakan *victim selection* dan *write-back* sederhana (dirty bit per entry, `flush_all` menulis seluruh entry kotor ke backing device)
5. Menguji seluruh lapisan lewat host unit test: baca/tulis dasar, validasi batas LBA (`ERANGE`)/argumen (`EINVAL`), serta perilaku cache (hit/miss, dirty sebelum flush, konsistensi setelah `flush_all`)
6. Mengaudit hasil link relokatabel gabungan (`ld -r`) sebagai satu objek `m14_block_layer.o`, memverifikasi tidak ada undefined symbol, serta menghasilkan `readelf`, `objdump`, dan `sha256sum` sebagai bukti deterministik
7. Mengintegrasikan block layer ke `kmain.c` (`m14_block_bringup()`) lewat script Python yang menyisipkan kode setelah titik anchor `m13_vfs_bringup();`, dan memverifikasi lolos QEMU smoke test tanpa regresi M6–M13
8. Menemukan dan memperbaiki masalah `.gitignore` yang secara tidak sengaja meng-exclude log evidence baru di `artifacts/m14/`

---

## 4. Capaian Pembelajaran Praktikum

| CPL/CPMK praktikum | Bukti yang harus ditunjukkan |
|---|---|
| Mendesain antarmuka block device generik berbasis vtable (`ops`) | Header `include/mcsos/block.h` |
| Mengimplementasikan registry dan dispatch generik ke driver konkret | Source `kernel/block/block.c` |
| Mengimplementasikan driver block device konkret pertama (RAM-backed) | Source `kernel/block/ramblk.c` |
| Mengimplementasikan buffer cache dengan kebijakan write-back sederhana | Source `kernel/block/bcache.c` |
| Menguji lapisan block lewat host unit test | `tests/host/test_m14_block.c` |
| Mengaudit objek freestanding gabungan tanpa undefined symbol | `Makefile.m14` target `audit` |
| Mengintegrasikan block layer ke boot sequence kernel | `m14_block_bringup()` di `kernel/core/kmain.c` |
| Mengelola evidence build/QEMU dan memperbaiki `.gitignore` yang salah exclude | Bagian 15 — Debugging |

---

## 5. Peta Milestone MCSOS

| Milestone | Fokus | Status dalam laporan |
|---|---|---|
| M5 | IDT, PIC, PIT | [✓] baseline (dipakai ulang) |
| M6 | Physical Memory Manager (PMM) | [✓] baseline (dipakai ulang) |
| M7 | Virtual Memory Manager (VMM) core | [✓] baseline (dipakai ulang) |
| M8 | Kernel heap bootstrap (kmem) | [✓] baseline (dipakai ulang) |
| M9 | Kernel thread scheduler | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M10 | ABI syscall, dispatcher | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M11 | ELF64 user loader | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M12 | Primitif sinkronisasi | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M13 | VFS minimal, FD table, RAMFS | [✓] baseline (dipakai ulang, diverifikasi tidak regresi) |
| M14 | Block device layer, RAM block driver, buffer cache | [✓] selesai praktikum |

Batas cakupan praktikum:

```text
Praktikum ini berfokus pada M14: membangun antarmuka block device generik, satu driver
konkret berbasis RAM, dan buffer cache minimal dengan kebijakan write-back sederhana.
Belum ada driver block device fisik (AHCI/NVMe/virtio-blk), belum ada penjadwalan I/O
(I/O scheduler), belum ada cache eviction policy yang canggih (baru round-robin/urutan
sederhana), dan buffer cache belum terhubung ke RAMFS/VFS (M13) sebagai backing storage
persisten — keduanya masih berjalan independen pada milestone ini.
```

---

## 6. Dasar Teori Ringkas

### 6.1 Konsep Sistem Operasi yang Diuji

Praktikum M14 mengimplementasikan:
1. **Block device abstraction**: antarmuka generik berbasis vtable (`struct ops` berisi pointer fungsi `read`/`write`/`flush`) sehingga kernel dapat mendukung banyak jenis driver storage tanpa mengubah kode pemanggil
2. **RAM block driver**: implementasi block device paling sederhana, membaca/menulis langsung ke buffer memori, berguna sebagai alat uji sebelum ada driver storage fisik
3. **Buffer cache (write-back)**: lapisan yang menyimpan salinan blok yang sering diakses di memori, menunda penulisan ke device sesungguhnya hingga `flush` dipanggil (dirty bit menandai entry yang belum disinkronkan)
4. **Victim selection**: kebijakan memilih entry cache mana yang digantikan ketika cache penuh dan blok baru perlu dimuat

### 6.2 Konsep Desain yang Relevan

| Konsep | Relevansi pada praktikum | Bukti/verifikasi |
|---|---|---|
| Vtable berbasis pointer fungsi (`dev->ops->read/write/flush`) | Memisahkan API generik dari implementasi driver konkret | `g_ramblk_ops` sebagai instance `mcsos_blk_ops_t` statis |
| Validasi rentang LBA sebelum dispatch ke driver | Mencegah driver menerima permintaan out-of-bounds | `mcsos_blk_validate_range` dipanggil di awal `mcsos_blk_read/write` |
| Validasi ukuran blok pangkat dua | Menjaga kompatibilitas dengan asumsi umum block device | `mcsos_ramblk_init`: `block_size` harus ≥ sektor default dan pangkat dua |
| Write-back cache dengan dirty bit | Baca langsung ke device (tanpa flush) tidak mencerminkan tulisan yang masih di cache | Host test: `blk_read` sebelum `flush_all` menghasilkan mismatch, setelah `flush_all` cocok |
| Flush idempotent per entry | `flush_all` aman dipanggil berulang tanpa merusak data | `mcsos_bcache_flush_entry` per entry di dalam loop `flush_all` |

### 6.3 Konsep Implementasi Freestanding

| Aspek | Keputusan praktikum |
|---|---|
| Bahasa | C17 freestanding untuk `kernel/block/*.c`; C17 hosted untuk host test |
| Runtime | Tanpa hosted libc pada build freestanding |
| ABI | x86_64 System V |
| Compiler flags kritis | `--target=x86_64-elf`, `-ffreestanding`, `-fno-builtin`, `-fno-stack-protector`, `-fno-pic`, `-mno-red-zone`, `-O2` |
| Audit objek | Digabung lewat `ld -r` menjadi satu `m14_block_layer.o`, diverifikasi `nm -u` kosong |

---

## 7. Lingkungan Praktikum

### 7.1 Host dan Target

| Komponen | Nilai |
|---|---|
| Host OS | Windows 11 x64 |
| Lingkungan build | WSL 2 Ubuntu 26.04 LTS (`suryana@MSI`) |
| Target ISA | x86_64 |
| Target ABI | x86_64-unknown-none-elf |
| Emulator | QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1) |
| Bootloader | Limine (BIOS ISO hybrid) |
| Build system | Make |
| Bahasa utama | C17 (freestanding untuk kernel, hosted untuk host test) |

### 7.2 Toolchain yang Digunakan

```text
Linux MSI 6.6.114.1-microsoft-standard-WSL2 #1 SMP PREEMPT_DYNAMIC Mon Dec 1 2025 x86_64 GNU/Linux
Distributor ID : Ubuntu
Release        : 26.04
Codename       : resolute
clang          : Ubuntu clang version 21.1.8 (6ubuntu1)
ld             : GNU ld (GNU Binutils for Ubuntu) 2.46
nm             : GNU nm (GNU Binutils for Ubuntu) 2.46
readelf        : GNU readelf (GNU Binutils for Ubuntu) 2.46
objdump        : GNU objdump (GNU Binutils for Ubuntu) 2.46
make           : GNU Make 4.4.1
qemu-system-x86_64 : QEMU emulator version 10.2.1
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165300.png` (halaman 1 PDF `Screenshot_M14__664_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-08 165300.png`

### 7.3 Lokasi Repository

| Item | Nilai |
|---|---|
| Path repository di WSL | ~/src/mcsos |
| Filesystem Linux WSL | Ya |
| Branch | praktikum-m14-block-device |
| Commit hash akhir | ed41fc1 |
| Commit implementasi utama | 5e730c5 |
| Commit parent (baseline sebelum M14) | 37aaa12 (M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher) |

---

## 8. Repository dan Struktur File

### 8.1 Struktur Direktori Relevan M14

```
mcsos/
├── include/mcsos/
│   └── block.h                        <-- baru M14 (94 baris)
├── kernel/
│   ├── block/
│   │   ├── block.c                    <-- baru M14 (108 baris)
│   │   ├── ramblk.c                   <-- baru M14 (81 baris)
│   │   └── bcache.c                   <-- baru M14 (141 baris)
│   └── core/
│       └── kmain.c                    <-- diubah (m14_block_bringup)
├── tests/host/
│   └── test_m14_block.c               <-- baru M14 (66 baris)
├── scripts/
│   └── m14_preflight.sh               <-- baru M14
├── Makefile.m14                        <-- baru M14
├── build/
│   ├── block.o, ramblk.o, bcache.o, m14_block_layer.o, test_m14_block
└── artifacts/m14/
    ├── host_info.txt, tool_versions.txt, git_status_before_m14.txt
    ├── m14_nm_undefined.txt, m14_readelf_block.txt, m14_objdump_block.txt, m14_sha256.txt
    ├── m14_make_all.log, kernel_build.log, kernel_build_integrated.log
    └── preflight.log, qemu_m14.log
```

### 8.2 File yang Dibuat atau Diubah

| File | Jenis perubahan | Alasan perubahan | Risiko |
|---|---|---|---|
| include/mcsos/block.h | Baru | Kontrak generik block device, ramblk, buffer cache | Rendah - deklarasi murni |
| kernel/block/block.c | Baru | Registry, validasi rentang, dispatch `read/write/flush` ke `ops` | Sedang - jalur validasi kritis |
| kernel/block/ramblk.c | Baru | Driver RAM block: init, validasi ukuran blok/storage, ops table | Sedang - implementasi driver pertama |
| kernel/block/bcache.c | Baru | Buffer cache write-back: find, select victim, write, flush_all | Sedang - logic cache & konsistensi data |
| tests/host/test_m14_block.c | Baru | Host test: baca/tulis dasar, batas LBA, perilaku cache | Rendah |
| kernel/core/kmain.c | Diubah | Tambah `m14_block_bringup()` dipanggil setelah `m13_vfs_bringup()` | Sedang - integrasi runtime |
| scripts/m14_preflight.sh | Baru | Verifikasi toolchain, direktori wajib, dan dokumentasi milestone sebelum mulai kerja | Rendah |
| Makefile.m14 | Baru | Target `host-test`, `freestanding`, `audit`, `clean` | Rendah |

Total commit `5e730c5` (implementasi & integrasi block layer): **15 files changed, 1762 insertions(+)**.
Total commit `ed41fc1` (pelengkap evidence log): **5 files changed, 244 insertions(+)**.

---

## 9. Desain Teknis

### 9.1 Masalah yang Diselesaikan

Kernel M13 belum memiliki:
1. Cara apa pun untuk mengakses storage berbasis blok (baik fisik maupun simulasi) — RAMFS M13 murni in-memory tanpa lapisan block sama sekali
2. Antarmuka generik yang memungkinkan penambahan driver storage baru tanpa mengubah kode pemanggil
3. Mekanisme caching untuk mengurangi jumlah operasi I/O langsung ke device

### 9.2 Keputusan Desain

| Keputusan | Alternatif | Alasan | Konsekuensi |
|---|---|---|---|
| Antarmuka block device berbasis vtable (`mcsos_blk_ops_t`) | Fungsi global khusus per driver (mis. `ramblk_read`, `ahci_read` terpisah) | Kode pemanggil (`mcsos_blk_read/write/flush`) seragam untuk semua driver | Driver wajib mengisi struct `ops` dengan benar |
| Validasi rentang LBA di lapisan generik (`block.c`), bukan di tiap driver | Validasi diulang di setiap driver | Mencegah duplikasi logic dan potensi driver lupa validasi | Driver individual boleh lebih sederhana (asumsi input sudah tervalidasi) |
| Buffer cache write-back sederhana (bukan write-through) | Write-through (langsung tulis ke device setiap saat) | Mengurangi jumlah operasi tulis ke device, mendemonstrasikan konsep dirty bit | Data yang di-cache belum tentu langsung terlihat lewat `blk_read` langsung sebelum `flush` |
| Cache berukuran tetap dengan victim selection sederhana | Cache dinamis / LRU penuh | Cukup untuk membuktikan siklus cache-hit/cache-miss/flush bekerja benar | Kebijakan eviction belum optimal untuk workload nyata |
| Audit lewat `ld -r` menggabungkan seluruh objek block menjadi satu `m14_block_layer.o` | Audit objek satu per satu | Memverifikasi tidak ada undefined symbol lintas file sekaligus (link internal antar block.c/ramblk.c/bcache.c) | Perlu tahapan `ld -r` tambahan di target `audit` |

### 9.3 Arsitektur Ringkas

```
[mcsos_blk_device_t]  --ops--> mcsos_blk_ops_t { read, write, flush }
                       --block_size, block_count, driver_data--

mcsos_blk_read/write(dev, lba, count, buf)
    --> mcsos_blk_validate_range(dev, lba, count, buf)
    --> jika dev->ops->read/write == NULL -> MCSOS_BLK_EINVAL
    --> else -> dev->ops->read/write(dev, lba, count, buf)

[mcsos_ramblk_t]  --init(dev, ram, name, storage, storage_size, block_size)--
                   validasi: block_size pangkat dua & >= sektor default,
                             storage_size habis dibagi block_size
                   g_ramblk_ops = { mcsos_ramblk_read, mcsos_ramblk_write, mcsos_ramblk_flush }

[mcsos_bcache_t]  --write(cache, dev, lba, buf)--> find entry existing atau select_victim
                   --> copy buf ke entry->data, tandai dirty=1
                   --read(cache, dev, lba, buf)--> jika cache hit, copy dari entry->data
                   --flush_all(cache)--> untuk setiap entry: flush_entry (tulis ke dev bila dirty)
```

### 9.4 Kontrak Antarmuka

| Antarmuka | Pemanggil | Penerima | Precondition | Postcondition | Error path |
|---|---|---|---|---|---|
| `mcsos_blk_register(dev)` | Boot/demo | block.c | `dev` terisi lengkap (`ops`, `block_size`, dll) | Device terdaftar di registry global | `MCSOS_BLK_EINVAL` bila `dev` tidak valid |
| `mcsos_blk_read(dev, lba, count, buf)` | Caller (bcache/demo) | block.c → driver `ops->read` | `dev` teregister, `lba+count` dalam rentang | Data disalin ke `buf` | `MCSOS_BLK_ERANGE`/`EINVAL` |
| `mcsos_blk_write(dev, lba, count, buf)` | Caller | block.c → driver `ops->write` | Sama seperti `read` | Data ditulis ke device | `MCSOS_BLK_ERANGE`/`EINVAL` |
| `mcsos_ramblk_init(dev, ram, name, storage, storage_size, block_size)` | Boot/demo | ramblk.c | `storage` non-null, ukuran valid | `dev` siap dipakai lewat antarmuka generik | `MCSOS_BLK_EINVAL` |
| `mcsos_bcache_write(cache, dev, lba, buf)` | Caller | bcache.c | `cache` sudah di-init, `block_size` cache == `dev` | Entry cache terisi & `dirty=1` | `MCSOS_BLK_EINVAL` |
| `mcsos_bcache_flush_all(cache)` | Caller (sebelum baca langsung/shutdown) | bcache.c → `mcsos_blk_write` | `cache` sudah di-init | Semua entry dirty tertulis ke device | Mengembalikan status pertama yang gagal, bila ada |

### 9.5 Invariants

1. `mcsos_blk_read`/`mcsos_blk_write` selalu memvalidasi rentang LBA sebelum memanggil `dev->ops`, tidak pernah mendelegasikan validasi ke driver
2. `mcsos_ramblk_init` selalu menolak `block_size` yang bukan pangkat dua atau lebih kecil dari sektor default (`MCSOS_BLK_EINVAL`)
3. `mcsos_ramblk_init` selalu menolak `storage_size` yang tidak habis dibagi `block_size`
4. Entry buffer cache yang `dirty` tidak pernah hilang tanpa melalui `flush`; `mcsos_bcache_select_victim` hanya memilih entry yang sudah bersih (atau melakukan flush implisit sebelum eviction, sesuai desain)
5. `mcsos_bcache_flush_all` selalu memproses seluruh entry cache, tidak berhenti di entry pertama yang bersih

---

## 10. Langkah Kerja Implementasi

### Langkah 1 — Preflight: Branch, Direktori, dan Verifikasi Toolchain

Maksud: Mencatat kondisi lingkungan dan commit baseline (hasil akhir M13) sebelum memulai implementasi M14.

Perintah:
```bash
cd ~/src/mcsos
git switch -c praktikum-m14-block-device
mkdir -p include/mcsos kernel/block tests/host scripts artifacts/m14

{ uname -a; lsb_release -a 2>/dev/null || cat /etc/os-release; } | tee artifacts/m14/host_info.txt
{ clang --version; ld --version | head -n 1; nm --version | head -n 1; readelf --version | head -n 1; \
  objdump --version | head -n 1; make --version | head -n 1; qemu-system-x86_64 --version; } \
  | tee artifacts/m14/tool_versions.txt
```

Output kunci:
```text
Switched to a new branch 'praktikum-m14-block-device'
Linux MSI 6.6.114.1-microsoft-standard-WSL2 ... x86_64 GNU/Linux
Distributor ID: Ubuntu
Release: 26.04
Codename: resolute
Ubuntu clang version 21.1.8 (6ubuntu1)
GNU ld/nm/readelf/objdump (GNU Binutils for Ubuntu) 2.46
GNU Make 4.4.1
QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.1)
Copyright (c) 2003-2025 Fabrice Bellard and the QEMU Project developers
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165300.png` (halaman 1 PDF `Screenshot_M14__664_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-08 165300.png`

---

### Langkah 2 — Script Preflight Otomatis (`scripts/m14_preflight.sh`)

Maksud: Mengotomasi pemeriksaan status git (working tree bersih), keberadaan direktori wajib, dan dokumentasi panduan milestone sebelum mulai bekerja.

```bash
git status --short | tee artifacts/m14/git_status_before_m14.txt
if [[ -s artifacts/m14/git_status_before_m14.txt ]]; then
  echo "WARN: working tree tidak bersih; commit atau stash perubahan sebelum final grading" | tee -a "$LOG"
fi
echo "M14_PREFLIGHT_DONE" | tee -a "$LOG"
```

Output menunjukkan seluruh cek toolchain lulus (`OK_CMD: ...`), direktori wajib tersedia (`OK_DIR: include`, `kernel`, `tests`, `scripts`), namun ditemukan peringatan `WARN_DOC_NOT_FOUND_IN_REPO` untuk `OS_panduan_M0.md` s.d. `OS_panduan_M13.md` (dokumen panduan tidak tersimpan sebagai berkas dalam repo — informatif, tidak menghambat), serta `WARN: working tree tidak bersih` karena direktori `artifacts/` dan script preflight itu sendiri belum ter-commit (wajar, karena keduanya baru dibuat pada langkah ini). Script diakhiri dengan `M14_PREFLIGHT_DONE`.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 165400.png` (halaman 2 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 3 — Mendesain Header Kontrak `include/mcsos/block.h`

Maksud: Mendefinisikan struct `mcsos_blk_device_t`, `mcsos_blk_ops_t`, `mcsos_ramblk_t`, `mcsos_bcache_entry_t`, `mcsos_bcache_t`, serta seluruh deklarasi fungsi publik.

```c
mcsos_blk_status_t mcsos_blk_read(mcsos_blk_device_t *dev, uint64_t lba, uint32_t count, void *buffer);
mcsos_blk_status_t mcsos_blk_write(mcsos_blk_device_t *dev, uint64_t lba, uint32_t count, const void *buffer);
mcsos_blk_status_t mcsos_blk_flush(mcsos_blk_device_t *dev);

mcsos_blk_status_t mcsos_ramblk_init(mcsos_blk_device_t *dev,
                                      mcsos_ramblk_t *ram,
                                      const char *name,
                                      uint8_t *storage,
                                      uint64_t storage_size,
                                      uint32_t block_size);

mcsos_blk_status_t mcsos_bcache_init(mcsos_bcache_t *cache,
                                      mcsos_bcache_entry_t *entries,
                                      uint32_t entry_count,
                                      uint8_t *data_pool,
                                      uint32_t block_size);
mcsos_blk_status_t mcsos_bcache_read(mcsos_bcache_t *cache, mcsos_blk_device_t *dev,
                                      uint64_t lba, void *buffer);
mcsos_blk_status_t mcsos_bcache_write(mcsos_bcache_t *cache, mcsos_blk_device_t *dev,
                                       uint64_t lba, const void *buffer);
mcsos_blk_status_t mcsos_bcache_flush_all(mcsos_bcache_t *cache);
```

`wc -l include/mcsos/block.h` → **94 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 170400.png` (halaman 3-4 PDF `Screenshot_M14__664_.pdf`)
- Lokasi: `C:\Users\Surya\OneDrive\Pictures\Screenshots\Screenshot 2026-07-08 170400.png`

---

### Langkah 4 — Implementasi Lapisan Generik (`kernel/block/block.c`)

Maksud: Mengimplementasikan `mcsos_blk_read`, `mcsos_blk_write`, `mcsos_blk_flush` yang memvalidasi rentang sebelum mendelegasikan ke `dev->ops`.

```c
mcsos_blk_status_t mcsos_blk_read(mcsos_blk_device_t *dev, uint64_t lba, uint32_t count, void *buffer) {
    mcsos_blk_status_t st = mcsos_blk_validate_range(dev, lba, count, buffer);
    if (st != MCSOS_BLK_OK) {
        return st;
    }
    if (dev->ops->read == 0) {
        return MCSOS_BLK_EINVAL;
    }
    return dev->ops->read(dev, lba, count, buffer);
}

mcsos_blk_status_t mcsos_blk_write(mcsos_blk_device_t *dev, uint64_t lba, uint32_t count, const void *buffer) {
    mcsos_blk_status_t st = mcsos_blk_validate_range(dev, lba, count, buffer);
    if (st != MCSOS_BLK_OK) {
        return st;
    }
    if (dev->ops->write == 0) {
        return MCSOS_BLK_EINVAL;
    }
    return dev->ops->write(dev, lba, count, (void *)buffer);
}

mcsos_blk_status_t mcsos_blk_flush(mcsos_blk_device_t *dev) {
    if (dev == 0 || dev->ops == 0) {
        return MCSOS_BLK_EINVAL;
    }
    if (dev->ops->flush == 0) {
        return MCSOS_BLK_OK;
    }
    return dev->ops->flush(dev, 0, 0, 0);
}
```

`wc -l kernel/block/block.c` → **108 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 170700.png` (halaman 5 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 5 — Implementasi Driver RAM Block (`kernel/block/ramblk.c`)

Maksud: Mengimplementasikan `mcsos_ramblk_read/write/flush` dan `mcsos_ramblk_init` dengan validasi ukuran blok (pangkat dua, ≥ sektor default) dan ukuran storage (kelipatan `block_size`).

```c
static const mcsos_blk_ops_t g_ramblk_ops = {
    .read  = mcsos_ramblk_read,
    .write = mcsos_ramblk_write,
    .flush = mcsos_ramblk_flush,
};

mcsos_blk_status_t mcsos_ramblk_init(mcsos_blk_device_t *dev,
                                      mcsos_ramblk_t *ram,
                                      const char *name,
                                      uint8_t *storage,
                                      uint64_t storage_size,
                                      uint32_t block_size) {
    if (dev == 0 || ram == 0 || storage == 0 || name == 0) {
        return MCSOS_BLK_EINVAL;
    }
    if (block_size < MCSOS_BLK_DEFAULT_SECTOR_SIZE || !mcsos_is_power_of_two_u32_local(block_size)) {
        return MCSOS_BLK_EINVAL;
    }
    if (storage_size < block_size || (storage_size % block_size) != 0u) {
        return MCSOS_BLK_EINVAL;
    }
    ram->storage = storage;
    ram->storage_size = storage_size;
    mcsos_blk_copy_name_for_driver(dev->name, name);
    dev->block_size = block_size;
    dev->block_count = storage_size / block_size;
    dev->flags = 0;
    dev->ops = &g_ramblk_ops;
    dev->driver_data = ram;
    return MCSOS_BLK_OK;
}
```

`wc -l kernel/block/ramblk.c` → **81 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 170800.png` (halaman 6 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 6 — Implementasi Buffer Cache (`kernel/block/bcache.c`)

Maksud: Mengimplementasikan `mcsos_bcache_write` (cari entry existing atau pilih victim, tandai dirty) dan `mcsos_bcache_flush_all` (menulis seluruh entry dirty ke device backing).

```c
mcsos_blk_status_t mcsos_bcache_write(mcsos_bcache_t *cache,
                                       mcsos_blk_device_t *dev,
                                       uint64_t lba,
                                       const void *buffer) {
    if (cache == 0 || dev == 0 || buffer == 0 || cache->block_size != dev->block_size) {
        return MCSOS_BLK_EINVAL;
    }
    mcsos_bcache_entry_t *e = mcsos_bcache_find(cache, dev, lba);
    if (e == 0) {
        mcsos_blk_status_t st = mcsos_bcache_select_victim(cache, &e);
        if (st != MCSOS_BLK_OK) {
            return st;
        }
        e->dev = dev;
        e->lba = lba;
        e->valid = 1;
        e->dirty = 0;
    }
    mcsos_memcpy_u8_bcache(e->data, buffer, cache->block_size);
    e->dirty = 1;
    return MCSOS_BLK_OK;
}

mcsos_blk_status_t mcsos_bcache_flush_all(mcsos_bcache_t *cache) {
    if (cache == 0 || cache->entries == 0) {
        return MCSOS_BLK_EINVAL;
    }
    for (uint32_t i = 0; i < cache->entry_count; i++) {
        mcsos_blk_status_t st = mcsos_bcache_flush_entry(&cache->entries[i]);
        if (st != MCSOS_BLK_OK) {
            return st;
        }
    }
    return MCSOS_BLK_OK;
}
```

`wc -l kernel/block/bcache.c` → **141 baris**.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 170900.png` (halaman 7 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 7 — Menulis Host Unit Test (`tests/host/test_m14_block.c`)

Maksud: Menguji `ramblk` (baca/tulis dasar, batas `ERANGE`/`EINVAL`) dan `bcache` (hit/miss, dirty sebelum flush, konsistensi setelah `flush_all`).

```c
EXPECT_EQ(dev.block_count, 32u);
fill(tmp, sizeof(tmp), 7u);
EXPECT_OK(mcsos_blk_write(&dev, 3u, 1u, tmp));
EXPECT_OK(mcsos_blk_read(&dev, 3u, 1u, out));
EXPECT_EQ(memcmp(tmp, out, sizeof(tmp)), 0);
EXPECT_STATUS(mcsos_blk_read(&dev, 32u, 1u, out), MCSOS_BLK_ERANGE);
EXPECT_STATUS(mcsos_blk_write(&dev, 31u, 2u, tmp), MCSOS_BLK_ERANGE);
EXPECT_STATUS(mcsos_blk_write(&dev, 0u, 0u, tmp), MCSOS_BLK_EINVAL);
EXPECT_STATUS(mcsos_blk_write(&dev, 0u, 1u, 0), MCSOS_BLK_EINVAL);

mcsos_bcache_t cache;
mcsos_bcache_entry_t entries[2];
uint8_t pool[2u * 512u];
EXPECT_OK(mcsos_bcache_init(&cache, entries, 2u, pool, 512u));
fill(tmp, sizeof(tmp), 42u);
EXPECT_OK(mcsos_bcache_write(&cache, &dev, 4u, tmp));
memset(out, 0, sizeof(out));
EXPECT_OK(mcsos_bcache_read(&cache, &dev, 4u, out));
EXPECT_EQ(memcmp(tmp, out, sizeof(tmp)), 0);
memset(out, 0, sizeof(out));
EXPECT_OK(mcsos_blk_read(&dev, 4u, 1u, out));
EXPECT_EQ(memcmp(tmp, out, sizeof(tmp)) != 0, 1u);   /* belum di-flush -> beda */
EXPECT_OK(mcsos_bcache_flush_all(&cache));
EXPECT_OK(mcsos_blk_read(&dev, 4u, 1u, out));
EXPECT_EQ(memcmp(tmp, out, sizeof(tmp)), 0);          /* setelah flush -> cocok */

printf("M14 host tests PASS\n");
```

`wc -l tests/host/test_m14_block.c` → **66 baris**.

Poin verifikasi penting: baris `EXPECT_EQ(memcmp(tmp, out, sizeof(tmp)) != 0, 1u);` secara eksplisit membuktikan bahwa **sebelum `flush_all`**, pembacaan langsung ke device (`mcsos_blk_read`, bypass cache) **tidak** mencerminkan data yang baru ditulis lewat `mcsos_bcache_write` — ini adalah bukti nyata bahwa kebijakan cache benar-benar *write-back*, bukan *write-through*.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171000.png` (halaman 8 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 8 — Menulis `Makefile.m14`

```make
CC ?= cc
CLANG ?= clang
CFLAGS_HOST := -std=c17 -Wall -Wextra -Werror -Iinclude -O2
CFLAGS_FREESTANDING := --target=x86_64-elf -std=c17 -ffreestanding -fno-builtin \
  -fno-stack-protector -fno-pic -mno-red-zone -Wall -Wextra -Werror -Iinclude -O2 -c
SRC := kernel/block/block.c kernel/block/ramblk.c kernel/block/bcache.c
OBJ := build/block.o build/ramblk.o build/bcache.o

.PHONY: all host-test freestanding audit clean
all: host-test freestanding audit

host-test: build/test_m14_block
	./build/test_m14_block

build/test_m14_block: tests/host/test_m14_block.c $(SRC) include/mcsos/block.h
	mkdir -p build
	$(CC) $(CFLAGS_HOST) tests/host/test_m14_block.c $(SRC) -o $@

freestanding: $(OBJ)

build/%.o: kernel/block/%.c include/mcsos/block.h
	mkdir -p build
	$(CLANG) $(CFLAGS_FREESTANDING) $< -o $@

audit: freestanding
	ld -r -o build/m14_block_layer.o $(OBJ)
	nm -u build/m14_block_layer.o > artifacts/m14_nm_undefined.txt
	readelf -h build/m14_block_layer.o > artifacts/m14_readelf_block.txt
	objdump -dr build/m14_block_layer.o > artifacts/m14_objdump_block.txt
	sha256sum $(OBJ) build/m14_block_layer.o build/test_m14_block > artifacts/m14_sha256.txt
	test ! -s artifacts/m14_nm_undefined.txt

clean:
	rm -rf build artifacts/*.txt
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171100.png` (halaman 9 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 9 — Menjalankan `make -f Makefile.m14 clean && make -f Makefile.m14 all`

```bash
mkdir -p artifacts
make -f Makefile.m14 clean || true
make -f Makefile.m14 all | tee artifacts/m14/m14_make_all.log
```

Output kunci:
```text
cc -std=c17 -Wall -Wextra -Werror -Iinclude -O2 tests/host/test_m14_block.c \
   kernel/block/block.c kernel/block/ramblk.c kernel/block/bcache.c -o build/test_m14_block
./build/test_m14_block
M14 host tests PASS

clang --target=x86_64-elf -std=c17 -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-pic -mno-red-zone -Wall -Wextra -Werror -Iinclude -O2 -c kernel/block/block.c -o build/block.o
clang ... -c kernel/block/ramblk.c -o build/ramblk.o
clang ... -c kernel/block/bcache.c -o build/bcache.o
ld -r -o build/m14_block_layer.o build/block.o build/ramblk.o build/bcache.o
nm -u build/m14_block_layer.o > artifacts/m14_nm_undefined.txt
readelf -h build/m14_block_layer.o > artifacts/m14_readelf_block.txt
objdump -dr build/m14_block_layer.o > artifacts/m14_objdump_block.txt
sha256sum ... > artifacts/m14_sha256.txt
test ! -s artifacts/m14_nm_undefined.txt
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171100.png` (halaman 10-11 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 10 — Verifikasi Audit Objek Freestanding

```bash
cat artifacts/m14_nm_undefined.txt        # harus kosong
grep -E "Class:|Machine:|Type:" artifacts/m14_readelf_block.txt
cat artifacts/m14_sha256.txt
```

Output:
```text
Class:    ELF64
Type:     REL (Relocatable file)
Machine:  Advanced Micro Devices X86-64

dc243ee2096ee9d74ac64df0a02f3a229482feb898cb2f7f51cf438866d1e423  build/block.o
f86848e89e6aadf6ca006f984c26af38b564397b2358e5e8abfbee84a935dc68  build/ramblk.o
02ef7db9aaf4cbe1310b17769af54df432ac82f001f414451f989ef111cb06fe  build/bcache.o
e2a3314a7e8d9ef38478f84ebc5d6b45bbe8b1fc4d1ce2163802e09ee089fe6e  build/m14_block_layer.o
abfae5e887a778bfe796c51c41317d0b0169c371b3f1493d7688de99ed79b4e7  build/test_m14_block
```

`nm -u build/m14_block_layer.o` kosong — memastikan `block.c`, `ramblk.c`, dan `bcache.c` yang digabung lewat `ld -r` **tidak memiliki referensi simbol yang tidak terselesaikan** (tidak ada dependensi ke libc atau simbol eksternal lain).

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171100.png` (halaman 11 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 11 — Menyisipkan `m14_block_bringup()` ke `kmain.c` (Script Python)

Maksud: Menyisipkan fungsi baru dan memanggilnya di titik yang tepat (setelah `m13_vfs_bringup();`) tanpa menggunakan heredoc shell mentah — pelajaran dari kegagalan M12, dilanjutkan sebagai praktik baku di M14.

```python
m14_block = '''
static void m14_block_bringup(void) {
    ...
    if (mcsos_ramblk_init(&g_m14_ramblk_dev, &g_m14_ram, "m14-ramdisk",
                           g_m14_storage, sizeof(g_m14_storage), 512u) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: ramblk init failed", 0);
    }
    if (mcsos_blk_register(&g_m14_ramblk_dev) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: blk_register failed", 0);
    }
    if (mcsos_blk_write(&g_m14_ramdisk_dev, 0u, 1u, pattern) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: blk_write demo failed", 0);
    }
    ...
    if (mcsos_blk_read(&g_m14_ramdisk_dev, 0u, 1u, readback) != MCSOS_BLK_OK) {
        KERNEL_PANIC("M14: blk_read demo failed", 0);
    }
    for (i = 0; i < sizeof(pattern); i++) {
        if (pattern[i] != readback[i]) {
            KERNEL_PANIC("M14: readback mismatch", (uint64_t)i);
        }
    }
    log_key_value_hex64("m14_block_count", g_m14_ramdisk_dev.block_count);
    log_key_value_hex64("m14_block_size", (uint64_t)g_m14_ramdisk_dev.block_size);
    log_writeln("[M14] block layer initialized");
    log_writeln("[M14] ramblk read/write selftest passed");
}
'''
src = src.replace(anchor_func, m14_block + anchor_func, 1)

# Panggil m14_block_bringup() setelah m13_vfs_bringup(); di kmain()
anchor_call = "    m13_vfs_bringup();\n"
assert src.count(anchor_call) == 1, "anchor pemanggilan tidak unik/tidak ditemukan"
src = src.replace(anchor_call, anchor_call + "    m14_block_bringup();\n", 1)

with open(path, "w") as f:
    f.write(src)
print("OK: kmain.c berhasil dipatch untuk M14")
```

Output: `OK: kmain.c berhasil dipatch untuk M14`. Verifikasi hasil patch:
```bash
grep -n "mcsos/block.h\|m14_block_bringup\|M14" kernel/core/kmain.c
```
```text
17:#include <mcsos/block.h>
273:static void m14_block_bringup(void) {
...
434:    m14_block_bringup();
```

Teknik penyisipan ini sengaja memakai `assert src.count(anchor_call) == 1` untuk memastikan titik penyisipan **unik**, mencegah kesalahan penyisipan ganda seperti risiko pada pendekatan heredoc yang gagal di M12.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171600.png` (halaman 12, 20-22 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 12 — Build Kernel Terintegrasi Penuh

```bash
make clean
make all
```

Output kunci (ringkas, menunjukkan objek block ikut ter-link ke `kernel.elf`):
```text
clang --target=x86_64-unknown-none-elf -std=c17 -ffreestanding -fno-builtin \
  -fno-stack-protector -fno-stack-check -fno-pic -fno-pie -fno-lto -m64 -march=x86-64 \
  -mabi=sysv -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel \
  -Wall -Wextra -Werror -c kernel/block/bcache.c -o build/normal/kernel/block/bcache.o
clang ... -c kernel/block/block.c -o build/normal/kernel/block/block.o
clang ... -c kernel/block/ramblk.c -o build/normal/kernel/block/ramblk.o
ld.lld -nostdlib -static -z max-page-size=0x1000 -T linker.ld -Map=build/kernel.map \
  -o build/kernel.elf build/normal/kernel/block/bcache.o build/normal/kernel/block/block.o \
  build/normal/kernel/block/ramblk.o build/normal/kernel/core/kmain.o ...
```

`find build/normal -path "*kernel/block*"` mengonfirmasi ketiga objek (`ramblk.o`, `block.o`, `bcache.o`) berhasil dikompilasi dan berada di lokasi yang benar sebelum tahap linking.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171300.png` (halaman 13-15 PDF `Screenshot_M14__664_.pdf`)
- File: `Screenshot 2026-07-08 171800.png` (halaman 23 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 13 — QEMU Smoke Test (Verifikasi Integrasi Penuh)

```bash
qemu-system-x86_64 -cdrom build/mcsos.iso -serial stdio -display none | tee artifacts/m14/qemu_m14.log
```

Cuplikan log serial (tanpa regresi M6–M13, ditutup dengan hasil M14):
```text
[MCSOS:M6] pmm: smoke test PASS
[MCSOS:M7] vmm: core initialized
[MCSOS:M8] kmem: heap initialized
[M9] scheduler initialized
[M10] syscall int80 ok
[M11] user image plan ready
[M12] sync selftest passed
m13_demo_bytes_read=0x000000000000000f
[M13] vfs/fd/ramfs selftest passed
m14_block_count=0x0000000000000040
m14_block_size=0x0000000000000200
[M14] block layer initialized
[M14] ramblk read/write selftest passed
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
[M9] thread A tick
[M9] thread B tick
```

`m14_block_count=0x40` (64 desimal) dan `m14_block_size=0x200` (512 desimal) menunjukkan RAM disk demo berukuran **64 × 512 byte = 32 KiB**, dan seluruh siklus *init → register → write → read → verifikasi readback* berjalan sukses di lingkungan freestanding sungguhan, diikuti scheduler M9 yang tetap berjalan normal setelahnya — membuktikan tidak ada regresi.

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171800.png` (halaman 24-25 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 14 — Commit Implementasi dan Integrasi

```bash
git status --short
git add -A
git commit -m "M14: block device layer, RAM block driver, buffer cache minimal + kernel integration"
git log --oneline -n 5
```

Output:
```text
[praktikum-m14-block-device 5e730c5] M14: block device layer, RAM block driver, buffer cache minimal + kernel integration
 15 files changed, 1762 insertions(+)
 create mode 100644 Makefile.m14
 create mode 100644 include/mcsos/block.h
 create mode 100644 kernel/block/bcache.c
 create mode 100644 kernel/block/block.c
 create mode 100644 kernel/block/ramblk.c
 create mode 100755 scripts/m14_preflight.sh
 create mode 100644 tests/host/test_m14_block.c
```

```text
5e730c5 (HEAD -> praktikum-m14-block-device) M14: block device layer, RAM block driver, buffer cache minimal + kernel integration
37aaa12 (praktikum-m13-vfs-ramfs) M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher
7e29e09 M13: VFS minimal, FD table, RAMFS, syscall file I/O awal (host+freestanding verified)
f1e5a20 (origin/praktikum/m12-sync, praktikum/m12-sync) M12: spinlock atomic, mutex owner-aware, lockdep validator, host+freestanding+QEMU verified
5b96c3f (origin/praktikum-m11-elf-user-loader, praktikum-m11-elf-user-loader) M11: ELF64 user loader awal, validasi bounds/align/permission, host+QEMU verified
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171900.png` (halaman 26 PDF `Screenshot_M14__664_.pdf`)

---

### Langkah 15 — Menemukan dan Memperbaiki Isu `.gitignore` (Evidence Log Ter-exclude)

Maksud: Menyertakan log evidence (`kernel_build.log`, `m14_make_all.log`, `preflight.log`, `qemu_m14.log`) ke repository sebagai bukti deterministik, namun `git add` awal tidak menyertakannya.

```bash
cat .gitignore 2>/dev/null | grep -i log
git check-ignore -v artifacts/m14/qemu_m14.log
```

Output:
```text
*.log
# Evidence log/map wajib disimpan untuk laporan praktikum, kecualikan dari *.log / *.map global
!evidence/**/*.log
.gitignore:11:*.log    artifacts/m14/qemu_m14.log
```

Ditemukan bahwa pola `.gitignore` global `*.log` mengecualikan seluruh file `.log`, dan pengecualian `!evidence/**/*.log` yang sudah ditambahkan sejak M12 **hanya berlaku untuk folder `evidence/`**, sedangkan log M14 disimpan di `artifacts/m14/` — sehingga tetap ter-ignore. Diperbaiki dengan force-add spesifik:

```bash
git add -f artifacts/m14/*.log
git status --short
git commit -m "M14: sertakan log evidence preflight, build, dan QEMU smoke test"
git log --oneline -n 3
```

Output:
```text
[praktikum-m14-block-device ed41fc1] M14: sertakan log evidence preflight, build, dan QEMU smoke test
 5 files changed, 244 insertions(+)
 create mode 100644 artifacts/m14/kernel_build.log
 create mode 100644 artifacts/m14/kernel_build_integrated.log
 create mode 100644 artifacts/m14/m14_make_all.log
 create mode 100644 artifacts/m14/preflight.log
 create mode 100644 artifacts/m14/qemu_m14.log
```

**Bukti Screenshot:**
- File: `Screenshot 2026-07-08 171900.png` (halaman 27-28 PDF `Screenshot_M14__664_.pdf`)

---

## 11. Kode Sumber Lengkap (Ringkasan)

| File | Baris | Fungsi utama |
|---|---|---|
| `include/mcsos/block.h` | 94 | Kontrak tipe & deklarasi block device, ramblk, bcache |
| `kernel/block/block.c` | 108 | `mcsos_blk_read/write/flush`, validasi rentang, `copy_name_for_driver` |
| `kernel/block/ramblk.c` | 81 | `mcsos_ramblk_init`, `read/write/flush`, `g_ramblk_ops` |
| `kernel/block/bcache.c` | 141 | `mcsos_bcache_write/flush_all`, `find`, `select_victim` |
| `tests/host/test_m14_block.c` | 66 | Host test ramblk + bcache |
| `Makefile.m14` | ~40-an | Target host-test, freestanding, audit, clean |
| `scripts/m14_preflight.sh` | — | Verifikasi toolchain & direktori sebelum kerja M14 |

---

## 12. Hasil Pengujian

### 12.1 Host Unit Test

```text
M14 host tests PASS
```

Mencakup:
1. Baca/tulis dasar ke `ramblk` (LBA 3, 1 blok) dengan verifikasi `memcmp` cocok
2. Batas rentang: LBA 32 (di luar 32 blok) → `MCSOS_BLK_ERANGE`; LBA 31 count 2 (melampaui batas) → `MCSOS_BLK_ERANGE`; count 0 → `MCSOS_BLK_EINVAL`; buffer null → `MCSOS_BLK_EINVAL`
3. Buffer cache: write-hit-read (cocok), baca langsung ke device sebelum flush (tidak cocok — bukti write-back), `flush_all`, baca langsung setelah flush (cocok)

### 12.2 Audit Objek Freestanding

```text
nm -u build/m14_block_layer.o        -> (kosong, tidak ada undefined symbol)
readelf -h build/m14_block_layer.o   -> Class: ELF64, Type: REL, Machine: Advanced Micro Devices X86-64
```

### 12.3 QEMU Smoke Test (Integrasi Penuh)

```text
m14_block_count=0x0000000000000040
m14_block_size=0x0000000000000200
[M14] block layer initialized
[M14] ramblk read/write selftest passed
```

Tanpa regresi pada log M6–M13, dan scheduler M9 (`thread A/B tick`) tetap berjalan normal setelah `m14_block_bringup()` selesai.

---

## 13. Analisis Hasil

| Aspek | Hasil | Interpretasi |
|---|---|---|
| Validasi rentang LBA | `ERANGE` konsisten di batas atas | Validasi generik di `block.c` bekerja sebelum menyentuh driver |
| Validasi argumen | `EINVAL` untuk count=0/buffer null | Mencegah operasi tidak masuk akal diteruskan ke driver |
| Write-back cache | Mismatch sebelum flush, cocok setelah flush | Kebijakan cache benar-benar menunda penulisan (bukan write-through) |
| Host test vs QEMU | Ukuran device berbeda (32 blok host vs 64 blok freestanding) namun logic sama | Parameterisasi ukuran device tidak mempengaruhi kebenaran logic |
| Audit `nm -u` | Kosong pada objek gabungan | Tidak ada dependensi silang yang tidak terselesaikan antar `block.c`/`ramblk.c`/`bcache.c` |

---

## 14. Perbandingan dengan Target Rencana

| Rencana Awal | Realisasi | Keterangan |
|---|---|---|
| Antarmuka block device generik berbasis vtable | Tercapai | `mcsos_blk_ops_t` dengan `read/write/flush` |
| Driver RAM block pertama | Tercapai | `ramblk.c`, RAM disk 64×512 byte pada demo freestanding |
| Buffer cache write-back sederhana | Tercapai | `bcache.c`, dibuktikan lewat host test dirty-before-flush |
| Driver storage fisik (AHCI/NVMe/virtio-blk) | Belum | Di luar cakupan M14 |
| Integrasi block layer dengan RAMFS/VFS M13 | Belum | Keduanya masih berjalan independen pada milestone ini |

---

## 15. Debugging dan Mitigasi Risiko

### 15.1 Isu 1 — Patch `kmain.c` via Script Python (Bukan Heredoc Shell)

Melanjutkan pelajaran dari kegagalan heredoc shell di M12, penyisipan `m14_block_bringup()` ke `kmain.c` dilakukan lewat script Python yang secara eksplisit memverifikasi keunikan titik anchor (`assert src.count(anchor_call) == 1`) sebelum melakukan `replace`. Pendekatan ini berhasil tanpa kendala pada percobaan pertama, menunjukkan bahwa mitigasi yang diterapkan sejak M12/M13 efektif mencegah kesalahan penyisipan kode berulang.

### 15.2 Isu 2 — `.gitignore` Meng-exclude Log Evidence M14

Pola `!evidence/**/*.log` yang ditambahkan sejak M12 ternyata **tidak mencakup** direktori `artifacts/m14/` yang dipakai M14 untuk menyimpan log build dan QEMU. Ditemukan lewat `git check-ignore -v`, yang secara eksplisit menunjukkan baris `.gitignore` mana yang menyebabkan file di-ignore. Diperbaiki dengan `git add -f` yang ditargetkan secara spesifik ke `artifacts/m14/*.log`, dan dicatat sebagai commit terpisah (`ed41fc1`) agar riwayat commit tetap jelas maksudnya (implementasi vs pelengkap evidence).

Sebagai catatan perbaikan jangka panjang: pola `.gitignore` idealnya diperluas menjadi `!artifacts/**/*.log` di samping `!evidence/**/*.log`, agar milestone berikutnya tidak mengalami masalah serupa.

---

## 16. Refleksi Pembelajaran

Praktikum M14 memperkuat pemahaman tentang **desain berlapis (layered design)** pada subsistem storage kernel: lapisan generik (`block.c`) yang menegakkan kontrak dan validasi, lapisan driver konkret (`ramblk.c`) yang murni berurusan dengan mekanisme penyimpanan, dan lapisan cache (`bcache.c`) yang independen dari driver spesifik. Pola pemisahan tanggung jawab ini konsisten dengan arsitektur block layer pada kernel produksi (mis. Linux `struct block_device_operations`). Kejadian `.gitignore` yang meng-exclude log evidence juga menegaskan pentingnya memverifikasi hasil `git status`/`git add` secara eksplisit, bukan berasumsi seluruh file baru otomatis ter-tracking.

---

## 17. Kontribusi Individu

Seluruh pekerjaan M14 (desain header, implementasi block/ramblk/bcache, host test, integrasi kmain via script Python, audit objek, QEMU smoke test, perbaikan `.gitignore`, commit) dikerjakan secara individu oleh Suryana (25832074001) sesuai catatan pada Bagian 1.

---

## 18. Waktu Pengerjaan

| Tahap | Perkiraan waktu (WIB, 08 Juli 2026) |
|---|---|
| Preflight, branch, direktori, cek toolchain | 16:53 – 16:54 |
| Desain header `block.h` | 17:04 |
| Implementasi `block.c`, `ramblk.c`, `bcache.c` | 17:07 – 17:09 |
| Host test & `Makefile.m14` | 17:10 – 17:11 |
| Build host-test + freestanding + audit | 17:11 – 17:12 |
| Patch `kmain.c` (script Python) | 17:16 – 17:17 |
| Build kernel terintegrasi & QEMU smoke test | 17:17 – 17:18 |
| Commit implementasi (5e730c5) | 17:19 |
| Perbaikan `.gitignore` & commit evidence (ed41fc1) | 17:19 |

---

## 19. Risiko dan Batasan yang Diketahui Sejak Awal

1. Belum ada driver block device fisik (AHCI/NVMe/virtio-blk) — baru driver RAM
2. Belum ada I/O scheduler / penjadwalan permintaan block
3. Kebijakan victim selection buffer cache masih sederhana, belum LRU/CLOCK penuh
4. Buffer cache belum terhubung ke RAMFS/VFS (M13) sebagai backing storage persisten
5. Ukuran cache dan device pada demo bersifat tetap (belum dikonfigurasi secara dinamis)

---

## 20. Readiness Review

| Status | Pilihan |
|---|---|
| Siap uji QEMU | [✓] |
| Siap demonstrasi praktikum | [✓] |

Alasan readiness:
```text
Berdasarkan bukti host unit test yang lulus penuh (baca/tulis dasar, batas ERANGE/EINVAL,
perilaku write-back cache), audit objek freestanding gabungan tanpa undefined symbol, serta
QEMU serial log yang menunjukkan m14_block_count=0x40, m14_block_size=0x200, dan "[M14] block
layer initialized"/"[M14] ramblk read/write selftest passed" tanpa regresi M6-M13, praktikum
M14 layak disebut "siap demonstrasi praktikum". Batasan eksplisit yang perlu dicatat: belum
ada driver block device fisik, belum ada I/O scheduler, kebijakan cache masih sederhana, dan
buffer cache belum terhubung ke RAMFS/VFS M13.
```

Known issues:
| No. | Issue | Dampak | Target perbaikan |
|---|---|---|---|
| 1 | Belum ada driver block device fisik | Hanya bisa diuji dengan RAM disk simulasi | Implementasi driver AHCI/virtio-blk pada milestone lanjutan |
| 2 | Buffer cache belum terhubung ke RAMFS/VFS M13 | RAMFS dan block layer masih dua subsistem independen | Integrasi VFS-block sebagai backing store pada milestone lanjutan |
| 3 | Kebijakan victim selection masih sederhana | Belum optimal untuk workload cache nyata | Implementasi LRU/CLOCK pada milestone lanjutan |
| 4 | Pola `.gitignore` belum mencakup `artifacts/**/*.log` secara umum | Risiko log evidence milestone berikutnya ter-exclude lagi | Perluas pola exception `.gitignore` |

---

## 22. Kesimpulan

### 22.1 Yang Berhasil
- Kontrak block device generik (`mcsos_blk_device_t`, `mcsos_blk_ops_t`, `mcsos_ramblk_t`, `mcsos_bcache_t`) berhasil didefinisikan
- Driver RAM block (`ramblk.c`) berhasil melakukan baca/tulis dengan validasi ukuran blok dan storage yang benar
- Buffer cache (`bcache.c`) berhasil didemonstrasikan sebagai write-back sejati (dibuktikan lewat host test dirty-before-flush)
- Audit objek gabungan (`ld -r` → `m14_block_layer.o`) tidak menunjukkan undefined symbol
- Integrasi ke `kmain.c` via script Python berhasil tanpa kendala penyisipan kode berulang
- QEMU smoke test membuktikan integrasi `m14_block_bringup()` berjalan benar tanpa regresi M6-M13
- Isu `.gitignore` yang meng-exclude log evidence M14 berhasil ditemukan dan diperbaiki

### 22.2 Yang Belum Berhasil
- Belum ada driver block device fisik (AHCI/NVMe/virtio-blk)
- Belum ada I/O scheduler
- Buffer cache belum terhubung ke RAMFS/VFS M13 sebagai backing storage persisten
- Kebijakan victim selection cache masih sederhana

### 22.3 Rencana Perbaikan
1. Mengimplementasikan driver block device fisik (mis. virtio-blk untuk kemudahan uji di QEMU)
2. Menghubungkan buffer cache dan block layer M14 dengan RAMFS/VFS M13 sebagai backing storage persisten
3. Mengimplementasikan kebijakan victim selection yang lebih baik (LRU/CLOCK)
4. Memperluas pola `.gitignore` menjadi `!artifacts/**/*.log` agar konsisten dengan `!evidence/**/*.log`

---

## 23. Lampiran

### Lampiran A — Commit Log

```text
ed41fc1 (HEAD -> praktikum-m14-block-device) M14: sertakan log evidence preflight, build, dan QEMU smoke test
5e730c5 M14: block device layer, RAM block driver, buffer cache minimal + kernel integration
37aaa12 (praktikum-m13-vfs-ramfs) M13: integrasi VFS/FD/RAMFS ke kmain dan syscall dispatcher
```

### Lampiran B — Kode Status Block Device

```c
typedef enum {
    MCSOS_BLK_OK      = 0,
    MCSOS_BLK_EINVAL  = 1,
    MCSOS_BLK_ERANGE  = 2
} mcsos_blk_status_t;
```

### Lampiran C — Hasil Host Test Lengkap

```text
M14 host tests PASS
```

(mencakup pengujian `ramblk` baca/tulis dasar, batas `ERANGE`/`EINVAL`, dan perilaku `bcache` hit/miss/write-back sebagaimana dirinci pada Bagian 10 Langkah 7 dan Bagian 12.1)

### Lampiran D — SHA-256 Objek M14

```text
dc243ee2096ee9d74ac64df0a02f3a229482feb898cb2f7f51cf438866d1e423  build/block.o
f86848e89e6aadf6ca006f984c26af38b564397b2358e5e8abfbee84a935dc68  build/ramblk.o
02ef7db9aaf4cbe1310b17769af54df432ac82f001f414451f989ef111cb06fe  build/bcache.o
e2a3314a7e8d9ef38478f84ebc5d6b45bbe8b1fc4d1ce2163802e09ee089fe6e  build/m14_block_layer.o
abfae5e887a778bfe796c51c41317d0b0169c371b3f1493d7688de99ed79b4e7  build/test_m14_block
```

---

## 24. Daftar Referensi

[1] R. H. Arpaci-Dusseau and A. C. Arpaci-Dusseau, *Operating Systems: Three Easy Pieces*, Chapter "I/O Devices" dan "Files and Directories". Madison, WI, USA: Arpaci-Dusseau Books.

[2] Linux Kernel Documentation, *Block Layer*, https://docs.kernel.org/block/index.html

[3] Linux Kernel Documentation, *Writeback Cache*, https://docs.kernel.org/admin-guide/blockdev/index.html

[4] GNU Binutils Manual (`nm`, `readelf`, `objdump`), https://sourceware.org/binutils/docs/

[5] GNU Make Manual, https://www.gnu.org/software/make/manual/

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
| Isu `.gitignore` dan perbaikannya dicatat | Ya |
| Evidence collection terdokumentasi | Ya |

---

## 26. Pernyataan Pengumpulan

Status akhir: **Siap demonstrasi praktikum**

Ringkasan:
Praktikum M14 berhasil membangun lapisan block device untuk MCSOS: antarmuka generik
berbasis vtable, driver RAM block pertama, dan buffer cache minimal dengan kebijakan
write-back yang terbukti lewat host unit test (dirty-before-flush mismatch, cocok setelah
flush). Seluruh objek diaudit sebagai satu unit relokatabel gabungan (`m14_block_layer.o`)
tanpa undefined symbol, dan diintegrasikan ke `kmain.c` lewat `m14_block_bringup()` yang
disisipkan secara aman memakai script Python (melanjutkan mitigasi risiko sejak M12/M13).
Integrasi terverifikasi lolos QEMU smoke test (`m14_block_count=0x40`, `m14_block_size=0x200`,
"[M14] block layer initialized", "[M14] ramblk read/write selftest passed") tanpa regresi
M6-M13. Sempat ditemukan isu `.gitignore` yang meng-exclude log evidence baru di
`artifacts/m14/`, diperbaiki dengan `git add -f` yang ditargetkan dan dicatat sebagai commit
terpisah. Commit akhir tercatat pada hash `ed41fc1` (setelah commit implementasi `5e730c5`)
dengan batasan implementasi yang dicantumkan secara eksplisit (belum ada driver fisik, belum
ada I/O scheduler, belum terhubung ke RAMFS/VFS M13).

---

**Nama:** Suryana
**NIM:** 25832074001

---

## Catatan Penting Mengenai Nama File Screenshot

Nama file screenshot pada laporan ini (misalnya `Screenshot 2026-07-08 165300.png`) disusun
berdasarkan **jam yang terlihat di pojok kanan-bawah taskbar** pada tiap halaman screenshot
di file PDF yang Anda unggah (`Screenshot_M14__664_.pdf`, 28 halaman), mengikuti format
penamaan yang Anda contohkan (`Screenshot YYYY-MM-DD HHMMSS.png`). Karena detik tidak selalu
terbaca jelas dari taskbar, detik ditulis `00` sebagai perkiraan, dan beberapa halaman dengan
menit yang berdekatan (mis. Langkah 12-14, berlangsung antara 17:16-17:19) diestimasi
berdasarkan urutan kronologis di dalam dokumen serta kesesuaian dengan konten M13 (halaman
26 PDF `Screenshot_M13_625_.pdf`) yang menjadi acuan waktu commit `37aaa12` sebagai baseline
sebelum M14 dimulai.

Karena saya tidak memiliki akses langsung ke folder `C:\Users\Surya\OneDrive\Pictures\Screenshots\`,
**silakan cocokkan/ganti nomor halaman dan nama file di atas dengan yang sebenarnya tersimpan
di folder tersebut** sebelum laporan ini dikumpulkan.
