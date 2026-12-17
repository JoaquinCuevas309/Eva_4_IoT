#include "log_tee.h"
#include <SPI.h>
#include <MFRC522.h>
#include <ESP32Servo.h>
#include <WiFi.h>
#include <time.h>
#include "rfid_auth.h"
#include "cloud_client.h"
#include "event_buffer.h"

#define SS_PIN 5
#define SCK_PIN 18
#define MISO_PIN 19
#define MOSI_PIN 23
#define RST_PIN 21
MFRC522 mfrc522(SS_PIN, RST_PIN);

const int SERVO_PIN = 13; 
const int SERVO_ANGLE_CLOSED = 90;
const int SERVO_ANGLE_OPEN = 180;
const unsigned long AUTO_CLOSE_MS = 3000;

Servo lockServo;
const int SERVO_MIN_US = 500;
const int SERVO_MAX_US = 2400;
const unsigned long SERVO_HOLD_MS = 700;
unsigned long servoReleaseAt = 0;

void moveServo(int angle) {
  if (!lockServo.attached()) lockServo.attach(SERVO_PIN, SERVO_MIN_US, SERVO_MAX_US);
  lockServo.write(angle);
  servoReleaseAt = millis() + SERVO_HOLD_MS;
}

void releaseServoIfIdle() {
  if (servoReleaseAt != 0 && (long)(millis() - servoReleaseAt) >= 0) {
    lockServo.detach();
    servoReleaseAt = 0;
  }
}
bool doorIsOpen = false;
unsigned long doorOpenedAt = 0;

const int LED_PIN = 26;
const int BUZZER_PIN = 33;
const unsigned long BEEP_PATTERN_MS[] = {150, 100, 150};
const int BEEP_STEPS = sizeof(BEEP_PATTERN_MS) / sizeof(BEEP_PATTERN_MS[0]);
int beepStep = -1;
unsigned long beepStepAt = 0;

void startConnectBeep() {
  beepStep = 0;
  beepStepAt = millis();
  digitalWrite(BUZZER_PIN, HIGH);
}

void updateBeep() {
  if (beepStep < 0) return;
  if (millis() - beepStepAt < BEEP_PATTERN_MS[beepStep]) return;
  beepStep++;
  beepStepAt = millis();
  if (beepStep >= BEEP_STEPS) {
    beepStep = -1;
    digitalWrite(BUZZER_PIN, LOW);
    return;
  }
  digitalWrite(BUZZER_PIN, beepStep % 2 == 0 ? HIGH : LOW);
}

volatile bool cloudOnline = false;

const int REED_PIN = 15;
const int DOOR_CLOSED_LEVEL = LOW;
const unsigned long DOOR_STABLE_MS = 300;
const unsigned long UNLOCK_TIMEOUT_MS = 10000;
const unsigned long ALARM_EVENT_COOLDOWN_MS = 30000;
const unsigned long REED_CHECK_MS = 2000;
const int REED_FAULT_CONFIRM = 3;
const bool REED_MODULE_HAS_PULLUP = false;
bool doorClosed = true;
bool lastRawClosed = true;
unsigned long lastRawChange = 0;
bool lidOpenedSinceUnlock = false;
bool alarmActive = false;
unsigned long lastAlarmEventAt = 0;
bool alarmEventSent = false;
bool reedFault = false;
int reedFaultCount = 0;
unsigned long lastReedCheck = 0;

const uint8_t FAULT_RFID = 1;
const uint8_t FAULT_REED = 2;
volatile uint8_t faultMask = 0;

void queueEvent(EventBuffer::Kind kind, const char* usuario);
void closeLatch(const char* motivo);

bool readDoorClosed() {
  return digitalRead(REED_PIN) == DOOR_CLOSED_LEVEL;
}

