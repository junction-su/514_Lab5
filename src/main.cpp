#include <Arduino.h>
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"
#include <time.h>

#define WIFI_SSID       "UW MPSK"
#define WIFI_PASSWORD   "KdFMVnineAnDktPU"
#define API_KEY         "AIzaSyCiPzS52jFqS9WL0AAp8LSeEvB1cOuSkKM"
#define DATABASE_URL    "https://techin514-final-suhyun-default-rtdb.firebaseio.com/"

#define USER_EMAIL      "junction2@uw.edu"
#define USER_PASSWORD   "121300"

static const char* PATH_DISTANCE = "/ultrasonic/distance_cm";
static const char* PATH_TS_MS    = "/ultrasonic/ts_ms";

#define TRIG_PIN  7
#define ECHO_PIN  21

static const uint32_t WAKE_INTERVAL_SEC = 60;

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

static void logStage(const char* s) {
  Serial.println();
  Serial.println("==================================================");
  Serial.println(s);
  Serial.println("==================================================");
}

static void syncTime() {
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  time_t now = time(nullptr);
  uint32_t t0 = millis();
  Serial.print("Time syncing");
  while (now < 1700000000 && (millis() - t0) < 10000) {
    delay(200);
    Serial.print(".");
    now = time(nullptr);
  }
  Serial.println();
  Serial.print("Unix time=");
  Serial.println((long)now);
}

static bool connectWiFi(uint32_t timeoutMs = 15000) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  uint32_t t0 = millis();
  Serial.print("WiFi connecting");
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < timeoutMs) {
    delay(200);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi OK, IP=");
    Serial.println(WiFi.localIP());
    return true;
  }
  Serial.println("WiFi FAILED");
  return false;
}

static void disconnectWiFi() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(50);
}

static float readDistanceCM() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  uint32_t duration = pulseIn(ECHO_PIN, HIGH, 30000);
  if (duration == 0) return -1.0f;

  return (duration * 0.0343f) / 2.0f;
}

static bool firebaseSend(float d) {
  if (!Firebase.ready()) {
    Serial.println("Firebase not ready.");
    return false;
  }

  bool ok1 = Firebase.RTDB.setFloat(&fbdo, PATH_DISTANCE, d);
  bool ok2 = Firebase.RTDB.setInt(&fbdo, PATH_TS_MS, (int)millis());

  if (!ok1 || !ok2) {
    Serial.print("Firebase error: ");
    Serial.println(fbdo.errorReason());
    return false;
  }

  Serial.print("RTDB upload OK | d=");
  Serial.println(d);
  return true;
}

static void goDeepSleep(uint32_t sleepSec) {
  logStage("STAGE: Deep Sleep");
  Serial.print("Sleeping for ");
  Serial.print(sleepSec);
  Serial.println(" sec");
  Serial.flush();
  esp_sleep_enable_timer_wakeup((uint64_t)sleepSec * 1000000ULL);
  esp_deep_sleep_start();
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  logStage("BOOT");

  if (!connectWiFi()) {
    goDeepSleep(WAKE_INTERVAL_SEC);
  }

  syncTime();

  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  config.token_status_callback = tokenStatusCallback;

  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(false);

  logStage("STAGE: Firebase Ready Wait");
  uint32_t t0 = millis();
  Serial.print("Waiting Firebase");
  while (!Firebase.ready() && (millis() - t0) < 15000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (!Firebase.ready()) {
    Serial.println("Firebase not ready -> sleep and retry");
    disconnectWiFi();
    goDeepSleep(WAKE_INTERVAL_SEC);
  }

  logStage("SETUP DONE");
}

void loop() {
  logStage("STAGE: Ultrasonic Measure");
  float d = readDistanceCM();
  Serial.print("Distance(cm)=");
  Serial.println(d);

  logStage("STAGE: WiFi + Firebase Send");
  if (d >= 0) {
    firebaseSend(d);
  } else {
    Serial.println("Ultrasonic timeout -> skip upload");
  }

  logStage("STAGE: WiFi OFF");
  disconnectWiFi();

  goDeepSleep(WAKE_INTERVAL_SEC);
}
