#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <NewPing.h>
#include <Wire.h>
#include <MPU6050.h>
#include <ESP32Servo.h>
#include <U8g2lib.h>

// ──────────────────────────────── Pines ────────────────────────────────
#define TRIGGER_PIN 5
#define ECHO_PIN 18
#define MAX_DISTANCE 200
#define ALTURA_TOTAL_TOPPER 12.0

NewPing sonar(TRIGGER_PIN, ECHO_PIN, MAX_DISTANCE);

#define FLOW_PIN 34
volatile int flowPulses = 0;

#define RAIN_PIN 4
volatile int rainTips = 0;

MPU6050 mpu;
Servo compuertaServo;
#define SERVO_PIN 13
#define BUZZER_PIN 12

// LEDs
#define LED_POWER     15
#define LED_WIFI      16
#define LED_SENDING   17
#define LED_COMPUERTA 27

// ──────────────── OLEDs con Software I2C (pines directos) ────────────────
// OLED1: SCL=32, SDA=33
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled1(U8G2_R0, 32, 33, U8X8_PIN_NONE);
// OLED2: SCL=26, SDA=25
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled2(U8G2_R0, 26, 25, U8X8_PIN_NONE);

// Credenciales
const char* ssid       = "QUIRIRED";
const char* password   = "QUIRINO456";
const char* serverUrl  = "http://192.168.137.1:5000/insertar";  // IP del hotspot

// ──────────────────────────────── VARIABLES GLOBALES ────────────────────────────────
float nivel_agua = 0;
float caudal = 0;
float precipitacion = 0;
float vibraciones = 0;
bool compuertaAbierta = false;
String estadoRiesgo = "NORMAL";

// Interrupciones
void IRAM_ATTR flowISR() { flowPulses++; }
void IRAM_ATTR rainISR() { rainTips++; }

// ──────────────────────────────── ACTUALIZAR OLEDs ────────────────────────────────
void actualizarOLEDs() {
  // OLED1 - Valores de sensores
  oled1.clearBuffer();
  oled1.setFont(u8g2_font_6x13_tf);
  oled1.setCursor(0, 12); oled1.print("Nivel: "); oled1.print(nivel_agua, 1); oled1.print(" cm");
  oled1.setCursor(0, 26); oled1.print("Caudal: "); oled1.print(caudal, 1); oled1.print(" L/min");
  oled1.setCursor(0, 40); oled1.print("Lluvia: "); oled1.print(precipitacion, 1); oled1.print(" mm/h");
  oled1.setCursor(0, 54); oled1.print("Vib: "); oled1.print(vibraciones, 2); oled1.print(" g");
  oled1.sendBuffer();

  // OLED2 - Estado del sistema
  oled2.clearBuffer();
  oled2.setFont(u8g2_font_6x13_tf);
  oled2.setCursor(0, 15); oled2.print("Riesgo: "); oled2.print(estadoRiesgo);
  oled2.setCursor(0, 30); oled2.print("Compuerta: "); oled2.print(compuertaAbierta ? "ABIERTA" : "CERRADA");
  oled2.setCursor(0, 45); oled2.print("WiFi: "); oled2.print(WiFi.status() == WL_CONNECTED ? "OK" : "NO");
  oled2.setCursor(0, 60); oled2.print("Envio: "); oled2.print("---");
  oled2.sendBuffer();
}

// ──────────────────────────────── FUNCIÓN PARA EVALUAR RIESGO ────────────────────────────────
void evaluarRiesgo() {
  String riesgoAgua = "NORMAL";
  String riesgoLluvia = "NORMAL";
  String riesgoVib = "NORMAL";
  
  // Evaluar nivel de agua (topper de 12 cm)
  if (nivel_agua >= 9.0) {
    riesgoAgua = "EMERGENCIA";
  } else if (nivel_agua >= 6.0) {
    riesgoAgua = "RIESGO CRITICO";
  } else if (nivel_agua >= 3.0) {
    riesgoAgua = "RIESGO BAJO";
  } else {
    riesgoAgua = "NORMAL";
  }
  
  // Evaluar precipitación (mm/h)
  if (precipitacion > 15.0) {
    riesgoLluvia = "EMERGENCIA";
  } else if (precipitacion > 8.0) {
    riesgoLluvia = "RIESGO CRITICO";
  } else if (precipitacion > 4.0) {
    riesgoLluvia = "RIESGO BAJO";
  } else {
    riesgoLluvia = "NORMAL";
  }
  
  // Evaluar vibraciones (g)
  if (vibraciones > 0.6) {
    riesgoVib = "EMERGENCIA";
  } else if (vibraciones > 0.35) {
    riesgoVib = "RIESGO CRITICO";
  } else if (vibraciones > 0.15) {
    riesgoVib = "RIESGO BAJO";
  } else {
    riesgoVib = "NORMAL";
  }
  
  // Asignar el riesgo más alto
  if (riesgoAgua == "EMERGENCIA" || riesgoLluvia == "EMERGENCIA" || riesgoVib == "EMERGENCIA") {
    estadoRiesgo = "EMERGENCIA";
  } else if (riesgoAgua == "RIESGO CRITICO" || riesgoLluvia == "RIESGO CRITICO" || riesgoVib == "RIESGO CRITICO") {
    estadoRiesgo = "RIESGO CRITICO";
  } else if (riesgoAgua == "RIESGO BAJO" || riesgoLluvia == "RIESGO BAJO" || riesgoVib == "RIESGO BAJO") {
    estadoRiesgo = "RIESGO BAJO";
  } else {
    estadoRiesgo = "NORMAL";
  }
  
  // La compuerta SOLO se abre en EMERGENCIA
  if (estadoRiesgo == "EMERGENCIA") {
    compuertaAbierta = true;
    tone(BUZZER_PIN, 2000, 500);
  } else {
    compuertaAbierta = false;
    noTone(BUZZER_PIN);
  }
}

