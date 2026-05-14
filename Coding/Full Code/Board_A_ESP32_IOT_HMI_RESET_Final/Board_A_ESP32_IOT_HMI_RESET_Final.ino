// ====================================================
// BOARD A ONLINE - HMI + BLYNK (SMOOTH ENCODER / NO LAG)
// - Encoder logic kept same direction as your OFFLINE
// - FIX: UI redraw throttling + no delay() debounce + avoid lcd.clear() spam
// - FIX: Serial2 read only in loop (fast)
// ====================================================

// ---------- Blynk Authentication ----------
#define BLYNK_TEMPLATE_ID "TMPL6zE9pdRdM"
#define BLYNK_TEMPLATE_NAME "Smart IOT Based Green House Monitoring System"
#define BLYNK_AUTH_TOKEN "eUq-eVlpgQBmYgNMSVODIX84qFyP2mKv"

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- WiFi ----------
char ssid[] = "Dialog 4G 590";
char pass[] = "003091C1";

// ---------- LCD ----------
LiquidCrystal_I2C lcd(0x27, 16, 4);

// ---------- Encoder (KY-040) ----------
#define ENCODER_CLK 25
#define ENCODER_DT  26
#define ENCODER_SW  27

// ---------- Buzzers ----------
#define MENU_BUZZER_PIN 33  // Encoder status feedback buzzer
#define ALARM_BUZZER_PIN 2  // Main buzzer (alarms/notifications)

// ---------- Reset Button ----------
#define RESET_BUTTON_PIN 32  // Hardware reset pushbutton

// ---------- WiFi Status LEDs ----------
#define WIFI_CONNECTED_LED 2   // Blinks when connected (shared with alarm buzzer)
#define WIFI_DISCONNECTED_LED 18 // Solid on when not connected

// ---------- Serial to Board B ----------
#define RX_PIN 16
#define TX_PIN 17

// IMPORTANT: Do NOT share GPIO2 with buzzer.
// Use another pin for WiFi LED indicator:
#define WIFI_LED 4  // Keep for compatibility with existing code

// ---------- Menu ----------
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
  MENU_BLYNK_STATUS,
  MENU_RESET_CONFIRM
};

MenuItem currentMenu = MENU_MAIN;
int menuIndex = 0;

// Encoder vars (same style as offline)
int encoderPos = 0;
int lastEncoderPos = 0;
int lastCLK = HIGH;
int lastDT  = HIGH;
int lastSW  = HIGH;
bool buttonPressed = false;

// Non-blocking button debounce (fix lag)
unsigned long lastBtnTime = 0;
const unsigned long BTN_DEBOUNCE_MS = 180;

// UI redraw throttle (fix lag)
unsigned long lastUiUpdate = 0;
const unsigned long UI_UPDATE_MS = 70;   // try 60~100

// Serial buffer
String serialBuffer = "";
unsigned long lastDataReceived = 0;

// Sensor data from Board B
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

// Control states
bool lightsOn = false;
bool fanOn = false;
bool waterSprayOn = false;
bool autoMode = true;
bool emergencyMode = false;

// Settings
int lcdBrightness = 200;
bool soundEnabled = true;

// Thresholds
float tempThresholdHigh = 30.0;
int soilMoistureThreshold = 30;
int waterLevelThreshold = 20;

// Menu text
const char* mainMenuItems[]     = {"Value Monitor", "Control Panel", "Alarm Status", "Settings", "Emergency", "System Info", "Blynk Status", ""};
const char* settingsMenuItems[] = {"LCD Brightness", "Threshold Settings", "Sound On/Off", "Calibration", "System Reset", "<< BACK", ""};
const char* controlMenuItems[]  = {"Lights", "Fan", "Water Spray", "Auto/Manual", "<< BACK", ""};

// Monitoring page
int monitorPage = 0;

// Reset confirm
bool resetChoice = true;

// Blynk timer
BlynkTimer timer;

