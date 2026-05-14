// ====================================================
// BOARD A - HMI WITH FIXED DATA RECEPTION
// ====================================================

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// LCD Configuration (16x4 with I2C)
LiquidCrystal_I2C lcd(0x27, 16, 4);

// Rotary Encoder Pins (KY-040)
#define ENCODER_CLK 25
#define ENCODER_DT 26
#define ENCODER_SW 27

// Hardware Reset Button Pin
#define RESET_BUTTON_PIN 0

// Menu Structure
enum MenuItem {
  MENU_MAIN,
  MENU_MONITORING,
  MENU_CONTROL,
  MENU_SETTINGS,
  MENU_EMERGENCY,
  MENU_ALARMS,
  MENU_BRIGHTNESS,
  MENU_THRESHOLDS,
  MENU_SYSTEM_INFO,
  MENU_CALIBRATION,
  MENU_RESET_CONFIRM
};

// Global Variables
MenuItem currentMenu = MENU_MAIN;
int menuIndex = 0;
int encoderPos = 0;
int lastEncoderPos = 0;
bool buttonPressed = false;
unsigned long lastInteraction = 0;

// Encoder variables
int lastCLK = HIGH;
int lastDT = HIGH;
int lastSW = HIGH;

// Data reception buffer
String serialBuffer = "";
unsigned long lastDataReceived = 0;
bool dataReceived = false;

// Sensor Data from Board B
struct SensorData {
  float temperature = 0;
  float humidity = 0;
  int soilMoisture = 0;
  int airQuality = 0;
  int waterLevel = 0;
  int lightLevel = 0;
  bool flameDetected = false;
  bool systemStatus = false;
  unsigned long lastUpdate = 0;
};

SensorData sensorData;

// Control States
bool lightsOn = false;
bool fanOn = false;
bool waterSprayOn = false;
bool autoMode = true;
bool emergencyMode = false;

// System Settings
int lcdBrightness = 200;
bool soundEnabled = true;

// Threshold Settings
float tempThresholdHigh = 30.0;
int soilMoistureThreshold = 30;
int waterLevelThreshold = 20;

// Menu Items
const char* mainMenuItems[] = {"Value Monitor", "Control Panel", "Alarm Status", "Settings", "Emergency", "System Info", ""};
const char* settingsMenuItems[] = {"LCD Brightness", "Threshold Settings", "Sound On/Off", "Calibration", "System Reset", "<< BACK", ""};
const char* controlMenuItems[] = {"Lights", "Fan", "Water Spray", "Auto/Manual", "<< BACK", ""};

// Buzzer Pin
#define BUZZER_PIN 2

// Serial Communication with Board B
#define RX_PIN 16
#define TX_PIN 17

// Monitoring page variable
int monitorPage = 0;

// ====================================================
// DATA RECEPTION FUNCTIONS (FIXED)
// ====================================================

void checkSerialData() {
  while (Serial2.available()) {
    char c = Serial2.read();
    
    if (c == '\n') {
      // Complete message received
      parseSensorData(serialBuffer);
      serialBuffer = "";
      dataReceived = true;
      lastDataReceived = millis();
    } else {
      serialBuffer += c;
    }
  }
  
  // Check if data is too old
  if (millis() - lastDataReceived > 5000) {
    sensorData.systemStatus = false;
  } else {
    sensorData.systemStatus = true;
  }
}

void parseSensorData(String data) {
  data.trim();
  
  // Debug: Print received data
  Serial.print("Received: ");
  Serial.println(data);
  
  // Check if data starts with expected format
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
    
    sensorData.lastUpdate = millis();
    
    // Debug: Print parsed values
    Serial.print("Parsed - Temp: ");
    Serial.print(sensorData.temperature);
    Serial.print("C, Hum: ");
    Serial.print(sensorData.humidity);
    Serial.print("%, Soil: ");
    Serial.print(sensorData.soilMoisture);
    Serial.print("%, AirQ: ");
    Serial.print(sensorData.airQuality);
    Serial.print(", Water: ");
    Serial.print(sensorData.waterLevel);
    Serial.print("%, Light: ");
    Serial.print(sensorData.lightLevel);
    Serial.print(", Flame: ");
    Serial.println(sensorData.flameDetected ? "YES" : "NO");
  }
  else if (data == "CAL:DONE") {
    Serial.println("Calibration completed on Board B");
  }
  else if (data == "RESET:OK") {
    Serial.println("Board B reset acknowledged");
  }
}

// ====================================================
// NAVIGATION FUNCTIONS
// ====================================================

