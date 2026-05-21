// ============================================================
//  HEXAPOD – ROBOT (příjemce)
//  ESP32 + 2x PCA9685 + ESP-NOW
//  Autor: maturitní projekt
// ============================================================

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <esp_now.h>
#include <WiFi.h>

// ─── PCA9685 ────────────────────────────────────────────────
// 0x40 = pravé nohy  R1, R2, R3
// 0x41 = levé nohy   L1, L2, L3
Adafruit_PWMServoDriver pwmR = Adafruit_PWMServoDriver(0x40); // pravé
Adafruit_PWMServoDriver pwmL = Adafruit_PWMServoDriver(0x41); // levé

// ─── Servo limity ───────────────────────────────────────────
#define SERVO_FREQ   50
#define SERVO_MIN   150   // ~0°
#define SERVO_MAX   600   // ~180°

// ─── RGB LED ────────────────────────────────────────────────
#define LED_R  14
#define LED_G  12
#define LED_B  13

// ─── Kanály PCA9685 pro každou nohu ─────────────────────────
// Každá noha: { coxa, femur, tibia }
// PCA9685 0x40 – pravé nohy
const uint8_t R1_CH[3] = {0, 1, 2};
const uint8_t R2_CH[3] = {4, 5, 6};
const uint8_t R3_CH[3] = {7, 8, 9};
// PCA9685 0x41 – levé nohy
const uint8_t L1_CH[3] = {0, 1, 2};
const uint8_t L2_CH[3] = {4, 5, 6};
const uint8_t L3_CH[3] = {7, 8, 9};

// ─── Kalibrační hodnoty (stupně) ────────────────────────────
// { coxa, femur, tibia }
#define STAND_COXA   90
#define STAND_FEMUR  45
#define STAND_TIBIA  125

#define SIT_COXA     90
#define SIT_FEMUR    95
#define SIT_TIBIA    140

// ─── Tripod gait parametry ──────────────────────────────────
// Skupina A: R1, L2, R3  |  Skupina B: L1, R2, L3
#define STEP_HEIGHT     30    // stupně zdvihu femuru při kroku
#define STEP_LENGTH     25    // stupně vychylení coxy při kroku
#define GAIT_DELAY_MIN  30    // ms (max rychlost)
#define GAIT_DELAY_MAX  150   // ms (min rychlost)

// ─── Datová struktura ESP-NOW ────────────────────────────────
typedef struct {
  int16_t joyX;       // -100 až 100 (dopředu/dozadu)
  int16_t joyY;       // -100 až 100 (otočení)
  uint8_t speed;      // 0–100 (slider 1)
  uint8_t height;     // 0–100 (slider 2, jen v body-height módu)
  bool    btnStop;    // emergency stop
  bool    btnStand;   // sed / stoj toggle
  bool    btnMode;    // přepnutí módu
} ControlData;

// ─── Stav robota ────────────────────────────────────────────
ControlData rxData;
volatile bool newData = false;

bool isStanding   = false;
bool isStopped    = false;
bool bodyHeightMode = false;

uint8_t gaitPhase = 0;   // 0 = fáze A, 1 = fáze B

// ─── Pomocné funkce ──────────────────────────────────────────
uint16_t degreesToPwm(uint8_t deg) {
  return map(deg, 0, 180, SERVO_MIN, SERVO_MAX);
}

// Nastaví servo na PCA pravém (R) nebo levém (L) driveru
// side: 'R' nebo 'L'
void setServo(char side, const uint8_t ch[], uint8_t coxaDeg, uint8_t femurDeg, uint8_t tibiaDeg) {
  Adafruit_PWMServoDriver &pwm = (side == 'R') ? pwmR : pwmL;
  pwm.setPWM(ch[0], 0, degreesToPwm(coxaDeg));
  pwm.setPWM(ch[1], 0, degreesToPwm(femurDeg));
  pwm.setPWM(ch[2], 0, degreesToPwm(tibiaDeg));
}

void setLED(uint8_t r, uint8_t g, uint8_t b) {
  analogWrite(LED_R, r);
  analogWrite(LED_G, g);
  analogWrite(LED_B, b);
}

