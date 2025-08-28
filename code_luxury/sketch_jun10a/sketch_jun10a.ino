#define BLYNK_TEMPLATE_ID "TMPL6tK4KP2F0"
#define BLYNK_TEMPLATE_NAME "HỆ THỐNG QUẢN LÝ KHO LẠNH"
#define BLYNK_AUTH_TOKEN "KCDkE_V29F4giuxEzkdIlCHs6kRCaH4j"
#define BLYNK_EVENT_CODE "alarm_event"

#include <Wire.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include <BlynkSimpleEsp32.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>
#include <Keypad.h>
#include <DHT.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

const char* ssid = "iphone Nam";
const char* password = "123456789";

#define MQ2_PIN 34
#define DS18B20_PIN 4
#define PELTIER_PIN 5
#define FAN_PIN 18
#define BUZZER_PIN 23
#define SIM_TX_PIN 16
#define SIM_RX_PIN 17
#define SIM_PWRKEY 19
#define DHT22_PIN 2

#define DHTTYPE DHT22
DHT dht(DHT22_PIN, DHTTYPE);

const byte ROWS = 5;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'F', 'G', '#', '*'},
  {'1', '2', '3', 'U'},
  {'4', '5', '6', 'D'},
  {'7', '8', '9', 'E'},
  {'L', '0', 'R', 'N'}
};
byte rowPins[ROWS] = {13, 12, 14, 27, 26};
byte colPins[COLS] = {15, 32, 33, 25};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

OneWire oneWire(DS18B20_PIN);
DallasTemperature sensors(&oneWire);
hd44780_I2Cexp lcd;

AsyncWebServer server(80);

SemaphoreHandle_t i2cMutex;

float temperature = 0.0;
int gasValue = 0;
float humidity = 0.0;
bool systemOn = false;
bool settingMode = false;
double setpointTemp = 10.0;
double prevTemp = 0.0;
unsigned long lastTempCheck = 0;
bool tempDecreasing = true;
bool justStarted = true;

bool fanOn = false;
bool peltierOn = false;

bool observationMode = false;
unsigned long observationStartTime = 0;
const unsigned long OBSERVATION_TIME = 5 * 60 * 1000;
bool systemStable = false;

const int GAS_THRESHOLD = 1400;
const float HUMIDITY_THRESHOLD = 80.0;
const float TEMP_UPPER_THRESHOLD = 8.0;
const float TEMP_LOWER_THRESHOLD = 8.0;

int peltierPower = 128;
const int MAX_PELTIER_POWER = 255;

const int FILTER_SIZE = 5;
float tempBuffer[FILTER_SIZE];
int tempBufferIndex = 0;
bool tempBufferFull = false;

bool buzzerActive = false;
unsigned long buzzerDelayStartTime = 0;
const unsigned long BUZZER_DELAY = 30 * 1000;

unsigned long lastStatusPrint = 0;
const unsigned long STATUS_PRINT_INTERVAL = 5000;
unsigned long lastBlynkUpdate = 0;
const unsigned long BLYNK_UPDATE_INTERVAL = 2000;

bool sendingSMS = false;
unsigned long smsStartTime = 0;
int smsStep = 0;
String smsMessage = "";

bool alertFlag = false;
unsigned long lastAlertCheckTime = 0;
const unsigned long ALERT_CHECK_INTERVAL = 10000;

bool tempHighAlerted = false;
bool tempLowAlerted = false;
bool gasAlerted = false;
bool humidityAlerted = false;
bool tempNotDecreasingAlerted = false;
bool tempNotReachedSetpointAlerted = false;

double prevTempForPID = 0.0;
unsigned long lastTempCheckForPID = 0;
bool tempDecreasingForPID = true;

int controlPhase = 1;
const int STABLE_PWM = 50;
const int PWM_NEAR_SETPOINT = 50;
const int PWM_HIGH = 250;
const int PWM_MAX = 255;

const unsigned long CONTROL_UPDATE_INTERVAL = 1000;
unsigned long lastControlUpdate = 0;

unsigned long lastLCDUpdate = 0;
const unsigned long LCD_UPDATE_INTERVAL = 1000;

// Biến để theo dõi trạng thái kết nối WiFi
bool wifiConnected = false;
bool wifiConnectionFailedNotified = false; // Đánh dấu đã gửi SMS cảnh báo không có WiFi
unsigned long wifiConnectStartTime = 0;
bool wifiConnecting = false;
bool webServerRunning = false; // Theo dõi trạng thái web server

enum DisplayMode { NORMAL, SYSTEM_OFF, SETTING, WEB_INFO, CONNECTING_WIFI, WIFI_FAIL };
DisplayMode currentDisplayMode = NORMAL;
DisplayMode lastDisplayMode = NORMAL;
DisplayMode previousMode = NORMAL;

TaskHandle_t smsTaskHandle = NULL;
TaskHandle_t alarmTaskHandle = NULL;
TaskHandle_t sensorTaskHandle = NULL;
TaskHandle_t blynkTaskHandle = NULL;
TaskHandle_t webServerTaskHandle = NULL;
TaskHandle_t keypadTaskHandle = NULL;
TaskHandle_t peltierTaskHandle = NULL;

