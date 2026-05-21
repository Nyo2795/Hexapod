// ============================================================
//  HEXAPOD – OVLADAČ (vysílač)
//  ESP32 + joystick + slidery + tlačítka + ESP-NOW
//  Autor: maturitní projekt
// ============================================================

#include <esp_now.h>
#include <WiFi.h>

// ─── MAC adresa robota ───────────────────────────────────────
uint8_t robotMAC[] = {0x3C, 0x8A, 0x1F, 0xAE, 0x30, 0xF8};

// ─── Piny ovladače ──────────────────────────────────────────
const uint8_t PIN_JOY_X    = 36;
const uint8_t PIN_JOY_Y    = 39;
const uint8_t PIN_SPEED    = 34;
const uint8_t PIN_HEIGHT   = 35;
const uint8_t PIN_ESTOP    = 25;
const uint8_t PIN_STAND    = 26;
const uint8_t PIN_MODE     = 27;

// ─── Datová struktura ESP-NOW ────────────────────────────────
typedef struct {
  int16_t joyX;
  int16_t joyY;
  uint8_t speed;
  uint8_t height;
  bool    btnStop;
  bool    btnStand;
  bool    btnMode;
} ControlData;

ControlData txData;
esp_now_peer_info_t peerInfo;

// ─── ESP-NOW send callback ───────────────────────────────────
void onDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) { }

// ─── Debounce – stav každého tlačítka zvlášť ─────────────────
// Arduino IDE má problém s forward-deklarací funkcí přijímajících struct&
// Proto každé tlačítko má vlastní statické proměnné

bool readEStop() {
  static bool state = false, lastRaw = false;
  static uint32_t lastT = 0;
  bool raw = (digitalRead(PIN_ESTOP) == LOW);
  if (raw != lastRaw) { lastT = millis(); lastRaw = raw; }
  if (millis() - lastT > 50) state = raw;
  return state;
}

bool readStand() {
  static bool state = false, lastRaw = false;
  static uint32_t lastT = 0;
  bool raw = (digitalRead(PIN_STAND) == LOW);
  if (raw != lastRaw) { lastT = millis(); lastRaw = raw; }
  if (millis() - lastT > 50) state = raw;
  return state;
}

bool readMode() {
  static bool state = false, lastRaw = false;
  static uint32_t lastT = 0;
  bool raw = (digitalRead(PIN_MODE) == LOW);
  if (raw != lastRaw) { lastT = millis(); lastRaw = raw; }
  if (millis() - lastT > 50) state = raw;
  return state;
}

// ─── Klouzavý průměr pro analogové vstupy ───────────────────
const uint8_t AVG_N = 8;

uint16_t smoothRead(uint8_t pin, uint16_t *buf, uint8_t &idx) {
  buf[idx] = analogRead(pin);
  idx = (idx + 1) % AVG_N;
  uint32_t s = 0;
  for (uint8_t i = 0; i < AVG_N; i++) s += buf[i];
  return (uint16_t)(s / AVG_N);
}

uint16_t bufJoyX[AVG_N]; uint8_t idxJoyX = 0;
uint16_t bufJoyY[AVG_N]; uint8_t idxJoyY = 0;
uint16_t bufSpeed[AVG_N]; uint8_t idxSpeed = 0;
uint16_t bufHeight[AVG_N]; uint8_t idxHeight = 0;

// ─── Setup ──────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  // Inicializace bufferů na střed (2048)
  for (uint8_t i = 0; i < AVG_N; i++) {
    bufJoyX[i] = bufJoyY[i] = 2048;
    bufSpeed[i] = bufHeight[i] = 2048;
  }

  pinMode(PIN_ESTOP, INPUT_PULLUP);
  pinMode(PIN_STAND, INPUT_PULLUP);
  pinMode(PIN_MODE,  INPUT_PULLUP);

  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed!");
    while (true) delay(1000);
  }

  esp_now_register_send_cb(onDataSent);

  memcpy(peerInfo.peer_addr, robotMAC, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Failed to add peer!");
    while (true) delay(1000);
  }

  Serial.println("Ovladac pripraven.");
}

// ─── Loop ───────────────────────────────────────────────────
void loop() {
  uint16_t rawX = smoothRead(PIN_JOY_X, bufJoyX,   idxJoyX);
  uint16_t rawY = smoothRead(PIN_JOY_Y, bufJoyY,   idxJoyY);
  uint16_t rawS = smoothRead(PIN_SPEED, bufSpeed,  idxSpeed);
  uint16_t rawH = smoothRead(PIN_HEIGHT,bufHeight, idxHeight);

  // Joystick → -100 až 100 (mrtvá zóna ±152 ADC kolem středu 2048)
  int16_t mX = 0, mY = 0;
  if      (rawX > 2200) mX =  (int16_t)map(rawX, 2200, 4095, 0, 100);
  else if (rawX < 1896) mX = -(int16_t)map(rawX, 0, 1896, 100, 0);
  if      (rawY > 2200) mY =  (int16_t)map(rawY, 2200, 4095, 0, 100);
  else if (rawY < 1896) mY = -(int16_t)map(rawY, 0, 1896, 100, 0);

  txData.joyX   = constrain(mX, -100, 100);
  txData.joyY   = constrain(mY, -100, 100);
  txData.speed  = (uint8_t)map(rawS, 0, 4095, 0, 100);
  txData.height = (uint8_t)map(rawH, 0, 4095, 0, 100);

  txData.btnStop  = readEStop();
  txData.btnStand = readStand();
  txData.btnMode  = readMode();

  esp_now_send(robotMAC, (uint8_t *)&txData, sizeof(txData));

  // Debug (odkomentuj dle potřeby):
  // Serial.printf("X:%4d Y:%4d SPD:%3d HGT:%3d | E:%d S:%d M:%d\n",
  //   txData.joyX, txData.joyY, txData.speed, txData.height,
  //   txData.btnStop, txData.btnStand, txData.btnMode);

  delay(20); // 50 Hz
}