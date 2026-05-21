/*
 * HEXAPOD - TESTOVÁNÍ JEDNOTLIVÝCH NOHOU
 * Joysticky ovládají vytažení jednotlivých nohou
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
// STOJ - neutrální pozice
#define STAND_COXA  90
#define STAND_FEMUR 45
#define STAND_TIBIA 125

// SED - transport
#define SIT_COXA  90
#define SIT_FEMUR 95
#define SIT_TIBIA 140

// NATAŽENÁ NOHA - dopředu/dozadu/stranou
#define EXTEND_FEMUR 20   // Výš = menší úhel
#define EXTEND_TIBIA 90   // Natažená

// === ESP-NOW ===
typedef struct {
  int joyY;    // Levý joystick Y (invertováno: -100=nahoru, +100=dolů)
  int joyX;    // Pravý joystick X (invertováno: -100=doleva, +100=doprava)
  bool btnStand;
  bool btnRight;
} ControlData;

ControlData controlData;
bool dataReceived = false;
bool isStanding = true;

// Stav nohou - která je aktuálně natažená
enum LegExtended {
  NONE,
  FRONT_BOTH,   // Obě přední
  REAR_BOTH,    // Obě zadní
  MID_RIGHT,    // Pravá střední
  MID_LEFT      // Levá střední
};

LegExtended currentExtended = NONE;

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

// === VŠECHNY NOHY DO NEUTRÁLNÍ POZICE ===
void allLegsNeutral() {
  for (int i = 0; i < 3; i++) {
    setLeg(true, i, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
    setLeg(false, i, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  }
  currentExtended = NONE;
}

// === NATAŽENÍ PŘEDNÍCH NOHOU DOPŘEDU ===
void extendFrontLegs() {
  if (currentExtended == FRONT_BOTH) return; // Už natažené
  
  Serial.println("Natahuju přední nohy dopředu...");
  
  // Vrať ostatní do neutrální
  setLeg(true, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PM
  setLeg(false, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LM
  setLeg(true, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PZ
  setLeg(false, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LZ
  
  delay(100);
  
  // Nataž přední (coxa dopředu = více než 90°)
  setLeg(true, 0, 120, EXTEND_FEMUR, EXTEND_TIBIA);   // PP
  setLeg(false, 0, 60, EXTEND_FEMUR, EXTEND_TIBIA);   // LP (zrcadlově)
  
  currentExtended = FRONT_BOTH;
}

// === NATAŽENÍ ZADNÍCH NOHOU DOZADU ===
void extendRearLegs() {
  if (currentExtended == REAR_BOTH) return;
  
  Serial.println("Natahuju zadní nohy dozadu...");
  
  // Vrať ostatní do neutrální
  setLeg(true, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PP
  setLeg(false, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LP
  setLeg(true, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PM
  setLeg(false, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LM
  
  delay(100);
  
  // Nataž zadní (coxa dozadu = méně než 90°)
  setLeg(true, 2, 60, EXTEND_FEMUR, EXTEND_TIBIA);    // PZ
  setLeg(false, 2, 120, EXTEND_FEMUR, EXTEND_TIBIA);  // LZ (zrcadlově)
  
  currentExtended = REAR_BOTH;
}

// === NATAŽENÍ PRAVÉ STŘEDNÍ NOHY ===
void extendRightMid() {
  if (currentExtended == MID_RIGHT) return;
  
  Serial.println("Natahuju pravou střední nohu...");
  
  // Vrať ostatní do neutrální
  setLeg(true, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PP
  setLeg(false, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LP
  setLeg(true, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PZ
  setLeg(false, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LZ
  setLeg(false, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LM
  
  delay(100);
  
  // Nataž pravou střední (coxa zůstane 90°, jen zdvihni)
  setLeg(true, 1, STAND_COXA, EXTEND_FEMUR, EXTEND_TIBIA);  // PM
  
  currentExtended = MID_RIGHT;
}

// === NATAŽENÍ LEVÉ STŘEDNÍ NOHY ===
void extendLeftMid() {
  if (currentExtended == MID_LEFT) return;
  
  Serial.println("Natahuju levou střední nohu...");
  
  // Vrať ostatní do neutrální
  setLeg(true, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PP
  setLeg(false, 0, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LP
  setLeg(true, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PZ
  setLeg(false, 2, STAND_COXA, STAND_FEMUR, STAND_TIBIA); // LZ
  setLeg(true, 1, STAND_COXA, STAND_FEMUR, STAND_TIBIA);  // PM
  
  delay(100);
  
  // Nataž levou střední (coxa zůstane 90°, jen zdvihni)
  setLeg(false, 1, STAND_COXA, EXTEND_FEMUR, EXTEND_TIBIA);  // LM
  
  currentExtended = MID_LEFT;
}

// === PLYNULÝ PŘECHOD SED/STOJ ===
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
  Serial.println("\n=== POSTAVENÍ ROBOTA ===");
  smoothTransition(SIT_COXA, SIT_FEMUR, SIT_TIBIA,
                   STAND_COXA, STAND_FEMUR, STAND_TIBIA,
                   20, 30);
  currentExtended = NONE;
  Serial.println("Robot postaven!\n");
}

void sitDown() {
  Serial.println("\n=== POSAZENÍ ROBOTA ===");
  smoothTransition(STAND_COXA, STAND_FEMUR, STAND_TIBIA,
                   SIT_COXA, SIT_FEMUR, SIT_TIBIA,
                   20, 30);
  currentExtended = NONE;
  Serial.println("Robot sedí!\n");
}

// === SETUP ===
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== HEXAPOD - TEST NOHOU ===");
  
  Wire.begin();
  
  pwmRight.begin();
  pwmRight.setPWMFreq(SERVO_FREQ);
  pwmLeft.begin();
  pwmLeft.setPWMFreq(SERVO_FREQ);
  
  delay(100);
  Serial.println("PCA9685 OK");
  
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("Chyba ESP-NOW!");
    return;
  }
  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("ESP-NOW OK");
  
  Serial.println("\nOvládání:");
  Serial.println("- Levé tlačítko: Postav/Posaď");
  Serial.println("- Levý joy NAHORU: Nataž přední nohy");
  Serial.println("- Levý joy DOLŮ: Nataž zadní nohy");
  Serial.println("- Pravý joy VPRAVO: Nataž pravou střední");
  Serial.println("- Pravý joy VLEVO: Nataž levou střední");
  Serial.println("- Střed: Všechny nohy neutrální\n");
  
  // Začni v sed pozici
  for (int i = 0; i < 3; i++) {
    setLeg(true, i, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
    setLeg(false, i, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
  }
  delay(1000);
  
  standUp();
  Serial.println("Robot připraven!");
}

// === MAIN LOOP ===
void loop() {
  if (dataReceived) {
    dataReceived = false;
    
    // Kontrola tlačítka sed/stoj
    if (controlData.btnStand != isStanding) {
      isStanding = controlData.btnStand;
      
      if (isStanding) {
        standUp();
      } else {
        sitDown();
      }
    }
    
    // Ovládání nohou jen když stojí
    if (isStanding) {
      // Invertované osy
      int moveY = -controlData.joyY;  // Levý joystick Y
      int moveX = -controlData.joyX;  // Pravý joystick X
      
      // DEBUG - vypiš hodnoty
      if (abs(moveY) > 20 || abs(moveX) > 20) {
        Serial.printf("JoyY=%d JoyX=%d\n", moveY, moveX);
      }
      
      // Priorita: nejdřív kontroluj levý joystick Y (přední/zadní)
      if (abs(moveY) > 50) {
        if (moveY > 50) {
          // Nahoru = přední nohy
          extendFrontLegs();
        }
        else if (moveY < -50) {
          // Dolů = zadní nohy
          extendRearLegs();
        }
      }
      // Pak kontroluj pravý joystick X (střední nohy) - ALE JEN KDYŽ moveY je malé
      else if (abs(moveX) > 50) {
        if (moveX > 50) {
          // Vpravo = pravá střední
          extendRightMid();
        }
        else if (moveX < -50) {
          // Vlevo = levá střední
          extendLeftMid();
        }
      }
      else {
        // Joysticky ve středu = všechny nohy neutrální
        if (currentExtended != NONE) {
          Serial.println("Všechny nohy do neutrální pozice");
          allLegsNeutral();
        }
      }
    }
  }
  
  delay(20);
}