void checkWiFi();
void controlFan(bool state);
void controlPeltier(int power);
void syncToBlynk();
void updateLCD();
bool checkLCD();
void initSIM();
bool checkSIM();
void sendSMS(String message);
void processSMS();
float readTemperature();
int readGas();
float readHumidity();
void checkTempTrend();
void checkTempTrendForPID();
void triggerAlarm(String reason);
void controlPeltierWithPhases(double input, double setpoint);

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE HTML><html>
<head>
  <title>Quản lý kho lạnh</title>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <link href="https://fonts.googleapis.com/css2?family=Roboto:wght@400;700&display=swap" rel="stylesheet">
  <style>
    body { 
      font-family: 'Roboto', sans-serif; 
      text-align: center; 
    }
    .button { 
      padding: 10px 20px; 
      margin: 5px; 
      font-size: 16px; 
    }
  </style>
</head>
<body>
  <h1>Giám sát kho lạnh</h1>
  <p>Nhiệt độ: <span id="temp">0</span> °C</p>
  <p>Khí gas: <span id="gas">0</span></p>
  <p>Độ ẩm: <span id="humidity">0</span> %</p>
  <p>Trạng thái hệ thống: <span id="status">TẮT</span></p>
  <p>Ngưỡng nhiệt độ: <span id="threshold">25</span> °C</p>
  <button class="button" onclick="toggleSystem()">Bật/Tắt Hệ thống</button><br>
  <button class="button" onclick="setThreshold(1)">Tăng Ngưỡng</button>
  <button class="button" onclick="setThreshold(-1)">Giảm Ngưỡng</button><br>
  <button class="button" onclick="toggleFan()">Bật/Tắt Quạt</button>
  <button class="button" onclick="togglePeltier()">Bật/Tắt Sò Lạnh</button>
  <script>
    setInterval(function() {
      fetch('/data')
        .then(response => {
          if (!response.ok) {
            throw new Error('Network response was not ok: ' + response.statusText);
          }
          return response.json();
        })
        .then(data => {
          console.log('Data received:', data);
          document.getElementById('temp').innerText = data.temp;
          document.getElementById('gas').innerText = data.gas;
          document.getElementById('humidity').innerText = data.humidity;
          document.getElementById('status').innerText = data.status;
          document.getElementById('threshold').innerText = data.threshold;
        })
        .catch(error => console.error('Error fetching data:', error));
    }, 2000);

    function toggleSystem() { 
      fetch('/toggle')
        .then(response => console.log('Toggle response:', response.status))
        .catch(error => console.error('Error toggling system:', error));
    }
    function setThreshold(val) { 
      fetch('/setThreshold?value=' + val)
        .then(response => console.log('Set threshold response:', response.status))
        .catch(error => console.error('Error setting threshold:', error));
    }
    function toggleFan() { 
      fetch('/toggleFan')
        .then(response => console.log('Toggle fan response:', response.status))
        .catch(error => console.error('Error toggling fan:', error));
    }
    function togglePeltier() { 
      fetch('/togglePeltier')
        .then(response => console.log('Toggle peltier response:', response.status))
        .catch(error => console.error('Error toggling peltier:', error));
    }
  </script>
</body>
</html>
)rawliteral";

