#include <Wire.h>
#include <Adafruit_BMP280.h>
#include <TinyGPS++.h>
#include "MAX30100_PulseOximeter.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// WiFi credentials
const char* ssid = "S25 Ultra";
const char* password = "momentum";

// Server endpoint
const char* serverUrl = "https://iot-monitoring-dashboard.onrender.com/api/sensors";

// Sensor objects
Adafruit_BMP280 bmp;
TinyGPSPlus gps;
PulseOximeter pox;

// Use HardwareSerial for GPS on ESP32 (pins 25 and 26)
#define GPS_SERIAL Serial2

// Microphone pin (Analog pin for sound detection)
#define MIC_PIN 34  // GPIO34 (ADC1)

// Motion detection (using accelerometer or simple movement sensor)
#define MOTION_PIN 35  // GPIO35 for motion sensor

// Timing variables
unsigned long lastBMP280Read = 0;
unsigned long lastDataSend = 0;
unsigned long lastSoundRead = 0;
unsigned long lastMotionCheck = 0;
const unsigned long BMP280_INTERVAL = 2000;
const unsigned long SOUND_INTERVAL = 1000;
const unsigned long MOTION_INTERVAL = 1000;
const unsigned long SEND_INTERVAL = 10000; // Send data every 10 seconds

// BMP280 I2C address
#define BMP280_I2C_ADDRESS 0x76

// Sound detection variables
bool voiceEnabled = false;
const int SOUND_THRESHOLD = 500; // Adjust based on environment

// Motion detection variables
bool motionActive = false;
int motionCount = 0;

// Data structure matching your API
struct SensorData {
  String gps;
  float temperature;
  float heartbeat;
  float spo2;
  String motion;
  String voice;
  String deviceId;
};

SensorData currentData;

void setup() {
  Serial.begin(115200);
  
  // Initialize I2C with ESP32 pins
  Wire.begin(21, 22); // SDA, SCL
  
  // Initialize sensor pins
  pinMode(MIC_PIN, INPUT);
  pinMode(MOTION_PIN, INPUT);
  
  Serial.println("Initializing ESP32 Multi-Sensor System...");
  Serial.println("==========================================");

  // Generate unique device ID
  currentData.deviceId = "ESP32_" + String((uint32_t)ESP.getEfuseMac(), HEX);

  // Initialize default values
  currentData.gps = "0,0";
  currentData.temperature = 0.0;
  currentData.heartbeat = 0.0;
  currentData.spo2 = 0.0;
  currentData.motion = "Inactive";
  currentData.voice = "Disabled";

  // Initialize sensors
  initializeSensors();

  // Connect to WiFi
  connectToWiFi();
}

void loop() {
  unsigned long currentTime = millis();

  // Continuous update for MAX30100
  pox.update();

  // Read BMP280 data
  if (currentTime - lastBMP280Read >= BMP280_INTERVAL) {
    readBMP280();
    lastBMP280Read = currentTime;
  }

  // Read sound data
  if (currentTime - lastSoundRead >= SOUND_INTERVAL) {
    checkSound();
    lastSoundRead = currentTime;
  }

  // Check motion
  if (currentTime - lastMotionCheck >= MOTION_INTERVAL) {
    checkMotion();
    lastMotionCheck = currentTime;
  }

  // Read GPS data continuously
  readGPS();

  // Update heartbeat and SpO2 from MAX30100
  currentData.heartbeat = pox.getHeartRate();
  currentData.spo2 = pox.getSpO2();

  // Filter invalid readings
  if (isnan(currentData.heartbeat) || currentData.heartbeat < 30 || currentData.heartbeat > 220)
    currentData.heartbeat = 0.0;
  if (isnan(currentData.spo2) || currentData.spo2 < 70 || currentData.spo2 > 100)
    currentData.spo2 = 0.0;

  // Send data to server every 10 seconds
  if (currentTime - lastDataSend >= SEND_INTERVAL) {
    if (WiFi.status() == WL_CONNECTED) {
      formatGPSData();
      sendDataToServer();
    } else {
      Serial.println("WiFi disconnected! Attempting to reconnect...");
      connectToWiFi();
    }
    lastDataSend = currentTime;
  }

  // Display data locally every 5 seconds (optional)
  static unsigned long lastDisplay = 0;
  if (currentTime - lastDisplay >= 5000) {
    displayData();
    lastDisplay = currentTime;
  }
}

void initializeSensors() {
  // Initialize MAX30100
  Serial.print("Initializing MAX30100... ");
  if (!pox.begin()) {
    Serial.println("FAILED");
  } else {
    Serial.println("SUCCESS");
    pox.setIRLedCurrent(MAX30100_LED_CURR_7_6MA);
    pox.setOnBeatDetectedCallback(onBeatDetected);
  }

  // Initialize BMP280
  Serial.print("Initializing BMP280... ");
  if (bmp.begin(BMP280_I2C_ADDRESS)) {
    Serial.println("SUCCESS");
    bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                    Adafruit_BMP280::SAMPLING_X2,
                    Adafruit_BMP280::SAMPLING_X16,
                    Adafruit_BMP280::FILTER_X16,
                    Adafruit_BMP280::STANDBY_MS_500);
  } else {
    Serial.println("FAILED - Check wiring or I2C address");
  }

  // Initialize GPS on pins 25 (RX) and 26 (TX)
  GPS_SERIAL.begin(9600, SERIAL_8N1, 25, 26);
  Serial.println("GPS NEO-6M initialized on Serial2 (RX:25, TX:26)");

  // Initialize microphone and motion pins
  Serial.println("Microphone initialized on GPIO34");
  Serial.println("Motion sensor initialized on GPIO35");
}

void connectToWiFi() {
  Serial.println();
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);
  
  WiFi.begin(ssid, password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(1000);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nFailed to connect to WiFi!");
  }
}

void readBMP280() {
  float temp = bmp.readTemperature();
  if (!isnan(temp) && temp >= -40 && temp <= 85) {
    currentData.temperature = temp;
  }
}

void checkSound() {
  int soundValue = analogRead(MIC_PIN);
  voiceEnabled = (soundValue > SOUND_THRESHOLD);
  currentData.voice = voiceEnabled ? "Enabled" : "Disabled";
}

void checkMotion() {
  int motionValue = digitalRead(MOTION_PIN);
  if (motionValue == HIGH) {
    motionCount++;
    if (motionCount > 2) {
      motionActive = true;
      motionCount = 5;
    }
  } else {
    motionCount--;
    if (motionCount < 0) {
      motionActive = false;
      motionCount = 0;
    }
  }
  currentData.motion = motionActive ? "Active" : "Inactive";
}

void readGPS() {
  while (GPS_SER_
