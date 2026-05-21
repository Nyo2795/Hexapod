#include <Adafruit_NeoPixel.h>

#define SENSOR_PIN A0
#define LED_PIN    3
#define LED_COUNT  8
#define BUZZER_PIN 4      // Pin pro bzučák

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

int sensorMin = 100; 
int sensorMax = 700; 

unsigned long lastTickTime = 0; // Pro časování bzučáku

void setup() {
  strip.begin();
  strip.show();
  strip.setBrightness(50);
  pinMode(BUZZER_PIN, OUTPUT);
}

void loop() {
  int sensorValue = analogRead(SENSOR_PIN);

  // --- 1. ČÁST: OVLÁDÁNÍ LED PÁSKU ---
  int numLedsToLight = map(sensorValue, sensorMin, sensorMax, 0, LED_COUNT);
  numLedsToLight = constrain(numLedsToLight, 0, LED_COUNT);

  for (int i = 0; i < LED_COUNT; i++) {
    if (i < numLedsToLight) {
      int red = map(i, 0, LED_COUNT - 1, 0, 255);
      int green = map(i, 0, LED_COUNT - 1, 255, 0);
      strip.setPixelColor(i, strip.Color(red, green, 0));
    } else {
      strip.setPixelColor(i, strip.Color(0, 0, 0));
    }
  }
  strip.show();

  // --- 2. ČÁST: EFEKT DOZIMETRU (TIKÁNÍ) ---
  // Mapujeme hodnotu senzoru na prodlevu mezi tiknutím (v milisekundách)
  // Při nízké koncentraci tikne jednou za 1000ms, při vysoké každých 30ms
  int tickDelay = map(sensorValue, sensorMin, sensorMax, 1000, 30);
  tickDelay = constrain(tickDelay, 30, 1000);

  if (millis() - lastTickTime >= tickDelay) {
    // Generování krátkého "kliknutí"
    tone(BUZZER_PIN, 800, 5); // Frekvence 800Hz, trvání 5ms
    lastTickTime = millis();
  }
}