// ─── Pozice: Stoj / Sed ─────────────────────────────────────
void poseStand() {
  setServo('R', R1_CH, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setServo('R', R2_CH, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setServo('R', R3_CH, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setServo('L', L1_CH, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setServo('L', L2_CH, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
  setServo('L', L3_CH, STAND_COXA, STAND_FEMUR, STAND_TIBIA);
}

void poseSit() {
  setServo('R', R1_CH, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
  setServo('R', R2_CH, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
  setServo('R', R3_CH, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
  setServo('L', L1_CH, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
  setServo('L', L2_CH, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
  setServo('L', L3_CH, SIT_COXA, SIT_FEMUR, SIT_TIBIA);
}

// ─── Výška těla (body height mód) ───────────────────────────
// height 0–100 → interpolace mezi SIT a STAND femur/tibia
void poseBodyHeight(uint8_t heightPct) {
  uint8_t femur = map(heightPct, 0, 100, SIT_FEMUR, STAND_FEMUR);
  uint8_t tibia = map(heightPct, 0, 100, SIT_TIBIA, STAND_TIBIA);
  setServo('R', R1_CH, STAND_COXA, femur, tibia);
  setServo('R', R2_CH, STAND_COXA, femur, tibia);
  setServo('R', R3_CH, STAND_COXA, femur, tibia);
  setServo('L', L1_CH, STAND_COXA, femur, tibia);
  setServo('L', L2_CH, STAND_COXA, femur, tibia);
  setServo('L', L3_CH, STAND_COXA, femur, tibia);
}

// ─── Tripod Gait ─────────────────────────────────────────────
// joyX: dopředu(+) / dozadu(-)    joyY: otočení doleva(-) / doprava(+)
// stepDelay: prodleva mezi fázemi v ms
//
// Skupina A: R1, L2, R3  → ve vzduchu ve fázi 0
// Skupina B: L1, R2, L3  → ve vzduchu ve fázi 1
//
// Zjednodušený 2-fázový tripod:
//   Fáze 0: skupina A zvedne nohu, posune vpřed, spustí
//            skupina B posouvá tělo (posune coxa dozadu)
//   Fáze 1: obráceně

void tripodStep(int16_t fwdBias, int16_t turnBias, uint16_t stepDelay) {
  // Vypočítej coxy pro každou stranu
  // Pravé nohy: coxa + fwdBias + turnBias
  // Levé nohy:  coxa + fwdBias - turnBias  (zrcadlené otáčení)
  int16_t coxaR_fwd  = STAND_COXA + fwdBias + turnBias;
  int16_t coxaL_fwd  = STAND_COXA + fwdBias - turnBias;
  int16_t coxaR_back = STAND_COXA - fwdBias - turnBias;
  int16_t coxaL_back = STAND_COXA - fwdBias + turnBias;

  coxaR_fwd  = constrain(coxaR_fwd,  45, 135);
  coxaL_fwd  = constrain(coxaL_fwd,  45, 135);
  coxaR_back = constrain(coxaR_back, 45, 135);
  coxaL_back = constrain(coxaL_back, 45, 135);

  uint8_t liftFemur = STAND_FEMUR - STEP_HEIGHT;
  liftFemur = constrain(liftFemur, 0, 180);

  if (gaitPhase == 0) {
    // Skupina A (R1, L2, R3) jde vpřed – zvednutá noha
    setServo('R', R1_CH, (uint8_t)coxaR_fwd, liftFemur, STAND_TIBIA - 10);
    setServo('L', L2_CH, (uint8_t)coxaL_fwd, liftFemur, STAND_TIBIA - 10);
    setServo('R', R3_CH, (uint8_t)coxaR_fwd, liftFemur, STAND_TIBIA - 10);
    // Skupina B (L1, R2, L3) tlačí tělo – na zemi
    setServo('L', L1_CH, (uint8_t)coxaL_back, STAND_FEMUR, STAND_TIBIA);
    setServo('R', R2_CH, (uint8_t)coxaR_back, STAND_FEMUR, STAND_TIBIA);
    setServo('L', L3_CH, (uint8_t)coxaL_back, STAND_FEMUR, STAND_TIBIA);
  } else {
    // Skupina B (L1, R2, L3) jde vpřed – zvednutá noha
    setServo('L', L1_CH, (uint8_t)coxaL_fwd, liftFemur, STAND_TIBIA - 10);
    setServo('R', R2_CH, (uint8_t)coxaR_fwd, liftFemur, STAND_TIBIA - 10);
    setServo('L', L3_CH, (uint8_t)coxaL_fwd, liftFemur, STAND_TIBIA - 10);
    // Skupina A (R1, L2, R3) tlačí tělo – na zemi
    setServo('R', R1_CH, (uint8_t)coxaR_back, STAND_FEMUR, STAND_TIBIA);
    setServo('L', L2_CH, (uint8_t)coxaL_back, STAND_FEMUR, STAND_TIBIA);
    setServo('R', R3_CH, (uint8_t)coxaR_back, STAND_FEMUR, STAND_TIBIA);
  }

  delay(stepDelay);
  gaitPhase ^= 1;  // přepni fázi
}

// ─── ESP-NOW callback ────────────────────────────────────────
void onDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len == sizeof(ControlData)) {
    memcpy(&rxData, data, sizeof(ControlData));
    newData = true;
  }
}

// ─── Setup ──────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  // RGB LED
  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);
  setLED(255, 0, 0);  // červená = inicializace

  // PCA9685
  Wire.begin(21, 22);
  pwmR.begin(); pwmR.setOscillatorFrequency(27000000); pwmR.setPWMFreq(SERVO_FREQ);
  pwmL.begin(); pwmL.setOscillatorFrequency(27000000); pwmL.setPWMFreq(SERVO_FREQ);
  delay(100);

  poseSit();
  isStanding = false;

  // ESP-NOW
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed!");
    setLED(255, 0, 0);
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onDataRecv);

  setLED(0, 0, 255);  // modrá = čeká na příkazy
  Serial.println("Hexapod ready.");
}

// ─── Loop ───────────────────────────────────────────────────
void loop() {
  if (!newData) return;
  newData = false;

  // ── Emergency stop ──
  if (rxData.btnStop) {
    isStopped = true;
    poseStand();
    setLED(255, 0, 0);  // červená = stop
    return;
  }
  isStopped = false;

  // ── Stoj / Sed toggle ──
  static bool lastBtnStand = false;
  if (rxData.btnStand && !lastBtnStand) {
    isStanding = !isStanding;
    if (isStanding) { poseStand(); setLED(0, 255, 0); }
    else             { poseSit();  setLED(0, 0, 255); }
  }
  lastBtnStand = rxData.btnStand;

  // ── Mode toggle ──
  static bool lastBtnMode = false;
  if (rxData.btnMode && !lastBtnMode) {
    bodyHeightMode = !bodyHeightMode;
    if (bodyHeightMode) setLED(255, 165, 0);  // oranžová = body height mód
    else                setLED(0, 255, 0);
  }
  lastBtnMode = rxData.btnMode;

  if (!isStanding) return;  // robot sedí, nepohybuje se

  // ── Body height mód ──
  if (bodyHeightMode) {
    poseBodyHeight(rxData.height);
    return;
  }

  // ── Chůze ──
  // Mrtvá zóna joysticku ±10
  bool moving = (abs(rxData.joyX) > 10 || abs(rxData.joyY) > 10);

  if (!moving) {
    poseStand();
    return;
  }

  // Přepočet joysticku na kroky
  int16_t fwdBias  = map(rxData.joyX, -100, 100, -STEP_LENGTH, STEP_LENGTH);
  int16_t turnBias = map(rxData.joyY, -100, 100, -STEP_LENGTH, STEP_LENGTH);
  uint16_t stepDelay = map(rxData.speed, 0, 100, GAIT_DELAY_MAX, GAIT_DELAY_MIN);

  tripodStep(fwdBias, turnBias, stepDelay);
  setLED(0, 255, 0);  // zelená = pohyb
}
