#include <EEPROM.h>
#include <Keyboard.h>

const char* PROJECT_NAME = "Roller_HID_WebSerial_RP2040_Zero";

// --- HARDWARE ---
const int HALL_SENSOR_PIN = 26; // GP26 / ADC0 (3.3V max)

// --- SAVED CONFIG IN FLASH ---
const uint32_t CONFIG_MAGIC   = 0x52424332; // "RBC2" (bumped for new fields)
const uint16_t CONFIG_VERSION = 2;

enum OutputMode : uint8_t {
  MODE_HID    = 0,
  MODE_SERIAL = 1,
  MODE_BOTH   = 2
};

struct Config {
  uint32_t magic;
  uint16_t version;
  uint16_t magnetThreshold;  // 12-bit ADC (0-4095)
  uint32_t debounceUs;       // Chatter guard in microseconds
  uint32_t timeoutStopMs;    // Stop timeout in milliseconds
  uint8_t  stepKey;          // USB HID keycode
  uint8_t  outputMode;       // 0=HID, 1=SERIAL, 2=BOTH
  char     unitId[12];       // Short player/unit tag, e.g. "P1" or "P2"
};

Config cfg;

// --- RUNTIME STATE ---
bool magnetDetected = false;
bool isSpinning     = false;
unsigned long lastPulseTime_us = 0;
unsigned long lastPulseTime_ms = 0;
String cmdBuf;

void applyDefaults() {
  cfg.magic = CONFIG_MAGIC;
  cfg.version = CONFIG_VERSION;
  cfg.magnetThreshold = 2600;
  cfg.debounceUs = 1000;
  cfg.timeoutStopMs = 500;
  cfg.stepKey = KEY_UP_ARROW;
  cfg.outputMode = MODE_HID;
  strncpy(cfg.unitId, "P1", sizeof(cfg.unitId) - 1);
  cfg.unitId[sizeof(cfg.unitId) - 1] = '\0';
}

void loadConfig() {
  EEPROM.begin(sizeof(Config));
  EEPROM.get(0, cfg);
  if (cfg.magic != CONFIG_MAGIC || cfg.version != CONFIG_VERSION) {
    applyDefaults();
    EEPROM.put(0, cfg);
    EEPROM.commit();
  }
  cfg.unitId[sizeof(cfg.unitId) - 1] = '\0';
}

void saveConfig() {
  cfg.magic = CONFIG_MAGIC;
  cfg.version = CONFIG_VERSION;
  EEPROM.put(0, cfg);
  EEPROM.commit();
  Serial.println(F("OK: Config written to flash"));
}

const char* keyName(uint8_t k) {
  if (k == KEY_UP_ARROW) return "UP";
  if (k == 'w') return "W";
  if (k == ' ') return "SPACE";
  return "CUSTOM";
}

const char* modeName(uint8_t m) {
  if (m == MODE_SERIAL) return "SERIAL";
  if (m == MODE_BOTH)   return "BOTH";
  return "HID";
}

void printStatus() {
  Serial.print(F("STATUS: id="));
  Serial.print(cfg.unitId);
  Serial.print(F(" mode="));
  Serial.print(modeName(cfg.outputMode));
  Serial.print(F(" adc="));
  Serial.print(analogRead(HALL_SENSOR_PIN));
  Serial.print(F(" thresh="));
  Serial.print(cfg.magnetThreshold);
  Serial.print(F(" debounce_us="));
  Serial.print(cfg.debounceUs);
  Serial.print(F(" timeout_ms="));
  Serial.print(cfg.timeoutStopMs);
  Serial.print(F(" key="));
  Serial.println(keyName(cfg.stepKey));
}