void readKeypad() {
  char key = keypad.getKey();
  if (key) {
    Serial.println("=== Phim Duoc Nhan ===");
    Serial.print("Phim: ");
    Serial.println(key);
    Serial.print("He thong: ");
    Serial.println(systemOn ? "BAT" : "TAT");
    Serial.print("Quat: ");
    Serial.println(fanOn ? "BAT" : "TAT");
    Serial.print("So lanh: ");
    Serial.println(peltierOn ? "BAT" : "TAT");
    Serial.print("Che do quan sat: ");
    Serial.println(observationMode ? "BAT" : "TAT");
    Serial.print("Che do on dinh: ");
    Serial.println(systemStable ? "BAT" : "TAT");
    Serial.print("Che do cai dat: ");
    Serial.println(settingMode ? "BAT" : "TAT");
    Serial.println("---------------");

    if (key == '*') {
      previousMode = currentDisplayMode;
      if (wifiConnected) {
        currentDisplayMode = WEB_INFO;
      } else {
        // Thử kết nối WiFi
        wifiConnecting = true;
        wifiConnectStartTime = millis();
        WiFi.begin(ssid, password);
        currentDisplayMode = CONNECTING_WIFI;
      }
      updateLCD();
    } else if ((currentDisplayMode == WEB_INFO || currentDisplayMode == WIFI_FAIL || currentDisplayMode == CONNECTING_WIFI) && key == 'N') {
      currentDisplayMode = (previousMode != WEB_INFO && previousMode != CONNECTING_WIFI && previousMode != WIFI_FAIL) ? previousMode : SYSTEM_OFF;
      wifiConnecting = false;
      updateLCD();
    } else if (key == 'F') {
      settingMode = !settingMode;
      if (settingMode) {
        currentDisplayMode = SETTING;
      } else {
        currentDisplayMode = systemOn ? NORMAL : SYSTEM_OFF;
      }
      updateLCD();
      syncToBlynk();
    } else if (settingMode) {
      if (key == 'U') {
        setpointTemp += 1;
        observationMode = true;
        observationStartTime = millis();
        systemStable = false;
        buzzerDelayStartTime = 0;
        controlPhase = 1;
        currentDisplayMode = SETTING;
        updateLCD();
        syncToBlynk();
      } else if (key == 'D') {
        setpointTemp -= 1;
        observationMode = true;
        observationStartTime = millis();
        systemStable = false;
        buzzerDelayStartTime = 0;
        controlPhase = 1;
        currentDisplayMode = SETTING;
        updateLCD();
        syncToBlynk();
      } else if (key == 'N') {
        settingMode = false;
        currentDisplayMode = systemOn ? NORMAL : SYSTEM_OFF;
        updateLCD();
        syncToBlynk();
      }
    } else {
      if (key == 'E') {
        systemOn = !systemOn;
        if (systemOn) {
          fanOn = true;
          controlFan(true);
          observationMode = true;
          observationStartTime = millis();
          systemStable = false;
          buzzerDelayStartTime = 0;
          controlPhase = 1;
          currentDisplayMode = NORMAL;
        } else {
          fanOn = false;
          peltierOn = false;
          controlFan(false);
          controlPeltier(0);
          observationMode = false;
          systemStable = false;
          buzzerDelayStartTime = 0;
          digitalWrite(BUZZER_PIN, LOW);
          buzzerActive = false;
          currentDisplayMode = SYSTEM_OFF;
        }
        updateLCD();
        syncToBlynk();
      } else if (!systemOn) {
        if (key == '1') {
          fanOn = !fanOn;
          controlFan(fanOn);
          currentDisplayMode = SYSTEM_OFF;
          updateLCD();
          syncToBlynk();
        } else if (key == '2') {
          peltierOn = !peltierOn;
          controlPeltier(peltierOn ? peltierPower : 0);
          currentDisplayMode = SYSTEM_OFF;
          updateLCD();
          syncToBlynk();
        }
      }
    }
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}

void syncToBlynk() {
  if (!wifiConnected || !Blynk.connected()) {
    Serial.println("Cannot sync to Blynk: Not connected or no WiFi");
    return;
  }

  Blynk.virtualWrite(V0, temperature);
  Blynk.virtualWrite(V1, gasValue);
  Blynk.virtualWrite(V2, systemOn ? "BAT" : "TAT");
  Blynk.virtualWrite(V3, String(setpointTemp) + " C");
  Blynk.virtualWrite(V4, setpointTemp);
  Blynk.virtualWrite(V5, systemOn ? 1 : 0);
  Blynk.virtualWrite(V6, fanOn ? 1 : 0);
  Blynk.virtualWrite(V7, peltierOn ? 1 : 0);
  Blynk.virtualWrite(V8, humidity);

  Serial.println("=== Dong Bo Blynk ===");
  Serial.print("V0 (Nhiet do): ");
  Serial.println(temperature);
  Serial.print("V1 (Khi gas): ");
  Serial.println(gasValue);
  Serial.print("V2 (Trang thai he thong): ");
  Serial.println(systemOn ? "BAT" : "TAT");
  Serial.print("V3 (Nguong nhiet do): ");
  Serial.println(String(setpointTemp) + " C");
  Serial.print("V4 (Setpoint): ");
  Serial.println(setpointTemp);
  Serial.print("V5 (Trang thai he thong): ");
  Serial.println(systemOn ? 1 : 0);
  Serial.print("V6 (Quat): ");
  Serial.println(fanOn ? 1 : 0);
  Serial.print("V7 (So lanh): ");
  Serial.println(peltierOn ? 1 : 0);
  Serial.print("V8 (Do am): ");
  Serial.println(humidity);
  Serial.println("--------------------");

  vTaskDelay(10 / portTICK_PERIOD_MS);
}

BLYNK_WRITE(V4) {
  if (!wifiConnected) {
    Serial.println("BLYNK_WRITE(V4) ignored: No WiFi connection");
    return;
  }

  Serial.println("BLYNK_WRITE(V4) called");
  setpointTemp = param.asDouble();
  observationMode = true;
  observationStartTime = millis();
  systemStable = false;
  buzzerDelayStartTime = 0;
  controlPhase = 1;

  Serial.println("=== Blynk V4 ===");
  Serial.print("Setpoint moi: ");
  Serial.println(setpointTemp);
  Serial.print("Che do quan sat: ");
  Serial.println(observationMode ? "BAT" : "TAT");
  Serial.println("---------------");

  updateLCD();
  syncToBlynk();
}

BLYNK_WRITE(V5) {
  if (!wifiConnected) {
    Serial.println("BLYNK_WRITE(V5) ignored: No WiFi connection");
    return;
  }

  Serial.println("BLYNK_WRITE(V5) called");
  int value = param.asInt();
  Serial.print("Value received: ");
  Serial.println(value);
  systemOn = (value == 1);
  if (systemOn) {
    fanOn = true;
    controlFan(true);
    observationMode = true;
    observationStartTime = millis();
    systemStable = false;
    buzzerDelayStartTime = 0;
    controlPhase = 1;
    currentDisplayMode = NORMAL;
  } else {
    fanOn = false;
    peltierOn = false;
    controlFan(false);
    controlPeltier(0);
    observationMode = false;
    systemStable = false;
    buzzerDelayStartTime = 0;
    digitalWrite(BUZZER_PIN, LOW);
    buzzerActive = false;
    currentDisplayMode = SYSTEM_OFF;
  }

  Serial.println("=== Blynk V5 ===");
  Serial.print("He thong: ");
  Serial.println(systemOn ? "BAT" : "TAT");
  Serial.print("Quat: ");
  Serial.println(fanOn ? "BAT" : "TAT");
  Serial.print("So lanh: ");
  Serial.println(peltierOn ? "BAT" : "TAT");
  Serial.print("Che do quan sat: ");
  Serial.println(observationMode ? "BAT" : "TAT");
  Serial.println("---------------");

  updateLCD();
  syncToBlynk();
}

BLYNK_WRITE(V6) {
  if (!wifiConnected) {
    Serial.println("BLYNK_WRITE(V6) ignored: No WiFi connection");
    return;
  }

  Serial.println("BLYNK_WRITE(V6) called");
  int value = param.asInt();
  Serial.print("Value received: ");
  Serial.println(value);
  fanOn = (value == 1);
  controlFan(fanOn);

  Serial.println("=== Blynk V6 ===");
  Serial.print("Quat: ");
  Serial.println(fanOn ? "BAT" : "TAT");
  Serial.println("---------------");

  currentDisplayMode = SYSTEM_OFF;
  updateLCD();
  syncToBlynk();
}

BLYNK_WRITE(V7) {
  if (!wifiConnected) {
    Serial.println("BLYNK_WRITE(V7) ignored: No WiFi connection");
    return;
  }

  Serial.println("BLYNK_WRITE(V7) called");
  int value = param.asInt();
  Serial.print("Value received: ");
  Serial.println(value);
  peltierOn = (value == 1);
  controlPeltier(peltierOn ? peltierPower : 0);

  Serial.println("=== Blynk V7 ===");
  Serial.print("So lanh: ");
  Serial.println(peltierOn ? "BAT" : "TAT");
  Serial.println("---------------");

  currentDisplayMode = SYSTEM_OFF;
  updateLCD();
  syncToBlynk();
}

void initSIM() {
  pinMode(SIM_PWRKEY, OUTPUT);
  digitalWrite(SIM_PWRKEY, LOW);
  delay(1000);
  digitalWrite(SIM_PWRKEY, HIGH);
  delay(2000);
  Serial2.begin(115200, SERIAL_8N1, SIM_TX_PIN, SIM_RX_PIN);
}

bool checkSIM() {
  Serial2.println("AT");
  delay(1000);
  String response = "";
  while (Serial2.available()) {
    response += (char)Serial2.read();
  }
  Serial.println("AT Response: " + response);

  Serial2.println("AT+CSQ");
  delay(1000);
  response = "";
  while (Serial2.available()) {
    response += (char)Serial2.read();
  }
  Serial.println("AT+CSQ Response: " + response);

  Serial2.println("AT+COPS?");
  delay(1000);
  response = "";
  while (Serial2.available()) {
    response += (char)Serial2.read();
  }
  Serial.println("AT+COPS? Response: " + response);

  return response.indexOf("OK") != -1;
}

void sendSMS(String message) {
  if (!sendingSMS) {
    sendingSMS = true;
    smsStep = 0;
    smsMessage = message;
    smsStartTime = millis();
  }
}

void processSMS() {
  if (sendingSMS) {
    switch (smsStep) {
      case 0:
        Serial2.println("AT+CMGF=1");
        smsStep++;
        smsStartTime = millis();
        break;
      case 1:
        if (millis() - smsStartTime >= 1000) {
          Serial2.println("AT+CMGS=\"+84356750153\"");
          smsStep++;
          smsStartTime = millis();
        }
        vTaskDelay(10 / portTICK_PERIOD_MS);
        break;
      case 2:
        if (millis() - smsStartTime >= 1000) {
          Serial2.println(smsMessage);
          smsStep++;
          smsStartTime = millis();
        }
        vTaskDelay(10 / portTICK_PERIOD_MS);
        break;
      case 3:
        if (millis() - smsStartTime >= 1000) {
          Serial2.write(26);
          smsStep++;
          smsStartTime = millis();
        }
        vTaskDelay(10 / portTICK_PERIOD_MS);
        break;
      case 4:
        if (millis() - smsStartTime >= 1000) {
          sendingSMS = false;
          smsStep = 0;
        }
        vTaskDelay(10 / portTICK_PERIOD_MS);
        break;
    }
  }
}

float readTemperature() {
  sensors.requestTemperatures();
  float rawTemp = sensors.getTempCByIndex(0);

  if (rawTemp == DEVICE_DISCONNECTED_C) {
    Serial.println("Loi doc cam bien DS18B20!");
    return temperature;
  }

  tempBuffer[tempBufferIndex] = rawTemp;
  tempBufferIndex = (tempBufferIndex + 1) % FILTER_SIZE;
  if (tempBufferIndex == 0) tempBufferFull = true;

  float sum = 0.0;
  int count = tempBufferFull ? FILTER_SIZE : tempBufferIndex;
  for (int i = 0; i < count; i++) {
    sum += tempBuffer[i];
  }
  return count > 0 ? sum / count : rawTemp;
}

float readHumidity() {
  float h = dht.readHumidity();

  if (isnan(h)) {
    Serial.println("Loi doc do am tu DHT22!");
    return humidity;
  }
  return h;
}

int readGas() {
  int value = analogRead(MQ2_PIN);
  if (value < 0 || value > 4095) {
    Serial.println("Loi doc cam bien MQ2!");
    return gasValue;
  }
  return value;
}

void checkTempTrend() {
  if (millis() - lastTempCheck >= 5000) {
    if (temperature > prevTemp) {
      tempDecreasing = false;
    } else {
      tempDecreasing = true;
    }
    prevTemp = temperature;
    lastTempCheck = millis();

    Serial.println("=== Xu Huong Nhiet Do (Debug) ===");
    Serial.print("Nhiet do truoc: ");
    Serial.println(prevTemp);
    Serial.print("Nhiet do hien tai: ");
    Serial.println(temperature);
    Serial.print("Xu huong: ");
    Serial.println(tempDecreasing ? "Giam dan" : "Tang dan");
    Serial.println("---------------");
  }
}

void checkTempTrendForPID() {
  if (millis() - lastTempCheckForPID >= CONTROL_UPDATE_INTERVAL) {
    if (temperature > prevTempForPID) {
      tempDecreasingForPID = false;
    } else {
      tempDecreasingForPID = true;
    }
    prevTempForPID = temperature;
    lastTempCheckForPID = millis();

    Serial.println("=== Xu Huong Nhiet Do (Control) ===");
    Serial.print("Nhiet do truoc: ");
    Serial.println(prevTempForPID);
    Serial.print("Nhiet do hien tai: ");
    Serial.println(temperature);
    Serial.print("Xu huong: ");
    Serial.println(tempDecreasingForPID ? "Giam dan" : "Tang dan");
    Serial.println("---------------");
  }
}

void updateLCD() {
  if (millis() - lastLCDUpdate < LCD_UPDATE_INTERVAL) {
    return;
  }
  lastLCDUpdate = millis();

  if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    if (currentDisplayMode != lastDisplayMode) {
      lcd.clear();
      lastDisplayMode = currentDisplayMode;
    }

    if (currentDisplayMode == WEB_INFO) {
      lcd.setCursor(0, 0);
      lcd.print("WebSever Infor");
      lcd.setCursor(0, 1);
      lcd.print(WiFi.SSID().substring(0, 20));
      lcd.setCursor(0, 2);
      lcd.print(WiFi.localIP().toString());
      lcd.setCursor(0, 3);
      lcd.print("Nhan Ent de thoat");
    } else if (currentDisplayMode == CONNECTING_WIFI) {
      lcd.setCursor(0, 0);
      lcd.print("Connecting WiFi...");
      lcd.setCursor(0, 1);
      lcd.print("Please wait      ");
      lcd.setCursor(0, 2);
      lcd.print("                 ");
      lcd.setCursor(0, 3);
      lcd.print("                 ");
      // Kiểm tra trạng thái kết nối
      if (wifiConnecting) {
        if (WiFi.status() == WL_CONNECTED) {
          wifiConnected = true;
          wifiConnecting = false;
          currentDisplayMode = WEB_INFO;
          updateLCD(); // Cập nhật ngay lập tức để hiển thị thông tin WiFi/IP
        } else if (millis() - wifiConnectStartTime >= 30000) {
          wifiConnecting = false;
          currentDisplayMode = WIFI_FAIL;
          updateLCD(); // Cập nhật ngay lập tức để hiển thị lỗi
        }
      }
    } else if (currentDisplayMode == WIFI_FAIL) {
      lcd.setCursor(0, 0);
      lcd.print("Connect WiFi Fail");
      lcd.setCursor(0, 1);
      lcd.print("                 ");
      lcd.setCursor(0, 2);
      lcd.print("                 ");
      lcd.setCursor(0, 3);
      lcd.print("Nhan Ent de thoat");
    } else if (currentDisplayMode == SETTING) {
      lcd.setCursor(0, 0);
      lcd.print("cai dat nhiet do");
      lcd.setCursor(0, 1);
      lcd.print("                ");
      lcd.setCursor(0, 1);
      lcd.print(setpointTemp);
      lcd.print(" C");
      lcd.setCursor(0, 2);
      lcd.print("nhan:(U)tang-(D)giam");
      lcd.setCursor(0, 3);
      lcd.print("nhan Ent xac nhan");
    } else if (currentDisplayMode == SYSTEM_OFF) {
      lcd.setCursor(0, 0);
      lcd.print("he thong dang tat");
      lcd.setCursor(0, 1);
      lcd.print("nhan (1) :       ");
      lcd.setCursor(0, 1);
      lcd.print("nhan (1) : ");
      lcd.print(fanOn ? "tat quat" : "bat quat");
      lcd.setCursor(0, 2);
      lcd.print("nhan (2) :       ");
      lcd.setCursor(0, 2);
      lcd.print("nhan (2) : ");
      lcd.print(peltierOn ? "tat may" : "lam lanh");
      lcd.setCursor(0, 3);
      lcd.print("nhan ESC hoat dong");
    } else {
      lcd.setCursor(0, 0);
      lcd.print("kho dong lanh    ");
      lcd.setCursor(0, 1);
      lcd.print("H:");
      lcd.print(humidity);
      lcd.print(" G:");
      lcd.print(gasValue);
      lcd.print("      ");
      lcd.setCursor(0, 2);
      lcd.print("                    ");
      lcd.setCursor(0, 2);
      lcd.print(temperature);
      lcd.print(" C");
      lcd.setCursor(0, 3);
      lcd.print("Set: ");
      lcd.print(setpointTemp);
      lcd.print(" C      ");
    }

    xSemaphoreGive(i2cMutex);
  } else {
    Serial.println("Failed to take I2C mutex for LCD update");
  }
}

