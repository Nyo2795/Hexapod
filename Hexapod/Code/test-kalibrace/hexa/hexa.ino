/*
 * HEXAPOD - HLAVNÍ PROGRAM s novým ovladačem
 * Jednoduchý test: sed/stoj + pohyb nohou
 */

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <esp_now.h>
#include <WiFi.h>

// === PCA9685 ===
Adafruit_PWMServoDriver pwmRight = Adafruit_PWMServoDriver(0x40);
Adafruit_PWMServoDriver pwmLeft = Adafruit_PWMServoDriver(0x41);

#define SERVO_FREQ 50
#define SERVO_MIN 150
#define SERVO_MAX 600

// === MAPOVÁNÍ SERV ===
#define R_FRONT_COXA  0
#define R_FRONT_FEMUR 1
#define R_FRONT_TIBIA 2
#define R_MID_COXA    4
#define R_MID_FEMUR   5
#define R_MID_TIBIA   6
#define R_REAR_COXA   8
#define R_REAR_FEMUR  9
#define R_REAR_TIBIA  10

#define L_FRONT_COXA  8
#define L_FRONT_FEMUR 9
#define L_FRONT_TIBIA 10
#define L_MID_COXA    4
#define L_MID_FEMUR   5
#define L_MID_TIBIA   6
#define L_REAR_COXA   0
#define L_REAR_FEMUR  1
#define L_REAR_TIBIA  2

// === POZICE - ÚHLY ===
#define STAND_COXA  90
#define STAND_FEMUR 45
#define STAND_TIBIA 125

#define SIT_COXA  90
#define SIT_FEMUR 95
#define SIT_TIBIA 140

#define EXTEND_FEMUR 20
#define EXTEND_TIBIA 90

// === NOVÁ STRUKTURA DAT ===
typedef struct {
  int joyX;
  int joyY;
  int speedPercent;
  int heightPercent;
  bool emergency;
  bool standMode;
  uint8_t mode;
  bool joyPressed;
} ControlData;

ControlData controlData;
bool dataReceived = false;
bool isStanding = true;
bool wasEmergency = false;

// === STAV NOHOU ===
enum LegExtended {
  NONE,
  FRONT_BOTH,
  REAR_BOTH,
  MID_RIGHT,
  MID_LEFT
};
LegExtended currentExtended = NONE;

// === ESP-NOW CALLBACK ===
void OnDataRecv(const esp_now_recv_info *info, const uint8_t *incomingData, int len) {
  memcpy(&controlData, incomingData, sizeof(controlData));
  dataReceived = true;
}

// === NASTAVENÍ SERVA ===
void setServo(bool isRight, int channel, int angle) {
  angle = constrain(angle, 0, 180);
  int pulse = map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
  
  if (isRight) {
    pwmRight.setPWM(channel, 0, pulse);
  } else {
    pwmLeft.setPWM(channel, 0, pulse);
  }
}

// === NASTAVENÍ CELÉ NOHY ===
void setLeg(bool isRight, int legIndex, int coxa, int femur, int tibia) {
  int coxaCh, femurCh, tibiaCh;
  
  if (isRight) {
    switch(legIndex) {
      case 0: coxaCh = R_FRONT_COXA; femurCh = R_FRONT_FEMUR; tibiaCh = R_FRONT_TIBIA; break;
      case 1: coxaCh = R_MID_COXA; femurCh = R_MID_FEMUR; tibiaCh = R_MID_TIBIA; break;
      case 2: coxaCh = R_REAR_COXA; femurCh = R_REAR_FEMUR; tibiaCh = R_REAR_TIBIA; break;
    }
  } else {
    switch(legIndex) {
      case 0: coxaCh = L_FRONT_COXA; femurCh = L_FRONT_FEMUR; tibiaCh = L_FRONT_TIBIA; break;
      case 1: coxaCh = L_MID_COXA; femurCh = L_MID_FEMUR; tibiaCh = L_MID_TIBIA; break;
      case 2: coxaCh = L_REAR_COXA; femurCh = L_REAR_FEMUR; tibiaCh = L_REAR_TIBIA; break;
    }
  }
  
  setServo(isRight, coxaCh, coxa);
  setServo(isRight, femurCh, femur);
  setServo(isRight, tibiaCh, tibia);
}

