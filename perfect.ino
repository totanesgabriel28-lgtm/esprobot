#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>

// =====================================================
// WIFI SETTINGS
// =====================================================

const char* ssid = "dinorobot";
const char* password = "12345678";

WebServer server(80);

bool robotRunning = true;


// =====================================================
// PINS
// =====================================================

#define LEFT_IR 34
#define RIGHT_IR 35
#define BLACK LOW

#define TRIG_PIN 5
#define ECHO_PIN 18

#define SERVO_PIN 19
Servo scanner;

#define IN1 26
#define IN2 27
#define IN3 14
#define IN4 12
#define ENA 25
#define ENB 13


// =====================================================
// ROBOT SETTINGS  (tune these on your robot)
// =====================================================

// Line following speed (slow = accurate)
int motorSpeed = 60;
int turnSpeed = 60;

// Speed used while avoiding an obstacle (a bit higher so the wheels
// do not stall during reverse / pivot)
int avoidSpeed = 110;

// Obstacle is detected at or below this distance (cm)
int obstacleDistance = 15;

// A side must have at least this much free space (cm) to be used
int sideClearance = 25;

// How long to reverse after detecting an obstacle (ms)
int reverseTime = 600;

// Time to pivot about 90 degrees (ms)  <-- calibrate this first
int turn90Time = 400;

// Time to drive sideways away from the line (ms)
int sideStepTime = 900;

// Time to drive forward past the obstacle (ms)
int passTime = 1300;

// Max time to drive back toward the line (ms)
int lineRunTimeout = 4000;

// Max time to spin searching for the line (ms)
int lineSearchTimeout = 5000;


// =====================================================
// VARIABLES
// =====================================================

// PWM actually used by the motor functions
int pwmDrive = 70;
int pwmTurn = 70;

// Last side where the line was seen (used when the line is lost)
bool lastSeenLeft = true;


// =====================================================
// MOTOR CONTROL
// =====================================================

void moveForward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
  analogWrite(ENA, pwmDrive);
  analogWrite(ENB, pwmDrive);
}

void moveBackward() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
  analogWrite(ENA, pwmDrive);
  analogWrite(ENB, pwmDrive);
}

void turnLeft() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
  analogWrite(ENA, pwmTurn);
  analogWrite(ENB, pwmTurn);
}

void turnRight() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
  analogWrite(ENA, pwmTurn);
  analogWrite(ENB, pwmTurn);
}

void stopMotors() {
  analogWrite(ENA, 0);
  analogWrite(ENB, 0);
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
}

void useLineSpeed() {
  pwmDrive = motorSpeed;
  pwmTurn = turnSpeed;
}

void useAvoidSpeed() {
  pwmDrive = avoidSpeed;
  pwmTurn = avoidSpeed;
}


// =====================================================
// WEB CONTROL PAGE
// =====================================================

void handleRoot() {

  String webpage = R"rawliteral(

<!DOCTYPE html>

<html>

<head>

<meta name="viewport"
content="width=device-width, initial-scale=1">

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

STATUS:
<span id="status">Loading...</span>

</div>


<button class="play"
onclick="controlRobot('play')">

PLAY

</button>


<br>


<button class="pause"
onclick="controlRobot('pause')">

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
  server.send(200, "text/plain", robotRunning ? "RUNNING" : "PAUSED");
}


// =====================================================
// RESPONSIVE DELAY (keeps the web page working)
// Returns false if the robot was paused.
// =====================================================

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


// =====================================================
// ULTRASONIC
// =====================================================

// One ping. Returns distance in cm, or -1 if no echo (nothing in range).
int getDistance() {

  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // 12 ms timeout = about 2 meters, keeps the loop fast
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 12000);

  if (duration == 0) {
    return -1;
  }

  return (int)(duration * 0.0343 / 2);
}

// True only if TWO pings in a row see something close
// (ignores random noise so the robot does not stop for nothing).
bool obstacleAhead() {

  int d = getDistance();

  if (d <= 0 || d > obstacleDistance) {
    return false;
  }

  delay(10);

  d = getDistance();

  return (d > 0 && d <= obstacleDistance);
}

