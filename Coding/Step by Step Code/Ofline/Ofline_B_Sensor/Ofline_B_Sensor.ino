// ====================================================
// BOARD B - SENSORS AND ACTUATORS CONTROLLER
// Complete sensor monitoring and control system
// ====================================================

#include <DHT.h>

// Sensor and Actuator Pins
#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#define SOIL_MOISTURE_PIN 34
#define MQ135_PIN 35
#define TRIG_PIN 5
#define ECHO_PIN 18
#define LDR_PIN 32
#define FLAME_PIN 33
#define EMERGENCY_SWITCH 15

#define LIGHT_RELAY 12
#define FAN_RELAY 13
#define WATER_SPRAY_RELAY 14
#define BUZZER_PIN 2
#define STATUS_LED 2

// UART Communication with Board A
#define RX_PIN 16
#define TX_PIN 17

// System Variables
bool lightsOn = false;
bool fanOn = false;
bool waterSprayOn = false;
bool emergencyMode = false;
bool autoMode = true;

// Sensor Values
float temperature = 0;
float humidity = 0;
int soilMoisture = 0;
int airQuality = 0;
int waterLevel = 0;
int lightLevel = 0;
bool flameDetected = false;

// Thresholds (will be received from Board A)
float tempThresholdHigh = 30.0;
int soilMoistureThreshold = 30;
int waterLevelThreshold = 20;

// Calibration Values
int soilDryValue = 4095;
int soilWetValue = 1500;
int ldrDarkValue = 4095;
int ldrBrightValue = 100;

// Tank Configuration
#define TANK_HEIGHT_CM 50

// Timing Variables
unsigned long lastSensorRead = 0;
unsigned long lastAutoCheck = 0;
unsigned long lastSprayTime = 0;
unsigned long lastBuzzerUpdate = 0;

// Alarm States
bool soilAlarm = false;
bool waterAlarm = false;
bool flameAlarm = false;
bool tempAlarm = false;

// ====================================================
// SETUP FUNCTION
// ====================================================

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);
  
  // Initialize Pins
  pinMode(LIGHT_RELAY, OUTPUT);
  pinMode(FAN_RELAY, OUTPUT);
  pinMode(WATER_SPRAY_RELAY, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(STATUS_LED, OUTPUT);
  pinMode(EMERGENCY_SWITCH, INPUT_PULLUP);
  
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(FLAME_PIN, INPUT);
  
  // Initialize DHT
  dht.begin();
  
  // Turn off all relays initially
  digitalWrite(LIGHT_RELAY, HIGH);
  digitalWrite(FAN_RELAY, HIGH);
  digitalWrite(WATER_SPRAY_RELAY, HIGH);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(STATUS_LED, LOW);
  
  // Startup sequence
  startupSequence();
  
  Serial.println("Board B - Sensor Controller Ready");
  Serial.println("Waiting for commands from Board A...");
}

void startupSequence() {
  // Blink LED 3 times
  for (int i = 0; i < 3; i++) {
    digitalWrite(STATUS_LED, HIGH);
    delay(200);
    digitalWrite(STATUS_LED, LOW);
    delay(200);
  }
  
  // Read all sensors once
  readAllSensors();
  
  // Send initial data to Board A
  sendSensorData();
}

// ====================================================
// SENSOR READING FUNCTIONS
// ====================================================

void readAllSensors() {
  // Read DHT11
  temperature = dht.readTemperature();
  humidity = dht.readHumidity();
  
  // Handle DHT read errors
  if (isnan(temperature) || isnan(humidity)) {
    temperature = 25.0;
    humidity = 60.0;
    Serial.println("DHT read failed, using default values");
  }
  
  // Read Soil Moisture (calibrated)
  int soilRaw = analogRead(SOIL_MOISTURE_PIN);
  soilMoisture = map(soilRaw, soilDryValue, soilWetValue, 0, 100);
  if (soilMoisture < 0) soilMoisture = 0;
  if (soilMoisture > 100) soilMoisture = 100;
  
  // Read Air Quality
  airQuality = analogRead(MQ135_PIN);
  
  // Read Water Level
  waterLevel = readWaterLevel();
  
  // Read Light Level
  lightLevel = readLightLevel();
  
  // Read Flame Sensor (active LOW)
  flameDetected = digitalRead(FLAME_PIN) == LOW;
  
  // Read Emergency Switch (active LOW)
  emergencyMode = digitalRead(EMERGENCY_SWITCH) == LOW;
  
  // Update alarms
  updateAlarms();
}