// === VŠECHNY NOHY NEUTRÁLNÍ ===
void allLegsNeutral() {
  for (int i = 0; i < 3; i++) {
    setLeg(true, i, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
    setLeg(false, i, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  }
  currentExtended = NONE;
}

// === NATAŽENÍ PŘEDNÍCH NOHOU ===
void extendFrontLegs() {
  if (currentExtended == FRONT_BOTH) return;
  Serial.println("↑ Přední nohy dopředu");
  
  setLeg(true, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(true, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  delay(100);
  
  setLeg(true, 0, 120, EXTEND_FEMUR, EXTEND_TIBIA);
  setLeg(false, 0, 60, EXTEND_FEMUR, EXTEND_TIBIA);
  currentExtended = FRONT_BOTH;
}

// === NATAŽENÍ ZADNÍCH NOHOU ===
void extendRearLegs() {
  if (currentExtended == REAR_BOTH) return;
  Serial.println("↓ Zadní nohy dozadu");
  
  setLeg(true, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(true, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  delay(100);
  
  setLeg(true, 2, 60, EXTEND_FEMUR, EXTEND_TIBIA);
  setLeg(false, 2, 120, EXTEND_FEMUR, EXTEND_TIBIA);
  currentExtended = REAR_BOTH;
}

// === NATAŽENÍ PRAVÉ STŘEDNÍ ===
void extendRightMid() {
  if (currentExtended == MID_RIGHT) return;
  Serial.println("→ Pravá střední");
  
  setLeg(true, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(true, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  delay(100);
  
  setLeg(true, 1, STAND_COXA, EXTEND_FEMUR, EXTEND_TIBIA);
  currentExtended = MID_RIGHT;
}

// === NATAŽENÍ LEVÉ STŘEDNÍ ===
void extendLeftMid() {
  if (currentExtended == MID_LEFT) return;
  Serial.println("← Levá střední");
  
  setLeg(true, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(true, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(false, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setLeg(true, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  delay(100);
  
  setLeg(false, 1, STAND_COXA, EXTEND_FEMUR, EXTEND_TIBIA);
  currentExtended = MID_LEFT;
}

// === PLYNULÝ PŘECHOD ===
void smoothTransition(int startCoxa, int startFemur, int startTibia,
                       int endCoxa, int endFemur, int endTibia,
                       int steps, int delayMs) {
  for (int step = 0; step <= steps; step++) {
    float t = (float)step / (float)steps;
    
    int currentCoxa = startCoxa + (endCoxa - startCoxa) * t;
    int currentFemur = startFemur + (endFemur - startFemur) * t;
    int currentTibia = startTibia + (endTibia - startTibia) * t;
    
    for (int i = 0; i < 3; i++) {
      setLeg(true, i, currentCoxa, currentFemur, currentTibia);
      setLeg(false, i, currentCoxa, currentFemur, currentTibia);
    }
    delay(delayMs);
  }
}

void standUp() {
  Serial.println("\n🟢 POSTAVENÍ");
  smoothTransition(SIT_COXA, SIT_FEMUR, SIT_TIBIA,
                   STAND_COXA, STAND_FEMUR, STAND_TIBIA,
                   20, 30);
  currentExtended = NONE;
}

void sitDown() {
  Serial.println("\n🔵 POSAZENÍ");
  smoothTransition(STAND_COXA, STAND_FEMUR, STAND_TIBIA,
                   SIT_COXA, SIT_FEMUR, SIT_TIBIA,
                   20, 30);
  currentExtended = NONE;
}

// === SETUP ===
void setup() {
  Serial.begin(115200);
  Serial.println("\n╔═══════════════════════════════╗");
  Serial.println("║  HEXAPOD ROBOT v2.0          ║");
  Serial.println("╚═══════════════════════════════╝\n");
  
  Wire.begin();
  
  pwmRight.begin();
  pwmRight.setPWMFreq(SERVO_FREQ);
  pwmLeft.begin();
  pwmLeft.setPWMFreq(SERVO_FREQ);
  delay(100);
  
  Serial.println("✅ PCA9685 inicializovány");
  
  WiFi.mode(WIFI_STA);
  Serial.print("📡 MAC: ");
  Serial.println(WiFi.macAddress());
  
  if (esp_now_init() != ESP_OK) {
    Serial.println("❌ ESP-NOW chyba!");
    return;
  }
  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("✅ ESP-NOW připraven\n");
  
  // Začni v sed pozici
  for (int i = 0; i < 3; i++) {
    setLeg(true, i, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
    setLeg(false, i, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
  }
  delay(1000);
  
  standUp();
  Serial.println("✅ Robot připraven!\n");
}

// === MAIN LOOP ===
void loop() {
  if (dataReceived) {
    dataReceived = false;
    
    // === EMERGENCY STOP ===
    if (controlData.emergency) {
      if (!wasEmergency) {
        Serial.println("🚨 EMERGENCY - ZAMRZNUTÍ!");
        wasEmergency = true;
      }
      return;  // Nezpracovávej nic dalšího
    }
    
    if (wasEmergency) {
      Serial.println("✅ Emergency vypnuto - obnovuji ovládání");
      wasEmergency = false;
      allLegsNeutral();
    }
    
    // === STOJ/SED ===
    if (controlData.standMode != isStanding) {
      isStanding = controlData.standMode;
      
      if (isStanding) {
        standUp();
      } else {
        sitDown();
      }
    }
    
    // === NEUTRÁLNÍ POZICE (stisk joysticku) ===
    if (controlData.joyPressed) {
      Serial.println("🎯 Neutrální pozice");
      allLegsNeutral();
    }
    
    // === OVLÁDÁNÍ NOHOU (jen když stojí) ===
    if (isStanding && !controlData.joyPressed) {
      int joyY = controlData.joyY;
      int joyX = controlData.joyX;
      
      // Invertuj osy (ovladač posílá -100=nahoru, ale chceme +100=nahoru)
      joyY = -joyY;
      joyX = -joyX;
      
      if (abs(joyY) > 50) {
        if (joyY > 50) {
          extendFrontLegs();  // Nahoru = přední
        } else {
          extendRearLegs();   // Dolů = zadní
        }
      }
      else if (abs(joyX) > 50) {
        if (joyX > 50) {
          extendRightMid();   // Vpravo = pravá střední
        } else {
          extendLeftMid();    // Vlevo = levá střední
        }
      }
      else {
        // Joystick ve středu = neutrální
        if (currentExtended != NONE) {
          allLegsNeutral();
        }
      }
    }
    
    // Debug info
    static unsigned long lastDebug = 0;
    if (millis() - lastDebug > 1000) {
      Serial.printf("📊 Rychlost:%d%% Výška:%d%% Režim:%d\n", 
                    controlData.speedPercent, 
                    controlData.heightPercent,
                    controlData.mode);
      lastDebug = millis();
    }
  }
  
  delay(20);
}