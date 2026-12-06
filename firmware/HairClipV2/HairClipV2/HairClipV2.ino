#include <TFT_eSPI.h>
#include <U8g2_for_TFT_eSPI.h>

#include <esp_sleep.h>
#include <Preferences.h>

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <math.h>

#include <LittleFS.h>
#include <AnimatedGIF.h>


// ======================================================
// VERSION
// ======================================================

#define FIRMWARE_VERSION "1.2.0"


// ======================================================
// PRODUCTION SETTINGS
// ======================================================

// true  = แสดง Serial debug
// false = Production mode
const bool DEBUG_MODE =
  false;


// IMPORTANT:
// Production ต้องเป็น false เสมอ
const bool LOW_BATTERY_TEST_MODE =
  false;


// ======================================================
// HARDWARE
// ======================================================

#define TFT_BL 4
#define POWER_BUTTON 35

#define BATTERY_ADC_EN 14
#define BATTERY_ADC_PIN 34


// ======================================================
// DISPLAY
// ======================================================

TFT_eSPI tft = TFT_eSPI();

TFT_eSprite sprite =
  TFT_eSprite(&tft);

U8g2_for_TFT_eSPI u8f;


String message =
  "HELLO WORLD!";


int x = 0;
int textWidth = 0;


const int scrollSpeed =
  1;

const int frameDelay =
  25;

// ขนาดข้อความ
// 1 = ขนาดเดิม
// 2 = ใหญ่ 2 เท่า
const int TEXT_SCALE =
  2;


bool displayEnabled =
  true;

bool scrollEnabled =
  true;


// พื้นหลังจอ
// เก็บเป็น RGB888 (0xRRGGBB) ใน NVS
// สีตัวอักษร/ไอคอนเลือกอัตโนมัติ (ขาว/ดำ) ตามความสว่างพื้นหลัง
uint32_t backgroundRgb =
  0x000000;

uint16_t backgroundColor =
  TFT_BLACK;

uint16_t foregroundColor =
  TFT_WHITE;


// ======================================================
// GIF ANIMATION
// ======================================================

enum DisplayMode {
  MODE_TEXT,
  MODE_GIF
};


DisplayMode displayMode =
  MODE_TEXT;


const char *GIF_PATH =
  "/anim.gif";

const char *GIF_TEMP_PATH =
  "/anim.tmp";


// Pixel GIF ควรเล็ก (2–10KB)
// จำกัดไว้เพื่อไม่ให้ RAM หมด
const uint32_t GIF_MAX_BYTES =
  32 * 1024;


AnimatedGIF gif;


bool fsReady =
  false;

bool gifReady =
  false;


uint8_t *gifData =
  nullptr;

uint32_t gifDataSize =
  0;


int gifScale =
  1;

int gifOffsetX =
  0;

int gifOffsetY =
  0;

int gifCanvasWidth =
  0;

int gifCanvasHeight =
  0;


unsigned long gifNextFrameAt =
  0;


// เฟรมก่อนหน้า (สำหรับ disposal 2 = ล้างพื้นที่ก่อนเฟรมถัดไป)
int gifPrevX =
  0;

int gifPrevY =
  0;

int gifPrevWidth =
  0;

int gifPrevHeight =
  0;

uint8_t gifPrevDisposal =
  0;


uint16_t gifLineBuffer[240];


// ------------------------------------------------------
// GIF UPLOAD
// BLE task รับข้อมูลลง RAM
// loop() เป็นคนเขียนไฟล์
// ------------------------------------------------------

enum UploadState {
  UPLOAD_IDLE,
  UPLOAD_RECEIVING,
  UPLOAD_SAVING,
  UPLOAD_DONE,
  UPLOAD_ERROR
};


volatile UploadState uploadState =
  UPLOAD_IDLE;


uint8_t *uploadBuffer =
  nullptr;

uint32_t uploadSize =
  0;

uint32_t uploadReceived =
  0;


String uploadError =
  "";


// ======================================================
// ICON CONFIG
// ======================================================

const int ICON_WIDTH =
  30;

const int ICON_GAP =
  4;


// ======================================================
// POWER
// ======================================================

enum PowerSource {
  POWER_UNKNOWN,
  POWER_BATTERY,
  POWER_EXTERNAL
};


PowerSource powerSource =
  POWER_UNKNOWN;


float batteryVoltage =
  0.0f;


int batteryPercent =
  -1;


float powerSenseVoltage =
  0.0f;


unsigned long lastPowerRead =
  0;


// ESP32 วัดไฟทุก 5 วินาที
const unsigned long POWER_READ_INTERVAL =
  5000;


// จากการทดสอบจริง
// Battery ~3.x–4.2V
// USB ~4.6–4.7V
const float EXTERNAL_POWER_THRESHOLD =
  4.35f;


// ======================================================
// BATTERY SAFETY
// ======================================================

enum BatterySafetyState {
  BATTERY_SAFE,
  BATTERY_LOW,
  BATTERY_CRITICAL
};


BatterySafetyState batterySafetyState =
  BATTERY_SAFE;


// เริ่ม Low
const float LOW_BATTERY_VOLTAGE =
  3.60f;


// เริ่ม Critical
const float CRITICAL_BATTERY_VOLTAGE =
  3.50f;


// Shutdown protection
const float BATTERY_SHUTDOWN_VOLTAGE =
  3.45f;


// Test threshold
const float TEST_SHUTDOWN_VOLTAGE =
  4.15f;


// ต้องต่ำกว่า threshold
// ต่อเนื่อง 3 ครั้ง
const int LOW_BATTERY_CONFIRM_COUNT =
  3;


int lowBatteryConfirmCount =
  0;


// ======================================================
// RUNTIME DIAGNOSTICS
// ======================================================

bool runtimeActive =
  false;


unsigned long runtimeStartMs =
  0;


unsigned long runtimeFrozenSeconds =
  0;


int runtimeStartPercent =
  -1;


int runtimeStartMilliVolts =
  0;


// ======================================================
// STORAGE
// ======================================================

Preferences preferences;


// ======================================================
// BLE
// ======================================================

#define SERVICE_UUID \
  "c7a10001-6c9e-4d5d-a001-123456789abc"

#define CHARACTERISTIC_UUID \
  "c7a10002-6c9e-4d5d-a001-123456789abc"

// Binary GIF upload
#define GIF_DATA_UUID \
  "c7a10003-6c9e-4d5d-a001-123456789abc"


SemaphoreHandle_t commandMutex;

SemaphoreHandle_t stateMutex;

SemaphoreHandle_t uploadMutex;


String pendingCommand =
  "";


bool newCommandReady =
  false;


// ======================================================
// DEBUG HELPERS
// ======================================================

void debugLine(
  const String &text
) {

  if (
    !DEBUG_MODE
  ) {

    return;
  }


  Serial.println(
    text
  );
}


// ======================================================
// ICONS
// ======================================================

void drawHeart(
  int cx,
  int cy,
  uint16_t color
) {

  sprite.fillCircle(
    cx - 6,
    cy - 4,
    7,
    color
  );


  sprite.fillCircle(
    cx + 6,
    cy - 4,
    7,
    color
  );


  sprite.fillTriangle(
    cx - 13,
    cy - 2,

    cx + 13,
    cy - 2,

    cx,
    cy + 16,

    color
  );
}


// ------------------------------------------------------

void drawStar(
  int cx,
  int cy,
  uint16_t color
) {

  const int points =
    10;


  int px[points];

  int py[points];


  for (
    int i = 0;
    i < points;
    i++
  ) {

    float angle =
      -PI / 2
      +
      i * PI / 5;


    float radius =
      (
        i % 2 == 0
      )
        ? 15
        : 7;


    px[i] =
      cx
      +
      cos(angle)
      *
      radius;


    py[i] =
      cy
      +
      sin(angle)
      *
      radius;
  }


  for (
    int i = 0;
    i < points;
    i++
  ) {

    int next =
      (
        i + 1
      )
      %
      points;


    sprite.drawLine(
      px[i],
      py[i],

      px[next],
      py[next],

      color
    );
  }
}


// ------------------------------------------------------

void drawSmile(
  int cx,
  int cy,
  uint16_t color
) {

  sprite.drawCircle(
    cx,
    cy,
    15,
    color
  );


  sprite.fillCircle(
    cx - 5,
    cy - 4,
    2,
    color
  );


  sprite.fillCircle(
    cx + 5,
    cy - 4,
    2,
    color
  );


  sprite.drawLine(
    cx - 7,
    cy + 4,

    cx - 3,
    cy + 8,

    color
  );


  sprite.drawLine(
    cx - 3,
    cy + 8,

    cx + 3,
    cy + 8,

    color
  );


  sprite.drawLine(
    cx + 3,
    cy + 8,

    cx + 7,
    cy + 4,

    color
  );
}