// ──────────────────────────────── SETUP ────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("Iniciando sistema HIDRALIA...");

  // LEDs
  pinMode(LED_POWER, OUTPUT); digitalWrite(LED_POWER, HIGH);
  pinMode(LED_WIFI, OUTPUT);
  pinMode(LED_SENDING, OUTPUT);
  pinMode(LED_COMPUERTA, OUTPUT);

  // Sensores de flujo y lluvia
  pinMode(FLOW_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(FLOW_PIN), flowISR, RISING);
  pinMode(RAIN_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(RAIN_PIN), rainISR, FALLING);

  // MPU6050 en bus I2C principal (pines 21, 22)
  Wire.begin(21, 22);
  mpu.initialize();
  if (mpu.testConnection()) {
    Serial.println("MPU6050 conectado correctamente");
  } else {
    Serial.println("Error: MPU6050 no detectado");
  }

  // Servo
  compuertaServo.attach(SERVO_PIN);
  compuertaServo.write(0);
  
  // Buzzer
  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);

  // ──────────────── INICIALIZAR OLEDs (Software I2C) ────────────────
  oled1.begin();
  oled2.begin();
  
  // Probar OLED1
  oled1.clearBuffer();
  oled1.setFont(u8g2_font_6x13_tf);
  oled1.drawStr(0, 32, "HIDRALIA");
  oled1.sendBuffer();
  
  // Probar OLED2
  oled2.clearBuffer();
  oled2.setFont(u8g2_font_6x13_tf);
  oled2.drawStr(0, 32, "Sistema Listo");
  oled2.sendBuffer();
  
  delay(2000);

  // WiFi
  WiFi.begin(ssid, password);
  Serial.print("Conectando a WiFi");
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 20) {
    delay(500);
    Serial.print(".");
    intentos++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi conectado");
  } else {
    Serial.println("\nError WiFi");
  }
  
  // Bip de inicio
  tone(BUZZER_PIN, 1000, 200);
  delay(200);
}

// ──────────────────────────────── LOOP ────────────────────────────────
void loop() {
  // ──────────────── LECTURA DE SENSORES ────────────────
  
  // Nivel de agua
  nivel_agua = 0;
  for(int i = 0; i < 5; i++) {
    unsigned int distancia = sonar.ping_cm();
    if(distancia > 0 && distancia <= MAX_DISTANCE) {
      nivel_agua += ALTURA_TOTAL_TOPPER - distancia;
    }
    delay(40);
  }
  nivel_agua /= 5;
  if(nivel_agua < 0) nivel_agua = 0;
  if(nivel_agua > ALTURA_TOTAL_TOPPER) nivel_agua = ALTURA_TOTAL_TOPPER;

  // Caudal
  flowPulses = 0;
  delay(800);
  caudal = (flowPulses / 7.5) * 60.0;

  // Precipitación
  rainTips = 0;
  delay(800);
  precipitacion = rainTips * 0.5 * 60;

  // Vibraciones
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  vibraciones = sqrt(ax*ax + ay*ay + az*az) / 16384.0;

  // ──────────────── EVALUACIÓN DE RIESGO Y CONTROL DE COMPUERTA ────────────────
  evaluarRiesgo();
  
  // Control de servo
  if (compuertaAbierta) {
    compuertaServo.write(90);
  } else {
    compuertaServo.write(0);
  }
  
  digitalWrite(LED_COMPUERTA, compuertaAbierta ? HIGH : LOW);

  // ──────────────── ENVÍO DE DATOS AL SERVIDOR ────────────────
  digitalWrite(LED_WIFI, WiFi.status() == WL_CONNECTED ? HIGH : LOW);
  digitalWrite(LED_SENDING, HIGH);

  if (WiFi.status() == WL_CONNECTED) {
    DynamicJsonDocument doc(2048);
    doc["nivel_agua"] = nivel_agua;
    doc["caudal"] = caudal;
    doc["precipitacion"] = precipitacion;
    doc["vibraciones"] = vibraciones;
    doc["estado_riesgo"] = estadoRiesgo;
    doc["compuerta_abierta"] = compuertaAbierta;
    doc["nombre"] = "HIDRALIA";
    doc["dispositivo_id"] = "device1";

    String json;
    serializeJson(doc, json);
    
    HTTPClient http;
    http.begin(serverUrl);
    http.addHeader("Content-Type", "application/json");
    int httpResponseCode = http.POST(json);
    
    if (httpResponseCode > 0) {
      Serial.print("HTTP Response: ");
      Serial.println(httpResponseCode);
    } else {
      Serial.print("Error HTTP: ");
      Serial.println(httpResponseCode);
    }
    
    http.end();
  } else {
    Serial.println("WiFi no conectado");
  }
  
  digitalWrite(LED_SENDING, LOW);

  // ──────────────── DEBUG SERIAL ────────────────
  Serial.println("─────────────────────────────────");
  Serial.print("Nivel agua: "); Serial.print(nivel_agua, 1); Serial.println(" cm");
  Serial.print("Caudal: "); Serial.print(caudal, 1); Serial.println(" L/min");
  Serial.print("Precipitacion: "); Serial.print(precipitacion, 1); Serial.println(" mm/h");
  Serial.print("Vibraciones: "); Serial.print(vibraciones, 3); Serial.println(" g");
  Serial.print("Estado riesgo: "); Serial.println(estadoRiesgo);
  Serial.print("Compuerta: "); Serial.println(compuertaAbierta ? "ABIERTA" : "CERRADA");
  
  actualizarOLEDs();
  delay(8000);
}
