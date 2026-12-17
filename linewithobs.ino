
#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>

// ===============================
// WIFI SETTINGS
// ===============================
const char* ssid = "dinorobot";
const char* password = "12345678";

WebServer server(80);

bool robotRunning = true;

// ===============================
// IR SENSOR PINS
// ===============================
#define LEFT_IR 34
#define RIGHT_IR 35

// ===============================
// ULTRASONIC SENSOR PINS
// ===============================
#define TRIG_PIN 5
#define ECHO_PIN 18

// ===============================
// SERVO MOTOR
// ===============================
#define SERVO_PIN 19

Servo scanner;

// ===============================
// L298N MOTOR DRIVER PINS
// ===============================
#define IN1 26
#define IN2 27
#define IN3 14
#define IN4 12

#define ENA 25
#define ENB 13

// ===============================
// SETTINGS
// ===============================
#define BLACK LOW

int motorSpeed = 150;
int turnSpeed = 150;
int obstacleDistance = 15;

int leftDistance;
int rightDistance;

// ===============================
// MOTOR CONTROL
// ===============================

void moveForward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);

  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);

  analogWrite(ENA, motorSpeed);
  analogWrite(ENB, motorSpeed);
}

void moveBackward() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);

  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);

  analogWrite(ENA, motorSpeed);
  analogWrite(ENB, motorSpeed);
}

void turnLeft() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);

  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);

  analogWrite(ENA, turnSpeed);
  analogWrite(ENB, turnSpeed);
}

void turnRight() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);

  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);

  analogWrite(ENA, turnSpeed);
  analogWrite(ENB, turnSpeed);
}

void stopMotors() {
  analogWrite(ENA, 0);
  analogWrite(ENB, 0);

  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
}

// ===============================
// WEB CONTROL PAGE
// ===============================

void handleRoot() {

  String webpage = R"rawliteral(
  <!DOCTYPE html>
  <html>
  <head>
    <meta name="viewport" content="width=device-width, initial-scale=1">

    <title>DinoRobot Control</title>

    <style>
      body {
        background: #172B22;
        color: white;
        font-family: Arial;
        text-align: center;
        padding: 20px;
      }

      h1 {
        margin-top: 35px;
        font-size: 35px;
      }

      .status {
        font-size: 20px;
        margin: 30px;
        padding: 15px;
        background: #263F32;
        border-radius: 12px;
      }

      button {
        width: 85%;
        max-width: 300px;
        padding: 22px;
        margin: 15px;
        border: none;
        border-radius: 15px;
        font-size: 25px;
        font-weight: bold;
        color: white;
        cursor: pointer;
      }

      .play {
        background: #16834A;
      }

      .pause {
        background: #C43D3D;
      }

      button:active {
        transform: scale(0.96);
      }

      p {
        color: #B8DCC5;
      }
    </style>
  </head>

  <body>

    <h1>DINOROBOT</h1>
    <p>ESP32 Wi-Fi Controller</p>

    <div class="status">
      STATUS: <span id="status">Loading...</span>
    </div>

    <button class="play" onclick="controlRobot('play')">
      PLAY
    </button>

    <br>

    <button class="pause" onclick="controlRobot('pause')">
      PAUSE
    </button>

    <p>Line Following + Obstacle Avoidance</p>

    <script>

      function controlRobot(action) {

        fetch('/' + action)
          .then(response => response.text())
          .then(data => {
            updateStatus();
          })
          .catch(error => {
            document.getElementById('status').innerHTML =
              'Connection Error';
          });

      }

      function updateStatus() {

        fetch('/status')
          .then(response => response.text())
          .then(data => {
            document.getElementById('status').innerHTML = data;
          })
          .catch(error => {
            document.getElementById('status').innerHTML =
              'Connection Error';
          });

      }

      setInterval(updateStatus, 1000);
      updateStatus();

    </script>

  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", webpage);
}

// ===============================
// PLAY AND PAUSE FUNCTIONS
// ===============================

void handlePlay() {

  robotRunning = true;

  Serial.println("ROBOT RESUMED!");

  server.send(200, "text/plain", "Robot Running");
}

void handlePause() {

  robotRunning = false;

  stopMotors();

  Serial.println("ROBOT PAUSED!");

  server.send(200, "text/plain", "Robot Paused");
}

void handleStatus() {

  if (robotRunning) {
    server.send(200, "text/plain", "RUNNING");
  } else {
    server.send(200, "text/plain", "PAUSED");
  }
}

// ===============================
// RESPONSIVE DELAY
// CHECK WIFI DURING MOVEMENT
// ===============================

bool waitWithWeb(unsigned long duration) {

  unsigned long startTime = millis();

  while (millis() - startTime < duration) {

    server.handleClient();

    if (!robotRunning) {
      stopMotors();
      return false;
    }

    delay(5);
  }

  return true;
}

