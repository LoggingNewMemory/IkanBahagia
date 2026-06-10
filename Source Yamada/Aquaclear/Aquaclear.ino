#include <ESP8266WiFi.h>
#include <WiFiManager.h>
#include <FirebaseESP8266.h>
#include <Servo.h>
#include <time.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// --- Konfigurasi Pin ---
const int servoPin = 5;
const int ds18b20Pin = 4;

// ==========================================
//          PENGATURAN FIREBASE
// ==========================================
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

// --- VARIABEL JADWAL DINAMIS ALA KOBO ---
String daftarJadwal[20];   // Bisa nampung sampai 20 jadwal!
int jumlahJadwal = 0;      // Penghitung jumlah jadwal yang aktif
String jadwalTerakhirDieksekusi = "";

void setup() {
  Serial.begin(115200);
  Serial.println("\n--- MEMULAI SISTEM AQUACLEAR ---");
  
  feederServo.attach(servoPin);
  feederServo.write(180);

  sensors.begin();

  // 1. KONEKSI WI-FI DENGAN WIFIMANAGER
  WiFiManager wifiManager;
  Serial.println("Menyambungkan ke Wi-Fi atau membuka portal setup...");

  // --- SOLUSI LAYAR PUTIH (UBAH IP BAWAAN) ---
  IPAddress customIP(192, 168, 88, 1);
  IPAddress customGateway(192, 168, 88, 1);
  IPAddress customSubnet(255, 255, 255, 0);
  wifiManager.setAPStaticIPConfig(customIP, customGateway, customSubnet);
  
  // Membuat Access Point dengan nama "AquaClear_AP" jika gagal connect
  wifiManager.autoConnect("AquaClear_AP");

  Serial.println("\n[OK] Wi-Fi Terhubung!");

  // 2. AMBIL WAKTU INTERNET (NTP)
  configTime(timezone_offset, 0, "pool.ntp.org", "time.nist.gov");

  while (time(nullptr) < 100000) {
    delay(500);
    Serial.print(".");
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

  // --- A. UPDATE JAM SETIAP DETIK ---
  static unsigned long timerWaktu = 0;
  static String jamSekarang = "";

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

      // Update Suhu
      Firebase.setFloat(firebaseData, "/Sensor/suhu", suhuAir);

      // Kirim waktuSekarang (millis) biar ada data yang selalu berubah!
      Firebase.setInt(firebaseData, "/Sensor/heartbeat", waktuSekarang); 
    }
    timerSuhu = waktuSekarang;
  }

  // --- C. CEK JADWAL BARU DARI FIREBASE SETIAP 10 DETIK ---
  static unsigned long timerFirebase = 0;

  if (waktuSekarang - timerFirebase >= 10000) {
    
    // KOBO HACK: Ambil seluruh data jadwal (Udah Kobo benerin errornya!)
    if (Firebase.getJSON(firebaseData, "/Pakan_ikan/Jadwal")) {
      
      // FIX DI SINI! Kita pake jsonString() biar kebal versi library
      FirebaseJson json;
      json.setJsonData(firebaseData.jsonString()); 

      size_t len = json.iteratorBegin();
      String key, value;
      int type = 0;
      
      jumlahJadwal = 0; // Reset counter tiap kali ngecek

      // Masukin semua jam dari Firebase ke array daftarJadwal
      for (size_t i = 0; i < len; i++) {
        json.iteratorGet(i, type, key, value);
        value.replace("\"", ""); // Bersihin tanda kutip aneh dari JSON
        
        if (jumlahJadwal < 20) {
          daftarJadwal[jumlahJadwal] = value;
          jumlahJadwal++;
        }
      }
      json.iteratorEnd();
      
      Serial.print("[INFO] Total Jadwal Aktif: ");
      Serial.println(jumlahJadwal);
    }
    
    // --- CEK TOMBOL RESET VIRTUAL ---
    if (Firebase.getBool(firebaseData, "/Pakan_ikan/Reset_WiFi")) {
      if (firebaseData.boolData() == true) { 
        Serial.println("\n[WIFI] Perintah Reset Jarak Jauh dari Firebase diterima!");

        // Balikin nilainya ke false di Firebase biar ESP-nya nggak reset terus-terusan seumur hidup!
        Firebase.setBool(firebaseData, "/Pakan_ikan/Reset_WiFi", false);

        // Hapus memori WiFi 
        WiFiManager wifiManager;
        wifiManager.resetSettings();

        Serial.println("[WIFI] Memori Wi-Fi dihapus! Restarting dalam 1 detik...");
        delay(1000);
        ESP.restart();
      }
    }

    timerFirebase = waktuSekarang;
  }

  // --- D. LOGIKA EKSEKUSI PAKAN DINAMIS ---
  // Kita cek satu-satu jam di dalam array daftarJadwal
  for (int i = 0; i < jumlahJadwal; i++) {
    if (jamSekarang == daftarJadwal[i] && jadwalTerakhirDieksekusi != jamSekarang) {
      jalankanPemberianPakan(daftarJadwal[i]);
      jadwalTerakhirDieksekusi = jamSekarang; // Kunci biar gak ngulang terus di menit yang sama
    }
  }
}

// --- FUNGSI UTAMA PEMBERIAN PAKAN ---
void jalankanPemberianPakan(String waktu) {
  Serial.println("\n=============================================");
  Serial.println(">> WAKTUNYA MAKAN! Memulai Proses...");

  // 1. GERAKKAN SERVO UNTUK BUKA TUTUP
  Serial.println(">> Membuka Katup (35 derajat, arah berlawanan)...");
  feederServo.write(145);
  
  delay(500);
  
  Serial.println(">> Menutup Katup Kembali...");
  feederServo.write(180);

  // 2. UPDATE STATUS AKHIR KE FIREBASE
  Firebase.setString(firebaseData, "/Pakan_ikan/Status/Terakhir_makan", "Sukses jam " + waktu);

  // 3. TAMBAHKAN LOG KE RIWAYAT
  Firebase.pushString(firebaseData, "/Pakan_ikan/Logs", "Berhasil memberi pakan pada jam " + waktu);
  
  Serial.println(">> Proses Selesai.");
  Serial.println("=============================================\n");
}