void controlFan(bool state) {
  fanOn = state;
  digitalWrite(FAN_PIN, fanOn ? HIGH : LOW);
  Serial.println("Control Fan: " + String(fanOn ? "ON" : "OFF"));
}

void controlPeltier(int power) {
  peltierOn = (power > 0);
  analogWrite(PELTIER_PIN, power);
  Serial.println("Control Peltier: " + String(peltierOn ? "ON" : "OFF") + " with power " + String(power));
}

void controlPeltierWithPhases(double input, double setpoint) {
  if (millis() - lastControlUpdate >= CONTROL_UPDATE_INTERVAL) {
    checkTempTrendForPID();

    if (input > setpoint && tempDecreasingForPID) {
      controlPhase = 1;
      double diff = input - setpoint;
      if (diff > 0 && diff < 0.1 * setpoint) {
        controlPeltier(PWM_NEAR_SETPOINT);
      } else {
        controlPeltier(PWM_HIGH);
      }
    } else if (input < setpoint && tempDecreasingForPID) {
      controlPhase = 2;
      controlPeltier(0);
    } else if (input < setpoint && !tempDecreasingForPID) {
      controlPhase = 3;
      double diff = setpoint - input;
      if (diff > 0 && diff < 0.2 * setpoint) {
        controlPeltier(STABLE_PWM);
      } else {
        controlPeltier(0);
      }
    } else if (input > setpoint && !tempDecreasingForPID) {
      controlPhase = 4;
      controlPeltier(PWM_MAX);
    }

    lastControlUpdate = millis();

    Serial.println("=== Giai Doan Dieu Khien ===");
    Serial.print("Giai doan: ");
    Serial.println(controlPhase);
    Serial.print("Input: ");
    Serial.println(input);
    Serial.print("Setpoint: ");
    Serial.println(setpoint);
    Serial.print("Xu huong: ");
    Serial.println(tempDecreasingForPID ? "Giam dan" : "Tang dan");
    Serial.println("---------------");
  }
}