// Virtual Pins
#define TEMP_VPIN      V2
#define HUMIDITY_VPIN  V3
#define SOIL_VPIN      V4
#define WATER_VPIN     V5
#define LIGHT_VPIN     V6
#define AIR_VPIN       V7
#define FLAME_VPIN     V8
#define STATUS_VPIN    V9

#define LIGHTS_VPIN    V0
#define FAN_VPIN       V1
#define SPRAY_VPIN     V10
#define MODE_VPIN      V11
#define EMERGENCY_VPIN V12

// ---------- Forward declarations ----------
void displayWelcome();
void displayMenu(bool forceClear);
void displayMainMenu();
void displayMonitoring(bool force);
void displayControlPanel();
void displaySettingsMenu();
void displayEmergencyScreen();
void displayAlarmStatus();
void displayBrightnessSetting();
void displayThresholdSettings();
void displaySystemInfo();
void displayCalibration();
void displayBlynkStatus();
void displayResetConfirm();

void navigateTo(MenuItem newMenu);
void goBack();

void checkSerialData();
void parseSensorData(String data);

void readEncoder();     // smooth (no delay)
void beep(int ms);
void encoderBeep();     // Short feedback beep for encoder actions

void updateBlynkData();
void checkBlynkConnection();
void updateWiFiLEDs();  // New function for WiFi LED control

void sendControlCommand(char device, bool state);
void sendEmergencyCommand(bool state);
void sendCalibrationCommand();
void sendThresholds();

void checkResetButton(); // Check reset button

// ====================================================
// SETUP
// ====================================================
void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);

  // LCD
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setBacklight(lcdBrightness);

  // Encoder
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT_PULLUP);
  pinMode(ENCODER_SW, INPUT_PULLUP);

  lastCLK = digitalRead(ENCODER_CLK);
  lastDT  = digitalRead(ENCODER_DT);
  lastSW  = digitalRead(ENCODER_SW);

  // Buzzers
  pinMode(MENU_BUZZER_PIN, OUTPUT);
  digitalWrite(MENU_BUZZER_PIN, LOW);
  
  pinMode(ALARM_BUZZER_PIN, OUTPUT);
  digitalWrite(ALARM_BUZZER_PIN, LOW);

  // Reset Button
  pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);

  // WiFi LEDs
  pinMode(WIFI_CONNECTED_LED, OUTPUT);
  pinMode(WIFI_DISCONNECTED_LED, OUTPUT);
  digitalWrite(WIFI_CONNECTED_LED, LOW);
  digitalWrite(WIFI_DISCONNECTED_LED, LOW);

  // Keep for compatibility
  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);

  // Connect to Blynk
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Connecting WiFi");
  lcd.setCursor(0, 1);
  lcd.print("Please wait...");
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass, "blynk.cloud", 80);

  // Timers (NO Serial2 in timer)
  timer.setInterval(2000L, checkBlynkConnection);
  timer.setInterval(1000L, updateBlynkData);
  timer.setInterval(500L, updateWiFiLEDs); // Update WiFi LEDs every 500ms

  beep(80);
  displayWelcome();

  currentMenu = MENU_MAIN;
  displayMenu(true);
}

// ====================================================
// WELCOME
// ====================================================
void displayWelcome() {
  lcd.clear();
  lcd.setCursor(3, 0);
  lcd.print("GREEN HUT");
  lcd.setCursor(1, 1);
  lcd.print("IOT MONITORING");
  lcd.setCursor(0, 2);
  lcd.print("ESP32 + Blynk");
  lcd.setCursor(0, 3);
  lcd.print("BY- Asiri");
  delay(1500);
}

// ====================================================
// SERIAL2 RECEIVE (FAST, ONE PLACE)
// ====================================================
void checkSerialData() {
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
  sensorData.systemStatus = (millis() - lastDataReceived <= 5000);
}

