// Mochi ears setup: upload this ONCE with Tools > Partition Scheme > "ESP SR 16M (3MB APP/6MB SPIFFS/3.9MB MODEL)".
// It copies Espressif's speech models onto the cube so Mochi can understand voice commands.
// Then upload Mochi (firmware/mochi) with Tools > Partition Scheme > "Custom".
#include <M5Unified.h>
#include <esp32-hal-sr.h>   // makes the Arduino IDE put the speech models on the cube

void setup() {
  M5.begin();
  M5.Display.setRotation(1);
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextColor(0xFE49);
  M5.Display.setTextSize(2);
  M5.Display.setCursor(20, 100);
  M5.Display.print("Mochi's ears are ready!");
}
void loop() { delay(1000); }