// ISO/IEC 27001:2022 A.8.16 Monitoreo de actividades: solo sirve si el modulo reed trae su propia resistencia de
// pull-up (REED_MODULE_HAS_PULLUP). Si la lectura sigue al pull interno del ESP32 (LOW con pull-down y HIGH con
// pull-up), el cable de senal o la alimentacion del modulo estan sueltos. El modulo actual solo une S con GND,
// por eso la tapa abierta y un cable suelto se ven igual; en ese caso un cable cortado con la tapa cerrada se
// detecta como apertura no autorizada y activa la alarma.
bool reedLooksDisconnected() {
  pinMode(REED_PIN, INPUT_PULLDOWN);
  delayMicroseconds(200);
  int withPullDown = digitalRead(REED_PIN);
  pinMode(REED_PIN, INPUT_PULLUP);
  delayMicroseconds(200);
  int withPullUp = digitalRead(REED_PIN);
  return withPullDown == LOW && withPullUp == HIGH;
}

void checkReedHealth() {
  if (!REED_MODULE_HAS_PULLUP) return;
  if (millis() - lastReedCheck < REED_CHECK_MS) return;
  lastReedCheck = millis();
  bool looksBad = reedLooksDisconnected();
  reedFaultCount = looksBad ? min(reedFaultCount + 1, REED_FAULT_CONFIRM) : 0;
  bool faultNow = reedFaultCount >= REED_FAULT_CONFIRM;
  if (faultNow == reedFault) return;
  reedFault = faultNow;
  if (reedFault) {
    alarmActive = false;
    Log.println("FALLA: el sensor de tapa (reed switch) no responde: revisa S en P15, VCC en 3V3 y GND.");
  } else {
    doorClosed = readDoorClosed();
    lastRawClosed = doorClosed;
    Log.printf("Sensor de tapa (reed switch) OK de nuevo: %s.\n", doorClosed ? "tapa cerrada" : "tapa abierta");
  }
}

// ISO/IEC 27001:2022 A.7.4 Monitoreo de seguridad fisica y A.8.16 Monitoreo de actividades: el reed switch
// detecta la tapa. Abierta con autorizacion (app o tarjeta) el servo queda liberado hasta que la tapa se cierre;
// abierta sin autorizacion suena la alarma y queda en el historial. Al acercarse el iman el servo bloquea.
void checkDoor() {
  if (reedFault) return;
  bool closedNow = readDoorClosed();
  if (closedNow != lastRawClosed) {
    lastRawClosed = closedNow;
    lastRawChange = millis();
    return;
  }
  if (millis() - lastRawChange < DOOR_STABLE_MS) return;
  if (closedNow == doorClosed) return;
  doorClosed = closedNow;

  if (doorClosed) {
    if (alarmActive) Log.println("Tapa cerrada: alarma desactivada.");
    else Log.println("Tapa cerrada.");
    alarmActive = false;
    if (doorIsOpen) closeLatch("tapa cerrada");
    else queueEvent(EventBuffer::KIND_CLOSED, "");
    return;
  }
  if (doorIsOpen) {
    lidOpenedSinceUnlock = true;
    Log.println("Tapa abierta (apertura autorizada): el servo queda liberado hasta que se cierre.");
    return;
  }
  alarmActive = true;
  Log.println("*** ALARMA: tapa abierta sin autorizacion ***");
  if (!alarmEventSent || millis() - lastAlarmEventAt >= ALARM_EVENT_COOLDOWN_MS) {
    queueEvent(EventBuffer::KIND_ALARM, "");
    lastAlarmEventAt = millis();
    alarmEventSent = true;
  }
}

bool lidIsOpen() {
  return !reedFault && !doorClosed;
}

unsigned long lastWifiAttempt = 0 - 30000UL;
unsigned long wifiRetryDelay = 2000;
bool timeConfigured = false;

const int PENDING_CAPACITY = 32;

QueueHandle_t cloudQueue;
EventBuffer::Buffer<PENDING_CAPACITY> pendingEvents;
volatile bool cloudOpenRequested = false;
char cloudOpenUser[48] = "";

