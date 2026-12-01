# Pengukur Kadar Air Kayu — ESP32 + Probe Resistif + LCD I2C

Kayu 25 persen air? Furniturmu bisa melengkung dalam sebulan. Alat kecil
ini menusukkan dua paku ke kayu dan langsung tahu kadar airnya — hasilnya
tampil di LCD, dan kalau kadar air di atas 20%, buzzer berbunyi dan LED
merah menyala supaya kayu basah tidak keburu dipotong.

> 🎥 **Video demo (YouTube Shorts):** https://www.youtube.com/shorts/vZagYl3ArrY

## Cara kerja

Kayu basah menghantar listrik lebih baik daripada kayu kering: resistansi
kayu turun saat kadar air naik. Dua paku ditusuk ke kayu sejauh 2 cm dan
dihubungkan seri dengan resistor referensi 10k ohm membentuk pembagi
tegangan; tegangan di titik tengah dibaca ESP32 lewat ADC 12-bit.

ESP32 membaca tegangan itu, merata-rata 10 sampel supaya angka stabil,
mengonversinya jadi persen kadar air dengan kalibrasi dua titik (kayu
kering acuan dan kayu basah acuan), lalu menampilkannya di LCD 16x2 I2C
tiap detik.

Kayu kering untuk furnitur umumnya di bawah 12–15% kadar air; kayu di
atas 20% berisiko jamur dan melengkung. Di atas 20%, buzzer berbunyi dan
LED merah menyala. Di bawah 12%, LED hijau menyala: kayu aman dipotong.
Di antaranya, statusnya LEMBAP dan kedua LED menyala.

Pembagi tegangan memakai resistor referensi ke **3V3, bukan 5V** — supaya
tegangan di titik tengah tidak pernah melewati 3,3 V (batas ADC ESP32)
saat kayu sangat kering dan resistansinya mencapai mega-ohm.

## Wiring

| Komponen | Pin modul | ESP32 / lain |
|---|---|---|
| Probe paku 1 | — | Resistor referensi 10k ohm → 3V3 |
| Probe paku 2 | — | GND |
| Titik tengah pembagi | — | GPIO34 (ADC1) |
| LCD 16x2 I2C (0x27) | SDA | GPIO21 |
| LCD 16x2 I2C (0x27) | SCL | GPIO22 |
| LCD 16x2 I2C (0x27) | VCC | 5V (VIN) |
| LCD 16x2 I2C (0x27) | GND | GND |
| Buzzer aktif HIGH | + | GPIO25 |
| Buzzer aktif HIGH | − | GND |
| LED merah + resistor 220 Ω | anoda | GPIO33 |
| LED merah | katoda | GND |
| LED hijau + resistor 220 Ω | anoda | GPIO32 |
| LED hijau | katoda | GND |
| Tombol kalibrasi (INPUT_PULLUP) | kaki 1 | GPIO27 |
| Tombol kalibrasi | kaki 2 | GND |
| ESP32 | USB | Adaptor USB 5V |

Skema lengkap: [`schematic.png`](schematic.png)

## Konfigurasi

Semua pengaturan ada di bagian atas sketch
[`PengukurKadarAirKayu/PengukurKadarAirKayu.ino`](PengukurKadarAirKayu/PengukurKadarAirKayu.ino):

- `RESISTOR_REFERENSI_OHM = 10000` — resistor referensi pembagi tegangan
- `ADC_KERING_AWAL = 3800` — nilai ADC saat probe di kayu kering, sekitar 10%
- `ADC_BASAH_AWAL = 800` — nilai ADC saat probe di kayu basah, sekitar 30%
- `KADAR_KERING_PERSEN = 10,0`, `KADAR_BASAH_PERSEN = 30,0` — kadar air acuan
  dua titik kalibrasi
- `BATAS_KERING_PERSEN = 12,0` — di bawah ini kayu aman dipotong (LED hijau)
- `BATAS_BASAH_PERSEN = 20,0` — di atas ini buzzer bunyi (LED merah)
- `JUMLAH_SAMPEL = 10`, `INTERVAL_UKUR_MS = 1000` — rata-rata dan
  interval tampil di LCD

## Kalibrasi

Lakukan sekali per jenis kayu — tiap jenis kayu punya kurva resistansi
yang sedikit berbeda:

1. Titik kering: tusuk paku ke kayu kering acuan (kayu yang sudah lama
   dijemur, sekitar 10%), tekan tombol kalibrasi sekali. Nilai ADC saat
   itu disimpan sebagai titik kering baru (tampil di Serial Monitor).
2. Titik basah: nilai awal 800 (sekitar 30%) sudah cukup untuk pemakaian
   umum; kalau mau akurat, tusuk paku ke kayu basah acuan (direndam
   semalam, sekitar 30%), baca nilai ADC dari Serial Monitor, lalu isi
   ke `ADC_BASAH_AWAL`.

Jangan tusuk paku ke kayu yang masih dicat atau berlapis vernis — lapisan
itu isolator dan bacaannya jadi salah.

## Verifikasi compile

Sketch terverifikasi compile dengan Arduino CLI 1.6.0, ESP32 core 4.0.0:

- Sketch memakai **323.173 byte (24%)** dari program storage
- Variabel global memakai **24.728 byte (7%)** dari dynamic memory
- Library: LiquidCrystal_I2C 1.1.2 (lihat folder `libraries/`)

## Library yang dipakai

- LiquidCrystal_I2C 1.1.2 — lihat `libraries/LiquidCrystal_I2C.zip`
