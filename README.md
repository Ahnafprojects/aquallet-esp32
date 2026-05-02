# Aquantum ESP32

Firmware untuk Smart Water Meter sistem PDAM Prepaid **Aquantum**.  
Menggabungkan pembacaan flow sensor, input keypad, tampilan LCD, dan sinkronisasi real-time ke backend via WiFi.

---

## Daftar Isi

- [Komponen Hardware](#komponen-hardware)
- [Wiring / Skema Koneksi](#wiring--skema-koneksi)
- [Instalasi Library](#instalasi-library)
- [Konfigurasi](#konfigurasi)
- [Cara Upload ke ESP32](#cara-upload-ke-esp32)
- [Cara Kerja Sistem](#cara-kerja-sistem)
- [Token & Saldo](#token--saldo)
- [Komunikasi dengan Backend](#komunikasi-dengan-backend)
- [Mode Offline](#mode-offline)
- [Tampilan LCD](#tampilan-lcd)
- [Troubleshooting](#troubleshooting)

---

## Komponen Hardware

| Komponen             | Jumlah | Keterangan                        |
|----------------------|--------|-----------------------------------|
| ESP32 DevKit         | 1      | Mikrokontroler utama              |
| Flow Sensor YF-S201  | 1      | Mengukur debit & volume air       |
| Keypad 4×4 Membran   | 1      | Input token topup                 |
| LCD 16×2 I2C         | 1      | Tampilan saldo, volume, dan status|

---

## Wiring / Skema Koneksi

### Flow Sensor YF-S201

| Kabel Sensor | Pin ESP32 |
|--------------|-----------|
| Merah (VCC)  | 3.3V / 5V |
| Hitam (GND)  | GND       |
| Kuning (Data)| GPIO 27   |

### Keypad 4×4

| Keypad Pin | ESP32 GPIO |
|------------|------------|
| Row 1      | 14         |
| Row 2      | 26         |
| Row 3      | 25         |
| Row 4      | 33         |
| Col 1      | 32         |
| Col 2      | 23         |
| Col 3      | 18         |
| Col 4      | 19         |

### LCD 16×2 I2C

| LCD Pin | ESP32 Pin |
|---------|-----------|
| VCC     | 5V        |
| GND     | GND       |
| SDA     | GPIO 21   |
| SCL     | GPIO 22   |

> Alamat I2C default LCD: `0x27`. Jika LCD tidak menyala, coba `0x3F` atau jalankan sketch I2C Scanner untuk menemukan alamat yang benar.

---

## Instalasi Library

Buka Arduino IDE → **Tools → Manage Libraries**, lalu install:

| Library               | Author                          | Versi      |
|-----------------------|---------------------------------|------------|
| `Keypad`              | Mark Stanley, Alexander Brevig  | Latest     |
| `LiquidCrystal I2C`   | Frank de Brabander              | Latest     |
| `ArduinoJson`         | Benoit Blanchon                 | **6.x**    |

> `WiFi` dan `HTTPClient` sudah **built-in** di paket board ESP32 — tidak perlu install terpisah.

### Install Board ESP32 (jika belum)

1. Arduino IDE → **File → Preferences**
2. Tambahkan URL berikut ke *Additional Boards Manager URLs*:
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. **Tools → Board → Boards Manager** → cari `esp32` → Install

---

## Konfigurasi

Edit bagian paling atas file `aquantum-esp32.ino` sebelum upload:

```cpp
const char*   WIFI_SSID    = "NAMA_WIFI";              // Nama jaringan WiFi
const char*   WIFI_PASS    = "PASSWORD_WIFI";           // Password WiFi
const char*   SERVER_URL   = "http://192.168.1.x:3000"; // IP laptop + port backend
const String  PELANGGAN_ID = "P001";                    // ID pelanggan di sistem
```

### Cara menemukan IP laptop

```bash
# Mac / Linux
ifconfig | grep "inet " | grep -v 127.0.0.1

# Windows (Command Prompt)
ipconfig
```

Gunakan IP yang muncul di bagian WiFi/WLAN, contoh: `192.168.1.15`.  
Pastikan **laptop dan ESP32 terhubung ke WiFi yang sama**.

---

## Cara Upload ke ESP32

1. Hubungkan ESP32 ke laptop via kabel USB.
2. Arduino IDE → **Tools → Board** → pilih `ESP32 Dev Module`.
3. **Tools → Port** → pilih port COM/tty yang sesuai.
4. Klik tombol **Upload** (→).
5. Tunggu hingga muncul `Done uploading`.
6. Buka **Serial Monitor** (baud rate `115200`) untuk melihat log koneksi WiFi dan IP ESP32.

---

## Cara Kerja Sistem

```
┌─────────────────────────────────────────────────────┐
│                     LOOP UTAMA                      │
│                                                     │
│  Keypad input ──► '#' ditekan ──► prosesToken()     │
│                   '*' ditekan ──► hapus input        │
│                                                     │
│  Setiap 1 detik:                                    │
│    1. Baca pulsa flow sensor                        │
│    2. Hitung flowRate, volume, kurangi saldo        │
│    3. Kirim data ke backend (POST /api/esp32/data)  │
│    4. Terima status valve dari server               │
│                                                     │
│  LCD update setiap 200ms                            │
└─────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────┐
│                   PROSES TOKEN                      │
│                                                     │
│  1. Validasi token secara lokal                     │
│     "1111" ──► +10 saldo                            │
│     "4444" ──► +20 saldo                            │
│     Lainnya ──► "Token Salah" di LCD                │
│                                                     │
│  2. Jika valid ──► lapor ke backend                 │
│     POST /api/esp32/token                           │
│     Server mencatat token sudah terpakai            │
│     (mencegah token dipakai ulang)                  │
└─────────────────────────────────────────────────────┘
```

---

## Token & Saldo

### Konversi

| Saldo | Setara Air  |
|-------|-------------|
| 1     | 10 liter    |
| 10    | 100 liter   |
| 20    | 200 liter   |

> Saldo berkurang otomatis: setiap **10 liter** air mengalir, **1 saldo** terpotong.

### Token Preset

| Kode   | Saldo Ditambah | Air        |
|--------|----------------|------------|
| `1111` | +10 saldo      | +100 liter |
| `4444` | +20 saldo      | +200 liter |

### Cara Input Token di Keypad

| Tombol | Fungsi                       |
|--------|------------------------------|
| `0–9`  | Masukkan angka token         |
| `#`    | Konfirmasi / submit token    |
| `*`    | Hapus input, mulai dari awal |

Contoh: tekan `1` `1` `1` `1` lalu `#` → saldo bertambah 10.

---

## Komunikasi dengan Backend

### POST `/api/esp32/data` — Setiap 1 detik

Mengirim data sensor terkini ke server.

**Request:**
```json
{
  "pelanggan_id": "P001",
  "saldo": 44.5,
  "volume": 121.3,
  "flowRate": 1.5
}
```

**Response:**
```json
{
  "valve": true,
  "status": "ok"
}
```

Jika `valve: false` → LCD menampilkan `!! ISI TOKEN !!`.

---

### POST `/api/esp32/token` — Saat token dimasukkan

Melaporkan token yang baru dipakai agar server mencatatnya sebagai sudah terpakai.

**Request:**
```json
{
  "pelanggan_id": "P001",
  "token": "1111"
}
```

**Response berhasil:**
```json
{
  "valid": true,
  "nilai": 10,
  "saldo_baru": 54.5,
  "message": "Topup berhasil! +10 saldo (+100 liter)"
}
```

---

## Mode Offline

Jika WiFi tidak tersedia atau terputus di tengah jalan:

- ESP32 **tetap berjalan normal** — flow sensor, keypad, dan LCD tetap aktif.
- Token lokal (`1111` / `4444`) tetap bisa digunakan untuk menambah saldo.
- Data **tidak dikirim** ke backend selama offline.
- Begitu WiFi terhubung kembali, pengiriman data otomatis berlanjut.

> Data yang terlewat selama offline **tidak dikirim ulang** — hanya data real-time saat koneksi aktif yang dikirim.

---

## Tampilan LCD

### Kondisi Normal

```
S:45.5 V:120.3
In:_
```

| Baris | Isi                                          |
|-------|----------------------------------------------|
| 1     | `S:` = saldo saat ini, `V:` = total volume   |
| 2     | `In:` = angka token yang sedang diketik      |

### Saldo Habis

```
S:0.0  V:210.5
!! ISI TOKEN !!
```

### Saat Topup Berhasil

```
Topup 10
```

Lalu jika WiFi aktif, berganti ke konfirmasi server:

```
Server: OK!
Saldo:54.5
```

### Saat Startup

```
AQUANTUM
Smart Water
```

```
Connecting WiFi
...............
```

---

## Troubleshooting

| Masalah | Kemungkinan Penyebab | Solusi |
|---------|----------------------|--------|
| LCD tidak menyala | Alamat I2C salah | Jalankan I2C Scanner, ganti `0x27` ke alamat yang ditemukan |
| WiFi gagal terhubung | SSID/password salah | Periksa kembali `WIFI_SSID` dan `WIFI_PASS` |
| `ECONNREFUSED` di backend | Backend tidak jalan | Jalankan `npm start` di folder `aquantum-backend` |
| Token diterima lokal tapi server tolak | Token sudah dipakai sebelumnya | Gunakan token baru dari admin (`POST /api/admin/generate-token`) |
| Flow sensor tidak terbaca | Pin salah / interrupt bentrok | Pastikan `flowPin = 27` dan tidak dipakai pin lain |
| LCD menampilkan karakter aneh | Kabel I2C longgar | Periksa sambungan SDA/SCL |
| Serial Monitor kosong | Baud rate salah | Set ke `115200` |
