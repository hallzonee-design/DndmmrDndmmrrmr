/**
 * CYD Internet Radio + Bluetooth A2DP
 * Board: ESP32-2432S028 (Cheap Yellow Display)
 * 
 * Features:
 * - Internet radio streaming
 * - Bluetooth A2DP output to headphones
 * - Large touch buttons
 * - Station presets
 * - WiFi setup portal
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <SPI.h>
#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"
#include "BluetoothA2DPSource.h"

// ============ Pins ============
#define TFT_BL     21
#define TOUCH_CS   33
#define TOUCH_IRQ  36
#define TOUCH_MOSI 32
#define TOUCH_MISO 39
#define TOUCH_CLK  25

// ============ Display & Touch ============
TFT_eSPI tft = TFT_eSPI();
SPIClass touchSPI = SPIClass(VSPI);
XPT2046_Touchscreen ts(TOUCH_CS, TOUCH_IRQ);

// ============ Audio ============
URLStream urlStream;
I2SStream i2s;                    // fallback / not used when A2DP active
BluetoothA2DPSource a2dp;
EncodedAudioStream decoder(&a2dp, new MP3DecoderHelix());
StreamCopy copier(decoder, urlStream);

// ============ Stations ============
struct Station {
  const char* name;
  const char* url;
};

Station stations[] = {
  {"Radio Record",     "http://radiorecord.hostingradio.ru/rr_main96.aacp"},
  {"Europa Plus",      "http://ep128.hostingradio.ru:8030/ep128"},
  {"DFM",              "http://dfm.hostingradio.ru/dfm96.aacp"},
  {"Relax FM",         "http://ic6.101.ru:8000/stream/trust/mp3/128/5"},
  {"Jazz FM",          "http://jazz128.hostingradio.ru:8010/jazz128_320.mp3"},
  {"Rock FM",          "http://rock128.hostingradio.ru:8010/rock128_320.mp3"},
  {"BBC World",        "http://stream.live.vc.bbcmedia.co.uk/bbc_world_service"},
  {"Lofi Hip Hop",     "http://stream.zeno.fm/0r0xa792kwzuv"},
};

const int STATION_COUNT = sizeof(stations) / sizeof(stations[0]);
int currentStation = 0;
bool isPlaying = false;
bool btConnected = false;
int volume = 80;          // 0-100 for A2DP

// ============ UI State ============
enum Screen { SCREEN_MAIN, SCREEN_STATIONS, SCREEN_SETTINGS };
Screen currentScreen = SCREEN_MAIN;

// Colors
#define COL_BG        0x0A0A12
#define COL_CARD      0x161622
#define COL_ACCENT    0x4FC3F7
#define COL_ACCENT2   0x7C4DFF
#define COL_TEXT      0xFFFFFF
#define COL_TEXT_DIM  0x8888AA
#define COL_BTN       0x1E1E2E
#define COL_BTN_ACT   0x2A2A40
#define COL_GREEN     0x00E676
#define COL_RED       0xFF5252

// Button areas (x, y, w, h)
struct Btn {
  int x, y, w, h;
  const char* label;
};

Btn btnPlay   = {20,  200, 90, 55, "PLAY"};
Btn btnPrev   = {120, 200, 90, 55, "PREV"};
Btn btnNext   = {220, 200, 90, 55, "NEXT"};
Btn btnVolUp  = {20,  265, 90, 45, "VOL+"};
Btn btnVolDn  = {120, 265, 90, 45, "VOL-"};
Btn btnList   = {220, 265, 90, 45, "LIST"};

// ============ Forward declarations ============
void drawMainScreen();
void drawStationList();
void playStation(int idx);
void stopPlayback();
void handleTouch();
bool isTouched(Btn& b, int tx, int ty);
void drawButton(Btn& b, bool active = false);
void setVolume(int vol);

// ============ Setup ============
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== CYD Internet Radio + BT ===");

  // Backlight
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  // Display
  tft.init();
  tft.setRotation(1);          // Landscape 320x240
  tft.fillScreen(COL_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.drawString("CYD Radio", 160, 100, 4);
  tft.setTextColor(COL_TEXT_DIM, COL_BG);
  tft.drawString("Starting...", 160, 140, 2);

  // Touch
  touchSPI.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);

  // WiFi Manager
  WiFiManager wm;
  wm.setConfigPortalTimeout(180);
  tft.drawString("Connect to WiFi", 160, 160, 2);
  bool connected = wm.autoConnect("CYD-Radio");
  if (!connected) {
    tft.fillScreen(COL_BG);
    tft.setTextColor(COL_RED, COL_BG);
    tft.drawString("WiFi failed", 160, 120, 4);
    while (true) delay(1000);
  }

  tft.fillScreen(COL_BG);
  tft.setTextColor(COL_GREEN, COL_BG);
  tft.drawString("WiFi OK", 160, 110, 4);
  tft.setTextColor(COL_TEXT_DIM, COL_BG);
  tft.drawString(WiFi.localIP().toString(), 160, 145, 2);
  delay(800);

  // Bluetooth A2DP Source
  Serial.println("Starting Bluetooth A2DP...");
  a2dp.start("CYD-Radio");
  a2dp.set_volume(volume);
  btConnected = true;   // will update later with callback if needed

  // Audio pipeline
  AudioLogger::instance().begin(Serial, AudioLogger::Warning);
  auto cfg = decoder.defaultConfig();
  decoder.begin();

  drawMainScreen();
  playStation(currentStation);
}

// ============ Loop ============
void loop() {
  if (isPlaying) {
    copier.copy();
  }
  handleTouch();
  delay(5);
}

// ============ Playback ============
void playStation(int idx) {
  if (idx < 0) idx = STATION_COUNT - 1;
  if (idx >= STATION_COUNT) idx = 0;
  currentStation = idx;

  stopPlayback();
  delay(100);

  Serial.printf("Playing: %s\n%s\n", stations[idx].name, stations[idx].url);
  urlStream.begin(stations[idx].url, "audio/mp3");
  decoder.begin();
  isPlaying = true;

  drawMainScreen();
}

void stopPlayback() {
  isPlaying = false;
  copier.end();
  urlStream.end();
  decoder.end();
}

void setVolume(int vol) {
  volume = constrain(vol, 0, 100);
  a2dp.set_volume(volume);
  drawMainScreen();
}

// ============ Touch ============
bool isTouched(Btn& b, int tx, int ty) {
  return (tx >= b.x && tx <= b.x + b.w && ty >= b.y && ty <= b.y + b.h);
}

void handleTouch() {
  if (!ts.touched()) return;

  TS_Point p = ts.getPoint();
  // Calibration for typical CYD (adjust if needed)
  int tx = map(p.x, 200, 3800, 0, 320);
  int ty = map(p.y, 200, 3800, 0, 240);
  tx = constrain(tx, 0, 319);
  ty = constrain(ty, 0, 239);

  delay(30); // debounce

  if (currentScreen == SCREEN_MAIN) {
    if (isTouched(btnPlay, tx, ty)) {
      if (isPlaying) {
        stopPlayback();
        isPlaying = false;
      } else {
        playStation(currentStation);
      }
      drawMainScreen();
    }
    else if (isTouched(btnPrev, tx, ty)) {
      playStation(currentStation - 1);
    }
    else if (isTouched(btnNext, tx, ty)) {
      playStation(currentStation + 1);
    }
    else if (isTouched(btnVolUp, tx, ty)) {
      setVolume(volume + 10);
    }
    else if (isTouched(btnVolDn, tx, ty)) {
      setVolume(volume - 10);
    }
    else if (isTouched(btnList, tx, ty)) {
      currentScreen = SCREEN_STATIONS;
      drawStationList();
    }
  }
  else if (currentScreen == SCREEN_STATIONS) {
    // Tap on station row
    int row = (ty - 40) / 28;
    if (row >= 0 && row < STATION_COUNT) {
      playStation(row);
      currentScreen = SCREEN_MAIN;
      drawMainScreen();
    }
    // Back area
    if (ty > 210) {
      currentScreen = SCREEN_MAIN;
      drawMainScreen();
    }
  }

  // Wait release
  while (ts.touched()) delay(10);
}

// ============ Drawing ============
void drawButton(Btn& b, bool active) {
  uint16_t bg = active ? COL_BTN_ACT : COL_BTN;
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 10, bg);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 10, COL_ACCENT);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(COL_TEXT, bg);
  tft.drawString(b.label, b.x + b.w / 2, b.y + b.h / 2, 2);
}

void drawMainScreen() {
  tft.fillScreen(COL_BG);

  // Header
  tft.fillRect(0, 0, 320, 36, COL_CARD);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(COL_ACCENT, COL_CARD);
  tft.drawString("CYD RADIO", 12, 18, 2);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(btConnected ? COL_GREEN : COL_TEXT_DIM, COL_CARD);
  tft.drawString(btConnected ? "BT ON" : "BT --", 308, 18, 2);

  // Station card
  tft.fillRoundRect(12, 50, 296, 70, 12, COL_CARD);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(COL_TEXT_DIM, COL_CARD);
  tft.drawString("NOW PLAYING", 160, 65, 1);
  tft.setTextColor(COL_TEXT, COL_CARD);
  tft.drawString(stations[currentStation].name, 160, 90, 4);

  // Status
  tft.setTextColor(isPlaying ? COL_GREEN : COL_TEXT_DIM, COL_BG);
  tft.drawString(isPlaying ? "PLAYING" : "STOPPED", 160, 140, 2);

  // Volume bar
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(COL_TEXT_DIM, COL_BG);
  tft.drawString("VOL", 20, 170, 1);
  int barW = map(volume, 0, 100, 0, 240);
  tft.fillRoundRect(50, 163, 240, 12, 4, 0x222233);
  tft.fillRoundRect(50, 163, barW, 12, 4, COL_ACCENT);

  // Buttons
  btnPlay.label = isPlaying ? "STOP" : "PLAY";
  drawButton(btnPlay, isPlaying);
  drawButton(btnPrev);
  drawButton(btnNext);
  drawButton(btnVolUp);
  drawButton(btnVolDn);
  drawButton(btnList);
}

void drawStationList() {
  tft.fillScreen(COL_BG);
  tft.fillRect(0, 0, 320, 36, COL_CARD);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(COL_ACCENT, COL_CARD);
  tft.drawString("STATIONS", 160, 18, 2);

  tft.setTextDatum(ML_DATUM);
  for (int i = 0; i < STATION_COUNT; i++) {
    int y = 42 + i * 28;
    uint16_t bg = (i == currentStation) ? COL_BTN_ACT : COL_BG;
    if (i == currentStation) {
      tft.fillRoundRect(8, y - 2, 304, 26, 6, bg);
    }
    tft.setTextColor(i == currentStation ? COL_ACCENT : COL_TEXT, bg);
    tft.drawString(stations[i].name, 16, y + 10, 2);
  }

  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(COL_TEXT_DIM, COL_BG);
  tft.drawString("Tap station or bottom to back", 160, 225, 1);
}