void triggerAlarm(String reason) {
  bool shouldSendAlert = false;

  if (reason == "Nhiet do qua cao!" || reason == "Nhiet do qua thap!" ||
      reason == "Khi gas bat thuong!" || reason == "Do am vuot nguong!") {
    if (!alertFlag) {
      shouldSendAlert = true;
      alertFlag = true;
      lastAlertCheckTime = millis();
    } else if (millis() - lastAlertCheckTime >= ALERT_CHECK_INTERVAL) {
      shouldSendAlert = true;
      lastAlertCheckTime = millis();
    }
  } else if (reason == "Nhiet do khong giam trong giai doan quan sat!" ||
             reason == "Nhiet do khong dat setpoint sau OBSERVATION_TIME!") {
    shouldSendAlert = true; // Không kiểm tra alertFlag cho các cảnh báo trong observationMode
  }

  if (shouldSendAlert) {
    Blynk.logEvent(BLYNK_EVENT_CODE, "Canh bao: " + reason);
    sendSMS("Canh bao kho lanh: " + reason);
  }

  if (systemStable && !observationMode && 
      (reason == "Nhiet do qua cao!" || reason == "Nhiet do qua thap!" || reason == "Khi gas bat thuong!") && 
      !buzzerActive) {
    if (buzzerDelayStartTime == 0) {
      buzzerDelayStartTime = millis();
    }
    if (millis() - buzzerDelayStartTime >= BUZZER_DELAY) {
      digitalWrite(BUZZER_PIN, HIGH);
      buzzerActive = true;
      Serial.println("=== Coi Duoc Kich Hoat ===");
      Serial.print("Ly do: ");
      Serial.println(reason);
      Serial.println("---------------");
    }
  }

  Serial.println("=== CANH BAO ===");
  Serial.print("Ly do: ");
  Serial.println(reason);
  Serial.print("Che do quan sat: ");
  Serial.println(observationMode ? "BAT" : "TAT");
  Serial.println("---------------");
}