void navigateTo(MenuItem newMenu) {
  currentMenu = newMenu;
  menuIndex = 0;
  monitorPage = 0; // Reset monitoring page when navigating
  displayMenu();
}

void goBack() {
  currentMenu = MENU_MAIN;
  menuIndex = 0;
  monitorPage = 0; // Reset monitoring page when going back
  displayMenu();
}

// ====================================================
// ENCODER FUNCTIONS
// ====================================================

void readEncoder() {
  int currentCLK = digitalRead(ENCODER_CLK);
  int currentDT = digitalRead(ENCODER_DT);
  int currentSW = digitalRead(ENCODER_SW);
  
  if (currentCLK != lastCLK && currentCLK == LOW) {
    if (currentDT == HIGH) {
      encoderPos++;
    } else {
      encoderPos--;
    }
    lastInteraction = millis();
  }
  lastCLK = currentCLK;
  
  if (currentSW == LOW && lastSW == HIGH) {
    buttonPressed = true;
    lastInteraction = millis();
    delay(50);
  }
  lastSW = currentSW;
}

// ====================================================
// DISPLAY FUNCTIONS
// ====================================================

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);
  
  // Initialize LCD
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setBacklight(lcdBrightness);
  
  // Initialize Encoder
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT_PULLUP);
  pinMode(ENCODER_SW, INPUT_PULLUP);
  
  lastCLK = digitalRead(ENCODER_CLK);
  lastDT = digitalRead(ENCODER_DT);
  lastSW = digitalRead(ENCODER_SW);
  
  // Initialize Buzzer
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  
  // Welcome screen
  displayWelcome();
  
  currentMenu = MENU_MAIN;
  displayMenu();
}

void displayWelcome() {
  lcd.clear();
  lcd.setCursor(3, 0);
  lcd.print("GREEN HUT");
  lcd.setCursor(1, 1);
  lcd.print("MONITOR SYSTEM");
  lcd.setCursor(0, 3);
  lcd.print("BY- Asiri");
  delay(3000);
}

void displayMenu() {
  lcd.clear();
  lcd.setBacklight(lcdBrightness);
  
  switch(currentMenu) {
    case MENU_MAIN:
      displayMainMenu();
      break;
    case MENU_MONITORING:
      displayMonitoring();
      break;
    case MENU_CONTROL:
      displayControlPanel();
      break;
    case MENU_SETTINGS:
      displaySettingsMenu();
      break;
    case MENU_EMERGENCY:
      displayEmergencyScreen();
      break;
    case MENU_ALARMS:
      displayAlarmStatus();
      break;
    case MENU_BRIGHTNESS:
      displayBrightnessSetting();
      break;
    case MENU_THRESHOLDS:
      displayThresholdSettings();
      break;
    case MENU_SYSTEM_INFO:
      displaySystemInfo();
      break;
    case MENU_CALIBRATION:
      displayCalibration();
      break;
    default:
      displayMainMenu();
      break;
  }
}

void displayMainMenu() {
  lcd.setCursor(0, 0);
  lcd.print(">> MAIN MENU <<");
  
  for (int i = 0; i < 3; i++) {
    int displayIndex = (menuIndex + i) % 6;
    lcd.setCursor(0, i + 1);
    
    if (i == 0) lcd.print(">");
    else lcd.print(" ");
    
    lcd.print(mainMenuItems[displayIndex]);
    
    int len = strlen(mainMenuItems[displayIndex]);
    for (int j = len; j < 15; j++) lcd.print(" ");
  }
}