// ------------------------------------------------------

void drawSun(
  int cx,
  int cy,
  uint16_t color
) {

  sprite.drawCircle(
    cx,
    cy,
    8,
    color
  );


  for (
    int i = 0;
    i < 8;
    i++
  ) {

    float angle =
      i * PI / 4;


    int x1 =
      cx
      +
      cos(angle) * 12;


    int y1 =
      cy
      +
      sin(angle) * 12;


    int x2 =
      cx
      +
      cos(angle) * 17;


    int y2 =
      cy
      +
      sin(angle) * 17;


    sprite.drawLine(
      x1,
      y1,

      x2,
      y2,

      color
    );
  }
}


// ------------------------------------------------------

void drawMoon(
  int cx,
  int cy,
  uint16_t color
) {

  sprite.fillCircle(
    cx,
    cy,
    15,
    color
  );


  sprite.fillCircle(
    cx + 7,
    cy - 4,
    14,
    backgroundColor
  );
}


// ------------------------------------------------------

void drawMusic(
  int cx,
  int cy,
  uint16_t color
) {

  sprite.fillCircle(
    cx - 6,
    cy + 10,
    4,
    color
  );


  sprite.fillCircle(
    cx + 9,
    cy + 6,
    4,
    color
  );


  sprite.drawLine(
    cx - 2,
    cy + 10,

    cx - 2,
    cy - 12,

    color
  );


  sprite.drawLine(
    cx + 13,
    cy + 6,

    cx + 13,
    cy - 16,

    color
  );


  sprite.drawLine(
    cx - 2,
    cy - 12,

    cx + 13,
    cy - 16,

    color
  );
}


// ======================================================
// ICON TOKENS
// ======================================================

bool matchIconToken(
  const char *p,
  const char *token
) {

  while (*token) {

    if (
      *p != *token
    ) {

      return false;
    }


    p++;
    token++;
  }


  return true;
}


// ------------------------------------------------------

int getIconTokenLength(
  const char *p
) {

  if (
    matchIconToken(
      p,
      ":heart:"
    )
  ) return 7;


  if (
    matchIconToken(
      p,
      ":star:"
    )
  ) return 6;


  if (
    matchIconToken(
      p,
      ":smile:"
    )
  ) return 7;


  if (
    matchIconToken(
      p,
      ":sun:"
    )
  ) return 5;


  if (
    matchIconToken(
      p,
      ":moon:"
    )
  ) return 6;


  if (
    matchIconToken(
      p,
      ":music:"
    )
  ) return 7;


  return 0;
}


// ------------------------------------------------------

void drawIconToken(
  const char *p,
  int cx,
  int cy
) {

  if (
    matchIconToken(
      p,
      ":heart:"
    )
  ) {

    drawHeart(
      cx,
      cy,
      foregroundColor
    );

    return;
  }


  if (
    matchIconToken(
      p,
      ":star:"
    )
  ) {

    drawStar(
      cx,
      cy,
      foregroundColor
    );

    return;
  }


  if (
    matchIconToken(
      p,
      ":smile:"
    )
  ) {

    drawSmile(
      cx,
      cy,
      foregroundColor
    );

    return;
  }


  if (
    matchIconToken(
      p,
      ":sun:"
    )
  ) {

    drawSun(
      cx,
      cy,
      foregroundColor
    );

    return;
  }


  if (
    matchIconToken(
      p,
      ":moon:"
    )
  ) {

    drawMoon(
      cx,
      cy,
      foregroundColor
    );

    return;
  }


  if (
    matchIconToken(
      p,
      ":music:"
    )
  ) {

    drawMusic(
      cx,
      cy,
      foregroundColor
    );

    return;
  }
}


// ======================================================
// THAI
// ======================================================

bool isThaiCombiningMark(
  uint16_t codepoint
) {

  if (
    codepoint ==
    0x0E31
  ) {

    return true;
  }


  if (
    codepoint >= 0x0E34
    &&
    codepoint <= 0x0E3A
  ) {

    return true;
  }


  if (
    codepoint >= 0x0E47
    &&
    codepoint <= 0x0E4E
  ) {

    return true;
  }


  return false;
}


// ======================================================
// UTF-8
// ======================================================

uint16_t nextUTF8(
  const char *&p
) {

  uint8_t c =
    (uint8_t)*p++;


  if (
    c < 0x80
  ) {

    return c;
  }


  if (
    (c & 0xE0)
    ==
    0xC0
  ) {

    uint16_t result =
      (c & 0x1F)
      << 6;


    result |=
      (
        (uint8_t)*p++
        &
        0x3F
      );


    return result;
  }


  if (
    (c & 0xF0)
    ==
    0xE0
  ) {

    uint16_t result =
      (c & 0x0F)
      << 12;


    result |=
      (
        (
          (uint8_t)*p++
          &
          0x3F
        )
        << 6
      );


    result |=
      (
        (uint8_t)*p++
        &
        0x3F
      );


    return result;
  }


  if (
    (c & 0xF8)
    ==
    0xF0
  ) {

    p += 3;

    return '?';
  }


  return '?';
}


// ------------------------------------------------------

void codepointToUTF8(
  uint16_t codepoint,
  char *buffer
) {

  buffer[0] = '\0';
  buffer[1] = '\0';
  buffer[2] = '\0';
  buffer[3] = '\0';


  if (
    codepoint < 0x80
  ) {

    buffer[0] =
      (char)codepoint;

    return;
  }


  if (
    codepoint < 0x800
  ) {

    buffer[0] =
      0xC0
      |
      (
        codepoint >> 6
      );


    buffer[1] =
      0x80
      |
      (
        codepoint
        &
        0x3F
      );


    return;
  }


  buffer[0] =
    0xE0
    |
    (
      codepoint >> 12
    );


  buffer[1] =
    0x80
    |
    (
      (
        codepoint >> 6
      )
      &
      0x3F
    );


  buffer[2] =
    0x80
    |
    (
      codepoint
      &
      0x3F
    );
}


// ======================================================
// TEXT WIDTH
// ======================================================

int getGlyphAdvance(
  uint16_t codepoint
) {

  char utf8[4];


  codepointToUTF8(
    codepoint,
    utf8
  );


  return u8f.getUTF8Width(
    utf8
  );
}


// ------------------------------------------------------

int measureRichText(
  const String &text
) {

  const char *p =
    text.c_str();


  int width =
    0;


  while (*p) {

    int iconLength =
      getIconTokenLength(
        p
      );


    if (
      iconLength > 0
    ) {

      width +=
        ICON_WIDTH
        +
        ICON_GAP;


      p +=
        iconLength;


      continue;
    }


    uint16_t codepoint =
      nextUTF8(
        p
      );


    if (
      isThaiCombiningMark(
        codepoint
      )
    ) {

      continue;
    }


    width +=
      getGlyphAdvance(
        codepoint
      );
  }


  return width;
}


// ======================================================
// DRAW RICH TEXT
// ======================================================

int drawRichText(
  int startX,
  int baselineY,
  const String &text
) {

  int cursorX =
    startX;


  int baseX =
    startX;


  const char *p =
    text.c_str();


  while (*p) {

    int iconLength =
      getIconTokenLength(
        p
      );


    if (
      iconLength > 0
    ) {

      int iconCenterX =
        cursorX
        +
        ICON_WIDTH / 2;


      int iconCenterY =
        baselineY
        -
        8;


      drawIconToken(
        p,
        iconCenterX,
        iconCenterY
      );


      cursorX +=
        ICON_WIDTH
        +
        ICON_GAP;


      baseX =
        cursorX;


      p +=
        iconLength;


      continue;
    }


    uint16_t codepoint =
      nextUTF8(
        p
      );


    if (
      isThaiCombiningMark(
        codepoint
      )
    ) {

      u8f.drawGlyph(
        baseX,
        baselineY,
        codepoint
      );


      continue;
    }


    baseX =
      cursorX;


    int advance =
      u8f.drawGlyph(
        cursorX,
        baselineY,
        codepoint
      );


    cursorX +=
      advance;
  }


  return
    cursorX
    -
    startX;
}


// ======================================================
// TEXT POSITION
// ======================================================

int getTextBaselineY() {

  int ascent =
    u8f.getFontAscent();


  int descent =
    u8f.getFontDescent();


  int fontHeight =
    ascent
    -
    descent;


  return
    (
      (
        sprite.height()
        -
        fontHeight
      )
      /
      2
    )
    +
    ascent;
}


// ======================================================
// ADC
// ======================================================