void parseSensorData(String data) {
  data.trim();
  if (!data.startsWith("T:")) return;

  int tStart = data.indexOf("T:") + 2;
  int tEnd   = data.indexOf(",H:");
  if (tStart > 1 && tEnd > tStart) sensorData.temperature = data.substring(tStart, tEnd).toFloat();

  int hStart = data.indexOf("H:") + 2;
  int hEnd   = data.indexOf(",S:");
  if (hStart > 1 && hEnd > hStart) sensorData.humidity = data.substring(hStart, hEnd).toFloat();

  int sStart = data.indexOf("S:") + 2;
  int sEnd   = data.indexOf(",A:");
  if (sStart > 1 && sEnd > sStart) sensorData.soilMoisture = data.substring(sStart, sEnd).toInt();

  int aStart = data.indexOf("A:") + 2;
  int aEnd   = data.indexOf(",W:");
  if (aStart > 1 && aEnd > aStart) sensorData.airQuality = data.substring(aStart, aEnd).toInt();

  int wStart = data.indexOf("W:") + 2;
  int wEnd   = data.indexOf(",L:");
  if (wStart > 1 && wEnd > wStart) sensorData.waterLevel = data.substring(wStart, wEnd).toInt();

  int lStart = data.indexOf("L:") + 2;
  int lEnd   = data.indexOf(",F:");
  if (lStart > 1 && lEnd > lStart) sensorData.lightLevel = data.substring(lStart, lEnd).toInt();

  int fStart = data.indexOf("F:") + 2;
  if (fStart > 1) sensorData.flameDetected = (data.substring(fStart).toInt() == 1);

  sensorData.lastUpdate = millis();
}

// ====================================================
// BLYNK
// ====================================================
void updateBlynkData() {
  if (!Blynk.connected()) return;

  Blynk.virtualWrite(TEMP_VPIN, sensorData.temperature);
  Blynk.virtualWrite(HUMIDITY_VPIN, sensorData.humidity);
  Blynk.virtualWrite(SOIL_VPIN, sensorData.soilMoisture);
  Blynk.virtualWrite(WATER_VPIN, sensorData.waterLevel);
  Blynk.virtualWrite(LIGHT_VPIN, sensorData.lightLevel);
  Blynk.virtualWrite(AIR_VPIN, sensorData.airQuality);
  Blynk.virtualWrite(FLAME_VPIN, sensorData.flameDetected ? 1 : 0);
  Blynk.virtualWrite(STATUS_VPIN, sensorData.systemStatus ? 1 : 0);

  Blynk.virtualWrite(LIGHTS_VPIN, lightsOn ? 1 : 0);
  Blynk.virtualWrite(FAN_VPIN, fanOn ? 1 : 0);
  Blynk.virtualWrite(SPRAY_VPIN, waterSprayOn ? 1 : 0);
  Blynk.virtualWrite(MODE_VPIN, autoMode ? 1 : 0);
  Blynk.virtualWrite(EMERGENCY_VPIN, emergencyMode ? 1 : 0);
}

void checkBlynkConnection() {
  if (Blynk.connected()) digitalWrite(WIFI_LED, HIGH);
  else digitalWrite(WIFI_LED, (millis() % 1000) < 500);
}

void updateWiFiLEDs() {
  static unsigned long lastBlink = 0;
  static bool blinkState = false;
  
  if (WiFi.status() == WL_CONNECTED) {
    // WiFi connected: LED on D2 blinks, LED on D18 is off
    digitalWrite(WIFI_DISCONNECTED_LED, LOW);
    
    if (millis() - lastBlink > 1000) { // Blink every second
      blinkState = !blinkState;
      digitalWrite(WIFI_CONNECTED_LED, blinkState);
      lastBlink = millis();
    }
  } else {
    // WiFi not connected: LED on D18 is on solid, LED on D2 is off
    digitalWrite(WIFI_CONNECTED_LED, LOW);
    digitalWrite(WIFI_DISCONNECTED_LED, HIGH);
    lastBlink = millis(); // Reset blink timer
  }
}

