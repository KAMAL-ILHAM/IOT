# Sistem Presensi Berbasis Face Recognition Menggunakan ESP32-CAM dan Dashboard Web

Proyek Ujian Akhir Semester (UAS) Ganjil 2026/2027 — Mata Kuliah **Internet of Things dan Implementasinya (INF4323)**, Program Studi Teknik Informatika, Fakultas Sains dan Teknologi, Universitas Muhammadiyah Kalimantan Timur.

## Anggota Kelompok 10

| No | Nama | NIM | Peran Utama |
| :--- | :--- | :--- | :--- |
| 1 | Kamal Ilham | 2411102441015 | Ketua / Perangkat Keras & Rangkaian |
| 2 | Muhammad Alliyah Tilla Ilwa Fathami | 2411102441199 | Integrasi & Pengujian |
| 3 | Muhammad Rama Fahrezy | 2411102441231 | Pemrograman Mikrokontroler |
| 4 | Muhammad Rizky Raditya | 2411102441228 | Dashboard Web & Backend Server |

## Deskripsi & Arsitektur Sistem

Sistem presensi *contactless* hemat daya (*motion-triggered*) yang memisahkan tugas antara perangkat *edge* dan server lokal:

- **Terminal Pemindai (`firmware/`):** Menggunakan **ESP32-CAM** dan sensor gerak **PIR HC-SR501**. Kamera dan lampu *flash* hanya aktif saat terdeteksi gerakan, menangkap foto wajah setiap 3 detik untuk dikirim via HTTP POST ke server lokal, menayangkan *MJPEG live stream* (port 81), serta memberikan umpan balik melalui **LCD 16x2 I2C**, **LED Hijau/Merah**, dan **Buzzer**. Sistem otomatis masuk mode *auto-sleep* setelah 60 detik tanpa gerakan.
- **Backend & Computer Vision (`backend/`, `cv/`, `ml/`):** Server lokal berbasis **FastAPI (Python)** yang memproses deteksi wajah, mengekstrak *face embedding*, mencocokkannya dengan dataset terdaftar, serta menyimpan log kehadiran ke database.
- **Antarmuka Web (`frontend/`):** Dashboard web berbasis **React + Vite** untuk memantau *live stream* kamera, rekapitulasi presensi *real-time*, manajemen data mahasiswa, dan pengaturan sistem.

## Struktur Repositori

```text
├── firmware/esp32_presensi/   # Kode program mikrokontroler ESP32-CAM (.ino)
├── backend/                   # Server REST API FastAPI & manajemen database
├── cv/                        # Modul deteksi & prapemrosesan citra wajah
├── ml/                        # Ekstraksi face embedding, pencocokan & evaluasi threshold
├── frontend/                  # Dashboard web interaktif (React + Vite)
├── docs/                      # Catatan pengembangan & dokumentasi teknis
└── Dockerfile                 # Konfigurasi container backend
```

## Konfigurasi Pin Perangkat Keras (ESP32-CAM)

| Komponen | Pin Komponen | Pin ESP32-CAM | Tegangan | Keterangan |
| :--- | :--- | :--- | :--- | :--- |
| **Sensor PIR (HC-SR501)** | VCC / GND / OUT | 5V / GND / `GPIO 13` | 5V | Deteksi gerakan pemicu kamera |
| **LCD 16x2 I2C** | VCC / GND / SDA / SCL | 5V / GND / `GPIO 14` / `GPIO 15` | 5V | Menampilkan teks status presensi |
| **LED Hijau + Buzzer 1** | Anoda (+) / Katoda (-) | `GPIO 2` / GND | 3.3V | Indikator berhasil (paralel + resistor 220Ω) |
| **LED Merah + Buzzer 2** | Anoda (+) / Katoda (-) | `GPIO 12` / GND | 3.3V | Indikator ditolak (paralel + resistor 220Ω) |
| **Flash LED Bawaan** | Internal | `GPIO 4` | 3.3V | Pencahayaan tambahan otomatis |

## Cara Menjalankan Sistem

### 1. Menjalankan Backend Server (FastAPI)

```bash
cd backend
pip install -r requirements.txt
uvicorn main:app --host 0.0.0.0 --port 8000 --reload
```

### 2. Menjalankan Frontend Dashboard Web

```bash
cd frontend
npm install
npm run dev
```

### 3. Mengunggah Firmware ke ESP32-CAM

1. Buka file `firmware/esp32_presensi/esp32_presensi.ino` menggunakan Arduino IDE.
2. Sesuaikan konfigurasi `ssid`, `password` Wi-Fi lokal, serta `serverHost` dengan alamat IPv4 laptop/PC yang menjalankan server FastAPI.
3. Pilih board **AI Thinker ESP32-CAM** dan unggah program melalui modul downloader **ESP32-CAM-MB**.