int readWaterLevel() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  
  long duration = pulseIn(ECHO_PIN, HIGH);
  
  // Calculate distance in cm
  float distance = duration * 0.034 / 2;
  
  // Calculate water level percentage
  float waterHeight = TANK_HEIGHT_CM - distance;
  if (waterHeight < 0) waterHeight = 0;
  if (waterHeight > TANK_HEIGHT_CM) waterHeight = TANK_HEIGHT_CM;
  
  int level = (waterHeight / TANK_HEIGHT_CM) * 100;
  return level;
}

int readLightLevel() {
  int ldrRaw = analogRead(LDR_PIN);
  
  // Simple conversion to lux (approximate)
  // Lower raw value = more light
  int lux = map(ldrRaw, ldrDarkValue, ldrBrightValue, 0, 1000);
  if (lux < 0) lux = 0;
  if (lux > 1000) lux = 1000;
  
  return lux;
}

void updateAlarms() {
  // Check soil moisture alarm
  soilAlarm = (soilMoisture < soilMoistureThreshold);
  
  // Check water level alarm
  waterAlarm = (waterLevel < waterLevelThreshold);
  
  // Check temperature alarm
  tempAlarm = (temperature > tempThresholdHigh);
  
  // Check flame alarm
  flameAlarm = flameDetected;
  
  // Update buzzer based on alarms
  updateBuzzer();
}

void updateBuzzer() {
  if (emergencyMode) {
    // Emergency mode - continuous beeping
    digitalWrite(BUZZER_PIN, (millis() % 500) < 250);
  } 
  else if (flameAlarm) {
    // Flame alarm - fast beeping
    digitalWrite(BUZZER_PIN, (millis() % 300) < 150);
  }
  else if (soilAlarm || waterAlarm || tempAlarm) {
    // Other alarms - slow beeping
    digitalWrite(BUZZER_PIN, (millis() % 1000) < 200);
  }
  else {
    // No alarms
    digitalWrite(BUZZER_PIN, LOW);
  }
}

// ====================================================
// DATA COMMUNICATION FUNCTIONS
// ====================================================

void sendSensorData() {
  // Format: "T:25.5,H:60.0,S:45,A:120,W:80,L:500,F:0"
  String data = "T:";
  data += String(temperature, 1);
  data += ",H:";
  data += String(humidity, 1);
  data += ",S:";
  data += String(soilMoisture);
  data += ",A:";
  data += String(airQuality);
  data += ",W:";
  data += String(waterLevel);
  data += ",L:";
  data += String(lightLevel);
  data += ",F:";
  data += String(flameDetected ? 1 : 0);
  
  Serial2.println(data);
  
  // Also print to Serial for debugging
  Serial.print("Sent: ");
  Serial.println(data);
}

void receiveCommands() {
  if (Serial2.available()) {
    String command = Serial2.readStringUntil('\n');
    command.trim();
    
    Serial.print("Received: ");
    Serial.println(command);
    
    if (command.startsWith("CTRL:")) {
      // Control command: "CTRL:L1" or "CTRL:F0"
      char device = command.charAt(5);
      bool state = command.charAt(6) == '1';
      
      switch(device) {
        case 'L': // Lights
          lightsOn = state;
          autoMode = false;
          Serial.print("Lights: ");
          Serial.println(state ? "ON" : "OFF");
          break;
        case 'F': // Fan
          fanOn = state;
          autoMode = false;
          Serial.print("Fan: ");
          Serial.println(state ? "ON" : "OFF");
          break;
        case 'S': // Water Spray
          waterSprayOn = state;
          autoMode = false;
          Serial.print("Water Spray: ");
          Serial.println(state ? "ON" : "OFF");
          break;
      }
    }
    else if (command.startsWith("EMG:")) {
      // Emergency command: "EMG:1" or "EMG:0"
      emergencyMode = command.charAt(4) == '1';
      Serial.print("Emergency Mode: ");
      Serial.println(emergencyMode ? "ACTIVE" : "INACTIVE");
      
      if (emergencyMode) {
        // Emergency stop - turn everything off
        lightsOn = false;
        fanOn = false;
        waterSprayOn = false;
      }
    }
    else if (command.startsWith("THR:")) {
      // Thresholds: "THR:30.0,30,20"
      int firstComma = command.indexOf(',', 4);
      int secondComma = command.indexOf(',', firstComma + 1);
      
      if (firstComma > 0 && secondComma > firstComma) {
        tempThresholdHigh = command.substring(4, firstComma).toFloat();
        soilMoistureThreshold = command.substring(firstComma + 1, secondComma).toInt();
        waterLevelThreshold = command.substring(secondComma + 1).toInt();
        
        Serial.print("New thresholds - Temp: ");
        Serial.print(tempThresholdHigh);
        Serial.print("C, Soil: ");
        Serial.print(soilMoistureThreshold);
        Serial.print("%, Water: ");
        Serial.print(waterLevelThreshold);
        Serial.println("%");
      }
    }
    else if (command == "CAL") {
      // Calibration command
      calibrateSensors();
      Serial2.println("CAL:DONE");
    }
    else if (command == "RESET") {
      // Reset command
      Serial.println("Reset command received, restarting...");
      delay(100);
      ESP.restart();
    }
  }
}

