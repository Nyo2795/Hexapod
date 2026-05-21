/*
 * HEXAPOD - NOVÝ OVLADAČ
 * 1x Joystick, 2x Slider, 3x Tlačítko
 */

#include <esp_now.h>
#include <WiFi.h>

// === PINOUT ===
// Joystick
#define JOY_X 36
#define JOY_Y 39
#define JOY_BTN 32

// Potenciometry
#define SLIDER_SPEED 34    // Rychlost chůze
#define SLIDER_HEIGHT 35   // Výška kroku

// Tlačítka
#define BTN_EMERGENCY 25   // Červené - Emergency stop
#define BTN_STAND 26       // Zelené - Stoj/Sed
#define BTN_MODE 27        // Modré - Režim
// status LED
#define LED_R 14
#define LED_G 12
#define LED_B 13




// === MAC ADRESA HEXAPODA ===
uint8_t hexapodAddress[] = {0x3c, 0x8a, 0x1f, 0xae, 0x30, 0xf8};

// === STRUKTURA DAT ===
typedef struct {
  int joyX;           // -100 až 100 (vlevo/vpravo)
  int joyY;           // -100 až 100 (dozadu/dopředu)
  int speedPercent;   // 0-100% rychlost
  int heightPercent;  // 0-100% výška zdvihu
  bool emergency;     // Emergency stop
  bool standMode;     // true=stoj, false=sed
  uint8_t mode;       // 0=normální, 1=strafe, 2=demo
  bool joyPressed;    // Stisk joysticku (neutrální pozice)
} ControlData;

ControlData data;

// === KALIBRACE ===
int joyXCenter = 2048;
int joyYCenter = 2048;
int deadzone = 400;

// === STAVY ===
bool isStanding = true;
uint8_t currentMode = 0; 
bool emergencyActive = false;

// === DEBOUNCE ===
unsigned long lastStandPress = 0;
unsigned long lastModePress = 0;
unsigned long lastJoyPress = 0;
const unsigned long debounceDelay = 300;

// === ESP-NOW CALLBACK ===
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  if (status != ESP_NOW_SEND_SUCCESS) {
    Serial.println("Chyba odesílání!");
  }
}

// === ČTENÍ JOYSTICKU ===
int readJoystick(int pin, int center) {
  int raw = analogRead(pin);
  int value = raw - center;
  
  if (abs(value) < deadzone) return 0;
  
  if (value > 0) {
    return map(value, deadzone, 4095 - center, 0, 100);
  } else {
    return map(value, -(center - deadzone), -center, 0, -100);
  }
}

// === ČTENÍ SLIDERU (0-100%) ===
int readSlider(int pin) {
  int raw = analogRead(pin);
  return map(raw, 0, 4095, 0, 100);
}

/// === Pomocná funkce pro RGB ===
void setLED(bool r, bool g, bool b) {
  digitalWrite(LED_R, r ? HIGH : LOW);
  digitalWrite(LED_G, g ? HIGH : LOW);
  digitalWrite(LED_B, b ? HIGH : LOW);
}

// === Aktualizace stavu LED podle režimu ===
void updateLED() {
  if (emergencyActive) {

    setLED(true, false, false);  // Červená
  } else if (!isStanding) {

    setLED(false, false, true);  // Modrá
  } else {

    setLED(false, true, false);  // Zelená
  }
}

