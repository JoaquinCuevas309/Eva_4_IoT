const int LED_PIN = 26;
const int DOOR_PIN = 32;
const int PINS[] = {4, 14, 16, 17, 18, 19, 21, 22, 23, 25, 27, 32, 33};
const int N = sizeof(PINS) / sizeof(PINS[0]);
String last = "";

void setup() {
  Serial.begin(115200);
  delay(300);
  pinMode(LED_PIN, OUTPUT);
  for (int i = 0; i < N; i++) pinMode(PINS[i], INPUT_PULLUP);
  Serial.println();
  Serial.println("=== DIAGNOSTICO PUERTA (P32) ===");
  Serial.println("LED encendido = P32 suelto (puerta abierta). LED apagado = P32 a GND.");
  Serial.println("Ademas se listan todos los pines que estan tocando GND.");
}

void loop() {
  bool doorOpen = digitalRead(DOOR_PIN) == HIGH;
  digitalWrite(LED_PIN, doorOpen ? HIGH : LOW);
  String now = "";
  for (int i = 0; i < N; i++) {
    if (digitalRead(PINS[i]) == LOW) now += "P" + String(PINS[i]) + " ";
  }
  if (now != last) {
    last = now;
    Serial.printf("[%7lu ms] P32=%s | pines a GND: %s\n", millis(), doorOpen ? "SUELTO (abierta)" : "A GND (cerrada)", now.length() ? now.c_str() : "ninguno");
  }
  delay(50);
}
