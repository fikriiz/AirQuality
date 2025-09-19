#include <WiFi.h>
#include <WiFiClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include "math.h"
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <Adafruit_AHTX0.h>
#include "ScioSense_ENS160.h" // ENS160 library
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2); // set the LCD address to 0x27 for a 16 chars and 2 line display

Adafruit_AHTX0 aht;

// Variables Tim, reused same names so I did not have to change much.

// int tempC; // To store the temperature in C

// int tempF; // temp in F

// int humidity; // To store the humidity

///// AHT20 end

// ScioSense_ENS160 ens160(ENS160_I2CADDR_0); //0x52

ScioSense_ENS160 ens160(ENS160_I2CADDR_1); // 0x53..ENS160+AHT21

// Configuration
const char *ssid = "4GWiFi";
const char *password = "iot12345";
const char *mqtt_server = "mieiot.tech"; // or your MQTT broker
const int mqtt_port = 1883;
const char *mqtt_user = "mieiot";       // if needed
const char *mqtt_password = "@Mie-123"; // if needed
const char *mqtt_topic = "smart_shroom/sensor_data2";

// Threshold values
float tempThreshold = 30.0;     // Temperature threshold (Celsius)
float humidityThreshold = 60.0; // Humidity threshold (%)

// Shared data structure
struct SensorData
{
  float humidity;
  int tempC;
  int tempF;
  int tvoc;
  int eco2;
  bool coolerState;
  bool humidifierState;
  bool ventilationState;
};

// Global variables
SensorData sensorData;
SemaphoreHandle_t xMutex;
WiFiClient espClient;
PubSubClient client(espClient);

// Task handles
TaskHandle_t xSensorTaskHandle = NULL;
TaskHandle_t xControlTaskHandle = NULL;
TaskHandle_t xBlynkTaskHandle = NULL;
TaskHandle_t mqttTaskHandle = NULL;

void setup_wifi()
{
  delay(10);
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  Serial.println("");
  Serial.println("WiFi connected");
  Serial.println("IP address: ");
  Serial.println(WiFi.localIP());
}

void reconnect()
{
  // Loop until we're reconnected
  while (!client.connected())
  {
    Serial.print("Attempting MQTT connection...");

    // Attempt to connect
    String clientId = "ESP32Client-";
    clientId += String(random(0xffff), HEX);

    if (client.connect(clientId.c_str(), mqtt_user, mqtt_password))
    {
      Serial.println("connected");
    }
    else
    {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in 5 seconds");
      delay(5000);
    }
  }
}

