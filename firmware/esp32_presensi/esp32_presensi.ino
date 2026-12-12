#include "esp_camera.h"
#include "esp_http_server.h"
#include <WiFi.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// --- KONFIGURASI WIFI & SERVER LOKAL LAPTOP ---
const char* ssid = "iPhone2";
const char* password = "*******";

const char* serverHost = "172.20.10.6";
const int serverPort = 8000;
const char* recognizePath = "/recognize";
const char* previewPath = "/iot/preview";

// --- DEFINISI PIN ---
#define SDA_PIN 14
#define SCL_PIN 15
#define PIR_PIN 13
#define ALERT_PIN 12      // Pin IO12: LED Merah + Buzzer 2 (Indikator Gagal)
#define LED_HIJAU 2       // Pin IO2 : LED Hijau + Buzzer 1 (Indikator Berhasil)
#define FLASH_LED_PIN 4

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
httpd_handle_t stream_httpd = NULL;

volatile bool modeAktifPIR = false;
bool sedangPersiapan = false;
unsigned long waktuGerakanTerakhir = 0;
unsigned long waktuMulaiPersiapan = 0;
unsigned long waktuTerakhirScan = 0;

const unsigned long timeoutKameraMati = 60000; // Kamera baru mati jika tidak ada orang selama 1 menit (60 detik)
const unsigned long jedaPersiapanWajah = 4000; // Waktu ancang-ancang 4 detik saat baru terdeteksi PIR
const unsigned long intervalScanWajah = 4000;  // Jeda antar scan berikutnya (4 detik)

void tampilLCD(String baris1, String baris2) {
  while (baris1.length() < 16) baris1 += " ";
  while (baris2.length() < 16) baris2 += " ";

  lcd.setCursor(0, 0);
  lcd.print(baris1.substring(0, 16));
  lcd.setCursor(0, 1);
  lcd.print(baris2.substring(0, 16));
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

// Handler HTTP MJPEG Stream Lokal (Port 81) - Tetap Nyala Saat Pemindaian Berlangsung
static esp_err_t stream_handler(httpd_req_t *req) {
  camera_fb_t * fb = NULL;
  esp_err_t res = ESP_OK;
  char part_buf[64];

  httpd_resp_set_type(req, "multipart/x-mixed-replace;boundary=frame");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");

  while (true) {
    // Stream hanya berhenti jika PIR sudah timeout (60 detik tanpa gerakan)
    if (!modeAktifPIR) {
      delay(35);
      continue;
    }

    fb = esp_camera_fb_get();
    if (!fb) {
      delay(10);
      continue;
    }

    size_t hlen = snprintf(part_buf, 64, "\r\n--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", fb->len);
    res = httpd_resp_send_chunk(req, part_buf, hlen);
    if (res == ESP_OK) {
      res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
    }

    esp_camera_fb_return(fb);
    if (res != ESP_OK) break;
    delay(30); // Menjaga frame rate stabil tanpa memutus stream saat /recognize berjalan
  }
  return res;
}

void startStreamServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 81;
  config.ctrl_port = 32769;
  config.stack_size = 8192;

  httpd_uri_t stream_uri = {
    .uri       = "/stream",
    .method    = HTTP_GET,
    .handler   = stream_handler,
    .user_ctx  = NULL
  };

  if (httpd_start(&stream_httpd, &config) == ESP_OK) {
    httpd_register_uri_handler(stream_httpd, &stream_uri);
  }
}

void kirimSinyalAktifKeLokal(camera_fb_t * fb) {
  WiFiClient client;
  client.setNoDelay(true);
  client.setTimeout(1500);
  if (!client.connect(serverHost, serverPort)) return;

  String boundary = "----ESP32Wake";
  String head = "--" + boundary + "\r\n"
                "Content-Disposition: form-data; name=\"foto\"; filename=\"wake.jpg\"\r\n"
                "Content-Type: image/jpeg\r\n\r\n";
  String tail = "\r\n--" + boundary + "--\r\n";
  uint32_t totalLen = head.length() + fb->len + tail.length();

  client.println("POST " + String(previewPath) + " HTTP/1.1");
  client.println("Host: " + String(serverHost) + ":" + String(serverPort));
  client.println("Content-Length: " + String(totalLen));
  client.println("Content-Type: multipart/form-data; boundary=" + boundary);
  client.println("Connection: close");
  client.println();
  client.print(head);

  for (size_t n = 0; n < fb->len; n += 2048) {
    size_t chunk = (n + 2048 < fb->len) ? 2048 : (fb->len - n);
    client.write(fb->buf + n, chunk);
  }
  client.print(tail);

  unsigned long t = millis();
  while (client.available() == 0 && millis() - t < 1000) delay(5);
  client.stop();
}