bool checkLCD() {
  if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    int status = lcd.begin(20, 4);
    if (status == 0) {
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Kiem tra LCD...");
      delay(1000);
      xSemaphoreGive(i2cMutex);
      return true;
    }
    xSemaphoreGive(i2cMutex);
    return false;
  }
  return false;
}

void checkWiFi() {
  if (WiFi.status() != WL_CONNECTED && !wifiConnecting) {
    Serial.println("WiFi ngat ket noi, dang ket noi lai...");
    WiFi.disconnect();
    WiFi.begin(ssid, password);
    unsigned long startAttemptTime = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttemptTime < 10000) {
      vTaskDelay(100 / portTICK_PERIOD_MS);
      Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\nDa ket noi lai WiFi");
      Serial.println(WiFi.localIP());
      wifiConnected = true;
      wifiConnectionFailedNotified = false; // Reset để có thể gửi SMS khi khởi động lại nếu cần
      // Đồng bộ dữ liệu lên Blynk và khởi động web server
      if (!Blynk.connected()) {
        Serial.println("Blynk is not connected, attempting to connect...");
        if (Blynk.connect(5000)) {
          Serial.println("Blynk connected successfully");
          syncToBlynk(); // Đồng bộ ngay khi kết nối
        } else {
          Serial.println("Failed to connect to Blynk");
        }
      } else {
        syncToBlynk(); // Đồng bộ ngay khi kết nối
      }
      if (!webServerRunning) {
        server.begin();
        webServerRunning = true;
        Serial.println("Web server started");
      }
    } else {
      Serial.println("\nKhong the ket noi lai WiFi");
      wifiConnected = false;
      if (webServerRunning) {
        server.end();
        webServerRunning = false;
        Serial.println("Web server stopped");
      }
      if (Blynk.connected()) {
        Blynk.disconnect();
      }
    }
  } else if (WiFi.status() == WL_CONNECTED && !wifiConnected) {
    // Trường hợp WiFi vừa kết nối thành công từ trạng thái không kết nối
    wifiConnected = true;
    Serial.println("WiFi ket noi thanh cong");
    Serial.println(WiFi.localIP());
    if (!Blynk.connected()) {
      Serial.println("Blynk is not connected, attempting to connect...");
      if (Blynk.connect(5000)) {
        Serial.println("Blynk connected successfully");
        syncToBlynk(); // Đồng bộ ngay khi kết nối
      } else {
        Serial.println("Failed to connect to Blynk");
      }
    } else {
      syncToBlynk(); // Đồng bộ ngay khi kết nối
    }
    if (!webServerRunning) {
      server.begin();
      webServerRunning = true;
      Serial.println("Web server started");
    }
  }
  vTaskDelay(10 / portTICK_PERIOD_MS);
}