const unsigned long HEARTBEAT_MS = 10000;
const unsigned long POLL_FAST_MS = 1500;
const unsigned long POLL_SLOW_MS = 3000;
const unsigned long ACTIVITY_WINDOW_MS = 20000;
const long long COMMAND_TTL_MS = 15000;

void queueEvent(EventBuffer::Kind kind, const char* usuario) {
  EventBuffer::Item item;
  EventBuffer::fill(item, kind, usuario, millis());
  xQueueSend(cloudQueue, &item, 0);
}

long long nowEpochMs() {
  time_t t = time(nullptr);
  if (t < 1700000000) return 0;
  return (long long)t * 1000LL;
}

void openLocker() {
  moveServo(SERVO_ANGLE_OPEN);
  doorIsOpen = true;
  doorOpenedAt = millis();
  lidOpenedSinceUnlock = lidIsOpen();
  alarmActive = false;
}

void closeLatch(const char* motivo) {
  moveServo(SERVO_ANGLE_CLOSED);
  doorIsOpen = false;
  lidOpenedSinceUnlock = false;
  Log.printf("Servo bloqueado (%s).\n", motivo);
  queueEvent(EventBuffer::KIND_CLOSED, "");
}

const unsigned long RFID_POLL_INTERVAL_MS = 50;
unsigned long lastRfidPollMillis = 0;

bool rfidOk = false;
unsigned long lastRfidCheck = 0;

bool checkRfidReader(bool announce) {
  byte v = mfrc522.PCD_ReadRegister(MFRC522::VersionReg);
  bool ok = v != 0x00 && v != 0xFF;
  if (announce || ok != rfidOk) {
    if (ok) Log.printf("Lector RFID OK (version 0x%02X).\n", v);
    else Log.printf("Lector RFID NO responde (lectura 0x%02X): revisa 3V3, GND, SDA, SCK, MOSI, MISO y RST.\n", v);
  }
  rfidOk = ok;
  return ok;
}

// ISO/IEC 14443-A: el RC522 lee el UID de la tarjeta (MIFARE) por radiofrecuencia.
// ISO/IEC 27001:2022 A.5.15 Control de acceso: solo las tarjetas autorizadas abren el locker.
void checkRfid() {
  if (millis() - lastRfidCheck >= 5000) {
    lastRfidCheck = millis();
    if (!checkRfidReader(false)) {
      mfrc522.PCD_Init();
      return;
    }
  }
  if (!rfidOk) return;
  unsigned long now = millis();
  if (now - lastRfidPollMillis < RFID_POLL_INTERVAL_MS) return;
  lastRfidPollMillis = now;

  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) return;

  char uidHex[32];
  RfidAuth::uidToHexString(mfrc522.uid.uidByte, mfrc522.uid.size, uidHex, sizeof(uidHex));

  if (RfidAuth::isAuthorizedUID(uidHex)) {
    if (doorIsOpen) {
      Log.print("Tarjeta valida, pero el locker ya esta liberado: ");
      Log.println(uidHex);
    } else {
      Log.print("Acceso concedido: ");
      Log.println(uidHex);
      if (lidIsOpen()) Log.println("La tapa estaba abierta: alarma silenciada, se bloquea al cerrar la tapa.");
      openLocker();
      queueEvent(EventBuffer::KIND_RFID, "Tarjeta RFID");
    }
  } else {
    Log.print("Acceso denegado: ");
    Log.println(uidHex);
  }

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

volatile int wifiDisconnectReason = 0;

void connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  if (millis() - lastWifiAttempt < wifiRetryDelay) return;

  lastWifiAttempt = millis();
  if (wifiDisconnectReason) {
    Log.print("WiFi: ultimo motivo de desconexion ");
    Log.println(wifiDisconnectReason);
  }
  Log.println("Conectando a WiFi...");
  WiFi.setSleep(false);
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  wifiRetryDelay = min(wifiRetryDelay * 2, 30000UL);
}