float readPowerSenseVoltage() {

  const int samples =
    20;


  uint32_t totalMilliVolts =
    0;


  for (
    int i = 0;
    i < samples;
    i++
  ) {

    totalMilliVolts +=
      analogReadMilliVolts(
        BATTERY_ADC_PIN
      );


    delay(
      5
    );
  }


  float averageMilliVolts =
    totalMilliVolts
    /
    (float)samples;


  return
    (
      averageMilliVolts
      *
      2.0f
    )
    /
    1000.0f;
}


// ======================================================
// BATTERY PERCENT
// ======================================================

int voltageToPercent(
  float voltage
) {

  const float voltages[] = {

    4.20,
    4.15,
    4.11,
    4.08,
    4.02,

    3.98,
    3.95,
    3.91,
    3.87,
    3.85,

    3.82,
    3.80,
    3.79,
    3.77,
    3.75,

    3.73,
    3.71,
    3.69,
    3.61,
    3.50,

    3.30
  };


  const int percentages[] = {

    100,
    95,
    90,
    85,
    80,

    75,
    70,
    65,
    60,
    55,

    50,
    45,
    40,
    35,
    30,

    25,
    20,
    15,
    10,
    5,

    0
  };


  const int count =
    sizeof(voltages)
    /
    sizeof(voltages[0]);


  if (
    voltage >=
    voltages[0]
  ) {

    return 100;
  }


  if (
    voltage <=
    voltages[count - 1]
  ) {

    return 0;
  }


  for (
    int i = 0;
    i < count - 1;
    i++
  ) {

    float highVoltage =
      voltages[i];


    float lowVoltage =
      voltages[i + 1];


    if (
      voltage <= highVoltage
      &&
      voltage >= lowVoltage
    ) {

      int highPercent =
        percentages[i];


      int lowPercent =
        percentages[i + 1];


      float ratio =
        (
          voltage
          -
          lowVoltage
        )
        /
        (
          highVoltage
          -
          lowVoltage
        );


      int result =
        lowPercent
        +
        round(
          ratio
          *
          (
            highPercent
            -
            lowPercent
          )
        );


      return constrain(
        result,
        0,
        100
      );
    }
  }


  return 0;
}


// ======================================================
// POWER SOURCE
// ======================================================

const char *powerSourceCode(
  PowerSource source
) {

  switch (
    source
  ) {

    case POWER_BATTERY:

      return "BAT";


    case POWER_EXTERNAL:

      return "USB";


    default:

      return "UNK";
  }
}


// ======================================================
// SAFETY STATE
// ======================================================

BatterySafetyState getBatterySafetyState(
  float voltage
) {

  if (
    voltage <=
    CRITICAL_BATTERY_VOLTAGE
  ) {

    return BATTERY_CRITICAL;
  }


  if (
    voltage <=
    LOW_BATTERY_VOLTAGE
  ) {

    return BATTERY_LOW;
  }


  return BATTERY_SAFE;
}


// ------------------------------------------------------

const char *batterySafetyStateCode(
  BatterySafetyState state
) {

  switch (
    state
  ) {

    case BATTERY_LOW:

      return "LOW";


    case BATTERY_CRITICAL:

      return "CRITICAL";


    default:

      return "NORMAL";
  }
}


// ======================================================
// RUNTIME
// ======================================================

unsigned long getRuntimeSecondsUnsafe() {

  if (
    runtimeActive
  ) {

    return
      runtimeFrozenSeconds
      +
      (
        millis()
        -
        runtimeStartMs
      )
      /
      1000UL;
  }


  return
    runtimeFrozenSeconds;
}


// ------------------------------------------------------

void startNewRuntimeSessionUnsafe(
  int startPercent,
  int startMilliVolts
) {

  runtimeActive =
    true;


  runtimeStartMs =
    millis();


  runtimeFrozenSeconds =
    0;


  runtimeStartPercent =
    startPercent;


  runtimeStartMilliVolts =
    startMilliVolts;
}


// ------------------------------------------------------

void stopRuntimeSessionUnsafe() {

  if (
    !runtimeActive
  ) {

    return;
  }


  runtimeFrozenSeconds =
    getRuntimeSecondsUnsafe();


  runtimeActive =
    false;
}


// ------------------------------------------------------