// ====================================================
// ACTUATOR CONTROL FUNCTIONS
// ====================================================

void updateRelays() {
  if (emergencyMode) {
    // Emergency mode - turn everything OFF
    digitalWrite(LIGHT_RELAY, HIGH);
    digitalWrite(FAN_RELAY, HIGH);
    digitalWrite(WATER_SPRAY_RELAY, HIGH);
    
    // Blink status LED
    digitalWrite(STATUS_LED, (millis() % 500) < 250);
  } 
  else {
    // Normal operation
    digitalWrite(LIGHT_RELAY, lightsOn ? LOW : HIGH);
    digitalWrite(FAN_RELAY, fanOn ? LOW : HIGH);
    digitalWrite(WATER_SPRAY_RELAY, waterSprayOn ? LOW : HIGH);
    
    // Solid status LED
    digitalWrite(STATUS_LED, HIGH);
  }
}

// ====================================================
// AUTO MODE FUNCTIONS
// ====================================================

void handleAutoMode() {
  if (autoMode && !emergencyMode) {
    // Auto fan control based on temperature
    if (temperature > tempThresholdHigh) {
      fanOn = true;
    } else if (temperature < tempThresholdHigh - 2) {
      fanOn = false;
    }
    
    // Auto lights based on light level
    if (lightLevel < 50) {  // Night time
      lightsOn = true;
    } else if (lightLevel > 100) {  // Day time
      lightsOn = false;
    }
    
    // Auto water spray based on soil moisture
    if (soilMoisture < soilMoistureThreshold && 
        waterLevel > 10 && 
        millis() - lastSprayTime > 300000) { // Every 5 minutes max
      
      waterSprayOn = true;
      lastSprayTime = millis();
      
      // Spray for 10 seconds then turn off
      unsigned long sprayStart = millis();
      while (millis() - sprayStart < 10000) {
        updateRelays();
        delay(100);
      }
      waterSprayOn = false;
    }
  }
}

// ====================================================
// CALIBRATION FUNCTIONS
// ====================================================

void calibrateSensors() {
  Serial.println("=== SENSOR CALIBRATION ===");
  
  // Soil Moisture Calibration
  Serial.println("Soil Moisture Calibration:");
  Serial.println("1. Place sensor in DRY soil");
  Serial.println("   Press any key when ready...");
  waitForKey();
  soilDryValue = analogRead(SOIL_MOISTURE_PIN);
  Serial.print("   Dry value: ");
  Serial.println(soilDryValue);
  
  Serial.println("2. Place sensor in WET soil");
  Serial.println("   Press any key when ready...");
  waitForKey();
  soilWetValue = analogRead(SOIL_MOISTURE_PIN);
  Serial.print("   Wet value: ");
  Serial.println(soilWetValue);
  
  // LDR Calibration
  Serial.println("Light Sensor Calibration:");
  Serial.println("3. Cover LDR completely (dark)");
  Serial.println("   Press any key when ready...");
  waitForKey();
  ldrDarkValue = analogRead(LDR_PIN);
  Serial.print("   Dark value: ");
  Serial.println(ldrDarkValue);
  
  Serial.println("4. Expose LDR to bright light");
  Serial.println("   Press any key when ready...");
  waitForKey();
  ldrBrightValue = analogRead(LDR_PIN);
  Serial.print("   Bright value: ");
  Serial.println(ldrBrightValue);
  
  Serial.println("Calibration complete!");
  Serial.println("========================");
}

void waitForKey() {
  while (!Serial.available()) {
    delay(100);
  }
  Serial.read(); // Clear buffer
}

// ====================================================
// MAIN LOOP
// ====================================================

void loop() {
  unsigned long currentMillis = millis();
  
  // Read sensors every 2 seconds
  if (currentMillis - lastSensorRead >= 2000) {
    readAllSensors();
    sendSensorData();
    lastSensorRead = currentMillis;
  }
  
  // Receive commands from Board A
  receiveCommands();
  
  // Handle auto mode
  if (autoMode) {
    handleAutoMode();
  }
  
  // Update relays
  updateRelays();
  
  // Update buzzer for alarms
  updateBuzzer();
  
  // Small delay
  delay(50);
}
