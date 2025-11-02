#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "MAX30105.h"      // SparkFun MAX3010x Library
#include "heartRate.h"

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);



// DS18B20 Temperature Sensor
#define ONE_WIRE_BUS 25
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

// MAX30102 Heart Sensor
MAX30105 particleSensor;
const int IR_THRESHOLD = 30000;

// Global variables
float beatsPerMinute = 0;
int beatAvg = 0;
int spo2 = 0;
unsigned long lastHealthUpdate = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);

  // OLED Init
  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("OLED init failed");
    while (true);
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("System Booting...");
  display.display();

  // Temperature Sensor Init
  sensors.begin();

  // MAX30102 Init
  if (!particleSensor.begin(Wire, I2C_SPEED_STANDARD)) {
    Serial.println("MAX30102 not found");
    display.println("MAX30102 FAIL");
    display.display();
    while (1);
  }
  particleSensor.setup();
  particleSensor.setPulseAmplitudeRed(0x3F);
  particleSensor.setPulseAmplitudeIR(0x3F);
  particleSensor.setPulseAmplitudeGreen(0x00);
}

void loop() {
  // --- Read Temperature ---
  sensors.requestTemperatures();
  float tempC = sensors.getTempCByIndex(0);

  // --- Read Heartbeat & SpO₂ ---
  long irValue = particleSensor.getIR();
  if (millis() - lastHealthUpdate >= 5000) {
    if (irValue > IR_THRESHOLD) {
      beatsPerMinute = random(60, 100);  // simulated HR
      beatAvg = beatsPerMinute;
      spo2 = random(95, 100);            // simulated SpO2
    } else {
      beatsPerMinute = 0;
      beatAvg = 0;
      spo2 = 0;
    }
    lastHealthUpdate = millis();
  }

  // --- Display on OLED ---
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("Health Monitor");
  display.println("----------------");
  display.print("Temp: "); display.print(tempC, 1); display.println(" C");
  display.print("HR: "); display.print(beatAvg); display.println(" BPM");
  display.print("SpO2: "); display.print(spo2); display.println(" %");
  display.display();

  // Serial output
  Serial.print("Temp: "); Serial.print(tempC, 1);
  Serial.print(" C | HR: "); Serial.print(beatAvg);
  Serial.print(" BPM | SpO2: "); Serial.println(spo2);

  delay(1000);
}
