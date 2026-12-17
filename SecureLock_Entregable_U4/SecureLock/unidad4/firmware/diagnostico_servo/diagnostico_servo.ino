#include <ESP32Servo.h>
#include "esp_system.h"

const int SERVO_PIN = 13;
const int SERVO_MIN_US = 500;
const int SERVO_MAX_US = 2400;

RTC_NOINIT_ATTR uint32_t bootMagic;
RTC_NOINIT_ATTR uint32_t bootCount;
RTC_NOINIT_ATTR int32_t lastAngle;
RTC_NOINIT_ATTR uint32_t lastPhase;

Servo servo;

const char* resetText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "ENCENDIDO (normal)";
    case ESP_RST_EXT: return "PIN EN";
    case ESP_RST_SW: return "REINICIO POR SOFTWARE";
    case ESP_RST_PANIC: return "ERROR DE PROGRAMA (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "WATCHDOG";
    case ESP_RST_DEEPSLEEP: return "DEEP SLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT -> CAIDA DE VOLTAJE";
    case ESP_RST_SDIO: return "SDIO";
    default: return "DESCONOCIDO";
  }
}

const char* phaseText(uint32_t p) {
  switch (p) {
    case 1: return "esperando sin senal al servo";
    case 2: return "activando la senal (attach)";
    case 3: return "barrido de angulos";
    case 4: return "modo manual";
    default: return "arranque";
  }
}

void setPhase(uint32_t p) {
  lastPhase = p;
  Serial.printf("[%6lu ms] FASE %lu: %s\n", millis(), (unsigned long)p, phaseText(p));
}

void moveTo(int angle) {
  if (!servo.attached()) servo.attach(SERVO_PIN, SERVO_MIN_US, SERVO_MAX_US);
  lastAngle = angle;
  Serial.printf("[%6lu ms]   -> angulo %d\n", millis(), angle);
  Serial.flush();
  servo.write(angle);
}

void sweep() {
  setPhase(3);
  for (int a = 0; a <= 180; a += 15) { moveTo(a); delay(600); }
  for (int a = 180; a >= 0; a -= 15) { moveTo(a); delay(600); }
  moveTo(90);
  delay(600);
  servo.detach();
  Serial.println("Barrido completo sin reinicios. Servo suelto (sin senal).");
}

void printHelp() {
  Serial.println();
  Serial.println("Comandos (escribe en el Monitor Serie y presiona Enter):");
  Serial.println("  0..180  mover al angulo");
  Serial.println("  b       repetir barrido");
  Serial.println("  d       soltar el servo (sin senal, no consume)");
  Serial.println("  r       resumen de reinicios");
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  esp_reset_reason_t reason = esp_reset_reason();
  if (bootMagic != 0xC0FFEE42 || reason == ESP_RST_POWERON) {
    bootMagic = 0xC0FFEE42;
    bootCount = 0;
    lastAngle = -1;
    lastPhase = 0;
  }
  bootCount++;

  Serial.println();
  Serial.println("=========== DIAGNOSTICO SERVO ===========");
  Serial.printf("Motivo del ultimo reinicio: %s\n", resetText(reason));
  Serial.printf("Arranques desde el encendido: %lu\n", (unsigned long)bootCount);
  if (bootCount > 1) {
    Serial.printf("ANTES DEL REINICIO estaba en: %s", phaseText(lastPhase));
    if (lastAngle >= 0) Serial.printf(" (ultimo angulo %ld)", (long)lastAngle);
    Serial.println();
    if (reason == ESP_RST_BROWNOUT) {
      Serial.println(">>> DIAGNOSTICO: el voltaje cayo. El servo pide mas corriente de la que entrega la fuente.");
    }
  }
  Serial.printf("Pin de senal: GPIO%d\n", SERVO_PIN);
  Serial.println("==========================================");

  pinMode(SERVO_PIN, OUTPUT);
  digitalWrite(SERVO_PIN, LOW);
  setPhase(1);
  for (int i = 3; i > 0; i--) {
    Serial.printf("[%6lu ms]   servo alimentado, sin senal... %d\n", millis(), i);
    delay(1000);
  }
  Serial.println("OK: la placa aguanta el servo conectado y quieto.");

  setPhase(2);
  ESP32PWM::allocateTimer(0);
  servo.setPeriodHertz(50);
  moveTo(90);
  delay(1000);
  Serial.println("OK: la placa aguanta la senal del servo en 90.");

  sweep();
  setPhase(4);
  printHelp();
}

void loop() {
  if (Serial.available()) {
    String s = Serial.readStringUntil('\n');
    s.trim();
    if (s.length() == 0) return;
    if (s == "b") sweep();
    else if (s == "d") { servo.detach(); Serial.println("Servo suelto."); }
    else if (s == "r") Serial.printf("Arranques: %lu, ultima fase: %s, ultimo angulo: %ld\n", (unsigned long)bootCount, phaseText(lastPhase), (long)lastAngle);
    else {
      int a = s.toInt();
      if ((a == 0 && s != "0") || a < 0 || a > 180) Serial.println("Comando no valido.");
      else moveTo(a);
    }
    if (lastPhase != 4) setPhase(4);
  }
}
