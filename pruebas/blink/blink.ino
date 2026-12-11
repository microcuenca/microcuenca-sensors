// Prueba de comunicación: LED integrado (D4 / GPIO2, activo en bajo) y mensaje por serie.
void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
}

void loop() {
  digitalWrite(LED_BUILTIN, LOW);   // enciende
  delay(500);
  digitalWrite(LED_BUILTIN, HIGH);  // apaga
  delay(500);
  Serial.printf("blink ok, chip id %06X, uptime %lu ms\n", ESP.getChipId(), millis());
}