// Blynk Control handlers
BLYNK_WRITE(LIGHTS_VPIN) { lightsOn = (param.asInt() == 1); sendControlCommand('L', lightsOn); }
BLYNK_WRITE(FAN_VPIN)    { fanOn = (param.asInt() == 1);    sendControlCommand('F', fanOn); }
BLYNK_WRITE(SPRAY_VPIN)  { waterSprayOn = (param.asInt() == 1); sendControlCommand('S', waterSprayOn); }
BLYNK_WRITE(MODE_VPIN)   { autoMode = (param.asInt() == 1); }
BLYNK_WRITE(EMERGENCY_VPIN) {
  emergencyMode = (param.asInt() == 1);
  sendEmergencyCommand(emergencyMode);
  if (emergencyMode) {
    lightsOn = false; fanOn = false; waterSprayOn = false;
    beep(400);
  }
}

// ====================================================
// COMMANDS TO BOARD B
// ====================================================
void sendControlCommand(char device, bool state) {
  String command = "CTRL:";
  command += device;
  command += (state ? "1" : "0");
  Serial2.println(command);
}

void sendEmergencyCommand(bool state) {
  Serial2.println(state ? "EMG:1" : "EMG:0");
}

void sendCalibrationCommand() {
  Serial2.println("CAL");
}

void sendThresholds() {
  String command = "THR:";
  command += String(tempThresholdHigh, 1);
  command += ",";
  command += String(soilMoistureThreshold);
  command += ",";
  command += String(waterLevelThreshold);
  Serial2.println(command);
}

// ====================================================
// NAVIGATION
// ====================================================
void navigateTo(MenuItem newMenu) {
  currentMenu = newMenu;
  menuIndex = 0;
  monitorPage = 0;
  displayMenu(true);
}

void goBack() {
  currentMenu = MENU_MAIN;
  menuIndex = 0;
  monitorPage = 0;
  displayMenu(true);
}

// ====================================================
// ENCODER (NO LAG VERSION: NO delay())
// ====================================================
void readEncoder() {
  int currentCLK = digitalRead(ENCODER_CLK);
  int currentDT  = digitalRead(ENCODER_DT);
  int currentSW  = digitalRead(ENCODER_SW);

  // Rotation (same logic style as your offline)
  if (currentCLK != lastCLK && currentCLK == LOW) {
    if (currentDT == HIGH) {
      encoderPos++;
      encoderBeep(); // Feedback for rotation
    } else {
      encoderPos--;
      encoderBeep(); // Feedback for rotation
    }
  }
  lastCLK = currentCLK;

  // Button press (non-blocking debounce)
  if (currentSW == LOW && lastSW == HIGH) {
    if (millis() - lastBtnTime > BTN_DEBOUNCE_MS) {
      buttonPressed = true;
      lastBtnTime = millis();
    }
  }
  lastSW = currentSW;
}

void beep(int ms) {
  if (!soundEnabled) return;
  digitalWrite(ALARM_BUZZER_PIN, HIGH);
  delay(ms);
  digitalWrite(ALARM_BUZZER_PIN, LOW);
}

void encoderBeep() {
  if (!soundEnabled) return;
  digitalWrite(MENU_BUZZER_PIN, HIGH);
  delay(10); // Very short beep for encoder feedback
  digitalWrite(MENU_BUZZER_PIN, LOW);
}

// ====================================================
// RESET BUTTON CHECK
// ====================================================
void checkResetButton() {
  static unsigned long lastResetCheck = 0;
  static bool lastButtonState = HIGH;
  
  if (millis() - lastResetCheck > 50) { // Check every 50ms
    bool currentButtonState = digitalRead(RESET_BUTTON_PIN);
    
    if (currentButtonState == LOW && lastButtonState == HIGH) {
      // Button pressed - debounced
      delay(50); // Simple debounce
      if (digitalRead(RESET_BUTTON_PIN) == LOW) {
        // Confirm button is still pressed
        lcd.clear();
        lcd.setCursor(0, 1);
        lcd.print("  Resetting...  ");
        
        // Triple beep warning
        for (int i = 0; i < 3; i++) {
          digitalWrite(MENU_BUZZER_PIN, HIGH);
          delay(100);
          digitalWrite(MENU_BUZZER_PIN, LOW);
          delay(100);
        }
        
        delay(500);
        ESP.restart();
      }
    }
    
    lastButtonState = currentButtonState;
    lastResetCheck = millis();
  }
}

