#include <WiFi.h>
#include <WiFiUdp.h>
#include <OSCMessage.h>
#include <esp_arduino_version.h>

const int UNIT_ID = 1;
const bool DEBUG_OFFLINE_MODE = false;

char ssid[] = "HarmonicInstallation";
char pass[] = "Boislief45";

IPAddress outIp(192, 168, 0, 102);
const unsigned int outPort = 8000;
const unsigned int inPort  = 8888;

WiFiUDP Udp;

const int BUTTON_COUNT = 4;
const int BTN_PINS[BUTTON_COUNT] = { 21, 19, 18, 22 };
const int LED_PINS[BUTTON_COUNT] = { 27, 26, 25, 33 };

const int PWM_FREQ = 1000;
const int PWM_RESOLUTION = 8;
const uint8_t OPTOCOUPLER_MIN_CONDUCT_DUTY = 12;

const unsigned long DEBOUNCE_MS          = 25;
unsigned long chargeTimeMs               = 2000;
const unsigned long FLASH_DURATION_MS    = 120;
const unsigned long DECAY_TIME_MS        = 350;
unsigned long idleToAttractMs            = 4000;

int maxActivePerStation                  = 2;
unsigned long tapCutMaxMs                = 400;
float fallbackBeatMs                     = 500.0f;

const unsigned long ATTRACT_CYCLE_MS     = 16000;

const uint8_t PROGMEM GAMMA_LUT[256] = {
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    1,   1,   1,   1,   1,   1,   1,   1,   1,   2,   2,   2,   2,   2,   2,   3,
    3,   3,   3,   3,   4,   4,   4,   4,   5,   5,   5,   5,   6,   6,   6,   7,
    7,   7,   8,   8,   8,   9,   9,   9,  10,  10,  11,  11,  11,  12,  12,  13,
   13,  14,  14,  15,  15,  16,  16,  17,  17,  18,  18,  19,  19,  20,  21,  21,
   22,  22,  23,  24,  24,  25,  26,  26,  27,  28,  28,  29,  30,  31,  31,  32,
   33,  34,  34,  35,  36,  37,  38,  38,  39,  40,  41,  42,  43,  44,  45,  46,
   47,  48,  49,  50,  51,  52,  53,  54,  55,  56,  57,  58,  59,  60,  61,  62,
   64,  65,  66,  67,  68,  70,  71,  72,  73,  75,  76,  77,  79,  80,  81,  83,
   84,  85,  87,  88,  90,  91,  93,  94,  96,  97,  99, 100, 102, 103, 105, 107,
  108, 110, 112, 113, 115, 117, 119, 120, 122, 124, 126, 128, 130, 131, 133, 135,
  137, 139, 141, 143, 145, 147, 149, 152, 154, 156, 158, 160, 163, 165, 167, 169,
  172, 174, 176, 179, 181, 184, 186, 189, 191, 194, 196, 199, 201, 204, 207, 209,
  212, 215, 217, 220, 223, 226, 228, 231, 234, 237, 240, 243, 246, 249, 252, 255
};

enum ButtonLightMode {
  LIGHT_ATTRACT,
  LIGHT_CHARGING,
  LIGHT_LOCKED_ACTIVE,
  LIGHT_DECAY
};

struct ButtonStation {
  int btnPin;
  int ledPin;
  int lastRawState;
  unsigned long lastDebounceTime;
  bool isPressed;
  ButtonLightMode lightMode;
  unsigned long pressStartTime;
  unsigned long releaseTime;
  unsigned long lockTime;
};

ButtonStation BUTTONS[BUTTON_COUNT];

enum GlobalState {
  STATE_ATTRACT_MODE,
  STATE_INTERACTIVE_MODE
};
GlobalState globalState = STATE_ATTRACT_MODE;

unsigned long lastGlobalActivityTime = 0;
uint32_t hostClockOffsetMs           = 0;
int globalAttractUnits               = 0;
unsigned long lastBeatTickTime       = 0;

char unitOscPath[32];
uint32_t currentSequence   = 1;
bool needsAck                = true;
unsigned long lastSendTime   = 0;
int retryCount               = 0;
bool hasSyncedWithHost       = false;
unsigned long lastSyncPingMs = 0;