void smsTask(void *pvParameters) {
  while (1) {
    if (systemOn) {
      processSMS();
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void alarmTask(void *pvParameters) {
  while (1) {
    if (systemOn) {
      if (observationMode) {
        bool reachedSetpoint = (temperature >= setpointTemp - 0.5 && temperature <= setpointTemp + 0.5);
        if (reachedSetpoint) {
          observationMode = false;
          systemStable = true;
          digitalWrite(BUZZER_PIN, LOW); // Tắt còi khi đạt setpoint
          buzzerActive = false;
          Serial.println("=== Coi Duoc Tat (Da dat setpoint) ===");
          Serial.println("---------------");
        } else {
          digitalWrite(BUZZER_PIN, LOW); // Tắt còi trong giai đoạn quan sát trừ khi có cảnh báo
          buzzerActive = false;

          unsigned long elapsedTime = millis() - observationStartTime;
          if (elapsedTime >= OBSERVATION_TIME) {
            triggerAlarm("Nhiet do khong dat setpoint sau OBSERVATION_TIME!");
            tempNotReachedSetpointAlerted = true;
            observationMode = false;
            systemStable = true;
          } else if (!tempDecreasingForPID && temperature > setpointTemp) {
            triggerAlarm("Nhiet do khong giam trong giai doan quan sat!");
            tempNotDecreasingAlerted = true;
            observationMode = false;
            systemStable = true;
          }
        }
      } else if (systemStable) {
        if (temperature > setpointTemp + TEMP_UPPER_THRESHOLD) {
          triggerAlarm("Nhiet do qua cao!");
          tempHighAlerted = true;
        } else {
          tempHighAlerted = false;
        }

        if (temperature < setpointTemp - TEMP_LOWER_THRESHOLD) {
          triggerAlarm("Nhiet do qua thap!");
          tempLowAlerted = true;
        } else {
          tempLowAlerted = false;
        }

        if (gasValue > GAS_THRESHOLD) {
          triggerAlarm("Khi gas bat thuong!");
          gasAlerted = true;
        } else {
          gasAlerted = false;
        }

        if (buzzerActive && systemStable) {
          if (temperature >= setpointTemp - TEMP_LOWER_THRESHOLD && 
              temperature <= setpointTemp + TEMP_UPPER_THRESHOLD && 
              gasValue <= GAS_THRESHOLD) {
            digitalWrite(BUZZER_PIN, LOW);
            buzzerActive = false;
            Serial.println("=== Coi Duoc Tat (Nhiet Do Trong Nguong) ===");
            Serial.println("---------------");
          }
        }

        if (temperature >= setpointTemp - TEMP_LOWER_THRESHOLD && 
            temperature <= setpointTemp + TEMP_UPPER_THRESHOLD) {
          alertFlag = false;
        }
      }

      if (humidity > HUMIDITY_THRESHOLD) {
        triggerAlarm("Do am vuot nguong!");
        humidityAlerted = true;
      } else {
        humidityAlerted = false;
      }

      if (justStarted && !observationMode) {
        if (!tempDecreasingForPID && temperature > setpointTemp) {
          triggerAlarm("Nhiet do khong giam!");
          tempNotDecreasingAlerted = true;
        } else {
          tempNotDecreasingAlerted = false;
          alertFlag = false;
        }
        justStarted = false;
      }

      if (!tempHighAlerted && !tempLowAlerted && !gasAlerted && !humidityAlerted && 
          !tempNotDecreasingAlerted && !tempNotReachedSetpointAlerted) {
        alertFlag = false;
      }
    } else {
      justStarted = true;
      alertFlag = false;
      if (buzzerActive) {
        digitalWrite(BUZZER_PIN, LOW);
        buzzerActive = false;
        Serial.println("=== Coi Duoc Tat (He Thong Tat) ===");
        Serial.println("---------------");
      }
    }

    vTaskDelay(ALERT_CHECK_INTERVAL / portTICK_PERIOD_MS); // Đồng bộ với ALERT_CHECK_INTERVAL
  }
}

void sensorTask(void *pvParameters) {
  while (1) {
    temperature = readTemperature();
    humidity = readHumidity();
    gasValue = readGas();
    updateLCD();
    Serial.println("Cap nhat du lieu: T=" + String(temperature) + " H=" + String(humidity) + " G=" + String(gasValue));
    vTaskDelay(BLYNK_UPDATE_INTERVAL / portTICK_PERIOD_MS);
  }
}

void blynkTask(void *pvParameters) {
  while (1) {
    checkWiFi();
    if (wifiConnected) {
      if (!Blynk.connected()) {
        Serial.println("Blynk is not connected, attempting to connect...");
        if (Blynk.connect(5000)) {
          Serial.println("Blynk connected successfully");
        } else {
          Serial.println("Failed to connect to Blynk");
        }
      } else {
        Blynk.run();
      }
    } else {
      Serial.println("WiFi not connected, cannot run Blynk");
      if (Blynk.connected()) {
        Blynk.disconnect();
      }
    }

    static unsigned long lastSyncTime = 0;
    if (millis() - lastSyncTime >= BLYNK_UPDATE_INTERVAL) {
      if (wifiConnected && Blynk.connected()) {
        syncToBlynk();
      }
      lastSyncTime = millis();
    }

    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}

void webServerTask(void *pvParameters) {
  while (1) {
    checkWiFi();
    vTaskDelay(5000 / portTICK_PERIOD_MS);
  }
}

void keypadTask(void *pvParameters) {
  while (1) {
    readKeypad();
    vTaskDelay(50 / portTICK_PERIOD_MS);
  }
}

void peltierTask(void *pvParameters) {
  while (1) {
    if (systemOn) {
      controlPeltierWithPhases(temperature, setpointTemp);
    }
    vTaskDelay(CONTROL_UPDATE_INTERVAL / portTICK_PERIOD_MS);
  }
}

void setup() {
  Serial.begin(115200);

  delay(1000);

  sensors.begin();
  dht.begin();
  Wire.begin();

  i2cMutex = xSemaphoreCreateMutex();
  if (i2cMutex == NULL) {
    Serial.println("Loi tao semaphore I2C!");
    // while (true);
  }

  for (int i = 0; i < FILTER_SIZE; i++) {
    tempBuffer[i] = 0.0;
  }

  if (!checkLCD()) {
    Serial.println("Loi LCD I2C!");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("LCD Error");
    // while (true);
  }
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("LCD OK");
  delay(1000);

  pinMode(PELTIER_PIN, OUTPUT);
  pinMode(FAN_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(PELTIER_PIN, LOW);
  digitalWrite(FAN_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  initSIM();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Kiem tra SIM...");
  delay(1000);
  if (!checkSIM()) {
    Serial.println("Loi module SIM!");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("SIM Error");
    // while (true);
  }
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("SIM OK");
  delay(1000);

  temperature = readTemperature();
  humidity = readHumidity();
  gasValue = readGas();

  prevTemp = temperature;
  prevTempForPID = temperature;

  WiFi.begin(ssid, password);
  unsigned long wifiStartTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStartTime < 15000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nKhong the ket noi WiFi!");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi That Bai!");
    if (!wifiConnectionFailedNotified) {
      sendSMS("He thong khong ket noi duoc WiFi!");
      wifiConnectionFailedNotified = true;
    }
  } else {
    Serial.println("\nDa ket noi WiFi");
    Serial.println(WiFi.localIP());
    wifiConnected = true;
    wifiConnectionFailedNotified = false; // Reset khi kết nối thành công
    // Đồng bộ ngay lập tức
    Blynk.config(BLYNK_AUTH_TOKEN);
    if (Blynk.connect(10000)) {
      Serial.println("Da ket noi Blynk");
      syncToBlynk();
    } else {
      Serial.println("Khong the ket noi Blynk!");
    }
    server.begin();
    webServerRunning = true;
    Serial.println("Web server started");
  }

  currentDisplayMode = SYSTEM_OFF;
  updateLCD();

  xTaskCreate(smsTask, "SMSTask", 4096, NULL, 3, &smsTaskHandle);
  xTaskCreate(alarmTask, "AlarmTask", 4096, NULL, 4, &alarmTaskHandle);
  xTaskCreate(sensorTask, "SensorTask", 4096, NULL, 0, &sensorTaskHandle);
  xTaskCreate(blynkTask, "BlynkTask", 16384, NULL, 5, &blynkTaskHandle);
  xTaskCreate(webServerTask, "WebServerTask", 4096, NULL, 2, &webServerTaskHandle);
  xTaskCreate(keypadTask, "KeypadTask", 4096, NULL, 2, &keypadTaskHandle);
  xTaskCreate(peltierTask, "PeltierTask", 4096, NULL, 0, &peltierTaskHandle);
}

void loop() {
  vTaskDelay(1000 / portTICK_PERIOD_MS);
}