void resetRuntimeSession() {

  if (
    xSemaphoreTake(
      stateMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    runtimeFrozenSeconds =
      0;


    if (
      powerSource ==
      POWER_BATTERY
    ) {

      runtimeActive =
        true;


      runtimeStartMs =
        millis();


      runtimeStartPercent =
        batteryPercent;


      runtimeStartMilliVolts =
        round(
          batteryVoltage
          *
          1000.0f
        );

    } else {

      runtimeActive =
        false;


      runtimeStartPercent =
        -1;


      runtimeStartMilliVolts =
        0;
    }


    xSemaphoreGive(
      stateMutex
    );
  }


  debugLine(
    "Runtime test reset"
  );
}


// ======================================================
// LOW BATTERY SCREEN
// ======================================================

void showLowBatteryShutdownScreen() {

  digitalWrite(
    TFT_BL,
    HIGH
  );


  sprite.fillSprite(
    TFT_BLACK
  );


  sprite.setTextDatum(
    MC_DATUM
  );


  sprite.setTextColor(
    TFT_RED,
    TFT_BLACK
  );


  sprite.drawString(
    "LOW BATTERY",
    sprite.width() / 2,
    sprite.height() / 2 - 15,
    2
  );


  sprite.setTextColor(
    TFT_WHITE,
    TFT_BLACK
  );


  sprite.drawString(
    "Please charge",
    sprite.width() / 2,
    sprite.height() / 2 + 15,
    2
  );


  pushScaledSprite();


  delay(
    2500
  );
}


// ======================================================
// LOW BATTERY PROTECTION
// ======================================================

void enterLowBatteryProtection() {

  if (
    DEBUG_MODE
  ) {

    Serial.println(
      "LOW BATTERY PROTECTION"
    );
  }


  showLowBatteryShutdownScreen();


  digitalWrite(
    TFT_BL,
    LOW
  );


  digitalWrite(
    BATTERY_ADC_EN,
    LOW
  );


  if (
    DEBUG_MODE
  ) {

    Serial.flush();
  }


  while (
    digitalRead(
      POWER_BUTTON
    )
    ==
    LOW
  ) {

    delay(
      10
    );
  }


  delay(
    200
  );


  esp_sleep_enable_ext0_wakeup(
    GPIO_NUM_35,
    0
  );


  esp_deep_sleep_start();
}


// ======================================================
// PROCESS BATTERY PROTECTION
// ======================================================

void processBatteryProtection(
  PowerSource source,
  float measuredVoltage
) {

  if (
    source !=
    POWER_BATTERY
  ) {

    lowBatteryConfirmCount =
      0;


    return;
  }


  float shutdownVoltage =
    LOW_BATTERY_TEST_MODE
      ? TEST_SHUTDOWN_VOLTAGE
      : BATTERY_SHUTDOWN_VOLTAGE;


  if (
    measuredVoltage <=
    shutdownVoltage
  ) {

    lowBatteryConfirmCount++;

  } else {

    lowBatteryConfirmCount =
      0;
  }


  if (
    DEBUG_MODE
  ) {

    Serial.print(
      "Battery: "
    );


    Serial.print(
      measuredVoltage,
      3
    );


    Serial.print(
      " V | Safety: "
    );


    Serial.print(
      batterySafetyStateCode(
        getBatterySafetyState(
          measuredVoltage
        )
      )
    );


    Serial.print(
      " | Protection: "
    );


    Serial.print(
      lowBatteryConfirmCount
    );


    Serial.print(
      "/"
    );


    Serial.println(
      LOW_BATTERY_CONFIRM_COUNT
    );
  }


  if (
    lowBatteryConfirmCount >=
    LOW_BATTERY_CONFIRM_COUNT
  ) {

    enterLowBatteryProtection();
  }
}


// ======================================================
// UPDATE POWER
// ======================================================

void updatePowerReading() {

  float measuredVoltage =
    readPowerSenseVoltage();


  PowerSource newSource =
    POWER_UNKNOWN;


  float newBatteryVoltage =
    0.0f;


  int newBatteryPercent =
    -1;


  BatterySafetyState newSafetyState =
    BATTERY_SAFE;


  // ==================================================
  // BATTERY
  // ==================================================

  if (
    measuredVoltage >= 2.50f
    &&
    measuredVoltage <=
    EXTERNAL_POWER_THRESHOLD
  ) {

    newSource =
      POWER_BATTERY;


    newBatteryVoltage =
      measuredVoltage;


    newBatteryPercent =
      voltageToPercent(
        measuredVoltage
      );


    newSafetyState =
      getBatterySafetyState(
        measuredVoltage
      );
  }


  // ==================================================
  // USB
  // ==================================================

  else if (
    measuredVoltage >
    EXTERNAL_POWER_THRESHOLD
    &&
    measuredVoltage <= 5.50f
  ) {

    newSource =
      POWER_EXTERNAL;
  }


  // ==================================================
  // UPDATE SHARED STATE
  // ==================================================

  if (
    xSemaphoreTake(
      stateMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    PowerSource oldSource =
      powerSource;


    if (
      newSource ==
      POWER_BATTERY
      &&
      oldSource !=
      POWER_BATTERY
    ) {

      startNewRuntimeSessionUnsafe(
        newBatteryPercent,

        round(
          newBatteryVoltage
          *
          1000.0f
        )
      );
    }


    if (
      newSource !=
      POWER_BATTERY
      &&
      oldSource ==
      POWER_BATTERY
    ) {

      stopRuntimeSessionUnsafe();
    }


    powerSenseVoltage =
      measuredVoltage;


    powerSource =
      newSource;


    batteryVoltage =
      newBatteryVoltage;


    batteryPercent =
      newBatteryPercent;


    batterySafetyState =
      newSafetyState;


    xSemaphoreGive(
      stateMutex
    );

  } else {

    powerSenseVoltage =
      measuredVoltage;


    powerSource =
      newSource;


    batteryVoltage =
      newBatteryVoltage;


    batteryPercent =
      newBatteryPercent;


    batterySafetyState =
      newSafetyState;
  }


  processBatteryProtection(
    newSource,
    newBatteryVoltage
  );
}


// ======================================================
// GIF PLAYER
// ======================================================

// AnimatedGIF ส่งมาทีละบรรทัด
// palette เป็น RGB565 big-endian
// ส่งตรงเข้าจอได้เลย (swapBytes = false)
void gifDraw(
  GIFDRAW *pDraw
) {

  // เริ่มเฟรมใหม่
  if (
    pDraw->y == 0
  ) {

    // Disposal 2 ของเฟรมก่อน = คืนพื้นหลังตรงนั้น
    if (
      gifPrevDisposal == 2
      &&
      gifPrevWidth > 0
      &&
      gifPrevHeight > 0
    ) {

      const int clearWidth =
        min(
          gifPrevWidth,
          gifCanvasWidth - gifPrevX
        );

      const int clearHeight =
        min(
          gifPrevHeight,
          gifCanvasHeight - gifPrevY
        );


      if (
        clearWidth > 0
        &&
        clearHeight > 0
      ) {

        // fillRect ใช้สีปกติ (ไม่ swap)
        tft.fillRect(
          gifOffsetX + gifPrevX * gifScale,
          gifOffsetY + gifPrevY * gifScale,
          clearWidth * gifScale,
          clearHeight * gifScale,
          backgroundColor
        );
      }
    }


    gifPrevX =
      pDraw->iX;

    gifPrevY =
      pDraw->iY;

    gifPrevWidth =
      pDraw->iWidth;

    gifPrevHeight =
      pDraw->iHeight;

    gifPrevDisposal =
      pDraw->ucDisposalMethod;
  }


  const int canvasY =
    pDraw->iY
    +
    pDraw->y;


  if (
    canvasY >= gifCanvasHeight
  ) {

    return;
  }


  int width =
    pDraw->iWidth;


  if (
    pDraw->iX + width >
    gifCanvasWidth
  ) {

    width =
      gifCanvasWidth
      -
      pDraw->iX;
  }


  if (
    width <= 0
  ) {

    return;
  }


  const uint8_t *source =
    pDraw->pPixels;

  const uint16_t *palette =
    pDraw->pPalette;


  const bool hasTransparency =
    pDraw->ucHasTransparency;

  const uint8_t transparent =
    pDraw->ucTransparent;


  const int screenY =
    gifOffsetY
    +
    canvasY
    *
    gifScale;


  const int maxPixels =
    sizeof(gifLineBuffer)
    /
    sizeof(gifLineBuffer[0]);


  int sourceX =
    0;


  while (
    sourceX < width
  ) {

    // ช่องโปร่งใส = เห็นภาพที่อยู่ข้างใต้
    if (
      hasTransparency
      &&
      source[sourceX] == transparent
    ) {

      sourceX++;

      continue;
    }


    const int runStart =
      sourceX;


    int outputCount =
      0;


    while (
      sourceX < width
      &&
      outputCount + gifScale <= maxPixels
    ) {

      const uint8_t index =
        source[sourceX];


      if (
        hasTransparency
        &&
        index == transparent
      ) {

        break;
      }


      const uint16_t color =
        palette[index];


      for (
        int scaleX = 0;
        scaleX < gifScale;
        scaleX++
      ) {

        gifLineBuffer[outputCount++] =
          color;
      }


      sourceX++;
    }


    if (
      outputCount == 0
    ) {

      continue;
    }


    const int screenX =
      gifOffsetX
      +
      (
        pDraw->iX
        +
        runStart
      )
      *
      gifScale;


    for (
      int scaleY = 0;
      scaleY < gifScale;
      scaleY++
    ) {

      tft.pushImage(
        screenX,
        screenY + scaleY,
        outputCount,
        1,
        gifLineBuffer
      );
    }
  }
}


// ------------------------------------------------------

bool openGifBuffer(
  uint8_t *data,
  uint32_t size
) {

  gif.close();


  gifReady =
    false;


  if (
    !data
    ||
    size == 0
  ) {

    return false;
  }


  if (
    !gif.open(
      data,
      size,
      gifDraw
    )
  ) {

    return false;
  }


  const int width =
    gif.getCanvasWidth();

  const int height =
    gif.getCanvasHeight();


  if (
    width <= 0
    ||
    height <= 0
    ||
    width > tft.width()
    ||
    height > tft.height()
  ) {

    gif.close();

    return false;
  }


  gifScale =
    min(
      tft.width() / width,
      tft.height() / height
    );


  if (
    gifScale < 1
  ) {

    gifScale =
      1;
  }


  gifCanvasWidth =
    width;

  gifCanvasHeight =
    height;


  gifOffsetX =
    (
      tft.width()
      -
      width * gifScale
    )
    /
    2;


  gifOffsetY =
    (
      tft.height()
      -
      height * gifScale
    )
    /
    2;


  gifData =
    data;

  gifDataSize =
    size;


  gifNextFrameAt =
    0;


  gifPrevDisposal =
    0;


  gifReady =
    true;


  return true;
}


// ------------------------------------------------------

void loadGifFromFlash() {

  if (
    !fsReady
    ||
    !LittleFS.exists(
      GIF_PATH
    )
  ) {

    return;
  }


  fs::File file =
    LittleFS.open(
      GIF_PATH,
      "r"
    );


  if (
    !file
  ) {

    return;
  }


  const uint32_t size =
    file.size();


  if (
    size == 0
    ||
    size > GIF_MAX_BYTES
  ) {

    file.close();

    return;
  }


  uint8_t *buffer =
    (uint8_t *) malloc(
      size
    );


  if (
    !buffer
  ) {

    file.close();

    return;
  }


  const size_t readBytes =
    file.read(
      buffer,
      size
    );


  file.close();


  if (
    readBytes != size
    ||
    !openGifBuffer(
      buffer,
      size
    )
  ) {

    free(
      buffer
    );


    debugLine(
      "Stored GIF invalid"
    );
  }
}


// ------------------------------------------------------

void setDisplayMode(
  DisplayMode mode,
  bool save
) {

  // ไม่มี GIF = กลับไปโหมดข้อความ
  if (
    mode == MODE_GIF
    &&
    !gifReady
  ) {

    mode =
      MODE_TEXT;
  }


  if (
    xSemaphoreTake(
      stateMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    displayMode =
      mode;


    xSemaphoreGive(
      stateMutex
    );

  } else {

    displayMode =
      mode;
  }


  if (
    save
  ) {

    preferences.putUChar(
      "mode",
      mode == MODE_GIF
        ? 1
        : 0
    );
  }


  tft.fillScreen(
    backgroundColor
  );


  if (
    mode == MODE_GIF
  ) {

    gif.reset();


    gifNextFrameAt =
      0;


    gifPrevDisposal =
      0;

  } else {

    x =
      scrollEnabled
        ? sprite.width()
        : (
            sprite.width()
            -
            textWidth
          )
          /
          2;
  }
}


// ------------------------------------------------------

void serviceGif() {

  if (
    !gifReady
  ) {

    return;
  }


  if (
    (long) (
      millis()
      -
      gifNextFrameAt
    )
    <
    0
  ) {

    return;
  }


  int delayMs =
    0;


  tft.setSwapBytes(
    false
  );


  tft.startWrite();


  const int result =
    gif.playFrame(
      false,
      &delayMs
    );


  tft.endWrite();


  if (
    result < 0
  ) {

    debugLine(
      "GIF decode error"
    );


    gif.close();


    gifReady =
      false;


    setDisplayMode(
      MODE_TEXT,
      false
    );


    return;
  }


  // จบรอบ = เล่นใหม่
  if (
    result == 0
  ) {

    gif.reset();
  }


  // เหมือนเบราว์เซอร์: delay <= 10ms ใช้ 100ms
  if (
    delayMs <= 10
  ) {

    delayMs =
      100;
  }


  gifNextFrameAt =
    millis()
    +
    delayMs;
}


// ------------------------------------------------------

void deleteGif() {

  gif.close();


  gifReady =
    false;


  if (
    gifData
  ) {

    free(
      gifData
    );


    gifData =
      nullptr;
  }


  gifDataSize =
    0;


  if (
    fsReady
  ) {

    LittleFS.remove(
      GIF_PATH
    );
  }


  setDisplayMode(
    MODE_TEXT,
    true
  );
}


// ======================================================
// GIF UPLOAD
// ======================================================

uint32_t readUint32LE(
  const uint8_t *bytes
) {

  return
    (uint32_t) bytes[0]
    |
    ((uint32_t) bytes[1] << 8)
    |
    ((uint32_t) bytes[2] << 16)
    |
    ((uint32_t) bytes[3] << 24);
}


// ต้องถือ uploadMutex ก่อนเรียก
void clearUploadBufferUnsafe() {

  if (
    uploadBuffer
  ) {

    free(
      uploadBuffer
    );


    uploadBuffer =
      nullptr;
  }


  uploadSize =
    0;

  uploadReceived =
    0;
}


// ต้องถือ uploadMutex ก่อนเรียก
void setUploadErrorUnsafe(
  const char *code
) {

  clearUploadBufferUnsafe();


  uploadError =
    code;


  uploadState =
    UPLOAD_ERROR;
}


// เรียกตอน BLE หลุดกลางทาง
void abortGifUpload() {

  if (
    xSemaphoreTake(
      uploadMutex,
      pdMS_TO_TICKS(200)
    )
    !=
    pdTRUE
  ) {

    return;
  }


  if (
    uploadState ==
    UPLOAD_RECEIVING
  ) {

    clearUploadBufferUnsafe();


    uploadError =
      "";


    uploadState =
      UPLOAD_IDLE;
  }


  xSemaphoreGive(
    uploadMutex
  );
}


// ------------------------------------------------------

bool isValidGifHeader(
  const uint8_t *data,
  uint32_t size
) {

  if (
    size < 13
  ) {

    return false;
  }


  if (
    memcmp(
      data,
      "GIF87a",
      6
    )
    !=
    0
    &&
    memcmp(
      data,
      "GIF89a",
      6
    )
    !=
    0
  ) {

    return false;
  }


  const int width =
    data[6]
    |
    (data[7] << 8);


  const int height =
    data[8]
    |
    (data[9] << 8);


  return
    width > 0
    &&
    height > 0
    &&
    width <= tft.width()
    &&
    height <= tft.height();
}


// ------------------------------------------------------

bool writeGifFile(
  const uint8_t *data,
  uint32_t size
) {

  if (
    !fsReady
  ) {

    return false;
  }


  LittleFS.remove(
    GIF_TEMP_PATH
  );


  fs::File file =
    LittleFS.open(
      GIF_TEMP_PATH,
      "w"
    );


  if (
    !file
  ) {

    return false;
  }


  const size_t written =
    file.write(
      data,
      size
    );


  file.close();


  if (
    written != size
  ) {

    LittleFS.remove(
      GIF_TEMP_PATH
    );


    return false;
  }


  LittleFS.remove(
    GIF_PATH
  );


  return LittleFS.rename(
    GIF_TEMP_PATH,
    GIF_PATH
  );
}


// ------------------------------------------------------
// เรียกจาก loop()
// ------------------------------------------------------

void processGifUpload() {

  if (
    uploadState !=
    UPLOAD_SAVING
  ) {

    return;
  }


  uint8_t *buffer =
    nullptr;

  uint32_t size =
    0;


  if (
    xSemaphoreTake(
      uploadMutex,
      pdMS_TO_TICKS(100)
    )
    !=
    pdTRUE
  ) {

    return;
  }


  if (
    uploadState ==
    UPLOAD_SAVING
  ) {

    buffer =
      uploadBuffer;

    size =
      uploadSize;


    // loop() เป็นเจ้าของ buffer แล้ว
    uploadBuffer =
      nullptr;
  }


  xSemaphoreGive(
    uploadMutex
  );


  if (
    !buffer
  ) {

    return;
  }


  const char *error =
    nullptr;


  uint8_t *oldData =
    gifData;

  const uint32_t oldSize =
    gifDataSize;


  if (
    !isValidGifHeader(
      buffer,
      size
    )
  ) {

    error =
      "FORMAT";

  } else if (
    !openGifBuffer(
      buffer,
      size
    )
  ) {

    error =
      "DECODE";


    // เปิด GIF เดิมกลับมา
    if (
      oldData
      &&
      !openGifBuffer(
        oldData,
        oldSize
      )
    ) {

      free(
        oldData
      );


      gifData =
        nullptr;

      gifDataSize =
        0;
    }


    if (
      !gifReady
      &&
      displayMode == MODE_GIF
    ) {

      setDisplayMode(
        MODE_TEXT,
        false
      );
    }

  } else {

    // ใช้ GIF ใหม่แล้ว
    if (
      oldData
      &&
      oldData != buffer
    ) {

      free(
        oldData
      );
    }


    if (
      !writeGifFile(
        buffer,
        size
      )
    ) {

      // ยังเล่นได้ แต่รีบูตแล้วหาย
      error =
        "WRITE";
    }


    setDisplayMode(
      MODE_GIF,
      true
    );
  }


  if (
    error
    &&
    gifData != buffer
  ) {

    free(
      buffer
    );
  }


  if (
    xSemaphoreTake(
      uploadMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    uploadSize =
      size;

    uploadReceived =
      size;


    if (
      error
    ) {

      uploadError =
        error;


      uploadState =
        UPLOAD_ERROR;

    } else {

      uploadError =
        "";


      uploadState =
        UPLOAD_DONE;
    }


    xSemaphoreGive(
      uploadMutex
    );
  }


  debugLine(
    error
      ? String("GIF upload failed: ") + error
      : String("GIF saved")
  );
}


// ======================================================
// GIF DATA CALLBACK
//
// Packet (binary):
// 0x01 BEGIN  + uint32 size (LE)
// 0x02 DATA   + uint32 offset (LE) + bytes
// 0x03 END
// 0x04 ABORT
//
// Read: STATE,received,size,error
// STATE = IDLE | RX | SAVE | OK | ERR
// ======================================================

class GifDataCallbacks :
  public BLECharacteristicCallbacks {

  void onWrite(
    BLECharacteristic *pCharacteristic
  ) override {

    uint8_t *data =
      pCharacteristic->getData();

    const size_t length =
      pCharacteristic->getLength();


    if (
      !data
      ||
      length < 1
    ) {

      return;
    }


    if (
      xSemaphoreTake(
        uploadMutex,
        pdMS_TO_TICKS(200)
      )
      !=
      pdTRUE
    ) {

      return;
    }


    const uint8_t type =
      data[0];


    if (
      uploadState ==
      UPLOAD_SAVING
    ) {

      // กำลังบันทึก ไม่รับคำสั่งใหม่

    } else if (
      type == 0x01
    ) {

      clearUploadBufferUnsafe();


      uploadError =
        "";


      if (
        length < 5
      ) {

        setUploadErrorUnsafe(
          "PACKET"
        );

      } else {

        const uint32_t size =
          readUint32LE(
            data + 1
          );


        if (
          size < 13
          ||
          size > GIF_MAX_BYTES
        ) {

          setUploadErrorUnsafe(
            "SIZE"
          );

        } else if (
          ESP.getMaxAllocHeap()
          <
          size + 16 * 1024
        ) {

          setUploadErrorUnsafe(
            "MEM"
          );

        } else {

          uploadBuffer =
            (uint8_t *) malloc(
              size
            );


          if (
            !uploadBuffer
          ) {

            setUploadErrorUnsafe(
              "MEM"
            );

          } else {

            uploadSize =
              size;

            uploadReceived =
              0;

            uploadState =
              UPLOAD_RECEIVING;
          }
        }
      }

    } else if (
      type == 0x02
    ) {

      if (
        uploadState ==
        UPLOAD_RECEIVING
      ) {

        if (
          length < 5
        ) {

          setUploadErrorUnsafe(
            "PACKET"
          );

        } else {

          const uint32_t offset =
            readUint32LE(
              data + 1
            );

          const uint32_t payload =
            length - 5;


          if (
            offset !=
            uploadReceived
          ) {

            setUploadErrorUnsafe(
              "SEQ"
            );

          } else if (
            offset + payload >
            uploadSize
          ) {

            setUploadErrorUnsafe(
              "OVERFLOW"
            );

          } else {

            memcpy(
              uploadBuffer + offset,
              data + 5,
              payload
            );


            uploadReceived +=
              payload;
          }
        }
      }

    } else if (
      type == 0x03
    ) {

      if (
        uploadState ==
        UPLOAD_RECEIVING
      ) {

        if (
          uploadReceived !=
          uploadSize
        ) {

          setUploadErrorUnsafe(
            "SHORT"
          );

        } else {

          uploadState =
            UPLOAD_SAVING;
        }
      }

    } else if (
      type == 0x04
    ) {

      clearUploadBufferUnsafe();


      uploadError =
        "";


      uploadState =
        UPLOAD_IDLE;
    }


    xSemaphoreGive(
      uploadMutex
    );
  }


  void onRead(
    BLECharacteristic *pCharacteristic
  ) override {

    String status;


    if (
      xSemaphoreTake(
        uploadMutex,
        pdMS_TO_TICKS(100)
      )
      ==
      pdTRUE
    ) {

      const char *stateCode =
        "IDLE";


      switch (
        uploadState
      ) {

        case UPLOAD_RECEIVING:
          stateCode = "RX";
          break;

        case UPLOAD_SAVING:
          stateCode = "SAVE";
          break;

        case UPLOAD_DONE:
          stateCode = "OK";
          break;

        case UPLOAD_ERROR:
          stateCode = "ERR";
          break;

        default:
          break;
      }


      status =
        String(
          stateCode
        )
        +
        ","
        +
        String(
          uploadReceived
        )
        +
        ","
        +
        String(
          uploadSize
        )
        +
        ","
        +
        uploadError;


      xSemaphoreGive(
        uploadMutex
      );

    } else {

      status =
        "BUSY,0,0,";
    }


    pCharacteristic->setValue(
      status.c_str()
    );
  }
};


// ======================================================
// BLE CALLBACK
// ======================================================

class CommandCallbacks :
  public BLECharacteristicCallbacks {

  void onWrite(
    BLECharacteristic *pCharacteristic
  ) override {

    String value =
      pCharacteristic->getValue();


    value.trim();


    if (
      value.length() == 0
    ) {

      return;
    }


    if (
      DEBUG_MODE
    ) {

      Serial.print(
        "Received: "
      );


      Serial.println(
        value
      );
    }


    if (
      xSemaphoreTake(
        commandMutex,
        pdMS_TO_TICKS(100)
      )
      ==
      pdTRUE
    ) {

      pendingCommand =
        value;


      newCommandReady =
        true;


      xSemaphoreGive(
        commandMutex
      );
    }
  }


  // ----------------------------------------------------
  // READ STATE
  // ----------------------------------------------------

  void onRead(
    BLECharacteristic *pCharacteristic
  ) override {

    String currentMessage;


    bool currentScroll;

    bool currentDisplay;


    PowerSource currentPowerSource;


    int currentBatteryPercent;

    int currentBatteryMilliVolts;

    int currentSenseMilliVolts;


    BatterySafetyState currentSafety;


    bool currentRuntimeActive;

    uint32_t currentBackground;

    unsigned long currentRuntimeSeconds;


    int currentRuntimeStartPercent;

    int currentRuntimeStartMilliVolts;


    if (
      xSemaphoreTake(
        stateMutex,
        pdMS_TO_TICKS(100)
      )
      ==
      pdTRUE
    ) {

      currentMessage =
        message;


      currentScroll =
        scrollEnabled;


      currentDisplay =
        displayEnabled;


      currentPowerSource =
        powerSource;


      currentBatteryPercent =
        batteryPercent;


      currentBatteryMilliVolts =
        round(
          batteryVoltage
          *
          1000.0f
        );


      currentSenseMilliVolts =
        round(
          powerSenseVoltage
          *
          1000.0f
        );


      currentSafety =
        batterySafetyState;


      currentRuntimeActive =
        runtimeActive;


      currentRuntimeSeconds =
        getRuntimeSecondsUnsafe();


      currentRuntimeStartPercent =
        runtimeStartPercent;


      currentRuntimeStartMilliVolts =
        runtimeStartMilliVolts;


      currentBackground =
        backgroundRgb;


      xSemaphoreGive(
        stateMutex
      );

    } else {

      currentMessage =
        message;


      currentScroll =
        scrollEnabled;


      currentDisplay =
        displayEnabled;


      currentPowerSource =
        powerSource;


      currentBatteryPercent =
        batteryPercent;


      currentBatteryMilliVolts =
        round(
          batteryVoltage
          *
          1000.0f
        );


      currentSenseMilliVolts =
        round(
          powerSenseVoltage
          *
          1000.0f
        );


      currentSafety =
        batterySafetyState;


      currentRuntimeActive =
        runtimeActive;


      currentRuntimeSeconds =
        getRuntimeSecondsUnsafe();


      currentRuntimeStartPercent =
        runtimeStartPercent;


      currentRuntimeStartMilliVolts =
        runtimeStartMilliVolts;


      currentBackground =
        backgroundRgb;
    }


    String safetyCode =
      currentPowerSource ==
      POWER_BATTERY
        ? batterySafetyStateCode(
            currentSafety
          )
        : "NA";


    char backgroundHex[7];


    snprintf(
      backgroundHex,
      sizeof(backgroundHex),
      "%06lX",
      (unsigned long) currentBackground
    );


    // ==================================================
    // V2.12 STATE
    //
    // 0 scroll
    // 1 display
    // 2 source
    // 3 battery %
    // 4 battery mV
    // 5 sense mV
    // 6 runtime active
    // 7 runtime seconds
    // 8 runtime start %
    // 9 runtime start mV
    // 10 safety
    // 11 firmware
    // 12 background RRGGBB
    // 13 display mode (T / G)
    // 14 GIF stored (1 / 0)
    //
    // ==================================================

    String state =
      String(
        currentScroll
          ? "1"
          : "0"
      )
      +
      ","
      +
      String(
        currentDisplay
          ? "1"
          : "0"
      )
      +
      ","
      +
      powerSourceCode(
        currentPowerSource
      )
      +
      ","
      +
      String(
        currentBatteryPercent
      )
      +
      ","
      +
      String(
        currentBatteryMilliVolts
      )
      +
      ","
      +
      String(
        currentSenseMilliVolts
      )
      +
      ","
      +
      String(
        currentRuntimeActive
          ? "1"
          : "0"
      )
      +
      ","
      +
      String(
        currentRuntimeSeconds
      )
      +
      ","
      +
      String(
        currentRuntimeStartPercent
      )
      +
      ","
      +
      String(
        currentRuntimeStartMilliVolts
      )
      +
      ","
      +
      safetyCode
      +
      ","
      +
      FIRMWARE_VERSION
      +
      ","
      +
      backgroundHex
      +
      ","
      +
      (
        displayMode == MODE_GIF
          ? "G"
          : "T"
      )
      +
      ","
      +
      (
        gifReady
          ? "1"
          : "0"
      )
      +
      "\n"
      +
      currentMessage;


    pCharacteristic->setValue(
      state.c_str()
    );
  }
};


// ======================================================
// BLE SERVER CALLBACK
// ======================================================

class ServerCallbacks :
  public BLEServerCallbacks {

  void onConnect(
    BLEServer *pServer
  ) override {

    debugLine(
      "BLE connected"
    );
  }


  void onDisconnect(
    BLEServer *pServer
  ) override {

    debugLine(
      "BLE disconnected"
    );


    abortGifUpload();


    pServer
      ->getAdvertising()
      ->start();
  }
};


// ======================================================
// DEEP SLEEP
// ======================================================

void goToSleep() {

  debugLine(
    "Entering deep sleep"
  );


  digitalWrite(
    TFT_BL,
    LOW
  );


  digitalWrite(
    BATTERY_ADC_EN,
    LOW
  );


  if (
    DEBUG_MODE
  ) {

    Serial.flush();
  }


  while (
    digitalRead(
      POWER_BUTTON
    )
    ==
    LOW
  ) {

    delay(
      10
    );
  }


  delay(
    200
  );


  esp_sleep_enable_ext0_wakeup(
    GPIO_NUM_35,
    0
  );


  esp_deep_sleep_start();
}


// ======================================================
// SET MESSAGE
// ======================================================

void setMessage(
  const String &newMessage
) {

  if (
    newMessage.length() == 0
  ) {

    return;
  }


  int newWidth =
    measureRichText(
      newMessage
    );


  bool forcedScroll =
    false;


  if (
    xSemaphoreTake(
      stateMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    message =
      newMessage;


    textWidth =
      newWidth;


    if (
      !scrollEnabled
      &&
      textWidth >
      sprite.width()
    ) {

      scrollEnabled =
        true;


      forcedScroll =
        true;
    }


    xSemaphoreGive(
      stateMutex
    );

  } else {

    message =
      newMessage;


    textWidth =
      newWidth;


    if (
      !scrollEnabled
      &&
      textWidth >
      sprite.width()
    ) {

      scrollEnabled =
        true;


      forcedScroll =
        true;
    }
  }


  preferences.putString(
    "message",
    message
  );


  if (
    forcedScroll
  ) {

    preferences.putBool(
      "scroll",
      true
    );
  }


  if (
    scrollEnabled
  ) {

    x =
      sprite.width();

  } else {

    x =
      (
        sprite.width()
        -
        textWidth
      )
      /
      2;
  }
}


// ======================================================
// DISPLAY
// ======================================================

void setDisplay(
  bool enabled
) {

  if (
    xSemaphoreTake(
      stateMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    displayEnabled =
      enabled;


    xSemaphoreGive(
      stateMutex
    );

  } else {

    displayEnabled =
      enabled;
  }


  preferences.putBool(
    "display",
    enabled
  );


  digitalWrite(
    TFT_BL,
    enabled
      ? HIGH
      : LOW
  );
}


// ======================================================
// SCROLL
// ======================================================

void setScroll(
  bool enabled
) {

  if (
    enabled
  ) {

    if (
      xSemaphoreTake(
        stateMutex,
        pdMS_TO_TICKS(100)
      )
      ==
      pdTRUE
    ) {

      scrollEnabled =
        true;


      xSemaphoreGive(
        stateMutex
      );

    } else {

      scrollEnabled =
        true;
    }


    preferences.putBool(
      "scroll",
      true
    );


    x =
      sprite.width();


    return;
  }


  // ข้อความยาว
  // ห้ามปิด Scroll
  if (
    textWidth >
    sprite.width()
  ) {

    if (
      xSemaphoreTake(
        stateMutex,
        pdMS_TO_TICKS(100)
      )
      ==
      pdTRUE
    ) {

      scrollEnabled =
        true;


      xSemaphoreGive(
        stateMutex
      );

    } else {

      scrollEnabled =
        true;
    }


    preferences.putBool(
      "scroll",
      true
    );


    return;
  }


  if (
    xSemaphoreTake(
      stateMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    scrollEnabled =
      false;


    xSemaphoreGive(
      stateMutex
    );

  } else {

    scrollEnabled =
      false;
  }


  preferences.putBool(
    "scroll",
    false
  );


  x =
    (
      sprite.width()
      -
      textWidth
    )
    /
    2;
}


// ======================================================
// BACKGROUND
// ======================================================

bool parseHexColor(
  String text,
  uint32_t &rgb
) {

  text.trim();


  if (
    text.startsWith(
      "#"
    )
  ) {

    text =
      text.substring(
        1
      );
  }


  if (
    text.length() != 6
  ) {

    return false;
  }


  for (
    int i = 0;
    i < 6;
    i++
  ) {

    if (
      !isxdigit(
        text[i]
      )
    ) {

      return false;
    }
  }


  rgb =
    strtoul(
      text.c_str(),
      nullptr,
      16
    );


  return true;
}


void applyBackground(
  uint32_t rgb,
  bool save
) {

  rgb &=
    0xFFFFFF;


  const uint8_t r =
    (rgb >> 16) & 0xFF;

  const uint8_t g =
    (rgb >> 8) & 0xFF;

  const uint8_t b =
    rgb & 0xFF;


  // ความสว่างตามการมองเห็น (0–255)
  const uint32_t luma =
    (
      r * 299
      +
      g * 587
      +
      b * 114
    )
    /
    1000;


  const uint16_t newBackground =
    tft.color565(
      r,
      g,
      b
    );


  const uint16_t newForeground =
    luma > 140
      ? TFT_BLACK
      : TFT_WHITE;


  if (
    xSemaphoreTake(
      stateMutex,
      pdMS_TO_TICKS(100)
    )
    ==
    pdTRUE
  ) {

    backgroundRgb =
      rgb;


    xSemaphoreGive(
      stateMutex
    );

  } else {

    backgroundRgb =
      rgb;
  }


  backgroundColor =
    newBackground;


  foregroundColor =
    newForeground;


  u8f.setForegroundColor(
    newForeground
  );


  if (
    save
  ) {

    preferences.putUInt(
      "bg",
      rgb
    );
  }


  // เติมขอบจอที่ sprite ขยายแล้วไม่ครอบคลุม
  tft.fillScreen(
    newBackground
  );


  // วาด GIF ใหม่บนพื้นหลังใหม่
  if (
    displayMode == MODE_GIF
    &&
    gifReady
  ) {

    gif.reset();


    gifNextFrameAt =
      0;


    gifPrevDisposal =
      0;
  }
}


// ======================================================
// COMMAND HANDLER
// ======================================================

void handleCommand(
  String command
) {

  command.trim();


  if (
    command.length() == 0
  ) {

    return;
  }


  // ==================================================
  // BACKGROUND
  // BG:RRGGBB หรือ BG:#RRGGBB
  // ==================================================

  if (
    command.length() >= 3
  ) {

    String prefix =
      command.substring(
        0,
        3
      );


    prefix.toUpperCase();


    if (
      prefix ==
      "BG:"
    ) {

      uint32_t rgb;


      if (
        parseHexColor(
          command.substring(
            3
          ),
          rgb
        )
      ) {

        applyBackground(
          rgb,
          true
        );

      } else {

        debugLine(
          "Invalid BG command"
        );
      }


      return;
    }
  }


  // ==================================================
  // GIF / MODE
  // ==================================================

  if (
    command.equalsIgnoreCase(
      "MODE:GIF"
    )
  ) {

    setDisplayMode(
      MODE_GIF,
      true
    );

    return;
  }


  if (
    command.equalsIgnoreCase(
      "MODE:TEXT"
    )
  ) {

    setDisplayMode(
      MODE_TEXT,
      true
    );

    return;
  }


  if (
    command.equalsIgnoreCase(
      "GIF:DELETE"
    )
  ) {

    deleteGif();

    return;
  }


  // ==================================================
  // TEXT
  // ==================================================

  if (
    command.length() >= 5
  ) {

    String prefix =
      command.substring(
        0,
        5
      );


    prefix.toUpperCase();


    if (
      prefix ==
      "TEXT:"
    ) {

      String newMessage =
        command.substring(
          5
        );


      newMessage.trim();


      if (
        newMessage.length() > 0
      ) {

        setMessage(
          newMessage
        );


        // ส่งข้อความ = กลับไปโหมดข้อความ
        if (
          displayMode ==
          MODE_GIF
        ) {

          setDisplayMode(
            MODE_TEXT,
            true
          );
        }
      }


      return;
    }
  }


  // ==================================================
  // DISPLAY
  // ==================================================

  if (
    command.equalsIgnoreCase(
      "DISPLAY:ON"
    )
  ) {

    setDisplay(
      true
    );

    return;
  }


  if (
    command.equalsIgnoreCase(
      "DISPLAY:OFF"
    )
  ) {

    setDisplay(
      false
    );

    return;
  }


  // ==================================================
  // SCROLL
  // ==================================================

  if (
    command.equalsIgnoreCase(
      "SCROLL:ON"
    )
  ) {

    setScroll(
      true
    );

    return;
  }


  if (
    command.equalsIgnoreCase(
      "SCROLL:OFF"
    )
  ) {

    setScroll(
      false
    );

    return;
  }


  // ==================================================
  // DIAGNOSTICS
  // ==================================================

  if (
    command.equalsIgnoreCase(
      "RUNTIME:RESET"
    )
  ) {

    resetRuntimeSession();

    return;
  }


  // ==================================================
  // FALLBACK
  // ==================================================

  setMessage(
    command
  );


  if (
    displayMode ==
    MODE_GIF
  ) {

    setDisplayMode(
      MODE_TEXT,
      true
    );
  }
}


// ======================================================
// SCALE SPRITE TO DISPLAY
// ======================================================

void pushScaledSprite() {

  if (
    TEXT_SCALE <= 1
  ) {

    sprite.pushSprite(
      0,
      0
    );

    return;
  }


  const int sourceWidth =
    sprite.width();


  const int sourceHeight =
    sprite.height();


  const int outputWidth =
    sourceWidth
    *
    TEXT_SCALE;


  const int outputHeight =
    sourceHeight
    *
    TEXT_SCALE;


  const int offsetX =
    (
      tft.width()
      -
      outputWidth
    )
    /
    2;


  const int offsetY =
    (
      tft.height()
      -
      outputHeight
    )
    /
    2;


  static uint16_t scaledRow[240];


  // readPixel() คืนค่าสีแบบปกติ (RGB565)
  // แต่จอ ST7789 ต้องการ big-endian
  // ต้อง swap bytes ไม่งั้นสีที่ไม่ใช่ขาว/ดำจะเพี้ยน
  const bool oldSwapBytes =
    tft.getSwapBytes();


  tft.setSwapBytes(
    true
  );


  for (
    int sourceY = 0;
    sourceY < sourceHeight;
    sourceY++
  ) {

    int outputX =
      0;


    for (
      int sourceX = 0;
      sourceX < sourceWidth;
      sourceX++
    ) {

      uint16_t color =
        sprite.readPixel(
          sourceX,
          sourceY
        );


      for (
        int scaleX = 0;
        scaleX < TEXT_SCALE;
        scaleX++
      ) {

        scaledRow[outputX++] =
          color;
      }
    }


    for (
      int scaleY = 0;
      scaleY < TEXT_SCALE;
      scaleY++
    ) {

      tft.pushImage(

        offsetX,

        offsetY
          +
        sourceY
          *
        TEXT_SCALE
          +
        scaleY,

        outputWidth,

        1,

        scaledRow
      );
    }
  }


  tft.setSwapBytes(
    oldSwapBytes
  );
}


// ======================================================
// SETUP
// ======================================================

void setup() {

  if (
    DEBUG_MODE
  ) {

    Serial.begin(
      115200
    );


    delay(
      200
    );


    Serial.println();


    Serial.print(
      "HairClip firmware "
    );


    Serial.println(
      FIRMWARE_VERSION
    );
  }


  // ==================================================
  // BUTTON
  // ==================================================

  pinMode(
    POWER_BUTTON,
    INPUT
  );


  // ==================================================
  // NVS
  // ==================================================

  preferences.begin(
    "hairclip",
    false
  );


  message =
    preferences.getString(
      "message",
      "HELLO WORLD!"
    );


  displayEnabled =
    preferences.getBool(
      "display",
      true
    );


  scrollEnabled =
    preferences.getBool(
      "scroll",
      true
    );


  backgroundRgb =
    preferences.getUInt(
      "bg",
      0x000000
    );


  // ==================================================
  // MUTEX
  // ==================================================

  commandMutex =
    xSemaphoreCreateMutex();


  stateMutex =
    xSemaphoreCreateMutex();


  uploadMutex =
    xSemaphoreCreateMutex();


  // ==================================================
  // BATTERY ADC
  // ==================================================

  pinMode(
    BATTERY_ADC_EN,
    OUTPUT
  );


  digitalWrite(
    BATTERY_ADC_EN,
    HIGH
  );


  pinMode(
    BATTERY_ADC_PIN,
    INPUT
  );


  analogReadResolution(
    12
  );


  analogSetPinAttenuation(
    BATTERY_ADC_PIN,
    ADC_11db
  );


  delay(
    500
  );


  // ==================================================
  // DISPLAY
  // ==================================================

  pinMode(
    TFT_BL,
    OUTPUT
  );


  digitalWrite(
    TFT_BL,
    displayEnabled
      ? HIGH
      : LOW
  );


  tft.init();


  tft.setRotation(
    1
  );


  tft.fillScreen(
    TFT_BLACK
  );


  sprite.setColorDepth(
    16
  );


  sprite.createSprite(
  tft.width() / TEXT_SCALE,
  tft.height() / TEXT_SCALE
);


  sprite.fillSprite(
    TFT_BLACK
  );


  // ==================================================
  // FONT
  // ==================================================

  u8f.begin(
    sprite
  );


  u8f.setFontMode(
    1
  );


  u8f.setFontDirection(
    0
  );


  u8f.setForegroundColor(
    TFT_WHITE
  );


  // ใช้พื้นหลังที่บันทึกไว้
  applyBackground(
    backgroundRgb,
    false
  );


  u8f.setFont(
    u8g2_font_etl24thai_t
  );


  // ==================================================
  // MESSAGE
  // ==================================================

  textWidth =
    measureRichText(
      message
    );


  if (
    !scrollEnabled
    &&
    textWidth >
    sprite.width()
  ) {

    scrollEnabled =
      true;


    preferences.putBool(
      "scroll",
      true
    );
  }


  if (
    scrollEnabled
  ) {

    x =
      sprite.width();

  } else {

    x =
      (
        sprite.width()
        -
        textWidth
      )
      /
      2;
  }


  // ==================================================
  // GIF
  // ==================================================

  // ครั้งแรกจะ format พื้นที่ไฟล์ (ใช้เวลาไม่กี่วินาที)
  fsReady =
    LittleFS.begin(
      true
    );


  gif.begin(
    GIF_PALETTE_RGB565_BE
  );


  loadGifFromFlash();


  setDisplayMode(
    preferences.getUChar(
      "mode",
      0
    )
    ==
    1
      ? MODE_GIF
      : MODE_TEXT,
    false
  );


  // ==================================================
  // POWER
  // ==================================================

  updatePowerReading();


  lastPowerRead =
    millis();


  // ==================================================
  // BLE
  // ==================================================

  BLEDevice::init(
    "HairClip-V1"
  );


  // MTU ใหญ่ = ส่ง GIF เร็วขึ้น
  BLEDevice::setMTU(
    517
  );


  BLEServer *pServer =
    BLEDevice::createServer();


  pServer->setCallbacks(
    new ServerCallbacks()
  );


  BLEService *pService =
    pServer->createService(
      SERVICE_UUID
    );


  BLECharacteristic *pCharacteristic =
    pService->createCharacteristic(

      CHARACTERISTIC_UUID,

      BLECharacteristic::PROPERTY_READ
      |
      BLECharacteristic::PROPERTY_WRITE
      |
      BLECharacteristic::PROPERTY_WRITE_NR
    );


  pCharacteristic->setCallbacks(
    new CommandCallbacks()
  );


  BLECharacteristic *pGifCharacteristic =
    pService->createCharacteristic(

      GIF_DATA_UUID,

      BLECharacteristic::PROPERTY_READ
      |
      BLECharacteristic::PROPERTY_WRITE
    );


  pGifCharacteristic->setCallbacks(
    new GifDataCallbacks()
  );


  pService->start();


  BLEAdvertising *pAdvertising =
    pServer->getAdvertising();


  pAdvertising->addServiceUUID(
    SERVICE_UUID
  );


  pAdvertising->start();


  debugLine(
    "HairClip ready"
  );
}


// ======================================================
// LOOP
// ======================================================

void loop() {

  // ==================================================
  // PHYSICAL POWER BUTTON
  // ==================================================

  if (
    digitalRead(
      POWER_BUTTON
    )
    ==
    LOW
  ) {

    delay(
      50
    );


    if (
      digitalRead(
        POWER_BUTTON
      )
      ==
      LOW
    ) {

      goToSleep();
    }
  }


  // ==================================================
  // BLE COMMAND
  // ==================================================

  String command =
    "";


  bool executeCommand =
    false;


  if (
    xSemaphoreTake(
      commandMutex,
      0
    )
    ==
    pdTRUE
  ) {

    if (
      newCommandReady
    ) {

      command =
        pendingCommand;


      newCommandReady =
        false;


      executeCommand =
        true;
    }


    xSemaphoreGive(
      commandMutex
    );
  }


  if (
    executeCommand
  ) {

    handleCommand(
      command
    );
  }


  // ==================================================
  // POWER UPDATE
  // ==================================================

  if (
    millis()
    -
    lastPowerRead
    >=
    POWER_READ_INTERVAL
  ) {

    updatePowerReading();


    lastPowerRead =
      millis();
  }


  // ==================================================
  // GIF UPLOAD
  // ==================================================

  processGifUpload();


  // ==================================================
  // DISPLAY
  // ==================================================

  if (
    displayEnabled
    &&
    displayMode == MODE_GIF
    &&
    gifReady
  ) {

    serviceGif();

  } else if (
    displayEnabled
  ) {

    sprite.fillSprite(
      backgroundColor
    );


    int baselineY =
      getTextBaselineY();


    drawRichText(
      x,
      baselineY,
      message
    );


    pushScaledSprite();


    if (
      scrollEnabled
    ) {

      x -=
        scrollSpeed;


      if (
        x <
        -textWidth
      ) {

        x =
          sprite.width();
      }
    }
  }


  delay(
    frameDelay
  );
}