void printManPage(const String& topic) {
  if (topic.length() == 0) {
    Serial.println(F("ROLLER-HID(1)             User Commands             ROLLER-HID(1)"));
    Serial.println(F("NAME       roller-hid - RP2040-Zero Hall-effect USB/WebSerial bridge"));
    Serial.println(F("USAGE      <COMMAND> [ARG]   (115200 baud, Newline ending)"));
    Serial.println(F("COMMANDS"));
    Serial.println(F("  STATUS              Show live ADC and active config"));
    Serial.println(F("  ID <TEXT>           Set unit/player ID (max 11 chars, e.g. P1, P2)"));
    Serial.println(F("  MODE <HID|SERIAL|BOTH>  Output mode (default HID)"));
    Serial.println(F("  THRESH <0-4095>     Set magnet trigger level (default 2600)"));
    Serial.println(F("  DEBOUNCE <us>       Set chatter guard in us (default 1000)"));
    Serial.println(F("  TIMEOUT <ms>        Set stop release delay in ms (default 500)"));
    Serial.println(F("  KEY <UP|W|SPACE>    Set emitted HID key (default UP)"));
    Serial.println(F("  SAVE                Persist changes to flash"));
    Serial.println(F("  RESET               Restore defaults (then SAVE)"));
    Serial.println(F("  MAN [CMD]           Show this page or details for CMD"));
    return;
  }

  if (topic == "ID") {
    Serial.println(F("ID <TEXT>: Sets the unit tag printed on WebSerial pulses (e.g. P1,1)."));
  } else if (topic == "MODE") {
    Serial.println(F("MODE <HID|SERIAL|BOTH>: HID holds a key; SERIAL emits <ID>,1 per pulse."));
  } else if (topic == "THRESH") {
    Serial.println(F("THRESH <0-4095>: ADC count above which a magnet pass counts."));
  } else if (topic == "DEBOUNCE") {
    Serial.println(F("DEBOUNCE <us>: Minimum microseconds between valid triggers."));
  } else if (topic == "TIMEOUT") {
    Serial.println(F("TIMEOUT <ms>: Idle gap before releasing the held HID key."));
  } else if (topic == "KEY") {
    Serial.println(F("KEY <UP|W|SPACE>: HID key sent while rollers are spinning."));
  } else if (topic == "SAVE") {
    Serial.println(F("SAVE: Writes RAM config to flash. Avoid automating in loops."));
  } else if (topic == "RESET") {
    Serial.println(F("RESET: Loads factory defaults in RAM; run SAVE to keep."));
  } else {
    Serial.println(F("ERR: Unknown MAN topic. Try MAN or MAN MODE."));
  }
}

void releaseActiveKey() {
  if (isSpinning) {
    Keyboard.release(cfg.stepKey);
    isSpinning = false;
  }
}