// Turn the servo, then return the median of 3 pings.
// "No echo" is treated as FAR (clear), not as blocked.
int scanDirection(int angle) {

  scanner.write(angle);

  if (!waitWithWeb(400)) {
    return 0;
  }

  int r[3];

  for (int i = 0; i < 3; i++) {
    int d = getDistance();
    r[i] = (d < 0) ? 400 : d;
    delay(30);
  }

  // median of three
  if (r[0] > r[1]) { int t = r[0]; r[0] = r[1]; r[1] = t; }
  if (r[1] > r[2]) { int t = r[1]; r[1] = r[2]; r[2] = t; }
  if (r[0] > r[1]) { int t = r[0]; r[0] = r[1]; r[1] = t; }

  return r[1];
}


// =====================================================
// LINE HELPERS
// =====================================================

bool lineFound() {
  return (digitalRead(LEFT_IR) == BLACK ||
          digitalRead(RIGHT_IR) == BLACK);
}

// Spin in place until a black line is seen (or timeout / pause)
bool searchForLine(bool turnLeftDirection) {

  Serial.println("SEARCHING FOR BLACK LINE...");

  unsigned long startTime = millis();

  while (millis() - startTime < (unsigned long)lineSearchTimeout) {

    server.handleClient();

    if (!robotRunning) {
      stopMotors();
      return false;
    }

    if (lineFound()) {
      Serial.println("BLACK LINE FOUND!");
      stopMotors();
      waitWithWeb(100);
      return true;
    }

    if (turnLeftDirection) {
      turnLeft();
    } else {
      turnRight();
    }

    if (!waitWithWeb(40)) {
      return false;
    }
  }

  Serial.println("BLACK LINE NOT FOUND!");
  stopMotors();
  return false;
}


// =====================================================
// AVOIDANCE MOVES
// All return false if aborted (paused, or a new obstacle appeared).
// =====================================================

// Pivot in place for a given time, then stop briefly
bool pivot(bool left, unsigned long duration) {

  if (left) {
    turnLeft();
  } else {
    turnRight();
  }

  if (!waitWithWeb(duration)) {
    return false;
  }

  stopMotors();

  return waitWithWeb(120);
}

// Drive forward for a time, stopping if something gets in front
bool driveForwardChecked(unsigned long duration) {

  unsigned long startTime = millis();
  unsigned long lastPing = 0;

  moveForward();

  while (millis() - startTime < duration) {

    server.handleClient();

    if (!robotRunning) {
      stopMotors();
      return false;
    }

    if (millis() - lastPing >= 60) {
      lastPing = millis();

      if (obstacleAhead()) {
        Serial.println("OBSTACLE WHILE DETOURING!");
        stopMotors();
        return false;
      }
    }

    delay(5);
  }

  stopMotors();
  waitWithWeb(100);

  return true;
}

// Drive forward until a black line is under an IR sensor
bool driveToLine(unsigned long timeout) {

  Serial.println("RUNNING TO BLACK LINE...");

  unsigned long startTime = millis();
  unsigned long lastPing = 0;

  moveForward();

  while (millis() - startTime < timeout) {

    server.handleClient();

    if (!robotRunning) {
      stopMotors();
      return false;
    }

    if (lineFound()) {
      stopMotors();
      Serial.println("BLACK LINE REACHED!");
      waitWithWeb(100);
      return true;
    }

    if (millis() - lastPing >= 60) {
      lastPing = millis();

      if (obstacleAhead()) {
        stopMotors();
        return false;
      }
    }

    delay(2);
  }

  stopMotors();
  return false;
}

// Go around the obstacle on one side and return to the line:
//   1. pivot 90 toward the free side
//   2. drive away from the line
//   3. pivot back to the original direction
//   4. drive forward past the obstacle
//   5. pivot 90 toward the line
//   6. drive until a black line is found
//   7. pivot back to the original direction (line follower takes over)
bool detourAround(bool goLeft) {

  if (!pivot(goLeft, turn90Time)) return false;
  if (!driveForwardChecked(sideStepTime)) return false;

  if (!pivot(!goLeft, turn90Time)) return false;
  if (!driveForwardChecked(passTime)) return false;

  if (!pivot(!goLeft, turn90Time)) return false;
  if (!driveToLine(lineRunTimeout)) return false;

  if (!pivot(goLeft, turn90Time)) return false;

  return true;
}


