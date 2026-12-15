// OLED-Test im Stil des Heltec-Beispiels (ThingPulse-SSD1306-Treiber, wie in Heltecs Bibliothek)
// Bauen/Flashen: pio run -e oledtest -t upload --upload-port /dev/cu.usbserial-0001
// Der Test laeuft in einer Schleife durch drei Varianten und meldet jede im seriellen Monitor.
#include <Arduino.h>
#include <Wire.h>
#include <SSD1306Wire.h>

#define SDA_OLED 4
#define SCL_OLED 15
#define RST_OLED 16
#define VEXT     21

SSD1306Wire display(0x3c, SDA_OLED, SCL_OLED, GEOMETRY_128_64);

void resetOled() {
  pinMode(RST_OLED, OUTPUT);
  digitalWrite(RST_OLED, LOW);
  delay(50);
  digitalWrite(RST_OLED, HIGH);
  delay(50);
}

void showVariant(const char *name, int vextLevel, uint32_t i2cHz) {
  Serial.printf("\n=== %s (Vext=%s, I2C %lu kHz) ===\n", name, vextLevel == LOW ? "LOW/an" : "HIGH/aus", (unsigned long)(i2cHz / 1000));
  pinMode(VEXT, OUTPUT);
  digitalWrite(VEXT, vextLevel);
  delay(100);
  resetOled();
  display.init();
  display.setI2cAutoInit(true);
  Wire.setClock(i2cHz);
  display.displayOn();
  display.setContrast(255);
  display.flipScreenVertically();
  display.clear();
  display.setFont(ArialMT_Plain_16);
  display.setTextAlignment(TEXT_ALIGN_CENTER);
  display.drawString(64, 4, "OLED-Test");
  display.setFont(ArialMT_Plain_10);
  display.drawString(64, 26, name);
  display.drawRect(0, 0, 128, 64);
  display.fillRect(4, 46, 120, 14);
  display.display();
  Serial.println("Text gezeichnet - zeigt das Display etwas?");
  delay(6000);
  display.invertDisplay();
  display.display();
  delay(2000);
  display.normalDisplay();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nOLED-Test startet");
}

void loop() {
  showVariant("Variante 1: Heltec-Standard", LOW, 400000);
  showVariant("Variante 2: langsames I2C", LOW, 100000);
  showVariant("Variante 3: Vext aus", HIGH, 400000);
}
