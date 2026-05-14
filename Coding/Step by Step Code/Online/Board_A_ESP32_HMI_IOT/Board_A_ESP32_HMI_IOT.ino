// ====================================================
// BOARD A - ESP32 WITH BLYNK IOT AND LCD
// ====================================================

// Blynk Authentication
//#define BLYNK_TEMPLATE_ID "TMPL6_ZzBJcRa"
//#define BLYNK_TEMPLATE_NAME "Green Hut Monitor"
//#define BLYNK_AUTH_TOKEN "VaXtxGyfmSmksTV0J2kxKtJ0UikOsT2F"
#define BLYNK_TEMPLATE_ID "TMPL6zE9pdRdM"
#define BLYNK_TEMPLATE_NAME "Smart IOT Based Green House Monitoring System"
#define BLYNK_AUTH_TOKEN "pngJDA0fTfdyf8Lg0yNpxRV7T83rBKEL"

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// WiFi credentials
char ssid[] = "Dialog 4G 590";
char pass[] = "003091C1";

// LCD Configuration (16x4)
LiquidCrystal_I2C lcd(0x27, 16, 4); // Change to 0x3F if needed

// Buzzer Pin
#define BUZZER_PIN 2

// Serial Communication with Board B (Arduino)
#define RXD2 16  // GPIO16 for RX
#define TXD2 17  // GPIO17 for TX

// Virtual Pins
#define TEMP_VPIN      V2  // Temperature
#define HUMIDITY_VPIN  V3  // Humidity
#define SOIL_VPIN      V4  // Soil Moisture
#define WATER_VPIN     V5  // Water Level
#define LIGHT_VPIN     V6  // Light Level
#define AIR_VPIN       V7  // Air Quality
#define FLAME_VPIN     V8  // Flame Detection
#define STATUS_VPIN    V9  // System Status

#define LIGHTS_VPIN    V0  // Lights Control
#define FAN_VPIN       V1  // Fan Control
#define SPRAY_VPIN     V10 // Water Spray Control
#define MODE_VPIN      V11 // Auto/Manual Mode
#define EMERGENCY_VPIN V12 // Emergency Stop

// WiFi LED
#define WIFI_LED 2  // Built-in LED on ESP32

// Sensor Data
struct SensorData {
  float temperature = 0;
  float humidity = 0;
  int soilMoisture = 0;
  int airQuality = 0;
  int waterLevel = 0;
  int lightLevel = 0;
  bool flameDetected = false;
  bool systemStatus = false;
} sensorData;

// Control States
bool lightsOn = false;
bool fanOn = false;
bool waterSprayOn = false;
bool autoMode = true;
bool emergencyMode = false;

// Data buffer
String serialBuffer = "";
unsigned long lastDataReceived = 0;
int displayPage = 0;
unsigned long lastDisplayUpdate = 0;

// Timer
BlynkTimer timer;

// ====================================================
// SETUP
// ====================================================

void setup() {
  // Start Serial for debugging
  Serial.begin(115200);
  
  // Start Serial2 for communication with Board B
  Serial2.begin(115200, SERIAL_8N1, RXD2, TXD2);
  
  // Initialize LCD
  Wire.begin(21, 22);  // ESP32 default I2C pins: SDA=21, SCL=22
  lcd.init();
  lcd.backlight();
  lcd.clear();
  
  // Display startup message
  lcd.setCursor(0, 0);
  lcd.print("Green Hut Monitor");
  lcd.setCursor(0, 1);
  lcd.print("ESP32 Starting...");
  
  // Initialize Buzzer
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  
  // Initialize WiFi LED
  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW); // Start with LED OFF
  
  // Connect to Blynk
  Serial.println("Connecting to WiFi...");
  lcd.setCursor(0, 2);
  lcd.print("WiFi: Connecting");
  
  //Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
   Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass, "blynk.cloud", 80);
  
  // Setup timers
  timer.setInterval(2000L, checkConnection);
  timer.setInterval(1000L, readSensorData);
  timer.setInterval(2000L, updateDisplay);
  
  // Welcome beep
  digitalWrite(BUZZER_PIN, HIGH);
  delay(100);
  digitalWrite(BUZZER_PIN, LOW);
  
  Serial.println("System started!");
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("System Ready!");
  lcd.setCursor(0, 1);
  lcd.print("Waiting for data");
  
  delay(1000);
}

// ====================================================
// SENSOR DATA READING FROM BOARD B
// ====================================================

void readSensorData() {
  // Read data from Serial2 (from Board B)
  while (Serial2.available()) {
    char c = Serial2.read();
    
    if (c == '\n') {
      parseSensorData(serialBuffer);
      serialBuffer = "";
      lastDataReceived = millis();
    } else {
      serialBuffer += c;
    }
  }
  
  // Update connection status
  sensorData.systemStatus = (millis() - lastDataReceived < 5000);
  
  // Update Blynk
  updateBlynkData();
}

