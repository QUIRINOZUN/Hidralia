#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <NewPing.h>
#include <Wire.h>
#include <MPU6050.h>
#include <ESP32Servo.h>
#include <U8g2lib.h>

// ================= PINES =================
#define TRIGGER_PIN   5
#define ECHO_PIN     18
#define FLOW_PIN     34
#define RAIN_PIN      4
#define SERVO_PIN    13
#define BUZZER_PIN   12
#define LED_POWER    15
#define LED_WIFI     16
#define LED_SENDING  17
#define LED_COMPUERTA 27

// OLEDs
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled1(U8G2_R0, 32, 33, U8X8_PIN_NONE);
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled2(U8G2_R0, 26, 25, U8X8_PIN_NONE);

NewPing sonar(TRIGGER_PIN, ECHO_PIN, 200);

// ================= CONFIG =================
const char* ssid = "QUIRIRED";
const char* password = "QUIRINO456";
const char* mqtt_server = "192.168.1.67";
const int mqtt_port = 8883;
const char* mqtt_user = "hidralia";
const char* mqtt_pass = "2048";
const char* mqtt_topic = "hidralia/device1";

// ================= VARIABLES =================
float nivel_agua = 0, caudal = 0, precipitacion = 0, vibraciones = 0;
bool compuertaAbierta = false;
String estadoRiesgo = "NORMAL";

volatile int flowPulses = 0;
volatile int rainTips = 0;

MPU6050 mpu;
Servo compuertaServo;

WiFiClientSecure espClient;
PubSubClient client(espClient);

// ISR
void IRAM_ATTR flowISR() { flowPulses++; }
void IRAM_ATTR rainISR() { rainTips++; }

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n\n=== HIDRALIA Iniciando ===");

  pinMode(LED_POWER, OUTPUT);    digitalWrite(LED_POWER, HIGH);
  pinMode(LED_WIFI, OUTPUT);
  pinMode(LED_SENDING, OUTPUT);
  pinMode(LED_COMPUERTA, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  attachInterrupt(digitalPinToInterrupt(FLOW_PIN), flowISR, RISING);
  attachInterrupt(digitalPinToInterrupt(RAIN_PIN), rainISR, FALLING);

  Wire.begin(21, 22);
  mpu.initialize();

  compuertaServo.attach(SERVO_PIN);
  compuertaServo.write(0);

  oled1.begin();
  oled2.begin();

  oled1.clearBuffer();
  oled1.setFont(u8g2_font_6x13_tf);
  oled1.drawStr(0,32,"Iniciando HIDRALIA");
  oled1.sendBuffer();

  WiFi.begin(ssid, password);
  Serial.print("Conectando WiFi");

  // Espera inicial con LED parpadeando
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(LED_WIFI, !digitalRead(LED_WIFI)); // parpadeo durante conexión
    delay(500);
    Serial.print(".");
  }
  
  digitalWrite(LED_WIFI, HIGH);   // Enciende fijo una vez conectado
  Serial.println("\nWiFi CONECTADO!");

  espClient.setInsecure();
  client.setServer(mqtt_server, mqtt_port);

  Serial.println("Sistema listo!");
}

// ================= LOOP =================
void loop() {
  if (!client.connected()) {
    if (client.connect("ESP32_HIDRALIA", mqtt_user, mqtt_pass)) {
      Serial.println("MQTT CONECTADO");
    } else {
      Serial.println("MQTT FALLÓ");
    }
  }
  client.loop();

  // --- Lecturas de sensores ---
  nivel_agua = 0;
  for(int i = 0; i < 5; i++) {
    int d = sonar.ping_cm();
    if(d > 0) nivel_agua += 12.0 - d;
    delay(40);
  }
  nivel_agua /= 5;

  flowPulses = 0; delay(1000);
  caudal = (flowPulses / 7.5f) * 60.0;

  rainTips = 0; delay(1000);
  precipitacion = rainTips * 0.5 * 60;

  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  vibraciones = sqrt(ax*ax + ay*ay + az*az) / 16384.0;

  // Evaluar riesgo
  if (nivel_agua >= 9 || vibraciones >= 0.7 || precipitacion >= 25)      estadoRiesgo = "EMERGENCIA";
  else if (nivel_agua >= 6 || vibraciones >= 0.45 || precipitacion >= 12) estadoRiesgo = "RIESGO CRITICO";
  else if (nivel_agua >= 3 || vibraciones >= 0.25 || precipitacion >= 5)  estadoRiesgo = "RIESGO BAJO";
  else                                                                    estadoRiesgo = "NORMAL";

  compuertaAbierta = (estadoRiesgo == "EMERGENCIA");
  compuertaServo.write(compuertaAbierta ? 90 : 0);
  digitalWrite(LED_COMPUERTA, compuertaAbierta);

  // --- LED WiFi (lo más importante) ---
  digitalWrite(LED_WIFI, (WiFi.status() == WL_CONNECTED) ? HIGH : LOW);

  // --- Envío MQTT ---
  StaticJsonDocument<256> doc;
  doc["nivel_agua"] = nivel_agua;
  doc["caudal"] = caudal;
  doc["precipitacion"] = precipitacion;
  doc["vibraciones"] = vibraciones;
  doc["estado_riesgo"] = estadoRiesgo;
  doc["compuerta_abierta"] = compuertaAbierta;

  String json;
  serializeJson(doc, json);

  digitalWrite(LED_SENDING, HIGH);
  bool ok = client.publish(mqtt_topic, json.c_str());
  digitalWrite(LED_SENDING, LOW);

  // --- Actualizar OLEDs ---
  actualizarOLEDs(ok);

  Serial.println(json);
  delay(8000);
}

// ================= OLEDs =================
void actualizarOLEDs(bool envioOK) {
  oled1.clearBuffer();
  oled1.setFont(u8g2_font_6x13_tf);
  oled1.setCursor(0,12); oled1.print("N:"); oled1.print(nivel_agua,1); oled1.print("cm");
  oled1.setCursor(0,26); oled1.print("C:"); oled1.print(caudal,1);
  oled1.setCursor(0,40); oled1.print("L:"); oled1.print(precipitacion,1);
  oled1.setCursor(0,54); oled1.print("V:"); oled1.print(vibraciones,2);
  oled1.sendBuffer();

  oled2.clearBuffer();
  oled2.setFont(u8g2_font_6x13_tf);
  oled2.setCursor(0,15); oled2.print("Riesgo:"); oled2.print(estadoRiesgo);
  oled2.setCursor(0,30); oled2.print("Comp:"); oled2.print(compuertaAbierta?"ABI":"CER");
  oled2.setCursor(0,45); oled2.print("WiFi: OK");
  oled2.setCursor(0,60); oled2.print("MQTT:"); oled2.print(envioOK?"OK":"ERR");
  oled2.sendBuffer();
}