// ====================================================
// DISPLAY (NO CLEAR SPAM + THROTTLED UPDATES)
// ====================================================
void displayMenu(bool forceClear) {
  static MenuItem lastMenu = MENU_RESET_CONFIRM; // any different initial
  static int lastPage = -1;

  lcd.setBacklight(lcdBrightness);

  // Only clear when changing screens/pages, or forced
  if (forceClear || currentMenu != lastMenu || monitorPage != lastPage) {
    lcd.clear();
    lastMenu = currentMenu;
    lastPage = monitorPage;
  }

  switch (currentMenu) {
    case MENU_MAIN:          displayMainMenu(); break;
    case MENU_MONITORING:    displayMonitoring(false); break;
    case MENU_CONTROL:       displayControlPanel(); break;
    case MENU_SETTINGS:      displaySettingsMenu(); break;
    case MENU_EMERGENCY:     displayEmergencyScreen(); break;
    case MENU_ALARMS:        displayAlarmStatus(); break;
    case MENU_BRIGHTNESS:    displayBrightnessSetting(); break;
    case MENU_THRESHOLDS:    displayThresholdSettings(); break;
    case MENU_SYSTEM_INFO:   displaySystemInfo(); break;
    case MENU_CALIBRATION:   displayCalibration(); break;
    case MENU_BLYNK_STATUS:  displayBlynkStatus(); break;
    case MENU_RESET_CONFIRM: displayResetConfirm(); break;
  }
}

void displayMainMenu() {
  lcd.setCursor(0, 0);
  lcd.print(">> MAIN MENU << ");

  // Indicators
  lcd.setCursor(14, 0); lcd.print(Blynk.connected() ? "W" : "X");
  lcd.setCursor(15, 0); lcd.print(sensorData.systemStatus ? "C" : "X");

  for (int i = 0; i < 3; i++) {
    int displayIndex = (menuIndex + i) % 7;
    lcd.setCursor(0, i + 1);
    lcd.print(i == 0 ? ">" : " ");
    lcd.print(mainMenuItems[displayIndex]);

    int len = strlen(mainMenuItems[displayIndex]);
    for (int j = len; j < 15; j++) lcd.print(" ");
  }
}

void displayMonitoring(bool force) {
  // This function updates values without clearing screen each time
  if (force) lcd.clear();

  lcd.setCursor(0, 0);
  lcd.print("Monitor ");
  lcd.setCursor(8, 0);  lcd.print(monitorPage + 1); lcd.print("/3 ");
  lcd.setCursor(12, 0); lcd.print("<BK ");
  lcd.setCursor(15, 0); lcd.print(sensorData.systemStatus ? "C" : "X");

  if (monitorPage == 0) {
    lcd.setCursor(0, 1); lcd.print("Temp: "); lcd.print(sensorData.temperature, 1); lcd.print("C   ");
    lcd.setCursor(0, 2); lcd.print("Hum : "); lcd.print(sensorData.humidity, 1);    lcd.print("%   ");
    lcd.setCursor(0, 3); lcd.print("Soil: "); lcd.print(sensorData.soilMoisture);   lcd.print("%   ");
  } else if (monitorPage == 1) {
    lcd.setCursor(0, 1); lcd.print("Water: "); lcd.print(sensorData.waterLevel); lcd.print("%   ");
    lcd.setCursor(0, 2); lcd.print("Light: "); lcd.print(sensorData.lightLevel); lcd.print("lx  ");
    lcd.setCursor(0, 3); lcd.print("AirQ : "); lcd.print(sensorData.airQuality);  lcd.print("    ");
  } else {
    lcd.setCursor(0, 1); lcd.print("Flame: "); lcd.print(sensorData.flameDetected ? "DETECT " : "Normal ");
    lcd.setCursor(0, 2); lcd.print("Conn : "); lcd.print(sensorData.systemStatus ? "OK     " : "LOST   ");
    lcd.setCursor(0, 3); lcd.print("Blynk: "); lcd.print(Blynk.connected() ? "ONLINE " : "OFFLINE");
  }
}