void parseSensorData(String data) {
  data.trim();
  
  if (data.startsWith("T:")) {
    // Parse temperature
    int tStart = data.indexOf("T:") + 2;
    int tEnd = data.indexOf(",H:");
    if (tStart > 1 && tEnd > tStart) {
      sensorData.temperature = data.substring(tStart, tEnd).toFloat();
    }
    
    // Parse humidity
    int hStart = data.indexOf("H:") + 2;
    int hEnd = data.indexOf(",S:");
    if (hStart > 1 && hEnd > hStart) {
      sensorData.humidity = data.substring(hStart, hEnd).toFloat();
    }
    
    // Parse soil moisture
    int sStart = data.indexOf("S:") + 2;
    int sEnd = data.indexOf(",A:");
    if (sStart > 1 && sEnd > sStart) {
      sensorData.soilMoisture = data.substring(sStart, sEnd).toInt();
    }
    
    // Parse air quality
    int aStart = data.indexOf("A:") + 2;
    int aEnd = data.indexOf(",W:");
    if (aStart > 1 && aEnd > aStart) {
      sensorData.airQuality = data.substring(aStart, aEnd).toInt();
    }
    
    // Parse water level
    int wStart = data.indexOf("W:") + 2;
    int wEnd = data.indexOf(",L:");
    if (wStart > 1 && wEnd > wStart) {
      sensorData.waterLevel = data.substring(wStart, wEnd).toInt();
    }
    
    // Parse light level
    int lStart = data.indexOf("L:") + 2;
    int lEnd = data.indexOf(",F:");
    if (lStart > 1 && lEnd > lStart) {
      sensorData.lightLevel = data.substring(lStart, lEnd).toInt();
    }
    
    // Parse flame detection
    int fStart = data.indexOf("F:") + 2;
    if (fStart > 1) {
      sensorData.flameDetected = data.substring(fStart).toInt() == 1;
    }
    
    // Debug output
    Serial.print("Temp: "); Serial.print(sensorData.temperature);
    Serial.print("C, Hum: "); Serial.print(sensorData.humidity);
    Serial.print("%, Soil: "); Serial.print(sensorData.soilMoisture);
    Serial.print("%, Water: "); Serial.print(sensorData.waterLevel);
    Serial.print("%, Light: "); Serial.print(sensorData.lightLevel);
    Serial.print("lux, AirQ: "); Serial.print(sensorData.airQuality);
    Serial.print(", Flame: "); Serial.println(sensorData.flameDetected ? "YES" : "NO");
  }
}

// ====================================================
// DISPLAY FUNCTIONS
// ====================================================

void updateDisplay() {
  lcd.clear();
  
  // Display header
  lcd.setCursor(0, 0);
  lcd.print("Green Hut ");
  lcd.print(displayPage + 1);
  lcd.print("/3");
  
  // Display WiFi status
  lcd.setCursor(12, 0);
  lcd.print(Blynk.connected() ? "W:OK" : "W:NO");
  
  // Display sensor status
  lcd.setCursor(15, 0);
  lcd.print(sensorData.systemStatus ? "C" : "X");
  
  // Display data based on page
  switch(displayPage) {
    case 0: // Page 1: Temp, Humidity, Soil, Air
      lcd.setCursor(0, 1);
      lcd.print("T:");
      lcd.print(sensorData.temperature, 1);
      lcd.print("C H:");
      lcd.print(sensorData.humidity, 0);
      lcd.print("%");
      
      lcd.setCursor(0, 2);
      lcd.print("Soil:");
      lcd.print(sensorData.soilMoisture);
      lcd.print("% Air:");
      lcd.print(sensorData.airQuality);
      
      lcd.setCursor(0, 3);
      lcd.print("W:");
      lcd.print(sensorData.waterLevel);
      lcd.print("% L:");
      lcd.print(sensorData.lightLevel);
      lcd.print("lux");
      break;
      
    case 1: // Page 2: Controls and Status
      lcd.setCursor(0, 1);
      lcd.print("L:");
      lcd.print(lightsOn ? "ON " : "OFF");
      lcd.print(" F:");
      lcd.print(fanOn ? "ON " : "OFF");
      lcd.print(" S:");
      lcd.print(waterSprayOn ? "ON" : "OFF");
      
      lcd.setCursor(0, 2);
      lcd.print("Mode: ");
      lcd.print(autoMode ? "AUTO  " : "MANUAL");
      
      lcd.setCursor(0, 3);
      lcd.print("Emerg: ");
      lcd.print(emergencyMode ? "ON " : "OFF");
      lcd.print(" Flm:");
      lcd.print(sensorData.flameDetected ? "Y" : "N");
      break;
      
    case 2: // Page 3: System Info
      lcd.setCursor(0, 1);
      lcd.print("WiFi: ");
      if (WiFi.status() == WL_CONNECTED) {
        String ip = WiFi.localIP().toString();
        lcd.print(ip.substring(0, 8));
      } else {
        lcd.print("Disconnected");
      }
      
      lcd.setCursor(0, 2);
      lcd.print("Blynk: ");
      lcd.print(Blynk.connected() ? "Connected " : "No Conn");
      
      lcd.setCursor(0, 3);
      lcd.print("Uptime: ");
      unsigned long seconds = millis() / 1000;
      unsigned long minutes = seconds / 60;
      unsigned long hours = minutes / 60;
      lcd.print(hours);
      lcd.print("h ");
      lcd.print(minutes % 60);
      lcd.print("m");
      break;
  }
  
  // Rotate pages
  displayPage = (displayPage + 1) % 3;
}

