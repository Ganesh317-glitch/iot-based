#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "DHT.h"

// ---------- OLED: SH1106 1.3" 128x64 I2C ----------
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(
  U8G2_R0,
  U8X8_PIN_NONE
);

// ---------- DHT22 Setup ----------
#define DHTPIN  D5
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// ---------- WiFi Credentials ----------
const char* ssid     = "ALNS 2ND FLOOR";
const char* password = "9441446523";

// ---------- ThingSpeak Cloud ----------
String THINGSPEAK_API_KEY = "WT9MPECBYHVIUQCT";   // Write API Key
String THINGSPEAK_READ_KEY = "LFLFP2353GU46MGP";  // Read API Key (optional)
const char* server = "api.thingspeak.com";
unsigned long lastUpload = 0;
const unsigned long uploadInterval = 30000; // 30 seconds

// ---------- MANUAL NPK VALUES ----------
String N_status = "Medium";   // Options: "Low", "Medium", "High"
String P_status = "Low";      // Options: "Low", "Medium", "High"
String K_status = "High";     // Options: "Low", "Medium", "High"

int npkToCode(String s) {
  if (s == "Low") return 1;
  if (s == "Medium") return 2;
  if (s == "High") return 3;
  return 0;
}

// ---------- Soil Moisture Calibration ----------
int dryValue = 1023;
int wetValue = 300;

// ---------- Smoothing ----------
const int SMOOTH_SIZE = 6;
float moBuffer[SMOOTH_SIZE];
int moIndex = 0;
bool moFilled = false;

// ------------------------------------------------
int readRawMoisture() {
  return analogRead(A0);
}

float convertToPercent(int raw) {
  int r = raw;
  if (r > dryValue) r = dryValue;
  if (r < wetValue) r = wetValue;
  int pct = map(r, dryValue, wetValue, 0, 100);
  pct = constrain(pct, 0, 100);
  return pct;
}

float smoothMoisturePct(float newVal) {
  moBuffer[moIndex++] = newVal;
  if (moIndex >= SMOOTH_SIZE) {
    moIndex = 0;
    moFilled = true;
  }
  int count = moFilled ? SMOOTH_SIZE : moIndex;
  float sum = 0;
  for (int i = 0; i < count; i++) sum += moBuffer[i];
  return sum / max(1, count);
}

// ------------------------------------------------
String simpleCropSuggestion(float moisturePct, float tempC, float hum) {
  if (moisturePct < 20) return "Soil dry: Irrigate";
  else if (moisturePct < 45) return (tempC > 25) ? "Okra/Maize ok" : "Wheat ok";
  else return (tempC > 22) ? "Tomato/Chili ok" : "Leafy greens ok";
}

// ------------------------------------------------
void displayReadings(float moisture, float tempC, float hum,
                     String suggestion, bool wifiOK) {
  char line[24];

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x12_tf);

  u8g2.drawStr(0, 10, "Soil IoT Monitor");
  if (wifiOK) u8g2.drawStr(90, 10, "WiFi");
  else        u8g2.drawStr(90, 10, "NoWi");

  snprintf(line, sizeof(line), "Moist: %3.0f %%", moisture);
  u8g2.drawStr(0, 22, line);

  snprintf(line, sizeof(line), "Temp : %4.1f C", tempC);
  u8g2.drawStr(0, 32, line);

  snprintf(line, sizeof(line), "Hum  : %4.1f %%", hum);
  u8g2.drawStr(0, 42, line);

  String s = suggestion;
  if (s.length() > 20) s = s.substring(0, 20);
  s.toCharArray(line, sizeof(line));
  u8g2.drawStr(0, 52, line);

  String m = "N:" + N_status + " P:" + P_status + " K:" + K_status;
  m.toCharArray(line, sizeof(line));
  u8g2.drawStr(0, 62, line);

  u8g2.sendBuffer();
}

// ------------------------------------------------
void uploadToThingSpeak(float moisture, float tempC, float hum) {
  if (WiFi.status() != WL_CONNECTED) return;

  int N_code = npkToCode(N_status);
  int P_code = npkToCode(P_status);
  int K_code = npkToCode(K_status);

  WiFiClient client;
  HTTPClient http;

  String url = "http://api.thingspeak.com/update?api_key=" + THINGSPEAK_API_KEY;
  url += "&field1=" + String(moisture, 0);
  url += "&field2=" + String(tempC, 1);
  url += "&field3=" + String(hum, 1);
  url += "&field4=" + String(N_code);
  url += "&field5=" + String(P_code);
  url += "&field6=" + String(K_code);

  Serial.println("Uploading to ThingSpeak...");
  Serial.println(url);

  http.begin(client, url);
  http.GET();
  http.end();
}

// ------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);

  u8g2.begin();
  dht.begin();

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");

  for (int i = 0; i < SMOOTH_SIZE; i++) moBuffer[i] = 0;
}

// ------------------------------------------------
void loop() {
  int raw = readRawMoisture();
  float moisture = smoothMoisturePct(convertToPercent(raw));

  float hum = dht.readHumidity();
  float temp = dht.readTemperature();

  String suggestion = simpleCropSuggestion(moisture, temp, hum);

  displayReadings(moisture, temp, hum, suggestion, WiFi.status() == WL_CONNECTED);

  if (millis() - lastUpload > uploadInterval) {
    lastUpload = millis();
    uploadToThingSpeak(moisture, temp, hum);
  }

  delay(2000);
}