String lockerPath(const char* suffix) {
  return String("lockers/") + LOCKER_ID + suffix;
}

// ISO/IEC 27001:2022 A.8.16 Monitoreo de actividades: latido cada 10 s para que la app sepa si el locker esta en linea.
bool sendHeartbeat() {
  return CloudClient::dbPatch(lockerPath(""), "{\"ultimoLatido\":{\".sv\":\"timestamp\"}}");
}

// ISO/IEC 27001:2022 A.5.15 Control de acceso y A.8.28 Codificacion segura: el comando se borra al leerlo y se
// descarta si tiene mas de 15 s, para que no se pueda repetir una apertura antigua.
bool pollCommand() {
  String body;
  if (!CloudClient::dbGet(lockerPath("/comando"), body)) return false;
  std::string json(body.c_str());
  if (CloudUtil::isNullBody(json)) return false;

  long long since = 0;
  std::string por;
  CloudUtil::jsonGetNumber(json, "pendienteDesde", since);
  CloudUtil::jsonGetString(json, "por", por);

  CloudClient::dbPut(lockerPath("/comando"), "null");

  if (!CloudUtil::commandIsFresh(since, nowEpochMs(), COMMAND_TTL_MS)) {
    Log.println("Comando de apertura descartado (muy antiguo o sin hora valida).");
    return true;
  }

  String nombre;
  std::string nombreJson;
  if (por.size() > 0 && CloudClient::dbGet(String("usuarios/") + por.c_str() + "/nombre", nombre)) {
    CloudUtil::jsonGetString(std::string("{\"n\":") + nombre.c_str() + "}", "n", nombreJson);
  }
  if (nombreJson.empty()) nombreJson = "App";
  // ISO/IEC 27001:2022 A.8.28 Codificacion segura: copia con largo maximo, sin escribir fuera del buffer.
  strncpy(cloudOpenUser, nombreJson.c_str(), sizeof(cloudOpenUser) - 1);
  cloudOpenUser[sizeof(cloudOpenUser) - 1] = '\0';
  cloudOpenRequested = true;
  Log.print("Comando de apertura recibido de: ");
  Log.println(cloudOpenUser);
  return true;
}

// ISO/IEC 27001:2022 A.8.15 Registro de eventos: cada apertura queda en el historial, que solo el dispositivo puede escribir.
// ISO/IEC 27001:2022 A.5.34 Privacidad y datos personales: se guarda solo el tipo, el usuario y la hora.
bool publishEvent(EventBuffer::Item& ev) {
  long long eventTime = EventBuffer::eventEpochMs(nowEpochMs(), millis(), ev.atMs);
  char stamp[40];
  if (eventTime > 0) snprintf(stamp, sizeof(stamp), "%lld", eventTime);
  else snprintf(stamp, sizeof(stamp), "{\".sv\":\"timestamp\"}");
  String when(stamp);

  // ISO/IEC 27001:2022 A.8.28 Codificacion segura: se escapan las comillas antes de armar el JSON.
  std::string user = CloudUtil::jsonEscape(ev.user);
  String historyPath = String("accesos/") + LOCKER_ID;

  switch (ev.kind) {
    case EventBuffer::KIND_APP:
    case EventBuffer::KIND_RFID: {
      if (!ev.historyPosted) {
        String tipo = ev.kind == EventBuffer::KIND_APP ? "APP" : "RFID";
        String body = String("{\"tipo\":\"") + tipo + "\",\"usuario\":\"" + user.c_str() + "\",\"timestamp\":" + when + "}";
        if (!CloudClient::dbPost(historyPath, body)) return false;
        ev.historyPosted = true;
      }
      return CloudClient::dbPatch(lockerPath(""), String("{\"estado\":\"ABIERTO\",\"ultimoEvento\":") + when + "}");
    }
    case EventBuffer::KIND_ALARM:
      if (!ev.historyPosted) {
        if (!CloudClient::dbPost(historyPath, String("{\"tipo\":\"ALARMA\",\"timestamp\":") + when + "}")) return false;
        ev.historyPosted = true;
      }
      return CloudClient::dbPatch(lockerPath(""), String("{\"estado\":\"ABIERTO\",\"ultimoEvento\":") + when + "}");
    case EventBuffer::KIND_CLOSED:
      return CloudClient::dbPatch(lockerPath(""), "{\"estado\":\"CERRADO\"}");
  }
  return true;
}