void handleCommand(String line) {
  line.trim();
  if (line.length() == 0) return;

  String upper = line;
  upper.toUpperCase();

  if (upper == "HELP" || upper == "MAN") {
    printManPage("");
  } else if (upper.startsWith("MAN ")) {
    String topic = upper.substring(4);
    topic.trim();
    printManPage(topic);
  } else if (upper == "STATUS") {
    printStatus();
  } else if (upper == "SAVE") {
    saveConfig();
  } else if (upper == "RESET") {
    releaseActiveKey();
    applyDefaults();
    Serial.println(F("OK: Defaults loaded (run SAVE to persist)"));
  } else if (upper.startsWith("ID ")) {
    String newId = line.substring(3);
    newId.trim();
    if (newId.length() == 0 || newId.length() > 11) {
      Serial.println(F("ERR: ID must be 1..11 chars"));
      return;
    }
    strncpy(cfg.unitId, newId.c_str(), sizeof(cfg.unitId) - 1);
    cfg.unitId[sizeof(cfg.unitId) - 1] = '\0';
    Serial.print(F("OK: id="));
    Serial.println(cfg.unitId);
  } else if (upper.startsWith("MODE ")) {
    String m = upper.substring(5);
    m.trim();
    releaseActiveKey();
    if (m == "HID") cfg.outputMode = MODE_HID;
    else if (m == "SERIAL") cfg.outputMode = MODE_SERIAL;
    else if (m == "BOTH") cfg.outputMode = MODE_BOTH;
    else {
      Serial.println(F("ERR: MODE HID|SERIAL|BOTH"));
      return;
    }
    Serial.print(F("OK: mode="));
    Serial.println(modeName(cfg.outputMode));
  } else if (upper.startsWith("THRESH ")) {
    long v = line.substring(7).toInt();
    if (v >= 0 && v <= 4095) {
      cfg.magnetThreshold = (uint16_t)v;
      Serial.print(F("OK: thresh="));
      Serial.println(cfg.magnetThreshold);
    } else {
      Serial.println(F("ERR: THRESH 0..4095"));
    }
  } else if (upper.startsWith("DEBOUNCE ")) {
    long v = line.substring(9).toInt();
    if (v >= 0 && v <= 100000) {
      cfg.debounceUs = (uint32_t)v;
      Serial.print(F("OK: debounce_us="));
      Serial.println(cfg.debounceUs);
    } else {
      Serial.println(F("ERR: DEBOUNCE 0..100000"));
    }
  } else if (upper.startsWith("TIMEOUT ")) {
    long v = line.substring(8).toInt();
    if (v >= 50 && v <= 10000) {
      cfg.timeoutStopMs = (uint32_t)v;
      Serial.print(F("OK: timeout_ms="));
      Serial.println(cfg.timeoutStopMs);
    } else {
      Serial.println(F("ERR: TIMEOUT 50..10000"));
    }
  } else if (upper.startsWith("KEY ")) {
    String k = upper.substring(4);
    k.trim();
    releaseActiveKey();
    if (k == "UP") cfg.stepKey = KEY_UP_ARROW;
    else if (k == "W") cfg.stepKey = 'w';
    else if (k == "SPACE") cfg.stepKey = ' ';
    else {
      Serial.println(F("ERR: KEY UP|W|SPACE"));
      return;
    }
    Serial.print(F("OK: key="));
    Serial.println(k);
  } else {
    Serial.println(F("ERR: Unknown command. Type MAN for help."));
  }
}

void pollSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n') {
      handleCommand(cmdBuf);
      cmdBuf = "";
    } else if (c != '\r') {
      cmdBuf += c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1200);

  Serial.println(F("========================================"));
  Serial.print(F("Project: "));
  Serial.println(PROJECT_NAME);
  Serial.print(F("File: "));
  Serial.println(__FILE__);
  Serial.print(F("Compile Date: "));
  Serial.print(__DATE__);
  Serial.print(F(" "));
  Serial.println(__TIME__);
  Serial.println(F("========================================"));

  analogReadResolution(12);
  loadConfig();
  Keyboard.begin();
  printStatus();
  Serial.println(F("Type MAN for commands."));
}

void loop() {
  pollSerial();

  int analogReading = analogRead(HALL_SENSOR_PIN);
  unsigned long now_us = micros();
  unsigned long now_ms = millis();

  if (analogReading > (int)cfg.magnetThreshold) {
    if (!magnetDetected) {
      if (now_us - lastPulseTime_us > cfg.debounceUs) {
        lastPulseTime_us = now_us;
        lastPulseTime_ms = now_ms;

        if (cfg.outputMode == MODE_SERIAL || cfg.outputMode == MODE_BOTH) {
          Serial.print(cfg.unitId);
          Serial.println(F(",1"));
        }

        if ((cfg.outputMode == MODE_HID || cfg.outputMode == MODE_BOTH) && !isSpinning) {
          isSpinning = true;
          Keyboard.press(cfg.stepKey);
        }
      }
      magnetDetected = true;
    }
  } else {
    magnetDetected = false;
  }

  if (isSpinning && (now_ms - lastPulseTime_ms > cfg.timeoutStopMs)) {
    isSpinning = false;
    Keyboard.release(cfg.stepKey);
  }
}