const unsigned long RETRY_INTERVAL_MS = 40;
const int MAX_RETRIES                 = 50;

void sendStatePacket() {
  if (!DEBUG_OFFLINE_MODE) {
    OSCMessage msg(unitOscPath);
    msg.add((int32_t)currentSequence);
    for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
      msg.add(BUTTONS[buttonIndex].isPressed ? 1.0f : 0.0f);
    }
    Udp.beginPacket(outIp, outPort);
    msg.send(Udp);
    Udp.endPacket();
  }

  Serial.print(DEBUG_OFFLINE_MODE ? ">>> [OFFLINE OSC] " : ">>> [OSC Sent] ");
  Serial.print(unitOscPath);
  Serial.print(" seq=");
  Serial.print(currentSequence);
  Serial.print(" states=[");
  for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
    Serial.print(BUTTONS[buttonIndex].isPressed ? "1" : "0");
    if (buttonIndex < BUTTON_COUNT - 1) Serial.print(", ");
  }
  Serial.print("] (retry=");
  Serial.print(retryCount);
  Serial.println(")");
}

void triggerStateChange() {
  currentSequence++;
  needsAck = true;
  retryCount = 0;
  lastSendTime = millis();
  sendStatePacket();
}

void applyButtonPressState(int buttonIndex, bool isNowPressed, unsigned long now) {
  ButtonStation& button = BUTTONS[buttonIndex];
  button.isPressed = isNowPressed;
  lastGlobalActivityTime = now;

  if (isNowPressed) {
    button.pressStartTime = now;
    button.lightMode = LIGHT_CHARGING;
    Serial.printf("[Press] Button %d -> Stream Active\n", buttonIndex + 1);
  } else {
    button.releaseTime = now;
    button.lightMode = LIGHT_DECAY;
    Serial.printf("[Release] Button %d -> Stream Decay\n", buttonIndex + 1);
  }
}

void writePwmDuty(int buttonIndex, uint8_t duty) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(BUTTONS[buttonIndex].ledPin, duty);
#else
  analogWrite(BUTTONS[buttonIndex].ledPin, duty);
#endif
}

void applyLedLinear(int buttonIndex, float linearBrightness) {
  if (linearBrightness <= 0.005f) {
    writePwmDuty(buttonIndex, 0);
    return;
  }

  float clampedBrightness = min(linearBrightness, 1.0f);
  uint8_t lutIndex = (uint8_t)(clampedBrightness * 255.0f);
  uint8_t gammaCorrectedDuty = pgm_read_byte(&GAMMA_LUT[lutIndex]);

  uint8_t optocouplerCompensatedDuty = OPTOCOUPLER_MIN_CONDUCT_DUTY +
    (uint8_t)(((float)gammaCorrectedDuty / 255.0f) * (255 - OPTOCOUPLER_MIN_CONDUCT_DUTY));
  writePwmDuty(buttonIndex, optocouplerCompensatedDuty);
}

void showErrorBlink(uint8_t buttonMask, unsigned long now, unsigned long periodMs) {
  float level = ((now / periodMs) % 2 == 0) ? 0.85f : 0.0f;
  for (int i = 0; i < BUTTON_COUNT; i++) {
    applyLedLinear(i, (buttonMask & (1 << i)) ? level : 0.0f);
  }
}

