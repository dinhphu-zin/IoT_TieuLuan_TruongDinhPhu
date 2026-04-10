#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <ArduinoJson.h> 
#include <ESP32Servo.h> 

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

#define DHTPIN 25
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

#define POT_PIN 34       
#define SERVO_PIN 18   
#define LED_RED 14       
#define LED_GREEN 32   
#define LED_BLUE 26      
#define BUZZER_PIN 27    
#define BTN_MUTE_PIN 15  

Servo fanServo;

const char* ssid = "Wokwi-GUEST";
const char* password = "";

// Cấu hình MQTT HiveMQ
const char* mqtt_server = "30222ff9170046c4915524b9f69d903b.s1.eu.hivemq.cloud";
const int mqtt_port = 8883;
const char* mqtt_username = "dinhphu2004";
const char* mqtt_password = "Dinhphu2004@";


const char* TOPIC_SENSOR = "/iot/farm/sensor";     
const char* TOPIC_CMD = "/iot/farm/cmd";           
const char* TOPIC_GAS_SIM = "/iot/farm/gas_sim";  

WiFiClientSecure espClient;
PubSubClient client(espClient);

unsigned long lastMsg = 0;
const long MSG_INTERVAL = 2000; 


bool manualMode = false;
bool manualFan = false;
bool manualHeater = false;
bool manualMist = false;

bool useSimGas = false; 
int simGasValue = 0;    

bool isDanger = false;
bool isMuted = false;    

void turnOffAll() {
  digitalWrite(LED_RED, LOW);
  digitalWrite(LED_GREEN, LOW);
  noTone(BUZZER_PIN); 
  fanServo.writeMicroseconds(500); // 0 độ
}

void updateOLED(float temp, float hum, int gas, const String& status) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(15, 0);
  display.println("SMART FARM IOT");
  display.drawLine(0, 9, SCREEN_WIDTH - 1, 9, SSD1306_WHITE);

  display.setCursor(0, 13);
  if (isnan(temp) || isnan(hum)) {
    display.println("Loi cam bien DHT22!");
  } else {
    display.printf("Nhiet do: %.1f C\n", temp);
    display.printf("Do am   : %.1f %%\n", hum);
  }
  display.printf("Khi doc : %d %%\n", gas);

  display.drawLine(0, 44, SCREEN_WIDTH - 1, 44, SSD1306_WHITE);

  display.setCursor(0, 47);
  display.print("Trang thai: ");
  display.println(status);
  
  display.display();
}

void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  msg.trim(); 
  
  Serial.printf("MQTT Nhận [%s]: %s\n", topic, msg.c_str());
  
  if (String(topic) == TOPIC_CMD) {
    if (msg == "auto") {
      manualMode = false;
      Serial.println("-> Về chế độ Tự động");
    } 
    else if (msg == "stop") {
      manualMode = true;
      manualFan = false;
      manualHeater = false;
      manualMist = false;
      Serial.println("-> Thủ công: Tắt tất cả");
    }
    else if (msg == "mute") {
      isMuted = true;
      noTone(BUZZER_PIN); 
      Serial.println("-> Lệnh từ Node-RED: Đã tắt còi báo động!");
    }
    else {
      manualMode = true; 
      
      if (msg == "fan_on") {
        manualFan = true;
        manualHeater = false; 
      } 
      else if (msg == "fan_off") manualFan = false;
      
      else if (msg == "mist_on") {
        manualMist = true;
        manualHeater = false; 
      } 
      else if (msg == "mist_off") manualMist = false;
      
      else if (msg == "heater_on") {
        manualHeater = true;
        manualFan = false;  
        manualMist = false; 
      } 
      else if (msg == "heater_off") manualHeater = false;
      
      Serial.println("-> Đã cập nhật trạng thái thiết bị!");
    }
  }
  
  else if (String(topic) == TOPIC_GAS_SIM) {
    if (msg == "reset") {
      useSimGas = false;
      Serial.println("-> Hủy giả lập, đọc biến trở thật");
    } 
    else {
      int val = msg.toInt();
      if (msg == "0" || (val > 0 && val <= 100)) {
        useSimGas = true;
        simGasValue = val;
        Serial.printf("-> Giả lập khí độc: %d %%\n", simGasValue);
      }
    }
  }
}