// ====================================================
// BLYNK FUNCTIONS
// ====================================================

void updateBlynkData() {
  // Update sensor values on Blynk
  Blynk.virtualWrite(TEMP_VPIN, sensorData.temperature);
  Blynk.virtualWrite(HUMIDITY_VPIN, sensorData.humidity);
  Blynk.virtualWrite(SOIL_VPIN, sensorData.soilMoisture);
  Blynk.virtualWrite(WATER_VPIN, sensorData.waterLevel);
  Blynk.virtualWrite(LIGHT_VPIN, sensorData.lightLevel);
  Blynk.virtualWrite(AIR_VPIN, sensorData.airQuality);
  Blynk.virtualWrite(FLAME_VPIN, sensorData.flameDetected ? 1 : 0);
  Blynk.virtualWrite(STATUS_VPIN, sensorData.systemStatus ? 1 : 0);
  
  // Update control states
  Blynk.virtualWrite(LIGHTS_VPIN, lightsOn ? 1 : 0);
  Blynk.virtualWrite(FAN_VPIN, fanOn ? 1 : 0);
  Blynk.virtualWrite(SPRAY_VPIN, waterSprayOn ? 1 : 0);
  Blynk.virtualWrite(MODE_VPIN, autoMode ? 1 : 0);
  Blynk.virtualWrite(EMERGENCY_VPIN, emergencyMode ? 1 : 0);
}

void checkConnection() {
  // Update LED based on connection status
  if (Blynk.connected()) {
    digitalWrite(WIFI_LED, HIGH);  // LED ON when connected
  } else {
    // Blink when disconnected
    digitalWrite(WIFI_LED, (millis() % 1000) < 500);
  }
}

// Blynk Control Handlers
BLYNK_WRITE(LIGHTS_VPIN) {
  lightsOn = (param.asInt() == 1);
  sendControlCommand('L', lightsOn);
  Serial.print("Blynk - Lights: ");
  Serial.println(lightsOn ? "ON" : "OFF");
}

BLYNK_WRITE(FAN_VPIN) {
  fanOn = (param.asInt() == 1);
  sendControlCommand('F', fanOn);
  Serial.print("Blynk - Fan: ");
  Serial.println(fanOn ? "ON" : "OFF");
}

BLYNK_WRITE(SPRAY_VPIN) {
  waterSprayOn = (param.asInt() == 1);
  sendControlCommand('S', waterSprayOn);
  Serial.print("Blynk - Water Spray: ");
  Serial.println(waterSprayOn ? "ON" : "OFF");
}

BLYNK_WRITE(MODE_VPIN) {
  autoMode = (param.asInt() == 1);
  Serial.print("Blynk - Mode: ");
  Serial.println(autoMode ? "AUTO" : "MANUAL");
}

BLYNK_WRITE(EMERGENCY_VPIN) {
  emergencyMode = (param.asInt() == 1);
  sendEmergencyCommand(emergencyMode);
  if (emergencyMode) {
    lightsOn = false;
    fanOn = false;
    waterSprayOn = false;
    // Emergency beep
    digitalWrite(BUZZER_PIN, HIGH);
    delay(500);
    digitalWrite(BUZZER_PIN, LOW);
  }
  Serial.print("Blynk - Emergency: ");
  Serial.println(emergencyMode ? "ACTIVE" : "INACTIVE");
}

// ====================================================
// CONTROL FUNCTIONS
// ====================================================

void sendControlCommand(char device, bool state) {
  String command = "CTRL:";
  command += device;
  command += state ? "1" : "0";
  Serial2.println(command);
  Serial.print("Sent to Board B: ");
  Serial.println(command);
}

void sendEmergencyCommand(bool state) {
  String command = state ? "EMG:1" : "EMG:0";
  Serial2.println(command);
  Serial.print("Sent to Board B: ");
  Serial.println(command);
}

// ====================================================
// MAIN LOOP
// ====================================================

void loop() {
  Blynk.run();
  timer.run();
  
  // Small delay
  delay(10);
}
