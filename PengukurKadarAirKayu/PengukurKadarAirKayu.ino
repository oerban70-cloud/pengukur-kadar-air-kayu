/*
 * Video YouTube (Short): https://www.youtube.com/shorts/vZagYl3ArrY
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

// PengukurKadarAirKayu — Pengukur kadar air kayu dengan probe resistif
// (ESP32 + dua paku elektroda + LCD I2C + buzzer + tombol kalibrasi)
// ---------------------------------------------------------------------------
// Dua paku ditusuk ke kayu sejauh 2 cm. Kayu basah menghantar listrik
// lebih baik daripada kayu kering, jadi resistansi kayu turun saat kadar
// air naik. Paku dihubungkan seri dengan resistor referensi 10k ohm
// membentuk pembagi tegangan; tegangan di titik tengah dibaca ESP32
// lewat ADC 12-bit, dirata-rata 10 sampel, lalu dikonversi jadi persen
// kadar air dengan kalibrasi dua titik. Hasilnya tampil di LCD 16x2
// I2C tiap detik.
//
// Kayu kering untuk furnitur umumnya di bawah 12-15% kadar air; kayu
// di atas 20% berisiko jamur dan melengkung. Kalau kadar air di atas
// 20%, buzzer berbunyi dan LED merah menyala. Kalau di bawah 12%,
// LED hijau menyala: kayu aman dipotong.
//
// Kalibrasi (lakukan sekali per jenis kayu, lihat tombol di bawah):
//   1. Titik kering: tusuk paku ke kayu kering acuan (kayu yang sudah
//      lama dijemur, sekitar 10%), tekan tombol kalibrasi sekali.
//      Nilai ADC saat itu disimpan sebagai titik kering.
//   2. Titik basah: nilai awal 800 (sekitar 30%) sudah cukup untuk
//      pemakaian umum; kalau mau akurat, tusuk paku ke kayu basah
//      acuan (direndam semalam, sekitar 30%), lalu ubah
//      ADC_BASAH_AWAL di bawah dengan nilai dari Serial Monitor.
//   Tiap jenis kayu punya kurva resistansi yang sedikit berbeda, jadi
//   kalibrasi per jenis kayu memberi angka paling akurat.
//
// Wiring (lihat schematic.png):
//   Probe paku 1 -> resistor referensi 10k ohm -> 3V3
//   Probe paku 2 -> GND
//   Titik tengah (paku 1 / resistor) -> GPIO34 (ADC1)
//   LCD 16x2 I2C (0x27) SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V, GND -> GND
//   Buzzer aktif HIGH   +  -> GPIO25, - -> GND
//   LED merah (seri resistor 220 ohm)  anoda -> GPIO33, katoda -> GND
//   LED hijau (seri resistor 220 ohm)  anoda -> GPIO32, katoda -> GND
//   Tombol kalibrasi (tanpa resistor luar, INPUT_PULLUP) -> GPIO27, GND
//   ESP32 dicatu USB 5V.
//   PERHATIAN: jangan tusuk paku ke kayu yang masih dicat atau
//   berlapis vernis — lapisan itu isolator dan bacaannya jadi salah.
//
// Library yang dipakai:
//   LiquidCrystal_I2C 1.1.2 (lihat folder libraries/)
// ---------------------------------------------------------------------------

#include <LiquidCrystal_I2C.h>
#include <Wire.h>

// ------------------------- Konfigurasi -------------------------------------
// Pin probe dan aktuator.
constexpr uint8_t PIN_PROBE_ADC        = 34;  // titik tengah pembagi tegangan
constexpr uint8_t PIN_BUZZER           = 25;  // buzzer aktif HIGH
constexpr uint8_t PIN_LED_MERAH        = 33;  // LED merah alarm, aktif HIGH
constexpr uint8_t PIN_LED_HIJAU        = 32;  // LED hijau normal, aktif HIGH
constexpr uint8_t PIN_TOMBOL_KALIBRASI = 27;  // tombol aktif LOW (INPUT_PULLUP)

// Pin I2C LCD (pin default Wire ESP32).
constexpr uint8_t PIN_LCD_SDA = 21;
constexpr uint8_t PIN_LCD_SCL = 22;

// Alamat dan ukuran LCD.
constexpr uint8_t LCD_ALAMAT = 0x27;
constexpr uint8_t LCD_KOLOM  = 16;
constexpr uint8_t LCD_BARIS  = 2;

// ADC ESP32: resolusi 12 bit, referensi 3,3 V (3300 mV).
constexpr uint16_t ADC_MAKS             = 4095;
constexpr float    ADC_TEGANGAN_REF_MV  = 3300.0f;

// Pembagi tegangan: resistor referensi seri dengan resistansi kayu.
constexpr float RESISTOR_REFERENSI_OHM = 10000.0f;  // 10k ohm

// Kalibrasi dua titik (lihat cara kalibrasi di header). Satuan ADC mentah.
// Kayu kering (resistansi mega-ohm) memberi tegangan mendekati 3,3 V,
// kayu basah (resistansi kilo-ohm) menarik tegangan ke bawah.
constexpr uint16_t ADC_KERING_AWAL = 3800;  // probe di kayu kering, ~10%
constexpr uint16_t ADC_BASAH_AWAL  = 800;   // probe di kayu basah, ~30%

// Kadar air acuan untuk dua titik kalibrasi (persen).
constexpr float KADAR_KERING_PERSEN = 10.0f;
constexpr float KADAR_BASAH_PERSEN  = 30.0f;

// Batas status kayu (persen kadar air).
constexpr float BATAS_KERING_PERSEN = 12.0f;  // di bawah ini kayu aman dipotong
constexpr float BATAS_BASAH_PERSEN  = 20.0f;  // di atas ini buzzer bunyi
constexpr float KADAR_MAKS_PERSEN   = 40.0f;  // batas tampil di LCD

// Sampling, interval ukur, dan debounce tombol.
constexpr uint8_t  JUMLAH_SAMPEL       = 10;    // sampel yang dirata-rata
constexpr uint32_t JEDA_SAMPEL_MS      = 20;    // jeda antar sampel
constexpr uint32_t INTERVAL_UKUR_MS    = 1000;  // ukur dan tampil tiap 1 detik
constexpr uint32_t DEBOUNCE_TOMBOL_MS  = 50;    // anti bouncing tombol
constexpr uint32_t BAUD_SERIAL         = 115200;

// ------------------------- Objek global ------------------------------------
LiquidCrystal_I2C lcd(LCD_ALAMAT, LCD_KOLOM, LCD_BARIS);

uint32_t waktuUkurTerakhir = 0;   // millis() pengukuran terakhir
uint16_t adcKering = ADC_KERING_AWAL;  // titik kalibrasi kering (bisa diubah tombol)
uint16_t adcBasah  = ADC_BASAH_AWAL;   // titik kalibrasi basah

bool     tombolTerakhir = HIGH;    // status tombol sebelumnya (INPUT_PULLUP)
uint32_t waktuTombolTerakhir = 0;  // millis() perubahan tombol terakhir

// ------------------------- Fungsi ------------------------------------------
// Baca tegangan di titik tengah pembagi (mV), rata-rata dari beberapa
// sampel supaya angka di LCD tidak lompat-lompat.
float bacaTeganganProbeMv() {
  uint32_t jumlah = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    jumlah += analogRead(PIN_PROBE_ADC);
    delay(JEDA_SAMPEL_MS);
  }
  float rataRata = jumlah / static_cast<float>(JUMLAH_SAMPEL);
  return rataRata * ADC_TEGANGAN_REF_MV / ADC_MAKS;
}

// Baca nilai ADC mentah rata-rata (untuk kalibrasi tombol).
uint16_t bacaAdcProbe() {
  uint32_t jumlah = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    jumlah += analogRead(PIN_PROBE_ADC);
    delay(JEDA_SAMPEL_MS);
  }
  return static_cast<uint16_t>(jumlah / JUMLAH_SAMPEL);
}

// Hitung resistansi kayu (ohm) dari tegangan pembagi:
//   Vout = 3,3 V * Rkayu / (Rref + Rkayu)
//   -> Rkayu = Rref * Vout / (3,3 V - Vout)
float teganganKeResistansiKayu(float teganganMv) {
  if (teganganMv >= ADC_TEGANGAN_REF_MV - 1.0f) {
    return 10000000.0f;  // paku tidak menancap / kayu sangat kering
  }
  return RESISTOR_REFERENSI_OHM * teganganMv
         / (ADC_TEGANGAN_REF_MV - teganganMv);
}

// Ubah tegangan probe (mV) menjadi persen kadar air memakai kalibrasi
// dua titik: tegangan titik kering = KADAR_KERING_PERSEN, tegangan titik
// basah = KADAR_BASAH_PERSEN. Hasil dibatasi 0-40%.
float teganganKeKadarAir(float teganganMv) {
  float teganganKeringMv = adcKering * ADC_TEGANGAN_REF_MV / ADC_MAKS;
  float teganganBasahMv  = adcBasah * ADC_TEGANGAN_REF_MV / ADC_MAKS;
  float rentangMv = teganganKeringMv - teganganBasahMv;
  float kadar = KADAR_KERING_PERSEN
                + (teganganKeringMv - teganganMv) / rentangMv
                  * (KADAR_BASAH_PERSEN - KADAR_KERING_PERSEN);
  return constrain(kadar, 0.0f, KADAR_MAKS_PERSEN);
}

// Status kayu dari persen kadar air: 0 = KERING, 1 = LEMBAP, 2 = BASAH.
uint8_t statusKayu(float kadarPersen) {
  if (kadarPersen > BATAS_BASAH_PERSEN) {
    return 2;
  }
  if (kadarPersen >= BATAS_KERING_PERSEN) {
    return 1;
  }
  return 0;
}

// Tampilkan persen kadar air dan status di LCD (baris 1: angka,
// baris 2: status).
void tampilLcd(float kadarPersen, uint8_t status) {
  lcd.setCursor(0, 0);
  lcd.print("Air: ");
  lcd.print(kadarPersen, 1);
  lcd.print(" %     ");
  lcd.setCursor(0, 1);
  if (status == 2) {
    lcd.print("BASAH! JEMUR DULU");
  } else if (status == 1) {
    lcd.print("LEMBAP - AWAS");
  } else {
    lcd.print("KERING - AMAN");
  }
}

// Atur alarm: BASAH -> buzzer bunyi, LED merah nyala. KERING -> buzzer
// diam, LED hijau nyala. LEMBAP -> buzzer diam, kedua LED nyala.
void aturAlarm(uint8_t status) {
  digitalWrite(PIN_BUZZER, status == 2 ? HIGH : LOW);
  digitalWrite(PIN_LED_MERAH, status >= 1 ? HIGH : LOW);
  digitalWrite(PIN_LED_HIJAU, status <= 1 ? HIGH : LOW);
}

// Cek tombol kalibrasi (debounce): sekali tekan saat paku tertusuk di
// kayu kering acuan -> simpan ADC saat itu sebagai titik kering baru.
void cekTombolKalibrasi() {
  bool tombol = digitalRead(PIN_TOMBOL_KALIBRASI);
  uint32_t sekarang = millis();
  if (tombol != tombolTerakhir
      && sekarang - waktuTombolTerakhir >= DEBOUNCE_TOMBOL_MS) {
    waktuTombolTerakhir = sekarang;
    tombolTerakhir = tombol;
    if (tombol == LOW) {  // tombol ditekan (aktif LOW)
      adcKering = bacaAdcProbe();
      Serial.print("Kalibrasi kering disimpan, ADC = ");
      Serial.println(adcKering);
      lcd.setCursor(0, 1);
      lcd.print("KALIBRASI OK!   ");
      delay(800);
    }
  }
}

void setup() {
  Serial.begin(BAUD_SERIAL);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED_MERAH, OUTPUT);
  pinMode(PIN_LED_HIJAU, OUTPUT);
  pinMode(PIN_TOMBOL_KALIBRASI, INPUT_PULLUP);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_LED_MERAH, LOW);
  digitalWrite(PIN_LED_HIJAU, HIGH);

  Wire.begin(PIN_LCD_SDA, PIN_LCD_SCL);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Pengukur Kadar");
  lcd.setCursor(0, 1);
  lcd.print("Air Kayu ESP32");

  Serial.println("Pengukur kadar air kayu siap.");
  Serial.println("Tusuk 2 paku ke kayu, tekan tombol untuk kalibrasi kering.");
  delay(1500);
  lcd.clear();
}

void loop() {
  cekTombolKalibrasi();

  uint32_t sekarang = millis();
  if (sekarang - waktuUkurTerakhir < INTERVAL_UKUR_MS) {
    return;
  }
  waktuUkurTerakhir = sekarang;

  float teganganMv = bacaTeganganProbeMv();
  float kadarPersen = teganganKeKadarAir(teganganMv);
  uint8_t status = statusKayu(kadarPersen);

  tampilLcd(kadarPersen, status);
  aturAlarm(status);

  Serial.print("Tegangan: ");
  Serial.print(teganganMv, 0);
  Serial.print(" mV, R kayu: ");
  Serial.print(teganganKeResistansiKayu(teganganMv) / 1000.0f, 1);
  Serial.print(" kohm, Kadar: ");
  Serial.print(kadarPersen, 1);
  Serial.print(" %, ");
  Serial.println(status == 2 ? "BASAH" : (status == 1 ? "LEMBAP" : "KERING"));
}