// =====================================================
// OBSTACLE AVOIDANCE
// =====================================================

void runAvoidance() {

  Serial.println("==========================");
  Serial.println("OBSTACLE DETECTED!");

  // ---- STOP ----
  stopMotors();
  if (!waitWithWeb(200)) return;

  // ---- REVERSE (first, so there is room to turn) ----
  Serial.println("REVERSING...");
  moveBackward();
  if (!waitWithWeb(reverseTime)) return;
  stopMotors();
  if (!waitWithWeb(150)) return;

  // ---- SCAN BOTH SIDES ----
  int leftDistance = scanDirection(150);
  if (!robotRunning) return;

  int rightDistance = scanDirection(30);
  if (!robotRunning) return;

  scanner.write(90);
  if (!waitWithWeb(250)) return;

  Serial.print("LEFT: ");
  Serial.print(leftDistance);
  Serial.print(" cm | RIGHT: ");
  Serial.print(rightDistance);
  Serial.println(" cm");

  // ---- BOTH SIDES BLOCKED: back up more, turn around, follow line back ----
  if (leftDistance < sideClearance && rightDistance < sideClearance) {

    Serial.println("BOTH SIDES BLOCKED! TURNING AROUND");

    moveBackward();
    if (!waitWithWeb(reverseTime)) return;
    stopMotors();

    if (!pivot(true, turn90Time * 2)) return;

    searchForLine(true);
    return;
  }

  // ---- PICK THE CLEARER SIDE AND GO AROUND ----
  bool goLeft = (leftDistance >= rightDistance);

  Serial.println(goLeft ? "DETOUR: LEFT" : "DETOUR: RIGHT");

  if (!detourAround(goLeft)) {
    Serial.println("DETOUR ABORTED");
    return;
  }

  Serial.println("BACK ON LINE");
}

void avoidObstacle() {

  useAvoidSpeed();

  runAvoidance();

  // always restore normal state
  stopMotors();
  scanner.write(90);
  useLineSpeed();

  Serial.println("RETURNING TO LINE FOLLOWING");
  Serial.println("==========================");
}


// =====================================================
// SETUP
// =====================================================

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

  scanner.setPeriodHertz(50);
  scanner.attach(SERVO_PIN, 500, 2400);
  scanner.write(90);

  useLineSpeed();
  stopMotors();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, password);

  Serial.println("==========================");
  Serial.println("DINO ROBOT WIFI STARTED!");
  Serial.print("WiFi Name: ");
  Serial.println(ssid);
  Serial.print("IP Address: ");
  Serial.println(WiFi.softAPIP());
  Serial.println("==========================");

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


// =====================================================
// MAIN LOOP
// =====================================================

void loop() {

  server.handleClient();

  if (!robotRunning) {
    stopMotors();
    delay(10);
    return;
  }

  // ---- OBSTACLE CHECK (every 80 ms so line following stays fast) ----
  static unsigned long lastPing = 0;

  if (millis() - lastPing >= 80) {

    lastPing = millis();

    if (obstacleAhead()) {
      avoidObstacle();
      return;
    }
  }

  // ---- LINE FOLLOWING ----
  int leftSensor = digitalRead(LEFT_IR);
  int rightSensor = digitalRead(RIGHT_IR);

  if (leftSensor == BLACK && rightSensor == BLACK) {

    moveForward();

  } else if (leftSensor == BLACK) {

    lastSeenLeft = true;
    turnLeft();

  } else if (rightSensor == BLACK) {

    lastSeenLeft = false;
    turnRight();

  } else {

    // Line lost: spin toward the side where it was last seen
    stopMotors();

    if (!searchForLine(lastSeenLeft)) {
      if (robotRunning) {
        searchForLine(!lastSeenLeft);
      }
    }
  }

  delay(2);
}