// ISO/IEC 27001:2022 A.8.15 Registro de eventos: sin conexion los eventos quedan en un buffer y se suben al volver la red.
bool drainQueue(bool online) {
  bool received = false;
  EventBuffer::Item item;
  while (xQueueReceive(cloudQueue, &item, 0) == pdTRUE) {
    received = true;
    if (pendingEvents.push(item)) Log.println("Buffer lleno: se descarto el evento mas antiguo.");
    if (!online) {
      Log.print("Sin conexion: evento guardado. Pendientes: ");
      Log.println(pendingEvents.size());
    }
  }
  return received;
}

void flushPending() {
  int sent = 0;
  while (pendingEvents.size() > 0) {
    if (!publishEvent(*pendingEvents.front())) break;
    pendingEvents.pop();
    sent++;
  }
  if (sent > 0) {
    Log.print("Eventos sincronizados: ");
    Log.print(sent);
    Log.print(". Pendientes: ");
    Log.println(pendingEvents.size());
  }
}

String faultText(uint8_t mask) {
  String text;
  if (mask & FAULT_RFID) text += "Lector de tarjetas RFID (RC522)";
  if (mask & FAULT_REED) {
    if (text.length()) text += ",";
    text += "Sensor de tapa (reed switch)";
  }
  return text;
}

// ISO/IEC 27001:2022 A.8.16 Monitoreo de actividades: el dispositivo informa a la app que componente fallo.
bool publishFaults(uint8_t mask) {
  return CloudClient::dbPatch(lockerPath(""), String("{\"fallas\":\"") + faultText(mask) + "\"}");
}