void setup_wifi() {
  Serial.print("Connecting WiFi");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { 
    delay(500); Serial.print("."); 
  }
  Serial.println("\nWiFi OK");
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Đang kết nối MQTT HiveMQ...");
    digitalWrite(LED_BLUE, LOW); 
    
    if (client.connect("ESP32_FarmNode", mqtt_username, mqtt_password)) {
      Serial.println(" Thành công!");
      digitalWrite(LED_BLUE, HIGH); 
      client.subscribe(TOPIC_CMD);
      client.subscribe(TOPIC_GAS_SIM);
    } else {
      Serial.print(" Thất bại, rc="); Serial.print(client.state());
      Serial.println(" Thử lại sau 5s");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(POT_PIN, INPUT);
  
  pinMode(BTN_MUTE_PIN, INPUT_PULLUP);

  
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  fanServo.setPeriodHertz(50); 
  fanServo.attach(SERVO_PIN, 500, 2400); 

  turnOffAll();
  dht.begin();

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("Lỗi OLED!"); for (;;);
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(10, 25);
  display.println("KHOI DONG HE THONG...");
  display.display();

  setup_wifi();
  
  espClient.setInsecure(); 
  espClient.setTimeout(15000);
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  client.setBufferSize(512); 
}


void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  if (digitalRead(BTN_MUTE_PIN) == LOW) {
    if (!isMuted) { 
      Serial.println("-> Đã bấm nút cứng: Tắt còi ngay lập tức!");
    }
    isMuted = true; 
    noTone(BUZZER_PIN); 
  }

  unsigned long now = millis();
  if (now - lastMsg >= MSG_INTERVAL) {
    lastMsg = now;

    float t = dht.readTemperature();
    float h = dht.readHumidity();
    
    int gasPercent;
    if (useSimGas) {
      gasPercent = simGasValue;
    } else {
      int analogValue = analogRead(POT_PIN);
      gasPercent = map(analogValue, 0, 4095, 0, 100); 
    }
    
    String statusStr = "";
    isDanger = false;

    if (!manualMode) {
      if (gasPercent > 60) {
        isDanger = true;
        fanServo.writeMicroseconds(2500); // Ép xung quay 180 độ
        digitalWrite(LED_GREEN, LOW);
        digitalWrite(LED_RED, LOW);
        statusStr = "KHI DOC CAO!";
      } 
      else {
        if (t > 32.0) {
          fanServo.writeMicroseconds(1500); // Ép xung quay 90 độ      
          digitalWrite(LED_GREEN, HIGH); 
          digitalWrite(LED_RED, LOW);    
          statusStr = "NONG - PHUN SUONG";
        } else if (t < 20.0) {
          fanServo.writeMicroseconds(500);  // 0 độ         
          digitalWrite(LED_GREEN, LOW);  
          digitalWrite(LED_RED, HIGH);   
          statusStr = "LANH - BAT SUOI";
        } else {
          fanServo.writeMicroseconds(500);  // 0 độ
          digitalWrite(LED_GREEN, LOW);
          digitalWrite(LED_RED, LOW);
          statusStr = "BINH THUONG";
        }
      }
    } 
    else {
      if (manualHeater) {
        statusStr = "TC - SUOI ON";
      } else if (manualFan && manualMist) {
        statusStr = "TC - QUAT & SUONG";
      } else if (manualFan) {
        statusStr = "TC - QUAT ON";
      } else if (manualMist) {
        statusStr = "TC - PHUN SUONG";
      } else {
        statusStr = "TC - DUNG TAT CA";
      }

      if (manualFan) fanServo.writeMicroseconds(1500); else fanServo.writeMicroseconds(500);
      if (manualHeater) digitalWrite(LED_RED, HIGH); else digitalWrite(LED_RED, LOW);
      if (manualMist) digitalWrite(LED_GREEN, HIGH); else digitalWrite(LED_GREEN, LOW);
    }

    bool shouldAlarm = (isDanger || t > 38.0);

    if (shouldAlarm) {
      if (!isMuted) {
        tone(BUZZER_PIN, 1000); 
      } else {
        noTone(BUZZER_PIN); 
      }
    } else {
      noTone(BUZZER_PIN); 
      isMuted = false; 
    }

    updateOLED(t, h, gasPercent, statusStr);

    if (!isnan(t) && !isnan(h)) {
      
      JsonDocument doc; 
      doc["temperature"] = t;
      doc["humidity"] = h;
      doc["gas_nh3"] = gasPercent;
      doc["status"] = statusStr;
      doc["manual_mode"] = manualMode;
      doc["is_muted"] = isMuted; 
      
      doc["device_fan"] = (fanServo.readMicroseconds() > 600) ? "ON" : "OFF";
      doc["device_heater"] = digitalRead(LED_RED) ? "ON" : "OFF";
      doc["device_mist"] = digitalRead(LED_GREEN) ? "ON" : "OFF";

      String jsonString;
      serializeJson(doc, jsonString);
      client.publish(TOPIC_SENSOR, jsonString.c_str());
      Serial.println(jsonString);
    }
  }
}