void displayMonitoring() {
  lcd.setCursor(0, 0);
  lcd.print("--- Monitoring ---");
  lcd.setCursor(12, 0);
  lcd.print("<BACK");
  
  // Page indicator
  lcd.setCursor(8, 0);
  lcd.print(monitorPage + 1);
  lcd.print("/3");
  
  // Display sensor data based on current page
  switch(monitorPage) {
    case 0: // Page 1: Temperature, Humidity, Soil Moisture
      lcd.setCursor(0, 1);
      lcd.print("Temp: ");
      lcd.print(sensorData.temperature, 1);
      lcd.print("C   ");
      
      lcd.setCursor(0, 2);
      lcd.print("Hum:  ");
      lcd.print(sensorData.humidity, 1);
      lcd.print("%   ");
      
      lcd.setCursor(0, 3);
      lcd.print("Soil: ");
      lcd.print(sensorData.soilMoisture);
      lcd.print("%   ");
      break;
      
    case 1: // Page 2: Water Level, Light Level, Air Quality
      lcd.setCursor(0, 1);
      lcd.print("Water: ");
      lcd.print(sensorData.waterLevel);
      lcd.print("%   ");
      
      lcd.setCursor(0, 2);
      lcd.print("Light: ");
      lcd.print(sensorData.lightLevel);
      if (sensorData.lightLevel < 10) lcd.print("   ");
      else if (sensorData.lightLevel < 100) lcd.print("  ");
      else if (sensorData.lightLevel < 1000) lcd.print(" ");
      lcd.print("lux");
      
      lcd.setCursor(0, 3);
      lcd.print("Air Q: ");
      lcd.print(sensorData.airQuality);
      lcd.print("   ");
      break;
      
    case 2: // Page 3: Flame Detection, Connection Status, System Info
      lcd.setCursor(0, 1);
      lcd.print("Flame: ");
      lcd.print(sensorData.flameDetected ? "DETECTED" : "Normal ");
      
      lcd.setCursor(0, 2);
      lcd.print("Conn:  ");
      lcd.print(sensorData.systemStatus ? "OK     " : "LOST   ");
      
      lcd.setCursor(0, 3);
      lcd.print("Mode:  ");
      lcd.print(autoMode ? "Auto" : "Manual");
      break;
  }
  
  // Connection status indicator
  lcd.setCursor(14, 0);
  lcd.print(sensorData.systemStatus ? "C" : "X");
}

void displayControlPanel() {
  lcd.setCursor(0, 0);
  lcd.print("-- Control Panel --");
  
  for (int i = 0; i < 3; i++) {
    lcd.setCursor(0, i + 1);
    
    if (i == 0) lcd.print(">");
    else lcd.print(" ");
    
    int displayIndex = (menuIndex + i) % 5;
    lcd.print(controlMenuItems[displayIndex]);
    
    int len = strlen(controlMenuItems[displayIndex]);
    for (int j = len; j < 15; j++) lcd.print(" ");
  }
  
  lcd.setCursor(0, 3);
  if (menuIndex == 0) {
    lcd.print("Lights: ");
    lcd.print(lightsOn ? "ON " : "OFF");
  } else if (menuIndex == 1) {
    lcd.print("Fan:    ");
    lcd.print(fanOn ? "ON " : "OFF");
  } else if (menuIndex == 2) {
    lcd.print("Spray:  ");
    lcd.print(waterSprayOn ? "ON " : "OFF");
  } else if (menuIndex == 3) {
    lcd.print("Mode:   ");
    lcd.print(autoMode ? "AUTO" : "MANUAL");
  }
}

void displaySettingsMenu() {
  lcd.setCursor(0, 0);
  lcd.print("-- Settings Menu --");
  
  for (int i = 0; i < 3; i++) {
    lcd.setCursor(0, i + 1);
    
    if (i == 0) lcd.print(">");
    else lcd.print(" ");
    
    int displayIndex = (menuIndex + i) % 6;
    lcd.print(settingsMenuItems[displayIndex]);
    
    int len = strlen(settingsMenuItems[displayIndex]);
    for (int j = len; j < 15; j++) lcd.print(" ");
  }
}

void displayEmergencyScreen() {
  lcd.clear();
  lcd.setCursor(0, 0);
  
  if (emergencyMode) {
    lcd.print("! EMERGENCY ACTIVE!");
    lcd.setCursor(12, 0);
    lcd.print("<BACK");
    
    lcd.setCursor(0, 1);
    lcd.print("ALL SYSTEMS OFF");
    
    lcd.setCursor(0, 2);
    lcd.print("Press: Resume");
    
    lcd.setCursor(0, 3);
    lcd.print("Normal Ops");
  } else {
    lcd.print("EMERGENCY CONTROL");
    lcd.setCursor(12, 0);
    lcd.print("<BACK");
    
    lcd.setCursor(0, 1);
    lcd.print("Press to activate");
    
    lcd.setCursor(0, 2);
    lcd.print("Emergency Stop");
    
    lcd.setCursor(0, 3);
    lcd.print("All systems OFF");
  }
}

void displayAlarmStatus() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("--- Alarm Status ---");
  lcd.setCursor(12, 0);
  lcd.print("<BACK");
  
  lcd.setCursor(0, 1);
  lcd.print("Soil:   ");
  lcd.print(sensorData.soilMoisture < soilMoistureThreshold ? "[ALARM]" : "[ OK ]");
  
  lcd.setCursor(0, 2);
  lcd.print("Water:  ");
  lcd.print(sensorData.waterLevel < waterLevelThreshold ? "[ALARM]" : "[ OK ]");
  
  lcd.setCursor(0, 3);
  lcd.print("Temp:   ");
  lcd.print(sensorData.temperature > tempThresholdHigh ? "[HIGH]" : "[ OK ]");
}