// ===============================
// ULTRASONIC DISTANCE
// ===============================

int getDistance() {

  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);

  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duration == 0) {
    return -1;
  }

  return (int)(duration * 0.0343 / 2);
}

// ===============================
// SERVO SCANNING
// ===============================

int scanDirection(int angle) {

  scanner.write(angle);

  if (!waitWithWeb(500)) {
    return -1;
  }

  return getDistance();
}

// ===============================
// OBSTACLE AVOIDANCE
// ===============================

void avoidObstacle() {

  stopMotors();

  if (!waitWithWeb(300)) return;

  Serial.println("Scanning surroundings...");

  // Scan left
  leftDistance = scanDirection(150);

  if (!robotRunning) return;

  Serial.print("Left: ");
  Serial.println(leftDistance);

  // Scan right
  rightDistance = scanDirection(30);

  if (!robotRunning) return;

  Serial.print("Right: ");
  Serial.println(rightDistance);

  // Return to center
  scanner.write(90);

  if (!waitWithWeb(300)) return;

  // Reverse slightly
  moveBackward();

  if (!waitWithWeb(350)) return;

  stopMotors();

  if (!waitWithWeb(200)) return;

  // Invalid readings are unavailable
  if (leftDistance < 0) leftDistance = 0;
  if (rightDistance < 0) rightDistance = 0;

  // Choose clearer direction
  if (leftDistance > rightDistance &&
      leftDistance > obstacleDistance) {

    Serial.println("Turning LEFT");

    turnLeft();

    if (!waitWithWeb(550)) return;

  }

  else if (rightDistance > obstacleDistance) {

    Serial.println("Turning RIGHT");

    turnRight();

    if (!waitWithWeb(550)) return;

  }

  else {

    Serial.println("No clear direction!");

    stopMotors();
    return;
  }

  stopMotors();

  if (!waitWithWeb(200)) return;

  scanner.write(90);
}

// ===============================
// SETUP
// ===============================

void setup() {

  Serial.begin(115200);

  pinMode(LEFT_IR, INPUT);
  pinMode(RIGHT_IR, INPUT);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  pinMode(ENA, OUTPUT);
  pinMode(ENB, OUTPUT);

  // Initialize servo
  scanner.setPeriodHertz(50);
  scanner.attach(SERVO_PIN, 500, 2400);
  scanner.write(90);

  stopMotors();

  // ===============================
  // START WIFI ACCESS POINT
  // ===============================

  WiFi.mode(WIFI_AP);

  WiFi.softAP(ssid, password);

  Serial.println("==========================");
  Serial.println("DINO ROBOT WIFI STARTED!");
  Serial.print("WiFi Name: ");
  Serial.println(ssid);

  Serial.print("IP Address: ");
  Serial.println(WiFi.softAPIP());

  Serial.println("==========================");

  // ===============================
  // WEB SERVER ROUTES
  // ===============================

  server.on("/", handleRoot);

  server.on("/play", handlePlay);

  server.on("/pause", handlePause);

  server.on("/status", handleStatus);

  server.begin();

  Serial.println("WEB SERVER READY!");

  Serial.println("Connect to dinorobot");
  Serial.println("Open: http://192.168.4.1");

  delay(1000);
}

// ===============================
// MAIN PROGRAM
// ===============================

void loop() {

  // Always handle web requests
  server.handleClient();

  // If paused, keep motors stopped
  if (!robotRunning) {

    stopMotors();

    delay(10);
    return;
  }

  // ===============================
  // CHECK FRONT DISTANCE
  // ===============================

  scanner.write(90);

  if (!waitWithWeb(150)) return;

  int distance = getDistance();

  Serial.print("Front Distance: ");
  Serial.println(distance);

  // ===============================
  // OBSTACLE DETECTION
  // ===============================

  if (distance > 0 &&
      distance <= obstacleDistance) {

    Serial.println("OBSTACLE DETECTED!");

    avoidObstacle();

    return;
  }

  if (!robotRunning) return;

  // ===============================
  // READ IR SENSORS
  // ===============================

  int leftSensor = digitalRead(LEFT_IR);
  int rightSensor = digitalRead(RIGHT_IR);

  Serial.print("Left IR: ");
  Serial.print(leftSensor);

  Serial.print(" | Right IR: ");
  Serial.println(rightSensor);

  // ===============================
  // LINE FOLLOWING
  // ===============================

  if (leftSensor == BLACK &&
      rightSensor == BLACK) {

    moveForward();
  }

  else if (leftSensor == BLACK &&
           rightSensor != BLACK) {

    turnLeft();
  }

  else if (leftSensor != BLACK &&
           rightSensor == BLACK) {

    turnRight();
  }

  else {

    stopMotors();
  }

  delay(10);
}
