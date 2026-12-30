/*
 * RollerAnalog_Uno.ino
 * CALIBRATED FOR SS49E ANALOG SENSOR
 * Set PLAYER_ID to 1 or 2 before uploading to emit P1,1 or P2,1 over WebSerial.
 */

#define PLAYER_ID 1  // Set to 1 for Player 1, or 2 for Player 2

const int HALL_SENSOR_PIN = A0;
const int MAGNET_THRESHOLD = 650;

// --- STATE ---
bool magnetDetected = false;
unsigned long lastPulseTime_us = 0;

void setup() {
  Serial.begin(115200);
  pinMode(HALL_SENSOR_PIN, INPUT);
  Serial.print("Project: ");
  Serial.print(__FILE__);
  Serial.print(" | Compile: ");
  Serial.print(__DATE__);
  Serial.print(" ");
  Serial.println(__TIME__);
  Serial.print("--- Analog Roller System Active (P");
  Serial.print(PLAYER_ID);
  Serial.println(", 115200 baud) ---");
}

void loop() {
  int analogReading = analogRead(HALL_SENSOR_PIN);

  if (analogReading > MAGNET_THRESHOLD) {
    if (magnetDetected == false) {
      unsigned long currentTime_us = micros();

      // 1ms debounce - prevents 'chatter'
      if (currentTime_us - lastPulseTime_us > 1000) {
        lastPulseTime_us = currentTime_us;

        // Every pulse = One 81mm roller rotation for the selected player
        Serial.print("P");
        Serial.print(PLAYER_ID);
        Serial.println(",1");
      }
      magnetDetected = true;
    }
  } else {
    magnetDetected = false;
  }
}