void updateLighting(unsigned long now) {
  // Error Code 2: Wi-Fi connected, waiting for UE5 host (/pit/sync) -> Buttons 1+2 blink
  if (!DEBUG_OFFLINE_MODE && !hasSyncedWithHost) {
    showErrorBlink(0b0011, now, 600);
    return;
  }

  bool anyButtonPressed = false;
  bool anyCrystalLocked = false;
  for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
    if (BUTTONS[buttonIndex].isPressed) anyButtonPressed = true;
    if (BUTTONS[buttonIndex].lightMode == LIGHT_LOCKED_ACTIVE) anyCrystalLocked = true;
  }

  if (anyButtonPressed || anyCrystalLocked) {
    globalState = STATE_INTERACTIVE_MODE;
  } else if (globalState == STATE_INTERACTIVE_MODE && (now - lastGlobalActivityTime >= idleToAttractMs)) {
    globalState = STATE_ATTRACT_MODE;
    for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
      BUTTONS[buttonIndex].lightMode = LIGHT_ATTRACT;
    }
    Serial.println("[State] Entering ATTRACT MODE");
  }

  if (globalState == STATE_ATTRACT_MODE) {
    uint32_t syncedNow = (uint32_t)now + hostClockOffsetMs;

    if (globalAttractUnits > 1) {
      int totalButtons = globalAttractUnits * BUTTON_COUNT;
      int unitBaseBtn = (UNIT_ID - 1) * BUTTON_COUNT;
      int roomEffect = (int)((syncedNow / ATTRACT_CYCLE_MS) % 4UL);

      if (roomEffect == 0) {
        // 1. Grand Comet: sweeps seamlessly across all units and bounces back
        int span = totalButtons - 1;
        uint32_t stepMs = 180UL;
        uint32_t cycleMs = (uint32_t)(span * 2) * stepMs;
        float pos = (float)(syncedNow % cycleMs) / (float)stepMs;
        float cometPos = (pos <= (float)span) ? pos : (2.0f * (float)span - pos);

        for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
          float dist = fabs((float)(unitBaseBtn + buttonIndex) - cometPos);
          applyLedLinear(buttonIndex, expf(-dist * dist * 0.9f) * 0.90f);
        }
      } else if (roomEffect == 1) {
        // 2. Stadium Wave: smooth wave rolling continuously around the room
        float basePhase = (float)(syncedNow % 2400UL) * (2.0f * PI / 2400.0f);
        for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
          float phase = basePhase - ((float)(unitBaseBtn + buttonIndex) * (2.0f * PI / (float)totalButtons));
          float w = (sinf(phase) + 1.0f) * 0.5f;
          applyLedLinear(buttonIndex, w * w * 0.85f);
        }
      } else if (roomEffect == 2) {
        // 3. Call & Response: odd units swell while even units dim, then swap
        float wave = (sinf((float)(syncedNow % 2200UL) * (2.0f * PI / 2200.0f)) + 1.0f) * 0.5f;
        float level = ((UNIT_ID % 2) == 1 ? wave : (1.0f - wave)) * 0.85f;
        for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
          applyLedLinear(buttonIndex, level);
        }
      } else {
        // 4. Room Accordion: converges from outer units to room center and expands back out
        float center = (float)(totalButtons - 1) * 0.5f;
        float wavePos = (sinf((float)(syncedNow % 2400UL) * (2.0f * PI / 2400.0f)) + 1.0f) * 0.5f;
        for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
          float distNorm = fabs((float)(unitBaseBtn + buttonIndex) - center) / center;
          float d = fabs(distNorm - wavePos);
          applyLedLinear(buttonIndex, expf(-d * d * 14.0f) * 0.90f);
        }
      }
      return;
    }

    bool isCometPingPongPhase = ((syncedNow / ATTRACT_CYCLE_MS) % 2) == 0;

    if (isCometPingPongPhase) {
      float pingPongCycle = (float)(syncedNow % 2100UL) / 350.0f;
      float cometPosition = (pingPongCycle <= 3.0f) ? pingPongCycle : (6.0f - pingPongCycle);

      for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
        float distanceToComet = fabs((float)buttonIndex - cometPosition);
        float gaussianBrightness = expf(-distanceToComet * distanceToComet * 1.8f);
        applyLedLinear(buttonIndex, gaussianBrightness * 0.85f);
      }
    } else {
      float accordionWave = (sinf((float)(syncedNow % 1800UL) * (2.0f * PI / 1800.0f)) + 1.0f) * 0.5f;
      float outerButtonBrightness = accordionWave * 0.8f;
      float innerButtonBrightness = (1.0f - accordionWave) * 0.8f;

      applyLedLinear(0, outerButtonBrightness);
      applyLedLinear(1, innerButtonBrightness);
      applyLedLinear(2, innerButtonBrightness);
      applyLedLinear(3, outerButtonBrightness);
    }
    return;
  }

  for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
    ButtonStation& button = BUTTONS[buttonIndex];

    switch (button.lightMode) {
      case LIGHT_CHARGING: {
        // Tied strictly to the physical stream/press: bright immediately on press, builds to 100% while held
        unsigned long holdDurationMs = now - button.pressStartTime;
        float chargeProgress = min((float)holdDurationMs / (float)chargeTimeMs, 1.0f);
        float streamShimmer = sinf((float)now * 0.045f) * (0.06f * chargeProgress);
        float streamBrightness = constrain(0.65f + (0.35f * chargeProgress) + streamShimmer, 0.0f, 1.0f);
        applyLedLinear(buttonIndex, streamBrightness);
        break;
      }

      case LIGHT_LOCKED_ACTIVE: {
        unsigned long timeSinceLockMs = now - button.lockTime;
        if (timeSinceLockMs < FLASH_DURATION_MS) {
          applyLedLinear(buttonIndex, 1.0f);
        } else {
          float beatPulseBonus = 0.0f;
          if (lastBeatTickTime > 0) {
            unsigned long beatElapsedMs = now - lastBeatTickTime;
            if (beatElapsedMs < 250) {
              beatPulseBonus = (1.0f - ((float)beatElapsedMs / 250.0f)) * 0.30f;
            }
          } else {
            float localBeatPhase = fmod((float)now, fallbackBeatMs) / fallbackBeatMs;
            if (localBeatPhase < 0.35f) {
              beatPulseBonus = (1.0f - (localBeatPhase / 0.35f)) * 0.20f;
            }
          }
          applyLedLinear(buttonIndex, 0.70f + beatPulseBonus);
        }
        break;
      }

      case LIGHT_DECAY: {
        unsigned long decayElapsedMs = now - button.releaseTime;
        if (decayElapsedMs < DECAY_TIME_MS) {
          float decayRemaining = 1.0f - ((float)decayElapsedMs / (float)DECAY_TIME_MS);
          applyLedLinear(buttonIndex, decayRemaining * 0.5f);
        } else {
          button.lightMode = LIGHT_ATTRACT;
          applyLedLinear(buttonIndex, 0.0f);
        }
        break;
      }

      case LIGHT_ATTRACT:
      default: {
        float idleGuideBrightness = anyCrystalLocked ? 0.08f : 0.0f;
        applyLedLinear(buttonIndex, idleGuideBrightness);
        break;
      }
    }
  }
}

