// Probe every header GPIO (1..14): HIGH = pulled up externally, LOW = pulled down/driven low,
// float = nothing attached. With the GY-521 plugged in, its pulled-up SDA/SCL show up as HIGH.
#include <Arduino.h>
static char probe(int pin) {
  pinMode(pin, INPUT_PULLUP);   delay(3); int up = digitalRead(pin);
  pinMode(pin, INPUT_PULLDOWN); delay(3); int dn = digitalRead(pin);
  pinMode(pin, INPUT);
  return up && dn ? 'H' : (!up && !dn ? 'L' : '.');
}
void setup() { Serial.begin(115200); }
void loop() {
  Serial.print("[hdr]");
  for (int p = 1; p <= 14; p++) Serial.printf(" %d:%c", p, probe(p));
  Serial.println();
  delay(400);
}