// === SETUP ===
void setup() {
  Serial.begin(115200);
  Serial.println("\n╔═══════════════════════════════╗");
  Serial.println("║  HEXAPOD OVLADAČ v2.0        ║");
  Serial.println("╚═══════════════════════════════╝\n");

    // LED piny
  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);

  // Nastav počáteční barvu (např. modrá - sed)
  updateLED();

  
  // Nastavení pinů
  pinMode(JOY_BTN, INPUT_PULLUP);
  pinMode(BTN_EMERGENCY, INPUT_PULLUP);
  pinMode(BTN_STAND, INPUT_PULLUP);
  pinMode(BTN_MODE, INPUT_PULLUP);
  
  // WiFi
  WiFi.mode(WIFI_STA);
  Serial.print("MAC adresa: ");
  Serial.println(WiFi.macAddress());
  
  // ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW selhalo!");
    return;
  }
  
  esp_now_register_send_cb(OnDataSent);
  
  // Přidání Hexapoda
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, hexapodAddress, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;
  
  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Chyba přidání peer!");
    return;
  }
  
  Serial.println("ESP-NOW připraven\n");
  
  // Kalibrace joysticku
  delay(500);
  joyXCenter = analogRead(JOY_X);
  joyYCenter = analogRead(JOY_Y);
  Serial.printf("Kalibrace: X=%d, Y=%d\n\n", joyXCenter, joyYCenter);
  
  // Návod
  Serial.println("═══════════════════════════════");
  Serial.println("OVLÁDÁNÍ:");
  Serial.println("═══════════════════════════════");
  Serial.println("Joystick:");
  Serial.println("   ↑↓ = Dopředu/Dozadu");
  Serial.println("   ←→ = Otáčení vlevo/vpravo");
  Serial.println("    Neutrální pozice");
  Serial.println("");
  Serial.println(" Slidery:");
  Serial.println("   Levý = Rychlost (0-100%)");
  Serial.println("   Pravý = Výška kroku");
  Serial.println("");
  Serial.println("🔴 Červené = EMERGENCY STOP");
  Serial.println("🟢 Zelené = Stoj ↔ Sed");
  Serial.println("🔵 Modré = Režim chůze");
  Serial.println("═══════════════════════════════\n");
  
  Serial.println("Ovladač připraven!\n");
}

// === MAIN LOOP ===
void loop() {
  // === ČTENÍ JOYSTICKU ===
  data.joyX = readJoystick(JOY_X, joyXCenter);
  data.joyY = readJoystick(JOY_Y, joyYCenter);
  
  // === ČTENÍ SLIDERŮ ===
  data.speedPercent = readSlider(SLIDER_SPEED);
  data.heightPercent = readSlider(SLIDER_HEIGHT);
  
  // === TLAČÍTKO EMERGENCY (priorita!) ===
  if (digitalRead(BTN_EMERGENCY) == LOW) {
    if (!emergencyActive) {
      emergencyActive = true;
      data.emergency = true;
      Serial.println(" EMERGENCY STOP! ");
    }
  } else {
    if (emergencyActive) {
      emergencyActive = false;
      Serial.println("Emergency vypnuto");
    }
    data.emergency = false;
  }
  
  // === TLAČÍTKO STOJ/SED ===
  if (digitalRead(BTN_STAND) == LOW && (millis() - lastStandPress > debounceDelay)) {
    isStanding = !isStanding;
    lastStandPress = millis();
    
    if (isStanding) {
      Serial.println("Režim: STOJ");
    } else {
      Serial.println("Režim: SED (transport)");
    }
  }
  data.standMode = isStanding;
  
  // === TLAČÍTKO REŽIM ===
  if (digitalRead(BTN_MODE) == LOW && (millis() - lastModePress > debounceDelay)) {
    currentMode = (currentMode + 1) % 3;
    lastModePress = millis();
    
    Serial.print("Režim změněn: ");
    switch(currentMode) {
      case 0: Serial.println("NORMÁLNÍ chůze"); break;
      case 1: Serial.println("STRAFE (krokování do stran)"); break;
      case 2: Serial.println("DEMO (automatické pohyby)"); break;
    }
  }
  data.mode = currentMode;
  
  // === JOYSTICK BUTTON (neutrální pozice) ===
  if (digitalRead(JOY_BTN) == LOW && (millis() - lastJoyPress > debounceDelay)) {
    lastJoyPress = millis();
    data.joyPressed = true;
    Serial.println("Neutrální pozice");
  } else {
    data.joyPressed = false;
  }
  
  // === ODESÍLÁNÍ DAT ===
  esp_err_t result = esp_now_send(hexapodAddress, (uint8_t *)&data, sizeof(data));
  
  // === DEBUG VÝPIS (jen při pohybu) ===
  static unsigned long lastPrint = 0;
  if (millis() - lastPrint > 200 && (abs(data.joyX) > 10 || abs(data.joyY) > 10)) {
    Serial.printf("X:%3d Y:%3d | 🏃%d%% ⬆%d%% | %s\n", 
                  data.joyX, data.joyY, 
                  data.speedPercent, data.heightPercent,
                  emergencyActive ? "🚨STOP" : "✅OK");
    lastPrint = millis();
  }
  updateLED();
  delay(50);  // 20 Hz
}