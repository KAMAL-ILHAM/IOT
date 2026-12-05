#include "esp_camera.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// --- KONFIGURASI WIFI & DOMAIN HOSTING PERMANEN ---
const char* ssid = "RUMAH MUNGIL";
const char* password = "kekasihterbaik";

// GANTI DENGAN DOMAIN HUGGING FACE SPACES ANDA (tanpa https://)
const char* serverHost = "kamal-ilham-presensi-api.hf.space";
const int serverPort = 443;
const char* serverPath = "/recognize";

// --- DEFINISI PIN ---
#define SDA_PIN 14
#define SCL_PIN 15
#define PIR_PIN 13
#define BUZZER_PIN 12
#define LED_HIJAU 2
#define LED_MERAH 4

// --- PIN KAMERA AI-THINKER ---
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

LiquidCrystal_I2C lcd(0x27, 16, 2);

int statusPIRSebelumnya = LOW;
unsigned long waktuTerakhirJepret = 0;
const unsigned long jedaMinimal = 5000;

void tampilLCD(String baris1, String baris2) {
  while (baris1.length() < 16) baris1 += " ";
  while (baris2.length() < 16) baris2 += " ";
  
  lcd.setCursor(0, 0);
  lcd.print(baris1.substring(0, 16));
  delay(5);
  lcd.setCursor(0, 1);
  lcd.print(baris2.substring(0, 16));
  delay(5);
}

String ambilFieldJSON(String json, String key) {
  String cari = "\"" + key + "\":\"";
  int idxAwal = json.indexOf(cari);
  if (idxAwal == -1) return "";
  idxAwal += cari.length();
  int idxAkhir = json.indexOf("\"", idxAwal);
  if (idxAkhir == -1) return "";
  return json.substring(idxAwal, idxAkhir);
}

