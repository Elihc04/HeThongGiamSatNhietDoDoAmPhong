#include <WiFi.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h>
#include "DHT.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ==== LCD ====
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ==== DHT22 ====
#define DHTPIN 15
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// ==== Ngưỡng cảnh báo với hysteresis ====
float tempHigh = 30.0;  // bật LED nếu Temp vượt ngưỡng cao
float tempLow  = 29.5;  // tắt LED nếu Temp xuống dưới ngưỡng thấp
float humHigh  = 70.0;  // bật LED nếu Hum vượt ngưỡng cao
float humLow   = 68.0;  // tắt LED nếu Hum xuống dưới ngưỡng thấp

// ==== LED ====
#define LEDPIN 2
bool ledState = false;

// ==== Auto/Manual mode ====
bool autoMode = true;

// ==== WiFi ====
const char* ssid = "Wokwi-GUEST";
const char* wifi_password = "";

// ==== MQTT ====
const char* mqtt_server = "e9130a975bd940a08cf8562c099c64d8.s1.eu.hivemq.cloud";
const char* mqtt_user = "esp32_client";
const char* mqtt_pass = "Temperature01";
const char* mqtt_client_id = "esp32-dht22-sensor-001";

WiFiClientSecure espClient;
PubSubClient client(espClient);

// ==== Timer ====
unsigned long previousMillis = 0;
const long interval = 3000; // 5 giây đọc sensor và cập nhật LCD/MQTT

// ==== MQTT Callback ====
void callback(char* topic, byte* message, unsigned int length) {
  String msg = "";
  for (int i = 0; i < length; i++) msg += (char)message[i];

  Serial.print("Received: "); Serial.print(topic); Serial.print(" = "); Serial.println(msg);

  // Manual LED control (chỉ khi đang Manual mode)
  if (!autoMode && String(topic) == "room/led") {
    ledState = (msg == "ON");
    digitalWrite(LEDPIN, ledState ? HIGH : LOW);
  }

  // Auto/Manual mode change
  if (String(topic) == "room/mode") {
    autoMode = (msg == "AUTO");
    Serial.println(autoMode ? "Switched to AUTO mode" : "Switched to MANUAL mode");
  }
}

// ==== WiFi setup ====
void setup_wifi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(ssid, wifi_password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");
}

// ==== MQTT reconnect ====
void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT...");
    if (client.connect(mqtt_client_id, mqtt_user, mqtt_pass)) {
      Serial.println(" connected");
      client.subscribe("room/led");
      client.subscribe("room/mode");
    } else {
      Serial.print(" failed, rc=");
      Serial.print(client.state());
      Serial.println(" - retrying in 5 seconds");
      delay(5000);
    }
  }
}

// ==== Setup ====
void setup() {
  Serial.begin(115200);
  pinMode(LEDPIN, OUTPUT);
  dht.begin();
  setup_wifi();

  espClient.setInsecure();
  client.setServer(mqtt_server, 8883);
  client.setCallback(callback);

  // LCD
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0,0);
  lcd.print("Initializing...");
  delay(1000);
  lcd.clear();
}

// ==== Loop ====
void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  unsigned long currentMillis = millis();
  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;

    float t, h;

    // Fake sensor khi Wokwi
    if (String(ssid) == "Wokwi-GUEST") {
      t = 27.0 + sin(currentMillis / 300000.0) * 4.0 + sin(currentMillis / 37000.0) * 1.5 + (random(0, 20)/10.0 - 1.0);
      h = 60.0 - sin(currentMillis / 300000.0) * 18.0 + sin(currentMillis / 45000.0) * 5.0 + (random(0,30)/10.0 -1.5);
      t = constrain(t, 23.0, 36.0);
      h = constrain(h, 35.0, 90.0);
    } else {
      h = dht.readHumidity();
      t = dht.readTemperature();
      if (isnan(h) || isnan(t)) {
        Serial.println("Loi cam bien that!");
        return;
      }
    }

    // Chuyển thành chuỗi gửi MQTT
    char tempStr[8], humStr[8];
    dtostrf(t, 1, 1, tempStr);
    dtostrf(h, 1, 1, humStr);

    client.publish("room/temperature", tempStr);
    client.publish("room/humidity", humStr);

    Serial.printf("Temp: %.1f °C  |  Hum: %.1f %%\n", t, h);

    // LCD hiển thị
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Temp: "); lcd.print(t); lcd.print(" C");
    lcd.setCursor(0,1);
    lcd.print("Hum: "); lcd.print(h); lcd.print(" %");

   // === Auto mode LED với hysteresis ===
if (autoMode) {
  if (!ledState && (t > tempHigh || h > humHigh)) {
    ledState = true;
    digitalWrite(LEDPIN, HIGH);
    client.publish("room/led", "ON");   // gửi lên Node-RED
  } 
  else if (ledState && (t < tempLow && h < humLow)) {
    ledState = false;
    digitalWrite(LEDPIN, LOW);
    client.publish("room/led", "OFF");  // gửi lên Node-RED
  }
}
  }
}