void displayControlPanel() {
  lcd.setCursor(0, 0);
  lcd.print("Control Panel ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  for (int i = 0; i < 3; i++) {
    lcd.setCursor(0, i + 1);
    lcd.print(i == 0 ? ">" : " ");
    int displayIndex = (menuIndex + i) % 5;
    lcd.print(controlMenuItems[displayIndex]);

    int len = strlen(controlMenuItems[displayIndex]);
    for (int j = len; j < 15; j++) lcd.print(" ");
  }

  lcd.setCursor(0, 3);
  if (menuIndex == 0) { lcd.print("Lights: "); lcd.print(lightsOn ? "ON " : "OFF"); lcd.print("     "); }
  else if (menuIndex == 1) { lcd.print("Fan   : "); lcd.print(fanOn ? "ON " : "OFF"); lcd.print("     "); }
  else if (menuIndex == 2) { lcd.print("Spray : "); lcd.print(waterSprayOn ? "ON " : "OFF"); lcd.print("     "); }
  else if (menuIndex == 3) { lcd.print("Mode  : "); lcd.print(autoMode ? "AUTO" : "MAN "); lcd.print("     "); }
  else { lcd.print("Press to go BACK"); }
}

void displaySettingsMenu() {
  lcd.setCursor(0, 0);
  lcd.print("Settings     ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  for (int i = 0; i < 3; i++) {
    lcd.setCursor(0, i + 1);
    lcd.print(i == 0 ? ">" : " ");
    int displayIndex = (menuIndex + i) % 6;
    lcd.print(settingsMenuItems[displayIndex]);

    int len = strlen(settingsMenuItems[displayIndex]);
    for (int j = len; j < 15; j++) lcd.print(" ");
  }
}

void displayEmergencyScreen() {
  lcd.setCursor(0, 0);
  lcd.print("Emergency     ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  if (emergencyMode) {
    lcd.setCursor(0, 1); lcd.print("! ACTIVE !     ");
    lcd.setCursor(0, 2); lcd.print("ALL SYSTEMS OFF");
    lcd.setCursor(0, 3); lcd.print("Press: Resume  ");
  } else {
    lcd.setCursor(0, 1); lcd.print("Press to        ");
    lcd.setCursor(0, 2); lcd.print("activate        ");
    lcd.setCursor(0, 3); lcd.print("Emergency Stop  ");
  }
}

