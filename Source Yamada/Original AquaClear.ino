#include <ESP8266WiFi.h>
#include <FirebaseESP8266.h>
#include <Servo.h>
#include <time.h>
#include <OneWire.h>           
#include <DallasTemperature.h> 

// --- Konfigurasi Pin ---
const int servoPin = 5;      // Pin DS18B20 di D1 (GPIO 5)
const int ds18b20Pin = 4;    // Pin Servo di D2 (GPIO 4)

// ==========================================
//          PENGATURAN WIFI & FIREBASE
// ==========================================
#define WIFI_SSID "Galaxy A14 2F5D"
#define WIFI_PASSWORD "12345678" 
#define FIREBASE_HOST "aquaclear-36b3f-default-rtdb.asia-southeast1.firebasedatabase.app" 
#define FIREBASE_AUTH "goxEnBaIvSxgagoUSFWTnDb9QKsjQ475rYFOUhNi" 

// WIB = UTC +7
const long timezone_offset = 25200; 

// --- DEKLARASI OBJEK ---
Servo feederServo;
FirebaseData firebaseData;
FirebaseAuth auth;
FirebaseConfig config;

OneWire oneWire(ds18b20Pin);
DallasTemperature sensors(&oneWire);

// --- Variabel Jadwal ---
String jadwal1 = "09:00"; 
String jadwal2 = "15:00"; 
String jadwalTerakhirDieksekusi = ""; 

void setup() {
  Serial.begin(115200);
  Serial.println("\n--- MEMULAI SISTEM AQUACLEAR (PAKAN SAJA) ---");
  
  feederServo.attach(servoPin);
  feederServo.write(0); // Posisi awal katup tertutup

  sensors.begin(); 

  // 1. KONEKSI WI-FI
  Serial.print("Menyambungkan ke Wi-Fi ");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); Serial.print(".");
  }
  Serial.println("\n[OK] Wi-Fi Terhubung!");

  // 2. AMBIL WAKTU INTERNET (NTP)
  configTime(timezone_offset, 0, "pool.ntp.org", "time.nist.gov");
  while (time(nullptr) < 100000) {
    delay(500); Serial.print(".");
  }
  Serial.println("\n[OK] Waktu Sinkron!");

  // 3. KONEKSI FIREBASE
  config.database_url = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  
  if (Firebase.ready()) {
    Serial.println("[OK] Firebase Berhasil Terhubung!\n");
  }
}

void loop() {
  unsigned long waktuSekarang = millis();
  static unsigned long timerWaktu = 0;
  static String jamSekarang = ""; 
  
  // --- A. UPDATE JAM SETIAP DETIK ---
  if (waktuSekarang - timerWaktu >= 1000) {
    time_t now = time(nullptr);
    struct tm* p_tm = localtime(&now);
    char bufferWaktu[6];
    sprintf(bufferWaktu, "%02d:%02d", p_tm->tm_hour, p_tm->tm_min);
    jamSekarang = String(bufferWaktu);
    timerWaktu = waktuSekarang;
  }

  // --- B. BACA SUHU SETIAP 5 DETIK ---
  static unsigned long timerSuhu = 0;
  if (waktuSekarang - timerSuhu >= 5000) {
    sensors.requestTemperatures(); 
    float suhuAir = sensors.getTempCByIndex(0); 

    if (suhuAir != DEVICE_DISCONNECTED_C) {
      Serial.print(">> Suhu Air: "); Serial.print(suhuAir); Serial.println(" °C");
      Firebase.setFloat(firebaseData, "/Sensor/suhu", suhuAir);
    }
    timerSuhu = waktuSekarang;
  }

  // --- C. CEK JADWAL BARU DARI FIREBASE SETIAP 10 DETIK ---
  static unsigned long timerFirebase = 0;
  if (waktuSekarang - timerFirebase >= 10000) {
    if (Firebase.getString(firebaseData, "/Pakan_ikan/Jadwal/Jadwal_1")) {
      jadwal1 = firebaseData.stringData();
    }
    if (Firebase.getString(firebaseData, "/Pakan_ikan/Jadwal/Jadwal_2")) {
      jadwal2 = firebaseData.stringData();
    }
    timerFirebase = waktuSekarang;
  }

  // --- D. LOGIKA EKSEKUSI PAKAN ---
  if (jamSekarang == jadwal1 && jadwalTerakhirDieksekusi != jadwal1) {
    jalankanPemberianPakan(jadwal1);
    jadwalTerakhirDieksekusi = jadwal1; 
  } 
  else if (jamSekarang == jadwal2 && jadwalTerakhirDieksekusi != jadwal2) {
    jalankanPemberianPakan(jadwal2);
    jadwalTerakhirDieksekusi = jadwal2; 
  }

  // Reset flag eksekusi setelah lewat menit jadwal
  if (jamSekarang != jadwal1 && jamSekarang != jadwal2) {
    jadwalTerakhirDieksekusi = ""; 
  }
}

// --- FUNGSI UTAMA PEMBERIAN PAKAN ---
void jalankanPemberianPakan(String waktu) {
  Serial.println("\n=============================================");
  Serial.println(">> WAKTUNYA MAKAN! Memulai Proses...");
  
  // 1. GERAKKAN SERVO UNTUK BUKA TUTUP
  Serial.println(">> Membuka Katup (180 derajat)...");
  feederServo.write(180);      
  
  delay(3000); // TAHAN 3 DETIK AGAR PAKAN TURUN
  
  Serial.println(">> Menutup Katup (0 derajat)...");
  feederServo.write(0);       

  // 2. UPDATE STATUS AKHIR KE FIREBASE
  Firebase.setString(firebaseData, "/Pakan_ikan/Status/Terakhir_makan", "Sukses jam " + waktu);
  
  Serial.println(">> Proses Selesai.");
  Serial.println("=============================================\n");
}