void displayBrightnessSetting() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("LCD Brightness");
  lcd.setCursor(12, 0);
  lcd.print("<BACK");
  
  lcd.setCursor(0, 1);
  lcd.print("Value: ");
  lcd.print(lcdBrightness);
  lcd.print("   ");
  
  lcd.setCursor(0, 2);
  int bars = map(lcdBrightness, 0, 255, 0, 16);
  for (int i = 0; i < 16; i++) {
    lcd.write(i < bars ? 255 : '-');
  }
  
  lcd.setCursor(0, 3);
  lcd.print("Adjust & Press OK");
}

void displayThresholdSettings() {
  static int thresholdIndex = 0;
  
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Threshold Settings");
  lcd.setCursor(12, 0);
  lcd.print("<BACK");
  
  if (thresholdIndex == 0) {
    lcd.setCursor(0, 1);
    lcd.print("Temp High: ");
    lcd.print(tempThresholdHigh, 1);
    lcd.print(" C");
  } else if (thresholdIndex == 1) {
    lcd.setCursor(0, 1);
    lcd.print("Soil Moisture: ");
    lcd.print(soilMoistureThreshold);
    lcd.print("%");
  } else if (thresholdIndex == 2) {
    lcd.setCursor(0, 1);
    lcd.print("Water Level: ");
    lcd.print(waterLevelThreshold);
    lcd.print("%");
  }
  
  lcd.setCursor(0, 2);
  lcd.print("Use encoder to");
  lcd.setCursor(0, 3);
  lcd.print("adjust, press OK");
}

void displaySystemInfo() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("System Information");
  lcd.setCursor(12, 0);
  lcd.print("<BACK");
  
  lcd.setCursor(0, 1);
  lcd.print("Board A - HMI");
  
  lcd.setCursor(0, 2);
  lcd.print("Uptime: ");
  lcd.print(millis() / 1000);
  lcd.print("s");
  
  lcd.setCursor(0, 3);
  lcd.print("Press to return");
}

void displayCalibration() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Calibration");
  lcd.setCursor(12, 0);
  lcd.print("<BACK");
  
  lcd.setCursor(0, 1);
  lcd.print("Send CAL to");
  lcd.setCursor(0, 2);
  lcd.print("Board B");
  lcd.setCursor(0, 3);
  lcd.print("Press to send");
}

void beep(int duration) {
  if (soundEnabled) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(duration);
    digitalWrite(BUZZER_PIN, LOW);
  }
}

// ====================================================
// CONTROL FUNCTIONS
// ====================================================

void sendControlCommand(char device, bool state) {
  String command = "CTRL:";
  command += device;
  command += state ? "1" : "0";
  Serial2.println(command);
  Serial.print("Sent: ");
  Serial.println(command);
}

void sendEmergencyCommand(bool state) {
  String command = state ? "EMG:1" : "EMG:0";
  Serial2.println(command);
  Serial.print("Sent: ");
  Serial.println(command);
}

void sendCalibrationCommand() {
  Serial2.println("CAL");
  Serial.println("Sent: CAL");
}

void sendThresholds() {
  String command = "THR:";
  command += String(tempThresholdHigh, 1);
  command += ",";
  command += String(soilMoistureThreshold);
  command += ",";
  command += String(waterLevelThreshold);
  Serial2.println(command);
  Serial.print("Sent: ");
  Serial.println(command);
}

// ====================================================
// MAIN LOOP
// ====================================================