void displayAlarmStatus() {
  lcd.setCursor(0, 0);
  lcd.print("Alarm Status  ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  lcd.setCursor(0, 1);
  lcd.print("Soil : ");
  lcd.print(sensorData.soilMoisture < soilMoistureThreshold ? "ALARM " : " OK   ");
  lcd.print("   ");

  lcd.setCursor(0, 2);
  lcd.print("Water: ");
  lcd.print(sensorData.waterLevel < waterLevelThreshold ? "ALARM " : " OK   ");
  lcd.print("   ");

  lcd.setCursor(0, 3);
  lcd.print("Temp : ");
  lcd.print(sensorData.temperature > tempThresholdHigh ? "HIGH " : " OK   ");
  lcd.print("   ");
}

void displayBrightnessSetting() {
  lcd.setCursor(0, 0);
  lcd.print("Brightness    ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  lcd.setCursor(0, 1);
  lcd.print("Value: ");
  lcd.print(lcdBrightness);
  lcd.print("    ");

  lcd.setCursor(0, 2);
  int bars = map(lcdBrightness, 0, 255, 0, 16);
  for (int i = 0; i < 16; i++) lcd.write(i < bars ? 255 : '-');

  lcd.setCursor(0, 3);
  lcd.print("Rotate adjust  ");
}

void displayThresholdSettings() {
  static int thresholdIndex = 0;

  lcd.setCursor(0, 0);
  lcd.print("Thresholds    ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  // NOTE: In your old code rotation both selects & edits.
  // Here we keep your same behavior (it updates values in loop).
  // Screen only displays current values.

  lcd.setCursor(0, 1);
  if (thresholdIndex == 0) {
    lcd.print("TempHi: ");
    lcd.print(tempThresholdHigh, 1);
    lcd.print("C   ");
  } else if (thresholdIndex == 1) {
    lcd.print("SoilLo: ");
    lcd.print(soilMoistureThreshold);
    lcd.print("%   ");
  } else {
    lcd.print("WaterL: ");
    lcd.print(waterLevelThreshold);
    lcd.print("%   ");
  }

  lcd.setCursor(0, 2);
  lcd.print("Rotate change  ");
  lcd.setCursor(0, 3);
  lcd.print("Press Back     ");
}

void displaySystemInfo() {
  lcd.setCursor(0, 0);
  lcd.print("System Info   ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  lcd.setCursor(0, 1);
  lcd.print("ESP32 - HMI    ");

  lcd.setCursor(0, 2);
  lcd.print("Uptime: ");
  lcd.print(millis() / 1000);
  lcd.print("s   ");

  lcd.setCursor(0, 3);
  lcd.print("                ");
}

void displayCalibration() {
  lcd.setCursor(0, 0);
  lcd.print("Calibration   ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  lcd.setCursor(0, 1);
  lcd.print("Press to send  ");
  lcd.setCursor(0, 2);
  lcd.print("CAL to Board B ");
  lcd.setCursor(0, 3);
  lcd.print("                ");
}

void displayBlynkStatus() {
  lcd.setCursor(0, 0);
  lcd.print("Blynk Status  ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  lcd.setCursor(0, 1);
  lcd.print("State: ");
  lcd.print(Blynk.connected() ? "ON " : "OFF");
  lcd.print("       ");

  lcd.setCursor(0, 2);
  lcd.print("IP: ");
  if (WiFi.status() == WL_CONNECTED) lcd.print(WiFi.localIP());
  else lcd.print("None");
  lcd.print("   ");

  lcd.setCursor(0, 3);
  lcd.print("SSID: ");
  lcd.print(ssid);
}

void displayResetConfirm() {
  lcd.setCursor(0, 0);
  lcd.print("Reset System? ");
  lcd.setCursor(12, 0);
  lcd.print("<BK");

  lcd.setCursor(0, 1);
  lcd.print("Rotate Select ");

  lcd.setCursor(0, 2);
  lcd.print(resetChoice ? "> YES" : "  YES");
  lcd.setCursor(8, 2);
  lcd.print(resetChoice ? "  NO" : "> NO");

  lcd.setCursor(0, 3);
  lcd.print("Press Confirm ");
}

// ====================================================
// MAIN LOOP
// ====================================================
void loop() {
  Blynk.run();
  timer.run();

  // Check reset button
  checkResetButton();

  // Receive sensor data fast
  checkSerialData();

  // Read encoder fast (no delay)
  readEncoder();

  // ROTATION HANDLER (throttled UI redraw)
  if (encoderPos != lastEncoderPos) {
    int diff = encoderPos - lastEncoderPos;

    switch (currentMenu) {
      case MENU_MAIN:
        menuIndex = (diff > 0) ? (menuIndex + 1) % 7 : (menuIndex - 1 + 7) % 7;
        break;

      case MENU_SETTINGS:
        menuIndex = (diff > 0) ? (menuIndex + 1) % 6 : (menuIndex - 1 + 6) % 6;
        break;

      case MENU_CONTROL:
        menuIndex = (diff > 0) ? (menuIndex + 1) % 5 : (menuIndex - 1 + 5) % 5;
        break;

      case MENU_MONITORING:
        monitorPage = (diff > 0) ? (monitorPage + 1) % 3 : (monitorPage - 1 + 3) % 3;
        // page changed -> force clear handled inside displayMenu() because page tracked
        break;

      case MENU_BRIGHTNESS:
        lcdBrightness += diff * 5;
        if (lcdBrightness < 0) lcdBrightness = 0;
        if (lcdBrightness > 255) lcdBrightness = 255;
        lcd.setBacklight(lcdBrightness);
        break;

      case MENU_THRESHOLDS: {
        // keep your old behavior: rotate changes selection AND changes value
        static int thresholdIndex = 0;

        if (diff > 0) thresholdIndex = (thresholdIndex + 1) % 3;
        else thresholdIndex = (thresholdIndex - 1 + 3) % 3;

        if (thresholdIndex == 0) {
          tempThresholdHigh += diff * 0.5;
          if (tempThresholdHigh < 10) tempThresholdHigh = 10;
          if (tempThresholdHigh > 50) tempThresholdHigh = 50;
        } else if (thresholdIndex == 1) {
          soilMoistureThreshold += diff;
          if (soilMoistureThreshold < 5) soilMoistureThreshold = 5;
          if (soilMoistureThreshold > 95) soilMoistureThreshold = 95;
        } else {
          waterLevelThreshold += diff;
          if (waterLevelThreshold < 5) waterLevelThreshold = 5;
          if (waterLevelThreshold > 50) waterLevelThreshold = 50;
        }
      } break;

      case MENU_RESET_CONFIRM:
        if (diff != 0) resetChoice = !resetChoice;
        break;

      default:
        break;
    }

    lastEncoderPos = encoderPos;

    // Throttle LCD update to avoid lag
    if (millis() - lastUiUpdate > UI_UPDATE_MS) {
      displayMenu(false);
      lastUiUpdate = millis();
    }
  }

  // BUTTON PRESS HANDLER
  if (buttonPressed) {
    beep(40);

    switch (currentMenu) {
      case MENU_MAIN:
        if (menuIndex == 0) navigateTo(MENU_MONITORING);
        else if (menuIndex == 1) navigateTo(MENU_CONTROL);
        else if (menuIndex == 2) navigateTo(MENU_ALARMS);
        else if (menuIndex == 3) navigateTo(MENU_SETTINGS);
        else if (menuIndex == 4) navigateTo(MENU_EMERGENCY);
        else if (menuIndex == 5) navigateTo(MENU_SYSTEM_INFO);
        else if (menuIndex == 6) navigateTo(MENU_BLYNK_STATUS);
        break;

      case MENU_SETTINGS:
        if (menuIndex == 0) navigateTo(MENU_BRIGHTNESS);
        else if (menuIndex == 1) navigateTo(MENU_THRESHOLDS);
        else if (menuIndex == 2) { soundEnabled = !soundEnabled; displayMenu(false); }
        else if (menuIndex == 3) { sendCalibrationCommand(); lcd.clear(); lcd.print("CAL Sent"); delay(700); displayMenu(true); }
        else if (menuIndex == 4) navigateTo(MENU_RESET_CONFIRM);
        else if (menuIndex == 5) goBack();
        break;

      case MENU_CONTROL:
        if (menuIndex == 0) { lightsOn = !lightsOn; sendControlCommand('L', lightsOn); displayMenu(false); }
        else if (menuIndex == 1) { fanOn = !fanOn; sendControlCommand('F', fanOn); displayMenu(false); }
        else if (menuIndex == 2) { waterSprayOn = !waterSprayOn; sendControlCommand('S', waterSprayOn); displayMenu(false); }
        else if (menuIndex == 3) { autoMode = !autoMode; displayMenu(false); }
        else if (menuIndex == 4) goBack();
        break;

      case MENU_EMERGENCY:
        emergencyMode = !emergencyMode;
        sendEmergencyCommand(emergencyMode);
        if (emergencyMode) {
          lightsOn = false; fanOn = false; waterSprayOn = false;
          beep(350);
        }
        goBack();
        break;

      case MENU_RESET_CONFIRM:
        if (resetChoice) {
          lcd.clear();
          lcd.setCursor(0, 1);
          lcd.print("Resetting...");
          delay(800);
          ESP.restart();
        } else {
          goBack();
        }
        break;

      default:
        goBack();
        break;
    }

    buttonPressed = false;
  }

  // Smooth monitoring refresh: update ONLY monitoring page lines (no full menu redraw)
  if (currentMenu == MENU_MONITORING) {
    static unsigned long lastMonRefresh = 0;
    if (millis() - lastMonRefresh > 1000) {
      displayMonitoring(false);
      lastMonRefresh = millis();
    }
  }

  delay(2); // very small yield (keeps system stable without lag)
}