void cloudTask(void*) {
  unsigned long lastBeat = 0 - HEARTBEAT_MS;
  unsigned long lastPoll = 0;
  unsigned long lastActivity = millis();
  bool announcedClosed = false;
  uint8_t sentFaultMask = 0xFF;
  unsigned long lastFaultFailure = 0 - 60000UL;

  for (;;) {
    bool online = WiFi.status() == WL_CONNECTED && timeConfigured;
    if (drainQueue(online)) lastActivity = millis();

    if (!online) {
      cloudOnline = false;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!CloudClient::ensureAuth()) {
      cloudOnline = false;
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }

    if (!announcedClosed) {
      announcedClosed = CloudClient::dbPatch(lockerPath(""), (doorIsOpen || lidIsOpen()) ? "{\"estado\":\"ABIERTO\"}" : "{\"estado\":\"CERRADO\"}");
    }

    unsigned long now = millis();
    if (now - lastBeat >= HEARTBEAT_MS) {
      lastBeat = now;
      cloudOnline = sendHeartbeat();
    }
    unsigned long pollEvery = (now - lastActivity < ACTIVITY_WINDOW_MS) ? POLL_FAST_MS : POLL_SLOW_MS;
    if (now - lastPoll >= pollEvery) {
      lastPoll = now;
      if (pollCommand()) lastActivity = now;
    }

    flushPending();

    uint8_t mask = faultMask;
    if (mask != sentFaultMask && now - lastFaultFailure >= 60000UL) {
      if (publishFaults(mask)) sentFaultMask = mask;
      else lastFaultFailure = now;
    }

    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void setup() {
  Serial.begin(115200);
  Log.println("ESP32 locker (solo ESP32, nube) listo.");

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  pinMode(REED_PIN, INPUT_PULLUP);
  delay(20);
  doorClosed = readDoorClosed();
  lastRawClosed = doorClosed;
  Log.printf("Reed switch en P15: %s (nivel %s).\n", doorClosed ? "tapa cerrada" : "tapa abierta", digitalRead(REED_PIN) == LOW ? "LOW" : "HIGH");
  if (REED_MODULE_HAS_PULLUP && reedLooksDisconnected()) Log.println("Aviso: el sensor de tapa parece desconectado (se confirma en unos segundos).");

  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, SS_PIN);
  mfrc522.PCD_Init();
  checkRfidReader(true);

  lockServo.setPeriodHertz(50);
  moveServo(SERVO_ANGLE_CLOSED);


  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) wifiDisconnectReason = info.wifi_sta_disconnected.reason;
  });
  connectWifi();

  cloudQueue = xQueueCreate(8, sizeof(EventBuffer::Item));
  xTaskCreatePinnedToCore(cloudTask, "cloud", 20480, nullptr, 1, nullptr, 0);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWifi();
  } else {
    if (wifiRetryDelay != 2000) {
      wifiRetryDelay = 2000;
      wifiDisconnectReason = 0;
      WiFi.setSleep(true);
      Log.print("WiFi conectado. IP: ");
      Log.println(WiFi.localIP());
    }
    if (!timeConfigured) {
      configTime(0, 0, "pool.ntp.org", "time.google.com");
      timeConfigured = true;
    }
  }

  checkRfid();
  checkReedHealth();
  checkDoor();

  uint8_t faultsNow = (rfidOk ? 0 : FAULT_RFID) | (reedFault ? FAULT_REED : 0);
  if (faultsNow != faultMask) faultMask = faultsNow;

  if (cloudOpenRequested) {
    cloudOpenRequested = false;
    if (doorIsOpen || lidIsOpen()) {
      Log.println("Comando de apertura ignorado: la tapa ya esta abierta.");
    } else {
      openLocker();
      queueEvent(EventBuffer::KIND_APP, cloudOpenUser);
    }
  }

  // ISO/IEC 27001:2022 A.7 Controles fisicos: falla segura. Si nadie abre la tapa en 10 s el servo vuelve a
  // bloquear; si el sensor de tapa fallo, se vuelve al cierre automatico a los 3 s.
  if (doorIsOpen) {
    unsigned long abierto = millis() - doorOpenedAt;
    if (reedFault && abierto >= AUTO_CLOSE_MS) closeLatch("cierre automatico, sensor de tapa con falla");
    else if (!reedFault && !lidOpenedSinceUnlock && abierto >= UNLOCK_TIMEOUT_MS) closeLatch("nadie abrio la tapa");
  }

  releaseServoIfIdle();
  static bool alarmWasActive = false;
  if (alarmActive) {
    alarmWasActive = true;
    beepStep = -1;
    digitalWrite(BUZZER_PIN, HIGH);
    digitalWrite(LED_PIN, (millis() / 150) % 2 ? HIGH : LOW);
    return;
  }
  bool refreshLed = false;
  if (alarmWasActive) {
    alarmWasActive = false;
    digitalWrite(BUZZER_PIN, LOW);
    refreshLed = true;
  }
  updateBeep();
  // ISO/IEC 27001:2022 A.8.16 Monitoreo de actividades: el LED y el buzzer indican si el dispositivo esta conectado.
  static bool ledShown = false;
  bool ledNow = cloudOnline && WiFi.status() == WL_CONNECTED;
  if (refreshLed) digitalWrite(LED_PIN, ledShown ? HIGH : LOW);
  if (ledNow != ledShown) {
    ledShown = ledNow;
    digitalWrite(LED_PIN, ledNow ? HIGH : LOW);
    if (ledNow) startConnectBeep();
    Log.println(ledNow ? "Conectado a la app: LED encendido." : "Sin conexion con la app: LED apagado.");
  }
}