void setup() {
  setCpuFrequencyMhz(80);
  btStop();

  delay(500);
  Serial.begin(115200);
  unsigned long serialWaitStartMs = millis();
  while (!Serial && (millis() - serialWaitStartMs < 2500)) delay(10);

  snprintf(unitOscPath, sizeof(unitOscPath), "/pit/unit%d/inputs", UNIT_ID);

  Serial.println("\n==============================================");
  Serial.printf(" THE PIT PROJECT: STATION CONTROLLER (UNIT %d)\n", UNIT_ID);
  Serial.println("==============================================");

  for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
    BUTTONS[buttonIndex].btnPin       = BTN_PINS[buttonIndex];
    BUTTONS[buttonIndex].ledPin       = LED_PINS[buttonIndex];
    BUTTONS[buttonIndex].lastRawState = HIGH;
    BUTTONS[buttonIndex].isPressed    = false;
    BUTTONS[buttonIndex].lightMode    = LIGHT_ATTRACT;

    pinMode(BUTTONS[buttonIndex].btnPin, INPUT_PULLUP);
    pinMode(BUTTONS[buttonIndex].ledPin, OUTPUT);
    digitalWrite(BUTTONS[buttonIndex].ledPin, LOW);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcAttach(BUTTONS[buttonIndex].ledPin, PWM_FREQ, PWM_RESOLUTION);
    ledcWrite(BUTTONS[buttonIndex].ledPin, 0);
#else
    analogWriteFrequency(BUTTONS[buttonIndex].ledPin, PWM_FREQ);
    analogWriteResolution(BUTTONS[buttonIndex].ledPin, PWM_RESOLUTION);
    analogWrite(BUTTONS[buttonIndex].ledPin, 0);
#endif
  }

  if (DEBUG_OFFLINE_MODE) {
    Serial.println("\n*** DEBUG_OFFLINE_MODE ACTIVE ***");
    Serial.println("- Wi-Fi connection skipped for fast bench testing.");
    Serial.println("- Press buttons or type '1', '2', '3', '4' in Serial.");
    Serial.println("- Send 'k' to simulate ACK, 'b' to simulate beat tick.\n");
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setTxPower(WIFI_POWER_15dBm);
    WiFi.begin(ssid, pass);

    Serial.printf("Connecting to Wi-Fi '%s'", ssid);
    while (WiFi.status() != WL_CONNECTED) {
      showErrorBlink(0b0001, millis(), 250); // Error Code 1: No Wi-Fi -> Button 1 fast blink
      delay(50);
      Serial.print(".");
    }
    Serial.println("\n[Wi-Fi Connected!] ESP32 IP: " + WiFi.localIP().toString());

    Udp.begin(inPort);
    sendStatePacket();
  }
}

