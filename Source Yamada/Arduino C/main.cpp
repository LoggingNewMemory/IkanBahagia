#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <FirebaseESP8266.h>
#include <Servo.h>
#include <time.h>
#include <WiFiManager.h> // Added for dynamic WiFi setup

// --- Pin Configuration ---
const int servoPin = 4; // D2 on ESP8266

// --- Firebase Configuration ---
// Note: Fixed the URL ending to .app
#define FIREBASE_HOST "pakan-ikan-b72a9-default-rtdb.asia-southeast1.firebasedatabase.app" 
#define FIREBASE_AUTH "x4Qka9pCEYkfqJbUllNruQiIsAayP9toQyfPxAEj"

const long timezone_offset = 25200; // WIB = UTC +7 (7 * 3600 = 25200)

// --- Objects ---
Servo feederServo;
FirebaseData firebaseData;
FirebaseAuth auth;
FirebaseConfig config;

// --- Variables ---
String jadwal1 = "09:00"; 
String jadwal2 = "15:00"; 
String jadwalTerakhirDieksekusi = ""; 
String jamSekarang = "";

// --- Function Prototypes ---
void setupWiFi();
void setupTime();
void setupFirebase();
void updateTime();
void fetchFirebaseData();
void checkSchedule();
void jalankanPemberianPakan(String waktu);

void setup() {
  Serial.begin(9600);
  feederServo.attach(servoPin);
  feederServo.write(0); // Posisi awal tertutup

  setupWiFi();
  setupTime();
  setupFirebase();
}

void loop() {
  updateTime();
  fetchFirebaseData();
  checkSchedule();
}

// ==========================================
//              FUNCTIONS
// ==========================================

void setupWiFi() {
  Serial.println("\n[WIFI] Starting WiFiManager...");
  WiFiManager wm;
  
  // Creates an AP if it cannot connect to a saved network
  // Connect to "PakanIkan_Setup" via your phone to configure WiFi
  bool res = wm.autoConnect("PakanIkan_Setup"); 

  if (!res) {
    Serial.println("[WIFI] Failed to connect or hit timeout");
    ESP.restart(); // Restart and try again
  } 
  
  Serial.println("\n[OK] Wi-Fi Terhubung!");
}

void setupTime() {
  Serial.print("[TIME] Sinkronisasi waktu...");
  configTime(timezone_offset, 0, "pool.ntp.org", "time.nist.gov");
  while (time(nullptr) < 100000) {
    delay(500); 
    Serial.print(".");
  }
  Serial.println("\n[OK] Waktu Sinkron!");
}

void setupFirebase() {
  Serial.print("[FIREBASE] Menghubungkan...");
  config.database_url = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  Serial.println("\n[OK] Firebase Terhubung!");
}

void updateTime() {
  static unsigned long timerWaktu = 0;
  if (millis() - timerWaktu >= 1000) {
    time_t now = time(nullptr);
    struct tm* p_tm = localtime(&now);
    char bufferWaktu[6];
    sprintf(bufferWaktu, "%02d:%02d", p_tm->tm_hour, p_tm->tm_min);
    jamSekarang = String(bufferWaktu);
    timerWaktu = millis();
  }
}

void fetchFirebaseData() {
  static unsigned long timerFirebase = 0;
  if (millis() - timerFirebase >= 10000) { // Cek setiap 10 detik
    if (Firebase.getString(firebaseData, "/Pakan_ikan/Jadwal/Jadwal_1")) {
      jadwal1 = firebaseData.stringData();
    }
    if (Firebase.getString(firebaseData, "/Pakan_ikan/Jadwal/Jadwal_2")) {
      jadwal2 = firebaseData.stringData();
    }
    
    Serial.printf("[INFO] Jam: %s | Target: %s & %s\n", jamSekarang.c_str(), jadwal1.c_str(), jadwal2.c_str());
    timerFirebase = millis();
  }
}

void checkSchedule() {
  if (jamSekarang == jadwal1 && jadwalTerakhirDieksekusi != jadwal1) {
    jalankanPemberianPakan(jadwal1);
    jadwalTerakhirDieksekusi = jadwal1;
  } 
  else if (jamSekarang == jadwal2 && jadwalTerakhirDieksekusi != jadwal2) {
    jalankanPemberianPakan(jadwal2);
    jadwalTerakhirDieksekusi = jadwal2;
  }

  // Reset jadwal tracking ketika waktu sudah lewat
  if (jamSekarang != jadwal1 && jamSekarang != jadwal2) {
    jadwalTerakhirDieksekusi = ""; 
  }
}

void jalankanPemberianPakan(String waktu) {
  Serial.println(">> MEMBERI PAKAN...");
  feederServo.write(90); 
  delay(1000);           
  feederServo.write(0);  
  
  // Update status ke Firebase
  Firebase.setString(firebaseData, "/Pakan_ikan/Status/Terakhir_makan", "Sukses jam " + waktu);
}