// Mengirim foto ke FastAPI Online via HTTPS (Port 443) multipart/form-data
int kirimKeFastAPI(camera_fb_t * fb, String &barisAtas, String &barisBawah) {
  WiFiClientSecure client;
  client.setInsecure(); // Lewati verifikasi sertifikat SSL agar hemat RAM ESP32
  client.setTimeout(15000);

  Serial.printf("Menghubungkan HTTPS ke %s...\n", serverHost);
  if (!client.connect(serverHost, serverPort)) {
    Serial.println("Koneksi HTTPS gagal!");
    barisAtas = "Server Offline!";
    barisBawah = "Cek Internet/URL";
    return 0;
  }

  String boundary = "----ESP32Boundary7MA4YWxkTrZu0gW";
  String head = "--" + boundary + "\r\n"
                "Content-Disposition: form-data; name=\"foto\"; filename=\"presensi.jpg\"\r\n"
                "Content-Type: image/jpeg\r\n\r\n";
  String tail = "\r\n--" + boundary + "--\r\n";

  uint32_t totalLen = head.length() + fb->len + tail.length();

  client.println("POST " + String(serverPath) + " HTTP/1.1");
  client.println("Host: " + String(serverHost));
  client.println("Content-Length: " + String(totalLen));
  client.println("Content-Type: multipart/form-data; boundary=" + boundary);
  client.println("Connection: close");
  client.println();

  client.print(head);

  uint8_t *fbBuf = fb->buf;
  size_t fbLen = fb->len;
  for (size_t n = 0; n < fbLen; n += 1024) {
    if (n + 1024 < fbLen) {
      client.write(fbBuf, 1024);
      fbBuf += 1024;
    } else if (fbLen % 1024 > 0) {
      size_t remainder = fbLen % 1024;
      client.write(fbBuf, remainder);
    }
  }

  client.print(tail);

  unsigned long mulaiTunggu = millis();
  while (client.available() == 0) {
    if (millis() - mulaiTunggu > 15000) {
      Serial.println("Timeout menunggu balasan server!");
      client.stop();
      barisAtas = "Server Timeout!";
      barisBawah = "Coba Lagi...";
      return 0;
    }
    delay(10);
  }

  String statusLine = client.readStringUntil('\n');
  int httpCode = 0;
  int spasi1 = statusLine.indexOf(' ');
  if (spasi1 != -1) {
    httpCode = statusLine.substring(spasi1 + 1, spasi1 + 4).toInt();
  }

  String body = "";
  bool mulaiBody = false;
  while (client.available()) {
    String line = client.readStringUntil('\n');
    if (line == "\r") {
      mulaiBody = true;
      continue;
    }
    if (mulaiBody) {
      body += line;
    }
  }
  client.stop();

  Serial.printf("HTTP Code: %d\n", httpCode);
  Serial.println("Response JSON: " + body);

  if (httpCode == 200) {
    String nama = ambilFieldJSON(body, "nama");
    if (nama == "") nama = "Terverifikasi";

    if (body.indexOf("\"already_recorded\":true") != -1 || body.indexOf("\"already_recorded\": true") != -1) {
      barisAtas = "Sudah Absen:";
      barisBawah = nama;
    } else {
      barisAtas = "Hadir Tercatat:";
      barisBawah = nama;
    }
    return 200;
  } else if (httpCode == 404) {
    barisAtas = "Wajah Ditolak!";
    barisBawah = "Tidak Dikenali";
    return 404;
  } else if (httpCode == 400 || httpCode == 422) {
    barisAtas = "Wajah Tdk Jelas";
    barisBawah = "Hadap Kamera";
    return httpCode;
  } else {
    barisAtas = "Error Server";
    barisBawah = "HTTP: " + String(httpCode);
    return httpCode;
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PIR_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_HIJAU, OUTPUT);
  pinMode(LED_MERAH, OUTPUT);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(50000);
  delay(100);
  
  lcd.init();
  delay(50);
  lcd.backlight();
  tampilLCD("Sistem Presensi", "Menghubungkan...");

  digitalWrite(LED_HIJAU, HIGH);
  digitalWrite(BUZZER_PIN, HIGH);
  delay(150);
  digitalWrite(LED_HIJAU, LOW);
  digitalWrite(BUZZER_PIN, LOW);
  delay(50);

  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 10000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  if (psramFound()) {
    config.frame_size = FRAMESIZE_VGA;
    config.jpeg_quality = 10;
    config.fb_count = 2;
    config.fb_location = CAMERA_FB_IN_PSRAM;
  } else {
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = 15;
    config.fb_count = 1;
    config.fb_location = CAMERA_FB_IN_DRAM;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    tampilLCD("Kamera Error!", "Kode: 0x" + String(err, HEX));
    digitalWrite(LED_MERAH, HIGH);
    while (true) delay(1000);
  }

  WiFi.disconnect(true);
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int percobaan = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    percobaan++;
    if (percobaan > 40) {
      tampilLCD("WiFi Gagal!", "Cek SSID/Pass");
      while (true) delay(1000);
    }
  }

  lcd.init();
  delay(20);
  tampilLCD("Siap Presensi", "Dekatkan Wajah");
}

void loop() {
  int gerakan = digitalRead(PIR_PIN);
  unsigned long sekarang = millis();

  if (gerakan == HIGH && statusPIRSebelumnya == LOW && (sekarang - waktuTerakhirJepret > jedaMinimal)) {
    waktuTerakhirJepret = sekarang;

    tampilLCD("Wajah Terdeteksi", "Mengirim Cloud..");
    delay(150);

    camera_fb_t * fb = esp_camera_fb_get();
    if (fb) {
      String barisAtas = "";
      String barisBawah = "";
      int status = kirimKeFastAPI(fb, barisAtas, barisBawah);
      esp_camera_fb_return(fb);

      if (status == 200) {
        digitalWrite(LED_HIJAU, HIGH);
        digitalWrite(BUZZER_PIN, HIGH);
        delay(200);
        digitalWrite(BUZZER_PIN, LOW);
        delay(50);

        tampilLCD(barisAtas, barisBawah);
        delay(2500);
        digitalWrite(LED_HIJAU, LOW);
      } else {
        digitalWrite(LED_MERAH, HIGH);
        digitalWrite(BUZZER_PIN, HIGH);
        delay(500);
        digitalWrite(BUZZER_PIN, LOW);
        delay(50);

        tampilLCD(barisAtas, barisBawah);
        delay(2500);
        digitalWrite(LED_MERAH, LOW);
      }
    } else {
      digitalWrite(LED_MERAH, HIGH);
      tampilLCD("Gagal Jepret!", "Coba Lagi...");
      delay(1500);
      digitalWrite(LED_MERAH, LOW);
    }

    tampilLCD("Siap Presensi", "Dekatkan Wajah");
  }

  statusPIRSebelumnya = gerakan;
  delay(100);
}