void loop() {
  // Check for incoming data from Board B
  checkSerialData();
  
  // Read encoder
  readEncoder();
  
  // Handle encoder rotation
  if (encoderPos != lastEncoderPos) {
    int diff = encoderPos - lastEncoderPos;
    
    switch(currentMenu) {
      case MENU_MAIN:
        if (diff > 0) menuIndex = (menuIndex + 1) % 6;
        else menuIndex = (menuIndex - 1 + 6) % 6;
        displayMenu();
        break;
        
      case MENU_SETTINGS:
        if (diff > 0) menuIndex = (menuIndex + 1) % 6;
        else menuIndex = (menuIndex - 1 + 6) % 6;
        displayMenu();
        break;
        
      case MENU_CONTROL:
        if (diff > 0) menuIndex = (menuIndex + 1) % 5;
        else menuIndex = (menuIndex - 1 + 5) % 5;
        displayMenu();
        break;
        
      case MENU_MONITORING:
        // Handle monitoring page navigation
        if (diff > 0) {
          monitorPage = (monitorPage + 1) % 3;
        } else if (diff < 0) {
          monitorPage = (monitorPage - 1 + 3) % 3;
        }
        displayMenu();
        break;
        
      case MENU_BRIGHTNESS:
        lcdBrightness += diff * 5;
        if (lcdBrightness < 0) lcdBrightness = 0;
        if (lcdBrightness > 255) lcdBrightness = 255;
        lcd.setBacklight(lcdBrightness);
        displayMenu();
        break;
        
      case MENU_THRESHOLDS:
        static int thresholdIndex = 0;
        if (diff > 0) thresholdIndex = (thresholdIndex + 1) % 3;
        else if (diff < 0) thresholdIndex = (thresholdIndex - 1 + 3) % 3;
        
        // Adjust values
        if (thresholdIndex == 0) {
          tempThresholdHigh += diff * 0.5;
          if (tempThresholdHigh < 10) tempThresholdHigh = 10;
          if (tempThresholdHigh > 50) tempThresholdHigh = 50;
        }
        else if (thresholdIndex == 1) {
          soilMoistureThreshold += diff;
          if (soilMoistureThreshold < 5) soilMoistureThreshold = 5;
          if (soilMoistureThreshold > 95) soilMoistureThreshold = 95;
        }
        else if (thresholdIndex == 2) {
          waterLevelThreshold += diff;
          if (waterLevelThreshold < 5) waterLevelThreshold = 5;
          if (waterLevelThreshold > 50) waterLevelThreshold = 50;
        }
        displayMenu();
        break;
    }
    
    lastEncoderPos = encoderPos;
    lastInteraction = millis();
  }
  
  // Handle button press
  if (buttonPressed) {
    beep(50);
    
    switch(currentMenu) {
      case MENU_MAIN:
        switch(menuIndex) {
          case 0: navigateTo(MENU_MONITORING); break;
          case 1: navigateTo(MENU_CONTROL); break;
          case 2: navigateTo(MENU_ALARMS); break;
          case 3: navigateTo(MENU_SETTINGS); break;
          case 4: navigateTo(MENU_EMERGENCY); break;
          case 5: navigateTo(MENU_SYSTEM_INFO); break;
        }
        break;
        
      case MENU_SETTINGS:
        switch(menuIndex) {
          case 0: navigateTo(MENU_BRIGHTNESS); break;
          case 1: navigateTo(MENU_THRESHOLDS); break;
          case 2: 
            soundEnabled = !soundEnabled;
            displayMenu();
            break;
          case 3: 
            sendCalibrationCommand();
            lcd.clear();
            lcd.setCursor(0, 1);
            lcd.print("Calibration sent");
            delay(2000);
            displayMenu();
            break;
          case 4: 
            // System reset
            lcd.clear();
            lcd.setCursor(0, 1);
            lcd.print("Resetting...");
            delay(1000);
            ESP.restart();
            break;
          case 5: goBack(); break;
        }
        break;
        
      case MENU_CONTROL:
        switch(menuIndex) {
          case 0: 
            lightsOn = !lightsOn;
            sendControlCommand('L', lightsOn);
            displayMenu();
            break;
          case 1: 
            fanOn = !fanOn;
            sendControlCommand('F', fanOn);
            displayMenu();
            break;
          case 2: 
            waterSprayOn = !waterSprayOn;
            sendControlCommand('S', waterSprayOn);
            displayMenu();
            break;
          case 3: 
            autoMode = !autoMode;
            displayMenu();
            break;
          case 4: goBack(); break;
        }
        break;
        
      case MENU_EMERGENCY:
        emergencyMode = !emergencyMode;
        sendEmergencyCommand(emergencyMode);
        if (emergencyMode) {
          lightsOn = false;
          fanOn = false;
          waterSprayOn = false;
          beep(500);
        }
        goBack();
        break;
        
      case MENU_ALARMS:
      case MENU_SYSTEM_INFO:
      case MENU_CALIBRATION:
      case MENU_BRIGHTNESS:
      case MENU_THRESHOLDS:
        goBack();
        break;
        
      case MENU_MONITORING:
        goBack();
        break;
    }
    
    buttonPressed = false;
    lastInteraction = millis();
  }
  
  // Auto refresh monitoring screen every second
  if (currentMenu == MENU_MONITORING) {
    static unsigned long lastRefresh = 0;
    if (millis() - lastRefresh > 1000) {
      displayMenu();
      lastRefresh = millis();
    }
  }
  
  // Small delay
  delay(10);
}