void loop() {
  unsigned long now = millis();

  if (!DEBUG_OFFLINE_MODE && WiFi.status() != WL_CONNECTED) {
    hasSyncedWithHost = false;
    WiFi.disconnect();
    delay(200);
    WiFi.begin(ssid, pass);
    unsigned long reconnectStartMs = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - reconnectStartMs < 3000) {
      showErrorBlink(0b0001, millis(), 250); // Error Code 1: Wi-Fi lost -> Button 1 fast blink
      delay(50);
      Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
      WiFi.setSleep(false);
      WiFi.setTxPower(WIFI_POWER_15dBm);
      Udp.begin(inPort);
      Serial.println("\n[Wi-Fi Reconnected!]");
      triggerStateChange();
    }
  }

  // Serial Simulation for Bench Testing
  if (Serial.available()) {
    char serialCommand = Serial.read();
    if (serialCommand >= '1' && serialCommand <= '4') {
      int buttonIndex = serialCommand - '1';
      applyButtonPressState(buttonIndex, !BUTTONS[buttonIndex].isPressed, now);
      triggerStateChange();
    } else if (serialCommand == 'm' || serialCommand == 'M') {
      maxActivePerStation = (maxActivePerStation % BUTTON_COUNT) + 1;
      Serial.printf("<<< [Serial Config] maxActivePerStation = %d\n", maxActivePerStation);
    } else if (serialCommand == 'b' || serialCommand == 'B') {
      lastBeatTickTime = now;
      Serial.println("<<< [Serial Beat Tick]");
    } else if (serialCommand == 'k' || serialCommand == 'K') {
      needsAck = false;
      Serial.println("<<< [Serial Simulated ACK]");
    } else if (serialCommand == 'a' || serialCommand == 'A') {
      globalState = STATE_ATTRACT_MODE;
      for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
        BUTTONS[buttonIndex].lightMode = LIGHT_ATTRACT;
      }
      Serial.println("<<< [Serial Force ATTRACT MODE]");
    }
  }

  if (!DEBUG_OFFLINE_MODE) {
    int packetSize = Udp.parsePacket();
    if (packetSize > 0) {
      OSCMessage incomingOsc;
      while (packetSize--) incomingOsc.fill(Udp.read());

      if (!incomingOsc.hasError()) {
        if (incomingOsc.match("/pit/ack")) {
          int32_t ackedSequence = incomingOsc.isInt(0) ? incomingOsc.getInt(0) : 0;
          if (ackedSequence >= (int32_t)currentSequence) {
            needsAck = false;
          }
        } else if (incomingOsc.match("/pit/sync")) {
          hasSyncedWithHost = true;
          if (incomingOsc.isInt(0)) chargeTimeMs = (unsigned long)max(100, (int)incomingOsc.getInt(0));
          if (incomingOsc.isInt(1)) tapCutMaxMs = (unsigned long)max(50, (int)incomingOsc.getInt(1));
          if (incomingOsc.isInt(2)) idleToAttractMs = (unsigned long)max(500, (int)incomingOsc.getInt(2));
          if (incomingOsc.isInt(3)) maxActivePerStation = constrain((int)incomingOsc.getInt(3), 1, BUTTON_COUNT);
          if (incomingOsc.isFloat(4)) {
            float syncedBpm = constrain(incomingOsc.getFloat(4), 40.0f, 240.0f);
            fallbackBeatMs = 60000.0f / syncedBpm;
          }
          if (incomingOsc.isInt(5)) {
            hostClockOffsetMs = (uint32_t)incomingOsc.getInt(5) - (uint32_t)now;
          }
          if (incomingOsc.isInt(6)) {
            globalAttractUnits = constrain((int)incomingOsc.getInt(6), 0, 16);
          }
          Serial.printf("<<< [Sync] charge=%lums tapCut=%lums idle=%lums maxActive=%d beatMs=%.1f hostTime=%lums globalAttract=%d\n",
                        chargeTimeMs, tapCutMaxMs, idleToAttractMs, maxActivePerStation, fallbackBeatMs,
                        (unsigned long)((uint32_t)now + hostClockOffsetMs), globalAttractUnits);
          triggerStateChange();
        } else if (incomingOsc.match("/pit/beat") || incomingOsc.match("/pit/clock/bar")) {
          lastBeatTickTime = now;
        } else if (incomingOsc.match("/pit/attract")) {
          int newGlobalUnits = 0;
          if (incomingOsc.isInt(0)) {
            newGlobalUnits = constrain((int)incomingOsc.getInt(0), 0, 16);
          } else if (incomingOsc.isFloat(0)) {
            newGlobalUnits = (incomingOsc.getFloat(0) > 0.5f) ? max(globalAttractUnits, UNIT_ID) : 0;
          }
          globalAttractUnits = newGlobalUnits;
          if (globalAttractUnits > 0) {
            globalState = STATE_ATTRACT_MODE;
            for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
              BUTTONS[buttonIndex].lightMode = LIGHT_ATTRACT;
            }
          }
          Serial.printf("<<< [Attract] globalAttractUnits=%d\n", globalAttractUnits);
        } else if (incomingOsc.match("/pit/led/all")) {
          float targetLedLevel = incomingOsc.isFloat(0) ? incomingOsc.getFloat(0) : 0.0f;
          if (targetLedLevel <= 0.01f) {
            for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
              BUTTONS[buttonIndex].lightMode = LIGHT_ATTRACT;
            }
          }
        } else {
          char incomingAddress[48];
          incomingOsc.getAddress(incomingAddress);
          if (strncmp(incomingAddress, "/pit/led/player", 15) == 0) {
            int globalPlayerNumber = atoi(&incomingAddress[15]);
            int unitBaseChannel = (UNIT_ID - 1) * BUTTON_COUNT;
            if (globalPlayerNumber >= (unitBaseChannel + 1) && globalPlayerNumber <= (unitBaseChannel + BUTTON_COUNT)) {
              int localButtonIndex = globalPlayerNumber - (unitBaseChannel + 1);
              float targetLedLevel = incomingOsc.isFloat(0) ? incomingOsc.getFloat(0) : 0.0f;
              if (targetLedLevel <= 0.01f) {
                BUTTONS[localButtonIndex].lightMode = LIGHT_ATTRACT;
                Serial.printf("[OSC Expiry] Station Button %d -> Released from Lock back to Attract\n", localButtonIndex + 1);
              }
            }
          }
        }
      }
    }
  }

  bool anyButtonStateChanged = false;

  for (int buttonIndex = 0; buttonIndex < BUTTON_COUNT; buttonIndex++) {
    int rawPinState = digitalRead(BUTTONS[buttonIndex].btnPin);

    if (rawPinState != BUTTONS[buttonIndex].lastRawState &&
        (now - BUTTONS[buttonIndex].lastDebounceTime) > DEBOUNCE_MS) {
      BUTTONS[buttonIndex].lastDebounceTime = now;
      BUTTONS[buttonIndex].lastRawState = rawPinState;

      bool isNowPressed = (rawPinState == LOW);
      applyButtonPressState(buttonIndex, isNowPressed, now);
      anyButtonStateChanged = true;
    }
  }

  if (anyButtonStateChanged) {
    triggerStateChange();
  }

  updateLighting(now);

  if (needsAck && (now - lastSendTime >= RETRY_INTERVAL_MS)) {
    if (retryCount < MAX_RETRIES) {
      lastSendTime = now;
      retryCount++;
      sendStatePacket();
    } else {
      needsAck = false;
      Serial.println("[OSC Battery Saver] Radio paused until next button press or sync.");
    }
  }

  if (!DEBUG_OFFLINE_MODE && (now - lastSyncPingMs >= (hasSyncedWithHost ? 15000UL : 3000UL))) {
    lastSyncPingMs = now;
    sendStatePacket();
  }

  delay(2);
}
