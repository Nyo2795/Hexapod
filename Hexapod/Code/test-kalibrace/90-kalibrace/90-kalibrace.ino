// Controller.ino
// ESP32 controller: čte 2 joysticky a 2 tlačítka, I2C LCD, posílá ControlPacket přes ESP-NOW.
// Používá analog inputs a mapování do -100..100

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// Joystick pins (uprav podle připojení)
const int LJX = 36; // left joystick X (forward/back)
const int LJY = 39; // left joystick Y (unused)
const int LBTN = 32;

const int RJX = 33; // right joystick X (turn)
const int RJY = 34; // right joystick Y (unused)
const int RBTN = 25;

LiquidCrystal_I2C lcd(0x27, 16, 2); // address typical 0x27 (uprav pokud máš jinou)

// Packet struct (must match receiver)
typedef struct __attribute__((packed)) {
  int8_t forward;
  int8_t turn;
  uint8_t cmdFlags;
  uint8_t seq;
} ControlPacket;

ControlPacket packet;
uint8_t seq = 0;

// target MAC: if known, set here, else controller can broadcast (use peer) - recommended: set hexapod MAC
uint8_t peerMac[6] = {0x3c,0x8a,0x1f,0xae,0x30,0xf8}; // placeholder: broadcast (not ideal)
esp_now_peer_info_t peerInfo;

void onSent(const uint8_t *macAddr, esp_now_send_status_t status) {
  // optional: show status
  // Serial.print("Send status: "); Serial.println(status==ESP_NOW_SEND_SUCCESS?"OK":"ERR");
}

void setup() {
  Serial.begin(115200);
  pinMode(LBTN, INPUT_PULLUP);
  pinMode(RBTN, INPUT_PULLUP);

  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Controller init");

  // WiFi/ESP-NOW
  WiFi.mode(WIFI_STA);
  Serial.print("Controller MAC: ");
  Serial.println(WiFi.macAddress());
  lcd.setCursor(0,1);
  lcd.print(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("Err esp_now_init");
    lcd.setCursor(0,0); lcd.print("ESP-NOW ERR");
    return;
  }
  esp_now_register_send_cb(onSent);

  // If you know hexapod MAC, replace peerMac with it:
  // uint8_t knownMac[6] = {0x24,0x6F,0x28,0x...}; memcpy(peerMac, knownMac, 6);

  memset(&peerInfo, 0, sizeof(peerInfo));
  memcpy(peerInfo.peer_addr, peerMac, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = 0;
  esp_err_t rc = esp_now_add_peer(&peerInfo);
  if (rc != ESP_OK && rc != ESP_ERR_ESPNOW_EXIST) {
    Serial.printf("Add peer err %d\n", rc);
  }

  packet.forward = 0;
  packet.turn = 0;
  packet.cmdFlags = 0;
  packet.seq = seq;
}

int readJoystick(int pin) {
  int v = analogRead(pin); // 0..4095 on many ESP32 ADCs
  return v;
}

int mapJoystickToSigned(int val) {
  // center ~2048; create deadzone
  int centered = val - 2048;
  if (abs(centered) < 250) return 0;
  int out = map(centered, -2048, 2047, -100, 100);
  out = constrain(out, -100, 100);
  return out;
}

bool lastLbtn = HIGH;
bool lastRbtn = HIGH;
uint8_t dispMode = 0;

void loop() {
  int lraw = readJoystick(LJX);
  int rraw = readJoystick(RJX);
  int fwd = mapJoystickToSigned(lraw);
  int trn = mapJoystickToSigned(rraw);

  packet.forward = fwd;
  packet.turn = trn;

  bool lbtn = digitalRead(LBTN) == LOW;
  bool rbtn = digitalRead(RBTN) == LOW;
  if (lbtn && !lastLbtn) { // pressed
    packet.cmdFlags ^= 0x01; // toggle stand
  }
  if (rbtn && !lastRbtn) {
    dispMode++;
    if (dispMode > 2) dispMode = 0;
  }
  lastLbtn = lbtn;
  lastRbtn = rbtn;

  packet.seq = seq++;

  // send packet
  esp_err_t result = esp_now_send(peerMac, (uint8_t *)&packet, sizeof(packet));
  // debug
  // Serial.printf("sent fwd:%d turn:%d flags:%02X res:%d\n", packet.forward, packet.turn, packet.cmdFlags, result);

  // LCD display
  lcd.clear();
  if (dispMode == 0) {
    lcd.setCursor(0,0);
    lcd.print("My MAC:");
    lcd.setCursor(0,1);
    lcd.print(WiFi.macAddress());
  } else {
    lcd.setCursor(0,0);
    if (packet.forward > 0) lcd.print("walking forward");
    else if (packet.forward < 0) lcd.print("walking backward");
    else if (packet.turn > 0) lcd.print("turning left");
    else if (packet.turn < 0) lcd.print("turning right");
    else if (packet.cmdFlags & 0x01) lcd.print("standing");
    else lcd.print("sitting");
    lcd.setCursor(0,1);
    lcd.print("Fp:");
    lcd.print(packet.forward);
    lcd.print(" T:");
    lcd.print(packet.turn);
  }

  delay(80); // adjust send rate
}
