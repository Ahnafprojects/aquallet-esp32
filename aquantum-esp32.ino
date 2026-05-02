// ================================================================
//  Aquantum ESP32 — Smart Water Meter
//  Hardware : ESP32 + Flow Sensor YF-S201 + Keypad 4x4 + LCD I2C
//
//  Library yang perlu di-install di Arduino IDE (Library Manager):
//    1. Keypad              by Mark Stanley, Alexander Brevig
//    2. LiquidCrystal I2C   by Frank de Brabander
//    3. ArduinoJson         by Benoit Blanchon  (versi 6.x)
//    WiFi & HTTPClient sudah built-in di paket board ESP32.
// ================================================================

#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// -------- Library WiFi & HTTP (BARU) --------
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ================================================================
//  KONFIGURASI — Sesuaikan bagian ini sebelum upload ke ESP32
// ================================================================
const char*   WIFI_SSID     = "NAMA_WIFI";          // Nama jaringan WiFi
const char*   WIFI_PASS     = "PASSWORD_WIFI";       // Password WiFi
const char*   SERVER_URL    = "http://192.168.1.x:3000"; // IP laptop + port backend
const String  PELANGGAN_ID  = "P001";                // ID pelanggan di sistem
// ================================================================

// ================= LCD =================
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ================= FLOW SENSOR =================
volatile int pulseCount = 0;
float flowRate = 0;
float volume   = 0;

unsigned long lastTime = 0;
const int flowPin = 27;

// ================= SALDO =================
float saldo = 0;

// ================= KEYPAD =================
const byte ROWS = 4;
const byte COLS = 4;

char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

byte rowPins[ROWS] = {14, 26, 25, 33};
byte colPins[COLS] = {32, 23, 18, 19};

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// ================= TOKEN =================
String inputToken = "";

// ================= STATUS DARI SERVER (BARU) =================
// true  = valve boleh buka (saldo ada)
// false = server minta tutup (saldo habis)
bool valveOk = true;

// ================= INTERRUPT =================
void IRAM_ATTR countPulse() {
  pulseCount++;
}

// ================================================================
//  FUNGSI BARU: Kirim data sensor ke backend setiap 1 detik
//  Endpoint : POST /api/esp32/data
//  Response : { valve: true/false, status: "ok" }
// ================================================================
void kirimDataKeServer() {
  // Lewati jika WiFi tidak terhubung — ESP32 tetap jalan offline
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  String url = String(SERVER_URL) + "/api/esp32/data";

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(5000); // timeout 5 detik agar tidak freeze

  // Susun JSON body
  StaticJsonDocument<200> doc;
  doc["pelanggan_id"] = PELANGGAN_ID;
  doc["saldo"]        = saldo;
  doc["volume"]       = volume;
  doc["flowRate"]     = flowRate;

  String body;
  serializeJson(doc, body);

  int httpCode = http.POST(body);

  if (httpCode == 200) {
    String respStr = http.getString();

    // Parse valve status dari response server
    StaticJsonDocument<100> resp;
    if (deserializeJson(resp, respStr) == DeserializationError::Ok) {
      valveOk = resp["valve"].as<bool>();
    }
  }
  // Jika HTTP error: abaikan, pakai status valve sebelumnya

  http.end();
}

// ================================================================
//  FUNGSI BARU: Lapor pemakaian token ke backend
//  Endpoint : POST /api/esp32/token
//  Tujuan   : Server mencatat token sudah terpakai (one-time use)
//  Dipanggil hanya setelah validasi lokal berhasil
// ================================================================
void laporTokenKeServer(String kode) {
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  String url = String(SERVER_URL) + "/api/esp32/token";

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(5000);

  StaticJsonDocument<100> doc;
  doc["pelanggan_id"] = PELANGGAN_ID;
  doc["token"]        = kode;

  String body;
  serializeJson(doc, body);

  int httpCode = http.POST(body);

  lcd.clear();

  if (httpCode == 200) {
    // Server terima & konfirmasi saldo baru
    String respStr = http.getString();
    StaticJsonDocument<200> resp;
    if (deserializeJson(resp, respStr) == DeserializationError::Ok) {
      lcd.setCursor(0, 0);
      lcd.print("Server: OK!");
      lcd.setCursor(0, 1);
      lcd.print("Saldo:");
      lcd.print(resp["saldo_baru"].as<float>(), 1);
    }
  } else if (httpCode > 0) {
    // Server tolak (token sudah pernah dipakai di server lain misalnya)
    String respStr = http.getString();
    StaticJsonDocument<200> resp;
    if (deserializeJson(resp, respStr) == DeserializationError::Ok) {
      String msg = resp["message"].as<String>();
      lcd.setCursor(0, 0);
      lcd.print("Server Tolak!");
      lcd.setCursor(0, 1);
      lcd.print(msg.substring(0, 16)); // maks 16 karakter LCD
    }
  } else {
    // Koneksi gagal — tulis di serial tapi jangan crash
    Serial.println("[HTTP] laporToken gagal, code: " + String(httpCode));
    lcd.setCursor(0, 0);
    lcd.print("Server timeout");
  }

  http.end();
  delay(2000);
  lcd.clear();
}