// Sensor reading task
void vSensorTask(void *pvParameters)
{
  Serial.print("ENS160...");

  ens160.begin();

  Serial.println(ens160.available() ? "done." : "failed!");

  if (ens160.available())
  {

    // Print ENS160 versions

    Serial.print("\tRev: ");
    Serial.print(ens160.getMajorRev());

    Serial.print(".");
    Serial.print(ens160.getMinorRev());

    Serial.print(".");
    Serial.println(ens160.getBuild());

    Serial.print("\tStandard mode ");

    Serial.println(ens160.setMode(ENS160_OPMODE_STD) ? "done." : "failed!");
  }

  // AHT20 start

  Serial.println("Adafruit AHT10/AHT20 demo!");

  if (!aht.begin())
  {

    Serial.println("Could not find AHT? Check wiring");

    while (1)
      vTaskDelay(10);
  }

  Serial.println("AHT10 or AHT20 found");

  lcd.init(); // initialize the lcd
  // Print a message to the LCD.
  lcd.backlight();
  lcd.setCursor(3, 0);
  lcd.print("Hello, world!");
  lcd.setCursor(2, 1);
  lcd.print("Ywrobot Arduino!");
  lcd.setCursor(0, 2);
  lcd.print("Arduino LCM IIC 2004");
  lcd.setCursor(2, 3);
  lcd.print("Power By Ec-yuan!");
  vTaskDelay(2000);
  lcd.clear();

  // AHT20 end
  while (1)
  {
    if (xSemaphoreTake(xMutex, portMAX_DELAY))
    {
      sensors_event_t humidity1, temp; // Tim had to change to humidity1
      aht.getEvent(&humidity1, &temp); // populate temp and humidity objects with fresh data
      sensorData.tempC = (temp.temperature);
      sensorData.tempF = (temp.temperature) * 1.8 + 32;
      sensorData.humidity = (humidity1.relative_humidity);
      Serial.print("Temperature: ");
      Serial.print(sensorData.tempC);
      Serial.println(" degrees C");
      Serial.print("Temperature: ");
      Serial.print(sensorData.tempF);
      Serial.println(" degrees F");
      Serial.print("Humidity: ");
      Serial.print(sensorData.humidity);
      Serial.println("% rH");
      vTaskDelay(1000);

      ///// AHT20 end

      if (ens160.available())
      {

        // Give values to Air Quality Sensor.

        ens160.set_envdata(sensorData.tempC, sensorData.humidity);
        ens160.measure(true);
        ens160.measureRaw(true);
        Serial.print("AQI: ");
        Serial.print(ens160.getAQI());
        Serial.print("\t");
        Serial.print("TVOC: ");
        Serial.print(ens160.getTVOC());
        Serial.print("ppb\t");
        Serial.print("eCO2: ");
        Serial.print(ens160.geteCO2());
        Serial.println("ppm\t");
        sensorData.tvoc = ens160.getTVOC();
        sensorData.eco2 = ens160.geteCO2();
      }
      lcd.setCursor(0, 0);
      lcd.print("H:");
      lcd.setCursor(2, 0);
      lcd.print("    "); // clear old humidity
      lcd.setCursor(2, 0);
      lcd.print(sensorData.humidity);

      lcd.setCursor(0, 1);
      lcd.print("T:");
      lcd.setCursor(2, 1);
      lcd.print("    "); // clear old temp
      lcd.setCursor(2, 1);
      lcd.print(sensorData.tempC);

      lcd.setCursor(8, 0);
      lcd.print("CO:");
      lcd.setCursor(11, 0);
      lcd.print("    "); // clear old CO value
      lcd.setCursor(11, 0);
      lcd.print(sensorData.eco2);

      lcd.setCursor(8, 1);
      lcd.print("TV:");
      lcd.setCursor(11, 1);
      lcd.print("    "); // clear old CO value
      lcd.setCursor(11, 1);
      lcd.print(sensorData.tvoc);

      xSemaphoreGive(xMutex);
    }

    vTaskDelay(pdMS_TO_TICKS(2000)); // Read every 2 seconds
  }
}

// MQTT task
void vMqttTask(void *pvParameters)
{
  // This task can be used for MQTT operations if needed
  // For now, it will just run Blynk to keep the connection alive
  while (1)
  {
    if (!client.connected())
    {
      reconnect();
    }
    client.loop();
    // Create JSON document
    StaticJsonDocument<200> doc;
    doc["temperature"] = sensorData.tempC;
    doc["humidity"] = sensorData.humidity;
    doc["tvoc"] = sensorData.tvoc;
    doc["eco2"] = sensorData.eco2;
    doc["humidifier_state"] = sensorData.humidifierState ? "ON" : "OFF";
    doc["cooler_state"] = sensorData.coolerState ? "ON" : "OFF";
    doc["ventilation_state"] = sensorData.ventilationState ? "ON" : "OFF";
    doc["device"] = "smart_shroom";

    // Serialize JSON to string
    char jsonBuffer[200];
    serializeJson(doc, jsonBuffer);

    // Publish data
    if (client.publish(mqtt_topic, jsonBuffer))
    {
      Serial.println("Data published:");
      Serial.println(jsonBuffer);
    }
    else
    {
      Serial.println("Failed to publish data");
    }

    // Wait for 10 seconds before next publish
    vTaskDelay(10000 / portTICK_PERIOD_MS);
  }
}

void setup()
{
  Serial.begin(115200);

  // Initialize mutex
  xMutex = xSemaphoreCreateMutex();

  // Connect to WiFi
  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);

  // Create tasks
  xTaskCreate(
      vSensorTask,  // Task function
      "SensorTask", // Task name
      4096,         // Stack size
      NULL,         // Parameters
      2,            // Priority (higher than control task)
      &xSensorTaskHandle);

  xTaskCreate(
      vMqttTask,  // Task function
      "MqttTask", // Task name
      4096,       // Stack size (Blynk needs more)
      NULL,       // Parameters
      1,          // Priority
      &mqttTaskHandle);

  // Delete setup task
  vTaskDelete(NULL);
}

void loop()
{
  // Empty - handled by FreeRTOS tasks
}