int kirimKeFastAPILokal(camera_fb_t * fb, String &barisAtas, String &barisBawah) {
  WiFiClient client;
  client.setNoDelay(true);
  client.setTimeout(8000);

  if (!client.connect(serverHost, serverPort)) {
    barisAtas = "Server Offline!";
    barisBawah = "Cek IP Laptop";
    return 0;
  }

  String boundary = "----ESP32Boundary7MA4YWxkTrZu0gW";
  String head = "--" + boundary + "\r\n"
                "Content-Disposition: form-data; name=\"foto\"; filename=\"presensi.jpg\"\r\n"
                "Content-Type: image/jpeg\r\n\r\n";
  String tail = "\r\n--" + boundary + "--\r\n";
  uint32_t totalLen = head.length() + fb->len + tail.length();

  client.println("POST " + String(recognizePath) + " HTTP/1.1");
  client.println("Host: " + String(serverHost) + ":" + String(serverPort));
  client.println("Content-Length: " + String(totalLen));
  client.println("Content-Type: multipart/form-data; boundary=" + boundary);
  client.println("Connection: close");
  client.println();
  client.print(head);

  for (size_t n = 0; n < fb->len; n += 2048) {
    size_t chunk = (n + 2048 < fb->len) ? 2048 : (fb->len - n);
    client.write(fb->buf + n, chunk);
  }
  client.print(tail);

  unsigned long mulaiTunggu = millis();
  while (client.available() == 0) {
    if (millis() - mulaiTunggu > 8000) {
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
    if (mulaiBody) body += line;
  }
  client.stop();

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
  pinMode(LED_HIJAU, OUTPUT);
  pinMode(FLASH_LED_PIN, OUTPUT);
  digitalWrite(FLASH_LED_PIN, LOW);
  digitalWrite(LED_HIJAU, LOW);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);
  delay(100);

  lcd.init();
  delay(50);
  lcd.backlight();
  tampilLCD("Sistem Presensi", "Menghubungkan...");

  // Tes singkat LED Hijau & Buzzer 1 saja saat booting (IO12 aman tidak ditarik saat boot)
  digitalWrite(LED_HIJAU, HIGH);
  delay(150);
  digitalWrite(LED_HIJAU, LOW);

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
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode = CAMERA_GRAB_LATEST;

  // Resolusi QVGA (320x240) dengan 2 frame buffer PSRAM agar stream & scan jalan bersamaan
  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 22;
  config.fb_count = psramFound() ? 2 : 1;
  config.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    tampilLCD("Kamera Error!", "Kode: 0x" + String(err, HEX));
    while (true) delay(1000);
  }

  WiFi.disconnect(true);
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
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

  startStreamServer();

  // Aktifkan pin IO12 (LED Merah + Buzzer 2) setelah booting selesai
  pinMode(ALERT_PIN, OUTPUT);
  digitalWrite(ALERT_PIN, LOW);

  String ipStr = WiFi.localIP().toString();
  Serial.println("\nWiFi Terhubung! IP ESP32: " + ipStr);
  lcd.init();
  delay(20);
  tampilLCD("IP Kamera ESP32:", ipStr);
  delay(3500);

  tampilLCD("Siap Presensi", "Dekatkan Wajah");
}

void loop() {
  int gerakan = digitalRead(PIR_PIN);
  unsigned long sekarang = millis();

  // 1. Saat PIR pertama kali mendeteksi orang mendekat -> Beri waktu ancang-ancang 4 detik
  if (gerakan == HIGH) {
    waktuGerakanTerakhir = sekarang;

    if (!modeAktifPIR) {
      modeAktifPIR = true;
      sedangPersiapan = true;
      waktuMulaiPersiapan = sekarang;
      digitalWrite(FLASH_LED_PIN, LOW);

      tampilLCD("Kamera Aktif", "Paskan Wajah...");

      camera_fb_t * fbWake = esp_camera_fb_get();
      if (fbWake) {
        kirimSinyalAktifKeLokal(fbWake);
        esp_camera_fb_return(fbWake);
      }
    }
  }

  // 2. Hitung mundur persiapan di LCD selama 4 detik agar pengguna sempat mengepaskan wajah
  if (modeAktifPIR && sedangPersiapan) {
    unsigned long berlalu = sekarang - waktuMulaiPersiapan;
    if (berlalu < jedaPersiapanWajah) {
      int sisaDetik = ((jedaPersiapanWajah - berlalu) / 1000) + 1;
      tampilLCD("Paskan Wajah...", "Scan dlm " + String(sisaDetik) + " dtk");
      delay(150);
      return;
    } else {
      sedangPersiapan = false;
      waktuTerakhirScan = sekarang - intervalScanWajah;
    }
  }

  // 3. Lakukan pemindaian wajah tanpa mematikan tampilan stream kamera di web
  if (modeAktifPIR && !sedangPersiapan && (sekarang - waktuTerakhirScan >= intervalScanWajah)) {
    waktuTerakhirScan = sekarang;

    tampilLCD("Memindai Wajah", "Tahan Posisi...");
    camera_fb_t * fb = esp_camera_fb_get();
    if (fb) {
      String barisAtas = "";
      String barisBawah = "";
      int status = kirimKeFastAPILokal(fb, barisAtas, barisBawah);
      esp_camera_fb_return(fb);

      if (status == 200) {
        tampilLCD(barisAtas, barisBawah);
        // Berhasil: LED Hijau + Buzzer 1 bunyi 1 kali "tit" singkat
        digitalWrite(LED_HIJAU, HIGH);
        delay(180);
        digitalWrite(LED_HIJAU, LOW);

        // Tahan tampilan nama di LCD lebih lama (~4 detik total)
        delay(3800);
        waktuTerakhirScan = millis();
      } else {
        tampilLCD(barisAtas, barisBawah);
        // Gagal: LED Merah + Buzzer 2 bunyi 3 kali "tit-tit-tit"
        for (int i = 0; i < 3; i++) {
          digitalWrite(ALERT_PIN, HIGH);
          delay(180);
          digitalWrite(ALERT_PIN, LOW);
          delay(150);
        }
        delay(1000);
        waktuTerakhirScan = millis();
      }

      if (modeAktifPIR) {
        tampilLCD("Siap Scan Ulang", "Paskan Wajah...");
      }
    }
  }

  // 4. Matikan mode aktif setelah benar-benar tidak ada gerakan selama 1 menit (60 detik)
  if (modeAktifPIR && (sekarang - waktuGerakanTerakhir > timeoutKameraMati)) {
    modeAktifPIR = false;
    sedangPersiapan = false;
    digitalWrite(FLASH_LED_PIN, LOW);
    tampilLCD("Siap Presensi", "Dekatkan Wajah");
  }

  delay(40);
}