// ================================================================
//  SETUP
// ================================================================
void setup() {
  Serial.begin(115200);

  pinMode(flowPin, INPUT);
  attachInterrupt(digitalPinToInterrupt(flowPin), countPulse, RISING);

  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("AQUANTUM");
  lcd.setCursor(0, 1);
  lcd.print("Smart Water");
  delay(2000);
  lcd.clear();

  // -------- Koneksi WiFi (BARU) --------
  lcd.setCursor(0, 0);
  lcd.print("Connecting WiFi");
  Serial.print("Menghubungkan ke WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.begin(WIFI_SSID, WIFI_PASS);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    lcd.setCursor(attempts % 16, 1);
    lcd.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi terhubung!");
    Serial.print("IP ESP32: ");
    Serial.println(WiFi.localIP());

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi OK!");
    lcd.setCursor(0, 1);
    lcd.print(WiFi.localIP());
    delay(2000);
  } else {
    Serial.println("\nWiFi gagal — mode offline aktif.");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi GAGAL");
    lcd.setCursor(0, 1);
    lcd.print("Mode Offline");
    delay(2000);
  }

  lcd.clear();
  lastTime = millis();
}

// ================================================================
//  LOOP
// ================================================================
void loop() {

  // ===== INPUT KEYPAD =====
  char key = keypad.getKey();

  if (key) {
    if (key == '#') {
      // Tekan # untuk submit token
      prosesToken(inputToken);
      inputToken = "";
    }
    else if (key == '*') {
      // Tekan * untuk hapus input
      inputToken = "";
    }
    else {
      inputToken += key;
    }
  }

  // ===== FLOW SENSOR + KIRIM DATA KE SERVER setiap 1 detik =====
  if (millis() - lastTime >= 1000) {

    detachInterrupt(flowPin);

    // Hitung debit dan volume
    flowRate = pulseCount / 7.5;        // liter/menit
    float liter = flowRate / 60.0;      // liter dalam 1 detik ini
    volume += liter;

    // Konversi: 10 liter = 1 saldo
    saldo -= (liter / 10.0);
    if (saldo < 0) saldo = 0;

    pulseCount = 0;
    lastTime = millis();

    attachInterrupt(digitalPinToInterrupt(flowPin), countPulse, RISING);

    // Kirim data ke backend (BARU)
    kirimDataKeServer();
  }

  // ===== LCD =====
  lcd.setCursor(0, 0);
  lcd.print("S:");
  lcd.print(saldo, 1);
  lcd.print(" V:");
  lcd.print(volume, 1);
  lcd.print("   ");

  // Baris kedua: peringatan saldo habis, atau tampilkan input token
  if (saldo <= 0 || !valveOk) {
    lcd.setCursor(0, 1);
    lcd.print("!! ISI TOKEN !!  ");
  } else {
    lcd.setCursor(0, 1);
    lcd.print("In:");
    lcd.print(inputToken);
    lcd.print("            "); // clear sisa karakter
  }

  delay(200);
}

// ================================================================
//  TOKEN SYSTEM
//  Logika lokal tetap sama — backend dihubungi setelahnya
// ================================================================
void prosesToken(String kode) {

  lcd.clear();
  bool tokenValid = false;

  // Validasi & tambah saldo secara lokal (logika asli tidak diubah)
  if (kode == "1111") {
    saldo += 10;
    valveOk = true; // buka valve setelah topup
    lcd.print("Topup 10");
    tokenValid = true;
  }
  else if (kode == "4444") {
    saldo += 20;
    valveOk = true;
    lcd.print("Topup 20");
    tokenValid = true;
  }
  else {
    lcd.print("Token Salah");
  }

  delay(1500);
  lcd.clear();

  // Laporkan ke backend jika token valid (BARU)
  // Server akan mencatat token ini sudah terpakai (one-time use)
  if (tokenValid) {
    laporTokenKeServer(kode);
  }
}
