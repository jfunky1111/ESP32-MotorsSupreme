#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>

const char* ssid = "ESP32_MotorsSupreme";
WebServer server(80);

#define PCA_SERVO_ADDR 0x40
#define PCA_MOTOR_ADDR 0x41
#define SDA_PIN 33
#define SCL_PIN 35

const uint8_t motorIn2Pins[16] = {
  9,  10, 7,  8,  5,  6,  3,  4,
  11, 12, 13, 14, 15, 16, 17, 18
};

int16_t currentMotorSpeed = 2500;
uint16_t currentServoAngle = 90;

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>MotorsSupreme All-Channel Control</title>
  <style>
    body { font-family: Arial, sans-serif; background: #121212; color: #e0e0e0; margin: 0; padding: 20px; }
    h1 { text-align: center; color: #ffffff; margin-bottom: 20px; }
    .container { max-width: 500px; margin: 0 auto; display: flex; flex-direction: column; gap: 20px; }
    .card { background: #1e1e1e; padding: 20px; border-radius: 10px; border: 1px solid #333; }
    .row { display: flex; justify-content: space-between; align-items: center; margin-bottom: 12px; font-size: 18px; }
    input[type=range] { width: 100%; height: 28px; accent-color: #007bff; }
    .presets { display: flex; gap: 10px; margin-top: 15px; }
    button { flex: 1; background: #2c2c2c; color: white; border: 1px solid #444; padding: 12px; border-radius: 6px; cursor: pointer; font-size: 15px; }
    button:active { background: #007bff; }
  </style>
</head>
<body>
  <h1>All-Channel Live Control</h1>
  <div class="container">
    <div class="card">
      <div class="row"><strong>All 16 Motors (J3–J18)</strong><span id="m-val">2500</span></div>
      <input type="range" id="m-in" min="-4095" max="4095" value="2500" oninput="updateAll('m', this.value)">
      <div class="presets">
        <button onclick="setPreset('m', -4095)">Full Rev</button>
        <button onclick="setPreset('m', -2500)">Rev 60%</button>
        <button onclick="setPreset('m', 2500)">Fwd 60%</button>
        <button onclick="setPreset('m', 4095)">Full Fwd</button>
      </div>
    </div>

    <div class="card">
      <div class="row"><strong>All 16 Servos (J19)</strong><span id="s-val">90&deg;</span></div>
      <input type="range" id="s-in" min="0" max="180" value="90" oninput="updateAll('s', this.value)">
      <div class="presets">
        <button onclick="setPreset('s', 0)">0&deg;</button>
        <button onclick="setPreset('s', 45)">45&deg;</button>
        <button onclick="setPreset('s', 90)">90&deg;</button>
        <button onclick="setPreset('s', 135)">135&deg;</button>
        <button onclick="setPreset('s', 180)">180&deg;</button>
      </div>
    </div>
  </div>

  <script>
    let timer;
    function updateAll(type, val) {
      document.getElementById(`${type}-val`).innerText = val + (type === 's' ? '°' : '');
      clearTimeout(timer);
      timer = setTimeout(() => {
        fetch(`/set?type=${type}&val=${val}`);
      }, 30);
    }
    function setPreset(type, val) {
      document.getElementById(`${type}-in`).value = val;
      updateAll(type, val);
    }
  </script>
</body>
</html>
)rawliteral";

void writeReg(uint8_t devAddr, uint8_t regAddr, uint8_t value) {
  Wire.beginTransmission(devAddr);
  Wire.write(regAddr);
  Wire.write(value);
  Wire.endTransmission();
  delay(2);
}

void initPCA9685(uint8_t devAddr) {
  writeReg(devAddr, 0x00, 0x10);
  writeReg(devAddr, 0xFE, 0x79);
  writeReg(devAddr, 0x00, 0x00);
  delay(5);
  writeReg(devAddr, 0x00, 0xA1);
}

void setAllPWM(uint8_t devAddr, uint16_t onTime, uint16_t offTime) {
  Wire.beginTransmission(devAddr);
  Wire.write(0xFA);
  Wire.write((uint8_t)(onTime & 0xFF));
  Wire.write((uint8_t)(onTime >> 8));
  Wire.write((uint8_t)(offTime & 0xFF));
  Wire.write((uint8_t)(offTime >> 8));
  Wire.endTransmission();
  delay(2);
}

void applyAllOutputs() {
  if (currentServoAngle > 180) currentServoAngle = 180;
  uint16_t servoOff = 150 + ((currentServoAngle * 450) / 180);
  setAllPWM(PCA_SERVO_ADDR, 0, servoOff);

  if (currentMotorSpeed > 4095) currentMotorSpeed = 4095;
  if (currentMotorSpeed < -4095) currentMotorSpeed = -4095;

  if (currentMotorSpeed >= 0) {
    for (uint8_t i = 0; i < 16; i++) digitalWrite(motorIn2Pins[i], LOW);
    if (currentMotorSpeed == 4095) {
      setAllPWM(PCA_MOTOR_ADDR, 4096, 0);
    } else {
      setAllPWM(PCA_MOTOR_ADDR, 0, currentMotorSpeed);
    }
  } else {
    for (uint8_t i = 0; i < 16; i++) digitalWrite(motorIn2Pins[i], HIGH);
    uint16_t invSpeed = 4095 + currentMotorSpeed;
    if (invSpeed == 0) {
      setAllPWM(PCA_MOTOR_ADDR, 0, 0);
    } else {
      setAllPWM(PCA_MOTOR_ADDR, 0, invSpeed);
    }
  }
}

void handleRoot() {
  server.send(200, "text/html", index_html);
}

void handleSet() {
  if (server.hasArg("type") && server.hasArg("val")) {
    String type = server.arg("type");
    int val = server.arg("val").toInt();

    if (type == "m") {
      currentMotorSpeed = val;
    } else if (type == "s") {
      currentServoAngle = val;
    }
    applyAllOutputs();
    server.send(200, "text/plain", "OK");
  } else {
    server.send(400, "text/plain", "Missing parameters");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  for (uint8_t i = 0; i < 16; i++) {
    pinMode(motorIn2Pins[i], OUTPUT);
    digitalWrite(motorIn2Pins[i], LOW);
  }

  Wire.begin(SDA_PIN, SCL_PIN, 20000);
  Wire.setTimeOut(100);

  initPCA9685(PCA_SERVO_ADDR);
  initPCA9685(PCA_MOTOR_ADDR);

  applyAllOutputs();

  WiFi.softAP(ssid);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  server.on("/", handleRoot);
  server.on("/set", handleSet);
  server.begin();
}

void loop() {
  server.handleClient();
}
