#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <TFT_eTouch.h>
#include "forcel_logo.h"
#include "codex_network.h"
#include <time.h>

namespace {
// Forcel's ink, bright crest yellow and warm white, with a restrained pink accent.
// The background matches the dark field used by the source crest bitmap.
// Match the unedited source bitmap's dark field, so the crest has no visible tile.
constexpr uint16_t INK = 0x0862;
constexpr uint16_t PANEL = 0x18E4;
constexpr uint16_t LINE = 0x3186;
constexpr uint16_t PAPER = 0xFFFB;
constexpr uint16_t QUIET = 0xBDF7;
constexpr uint16_t GOLD = 0xFE20;
constexpr uint16_t PINK = 0xFE5D;
constexpr uint16_t TRACK = 0x2945;
constexpr int16_t W = 320;
constexpr uint8_t PAGE_COUNT = 3;

TFT_eSPI display;
SPIClass touchBus(HSPI);
TFT_eTouch<TFT_eSPI> touch(display, 33, 0xFF, touchBus);

uint8_t page = 0;
bool touchHeld = false;
int16_t touchStartX = 0;
int16_t touchLastX = 0;
uint32_t lastClockPaint = 0;

struct QuotaRenderState {
  bool initialized = false;
  bool available = false;
  bool visualAnimating = false;
  int free = -1;
  int used = -1;
  float renderedFree = 100.0f;
  float renderedUsed = 0.0f;
  float animationFromFree = 100.0f;
  float animationFromUsed = 0.0f;
  float animationToFree = 100.0f;
  float animationToUsed = 0.0f;
  uint32_t animationStartedAt = 0;
  uint32_t lastAnimationFrameAt = 0;
  String reset;
};
QuotaRenderState quotaRender[2];

struct UiMotion {
  bool navigationActive = false;
  bool headerSweepActive = false;
  bool statusPulseActive = false;
  bool idleGlintActive = false;
  int16_t navigationFromX = 145;
  int16_t navigationToX = 145;
  uint32_t navigationStartedAt = 0;
  uint32_t headerSweepStartedAt = 0;
  uint32_t statusPulseStartedAt = 0;
  uint32_t lastFrameAt = 0;
  uint32_t lastIdleFrameAt = 0;
  uint32_t lastBeaconFrameAt = 0;
};
UiMotion uiMotion;

constexpr uint32_t NAVIGATION_MOTION_MS = 260;
constexpr uint32_t ACCENT_MOTION_MS = 420;
constexpr uint32_t MOTION_FRAME_MS = 24;
constexpr uint32_t QUOTA_VALUE_MOTION_MS = 620;
constexpr uint32_t QUOTA_VALUE_FRAME_MS = 32;
constexpr uint32_t IDLE_SWEEP_CYCLE_MS = 9000;
constexpr uint32_t IDLE_SWEEP_DURATION_MS = 1300;
constexpr uint32_t IDLE_SWEEP_FRAME_MS = 48;
constexpr uint32_t IDLE_BEACON_PERIOD_MS = 3200;
constexpr uint32_t IDLE_BEACON_FRAME_MS = 64;

int remaining(const UsageWindow &window) {
  return constrain(static_cast<int>(lroundf(100.0f - window.usedPercent)), 0, 100);
}

int minutesToReset(const UsageWindow &window) {
  const uint32_t now = static_cast<uint32_t>(time(nullptr));
  if (!now || !window.resetsAt || window.resetsAt <= now) return -1;
  return static_cast<int>((window.resetsAt - now + 59) / 60);
}

String resetText(const UsageWindow &window) {
  const int mins = minutesToReset(window);
  if (mins < 0) return "--";
  if (mins >= 1440) return String(mins / 1440) + "D" + String((mins % 1440) / 60) + "H";
  char text[12];
  snprintf(text, sizeof(text), "%02d:%02d", mins / 60, mins % 60);
  return String(text);
}

String fitBuiltinText(String value, uint8_t font, int16_t maxWidth) {
  bool shortened = false;
  while (!value.isEmpty() && display.textWidth(value, font) > maxWidth) {
    value.remove(value.length() - 1);
    shortened = true;
  }
  while (shortened && !value.isEmpty() && display.textWidth(value + "...", font) > maxWidth) {
    value.remove(value.length() - 1);
  }
  if (shortened) value += "...";
  return value;
}

String fitFreeText(String value, const GFXfont *font, int16_t maxWidth) {
  display.setFreeFont(font);
  bool shortened = false;
  while (!value.isEmpty() && display.textWidth(value) > maxWidth) {
    value.remove(value.length() - 1);
    shortened = true;
  }
  while (shortened && !value.isEmpty() && display.textWidth(value + "...") > maxWidth) {
    value.remove(value.length() - 1);
  }
  if (shortened) value += "...";
  display.setFreeFont(nullptr);
  return value;
}

void freeText(const char *text, int16_t x, int16_t y, const GFXfont *font,
              uint16_t color, uint8_t datum = TL_DATUM) {
  display.setFreeFont(font);
  display.setTextDatum(datum);
  display.setTextColor(color, INK);
  display.drawString(text, x, y);
  display.setFreeFont(nullptr);
  display.setTextDatum(TL_DATUM);
}

void drawForcelLogo(int16_t x, int16_t y) {
  // pushImage passes through TFT_eSPI's byte-swap path. Write the source RGB565
  // values as native color words so black, white and Forcel yellow stay true.
  display.startWrite();
  for (uint16_t row = 0; row < FORCEL_LOGO_HEIGHT; ++row) {
    display.setAddrWindow(x, y + row, x + FORCEL_LOGO_WIDTH - 1, y + row);
    const uint16_t *line = FORCEL_LOGO_72 + row * FORCEL_LOGO_WIDTH;
    for (uint16_t col = 0; col < FORCEL_LOGO_WIDTH; ++col) {
      display.pushColor(pgm_read_word(line + col));
    }
  }
  display.endWrite();
}

float easeOutCubic(float progress) {
  const float inverse = 1.0f - constrain(progress, 0.0f, 1.0f);
  return 1.0f - inverse * inverse * inverse;
}

uint16_t blend565(uint16_t background, uint16_t foreground, uint8_t amount) {
  const uint16_t inverse = 255 - amount;
  const uint32_t red = (((background >> 11) & 0x1F) * inverse +
                        ((foreground >> 11) & 0x1F) * amount + 127) / 255;
  const uint32_t green = (((background >> 5) & 0x3F) * inverse +
                          ((foreground >> 5) & 0x3F) * amount + 127) / 255;
  const uint32_t blue = ((background & 0x1F) * inverse +
                         (foreground & 0x1F) * amount + 127) / 255;
  return static_cast<uint16_t>((red << 11) | (green << 5) | blue);
}

int16_t navigationIndicatorX(uint32_t now) {
  if (!uiMotion.navigationActive) return 145 + page * 14;
  const float progress = static_cast<float>(now - uiMotion.navigationStartedAt) /
                         NAVIGATION_MOTION_MS;
  const float eased = easeOutCubic(progress);
  return static_cast<int16_t>(lroundf(uiMotion.navigationFromX +
                                      (uiMotion.navigationToX - uiMotion.navigationFromX) * eased));
}

uint16_t headerAccentWidth(uint32_t now) {
  if (!uiMotion.headerSweepActive) return 32;
  const uint32_t elapsed = now - uiMotion.headerSweepStartedAt;
  const uint32_t half = ACCENT_MOTION_MS / 2;
  const float progress = elapsed < half
      ? static_cast<float>(elapsed) / half
      : 1.0f - static_cast<float>(elapsed - half) / half;
  return static_cast<uint16_t>(32 + lroundf(166.0f * easeOutCubic(progress)));
}

void drawHeaderAccent(uint16_t goldWidth) {
  display.drawFastHLine(102, 68, 198, LINE);
  display.drawFastHLine(102, 68, goldWidth, GOLD);
  if (uiMotion.idleGlintActive && !uiMotion.headerSweepActive) {
    const uint32_t phase = millis() % IDLE_SWEEP_CYCLE_MS;
    const float progress = static_cast<float>(phase) / IDLE_SWEEP_DURATION_MS;
    const float smooth = progress * progress * (3.0f - 2.0f * progress);
    const int16_t glintX = 134 + lroundf(152.0f * smooth);
    display.drawFastHLine(glintX, 68, 12, GOLD);
  }
}

void drawNavigationIndicator() {
  display.fillRect(138, 226, 44, 14, INK);
  const int16_t activeX = navigationIndicatorX(millis());
  for (uint8_t i = 0; i < PAGE_COUNT; ++i) {
    const int16_t x = 145 + i * 14;
    if (abs(x - activeX) < 5) continue;
    display.fillCircle(x, 232, 1, LINE);
  }
  display.fillRoundRect(activeX - 4, 230, 9, 4, 2, GOLD);
}

void startStatusPulse() {
  uiMotion.statusPulseActive = true;
  uiMotion.statusPulseStartedAt = millis();
}

void drawHeader() {
  display.fillRect(0, 0, W, 78, INK);
  // Draw the crest into the background so it reads as part of the Forcel mark.
  drawForcelLogo(7, 3);
  display.fillRoundRect(88, 19, 3, 39, 1, GOLD);
  freeText("CODEX", 102, 18, &FreeSansBold18pt7b, PAPER);
  display.setTextColor(GOLD, INK);
  display.drawString("FORCEL GAMES  /  USAGE", 104, 50, 1);

  // A quiet live indicator replaces the generic status ornament.
  display.drawCircle(294, 30, 7, LINE);
  display.fillCircle(294, 30, 3, quotaFresh() ? GOLD : PINK);
  drawHeaderAccent(headerAccentWidth(millis()));
}

void redrawStatusIndicator() {
  display.fillCircle(294, 30, 13, INK);
  if (uiMotion.statusPulseActive) {
    const float progress = static_cast<float>(millis() - uiMotion.statusPulseStartedAt) /
                           ACCENT_MOTION_MS;
    const int radius = 7 + lroundf(4.0f * easeOutCubic(progress));
    const uint8_t alpha = static_cast<uint8_t>(120.0f * (1.0f - constrain(progress, 0.0f, 1.0f)));
    display.drawCircle(294, 30, radius, blend565(INK, GOLD, alpha));
  } else if (quotaFresh()) {
    const float phase = static_cast<float>(millis() % IDLE_BEACON_PERIOD_MS) /
                        IDLE_BEACON_PERIOD_MS;
    const float breath = 0.5f - 0.5f * cosf(phase * 6.2831853f);
    const int radius = 8 + lroundf(4.0f * breath);
    const uint8_t alpha = static_cast<uint8_t>(45.0f + 75.0f * breath);
    display.drawCircle(294, 30, radius, blend565(INK, GOLD, alpha));
  }
  display.drawCircle(294, 30, 7, LINE);
  display.fillCircle(294, 30, 3, quotaFresh() ? GOLD : PINK);
}

void drawFooter() {
  display.drawFastHLine(14, 222, 292, LINE);
  if (hasQuota()) {
    // The carousel only appears after real usage data has loaded.
    display.drawLine(20, 232, 24, 228, QUIET);
    display.drawLine(20, 232, 24, 236, QUIET);
    display.drawLine(300, 232, 296, 228, QUIET);
    display.drawLine(300, 232, 296, 236, QUIET);
    drawNavigationIndicator();
  }
}

void updateUiMotion() {
  const uint32_t now = millis();
  const bool eventActive = uiMotion.navigationActive || uiMotion.headerSweepActive ||
                           uiMotion.statusPulseActive;
  const bool eventFrame = eventActive && now - uiMotion.lastFrameAt >= MOTION_FRAME_MS;
  if (eventFrame) {
    uiMotion.lastFrameAt = now;
    if (uiMotion.navigationActive && now - uiMotion.navigationStartedAt >= NAVIGATION_MOTION_MS)
      uiMotion.navigationActive = false;
    if (uiMotion.headerSweepActive && now - uiMotion.headerSweepStartedAt >= ACCENT_MOTION_MS)
      uiMotion.headerSweepActive = false;
    if (uiMotion.statusPulseActive && now - uiMotion.statusPulseStartedAt >= ACCENT_MOTION_MS)
      uiMotion.statusPulseActive = false;
  }

  const bool headerBusy = uiMotion.navigationActive || uiMotion.headerSweepActive;
  const bool idleShouldRun = quotaFresh() && !headerBusy &&
                             (now % IDLE_SWEEP_CYCLE_MS) < IDLE_SWEEP_DURATION_MS;
  const bool idleChanged = idleShouldRun != uiMotion.idleGlintActive;
  uiMotion.idleGlintActive = idleShouldRun;
  const bool idleFrame = idleShouldRun && now - uiMotion.lastIdleFrameAt >= IDLE_SWEEP_FRAME_MS;
  if (idleFrame) uiMotion.lastIdleFrameAt = now;
  const bool beaconFrame = quotaFresh() &&
                           now - uiMotion.lastBeaconFrameAt >= IDLE_BEACON_FRAME_MS;
  if (beaconFrame) uiMotion.lastBeaconFrameAt = now;

  if (eventFrame || idleChanged || idleFrame) {
    display.fillRect(102, 66, 198, 5, INK);
    drawHeaderAccent(headerAccentWidth(now));
  }
  if (eventFrame || beaconFrame) redrawStatusIndicator();
  if (eventFrame) {
    if (hasQuota()) drawNavigationIndicator();
  }
}

void drawRing(int cx, int cy, int radius, float pct) {
  display.drawArc(cx, cy, radius, radius - 7, 0, 360, TRACK, INK, true);
  display.drawArc(cx, cy, radius + 4, radius + 3, 0, 360, LINE, INK, true);
  if (pct > 0) {
    const float clampedPercent = constrain(pct, 0.0f, 100.0f);
    const uint32_t end = 270 + static_cast<uint32_t>(lroundf(360.0f * clampedPercent / 100.0f));
    if (end <= 360) {
      display.drawArc(cx, cy, radius, radius - 7, 270, end, GOLD, INK, true);
    } else {
      // TFT_eSPI clamps arc angles at 360°, so split the sweep at the top.
      display.drawArc(cx, cy, radius, radius - 7, 270, 360, GOLD, INK, true);
      display.drawArc(cx, cy, radius, radius - 7, 0, end - 360, GOLD, INK, true);
    }
  }
}

void drawQuotaFrame(bool isWeek) {
  const uint8_t index = isWeek ? 1 : 0;
  quotaRender[index].initialized = false;

  display.fillRect(0, 78, W, 144, INK);
  display.setTextColor(GOLD, INK);
  display.drawString(isWeek ? "7D  /  WEEK" : "5H  /  SESSION", 18, 86, 2);
  display.setTextDatum(TR_DATUM);
  display.setTextColor(QUIET, INK);
  display.drawString(isWeek ? "WEEKLY LIMIT" : "SESSION LIMIT", 302, 89, 1);
  display.setTextDatum(TL_DATUM);

  display.setTextColor(QUIET, INK);
  display.drawString("FREE", 21, 158, 2);
  display.fillRoundRect(20, 183, 153, 3, 1, TRACK);
  drawRing(257, 139, 37, 0);
  display.setTextDatum(MC_DATUM);
  display.setTextColor(QUIET, INK);
  display.drawString("USED", 257, 153, 1);
  display.setTextDatum(TL_DATUM);

  display.fillRoundRect(16, 194, 288, 24, 6, PANEL);
  display.drawFastVLine(163, 199, 14, LINE);
  display.setTextColor(QUIET, PANEL);
  display.drawString("USED", 28, 201, 1);
  display.drawString("RESETS", 178, 201, 1);
}

void drawQuotaVisuals(bool available, float freePercent, float usedPercent) {
  const int free = available
      ? constrain(static_cast<int>(lroundf(freePercent)), 0, 100) : -1;
  const int used = available
      ? constrain(static_cast<int>(lroundf(usedPercent)), 0, 100) : -1;
  const String freeLabel = available ? String(free) : "--";
  const int16_t percentX = 17 + display.textWidth(freeLabel, 7) + 4;
  display.fillRect(12, 101, 193, 56, INK);
  display.setTextColor(available ? GOLD : QUIET, INK);
  display.drawString(freeLabel, 17, 104, 7);
  display.setTextColor(PAPER, INK);
  display.drawString("%", percentX, 130, 4);

  display.fillRoundRect(20, 183, 153, 3, 1, TRACK);
  if (available && freePercent > 0.0f) {
    const int filled = constrain(static_cast<int>(lroundf(153.0f * freePercent / 100.0f)), 0, 153);
    display.fillRoundRect(20, 183, filled, 3, 1, GOLD);
    if (filled > 0 && filled < 153) display.fillCircle(19 + filled, 184, 1, PAPER);
  }

  display.fillCircle(257, 139, 42, INK);
  drawRing(257, 139, 37, available ? usedPercent : 0.0f);
  display.setTextDatum(MC_DATUM);
  display.setTextColor(available ? PAPER : QUIET, INK);
  display.drawString(available ? String(used) + "%" : "--", 257, 134, 2);
  display.setTextColor(QUIET, INK);
  display.drawString("USED", 257, 153, 1);
  display.setTextDatum(TL_DATUM);

  display.fillRect(72, 196, 84, 20, PANEL);
  display.setTextColor(PAPER, PANEL);
  display.drawString(available ? String(used) + "%" : "--", 78, 199, 2);
}

void drawQuotaValues(const UsageWindow &window, bool isWeek) {
  const uint8_t index = isWeek ? 1 : 0;
  QuotaRenderState &last = quotaRender[index];
  const bool available = hasQuota() && window.durationMinutes > 0;
  const int free = available ? remaining(window) : -1;
  const int used = available ? constrain(static_cast<int>(lroundf(window.usedPercent)), 0, 100) : -1;
  const String reset = available ? resetText(window) : "--";

  const bool valuesChanged = last.available != available || last.free != free || last.used != used;
  if (!last.initialized || valuesChanged) {
    if (valuesChanged && available) {
      last.animationFromUsed = last.available ? last.renderedUsed : 0.0f;
      last.animationFromFree = last.available ? last.renderedFree : 100.0f;
      last.animationToUsed = constrain(window.usedPercent, 0.0f, 100.0f);
      last.animationToFree = 100.0f - last.animationToUsed;
      last.animationStartedAt = millis();
      last.lastAnimationFrameAt = 0;
      last.visualAnimating = fabsf(last.animationToUsed - last.animationFromUsed) > 0.05f;
      last.renderedUsed = last.animationFromUsed;
      last.renderedFree = last.animationFromFree;
      if (last.visualAnimating) {
        drawQuotaVisuals(true, last.renderedFree, last.renderedUsed);
      } else {
        last.renderedUsed = last.animationToUsed;
        last.renderedFree = last.animationToFree;
        drawQuotaVisuals(true, last.renderedFree, last.renderedUsed);
      }
    } else {
      last.visualAnimating = false;
      last.renderedUsed = available ? constrain(window.usedPercent, 0.0f, 100.0f) : 0.0f;
      last.renderedFree = 100.0f - last.renderedUsed;
      drawQuotaVisuals(available, last.renderedFree, last.renderedUsed);
    }
  }
  if (!last.initialized || last.reset != reset) {
    display.fillRect(220, 196, 80, 20, PANEL);
    display.setTextColor(GOLD, PANEL);
    display.setTextDatum(TR_DATUM);
    display.drawString(reset, 294, 199, 2);
    display.setTextDatum(TL_DATUM);
  }
  last.initialized = true;
  last.available = available;
  last.free = free;
  last.used = used;
  last.reset = reset;
}

void updateQuotaValueMotion() {
  if (page >= 2) return;
  QuotaRenderState &state = quotaRender[page];
  if (!state.visualAnimating) return;
  const uint32_t now = millis();
  if (now - state.lastAnimationFrameAt < QUOTA_VALUE_FRAME_MS) return;
  state.lastAnimationFrameAt = now;
  const float progress = constrain(static_cast<float>(now - state.animationStartedAt) /
                                   QUOTA_VALUE_MOTION_MS, 0.0f, 1.0f);
  const float eased = easeOutCubic(progress);
  state.renderedUsed = state.animationFromUsed +
      (state.animationToUsed - state.animationFromUsed) * eased;
  state.renderedFree = state.animationFromFree +
      (state.animationToFree - state.animationFromFree) * eased;
  drawQuotaVisuals(true, state.renderedFree, state.renderedUsed);
  if (progress >= 1.0f) state.visualAnimating = false;
}

void drawQuotaPage(const UsageWindow &window, bool isWeek) {
  drawHeader();
  drawQuotaFrame(isWeek);
  drawQuotaValues(window, isWeek);
  drawFooter();
}

void drawConnectionValues() {
  const bool online = quotaFresh();
  if (linkState() == PanelLinkState::Linking) return;
  display.fillRect(29, 181, 262, 20, PANEL);
  display.setTextColor(GOLD, PANEL);
  display.drawString(online ? "UPDATED" : "LAST UPDATE", 31, 184, 1);
  display.setTextDatum(TR_DATUM);
  display.setTextColor(PAPER, PANEL);
  display.drawString(lastSyncLabel(), 287, 180, 2);
  display.setTextDatum(TL_DATUM);
}

void drawConnectionPage() {
  drawHeader();
  display.fillRect(0, 78, W, 144, INK);
  display.setTextColor(GOLD, INK);
  display.drawString("CONNECTION", 18, 87, 2);

  display.fillRoundRect(16, 112, 288, 95, 9, PANEL);
  display.drawRoundRect(16, 112, 288, 95, 9, LINE);
  const bool online = quotaFresh();
  display.fillCircle(35, 136, 5, online ? GOLD : PINK);
  const String stateLine = fitFreeText(statusLabel(), &FreeSansBold12pt7b, 238);
  freeText(stateLine.c_str(), 49, 123, &FreeSansBold12pt7b, PAPER);
  display.setTextColor(QUIET, PANEL);
  if (linkState() == PanelLinkState::Linking) {
    display.drawString("auth.openai.com/codex/device", 31, 151, 1);
  } else {
    const String networkName = wifiName().isEmpty() ? "WI-FI" : fitBuiltinText(wifiName(), 2, 250);
    display.drawString(networkName, 31, 151, 2);
  }
  display.drawFastHLine(31, 176, 258, LINE);
  if (linkState() == PanelLinkState::Linking) {
    display.setTextDatum(MC_DATUM);
    display.setTextColor(GOLD, PANEL);
    display.drawString(pairingCode(), 160, 191, 4);
    display.setTextDatum(TL_DATUM);
  } else {
    drawConnectionValues();
    if (linkState() == PanelLinkState::Error &&
        statusLabel().indexOf("tap to retry") >= 0) {
      display.setTextDatum(MC_DATUM);
      display.setTextColor(GOLD, INK);
      display.drawString("TAP TO RETRY", 160, 191, 1);
      display.setTextDatum(TL_DATUM);
    }
  }
  drawFooter();
}

void drawPage() {
  display.fillScreen(INK);
  if (page == 0) drawQuotaPage(fiveHourQuota(), false);
  else if (page == 1) drawQuotaPage(weeklyQuota(), true);
  else drawConnectionPage();
}

void redrawLiveData() {
  if (page < 2) {
    // Update only changed digits, bars or dial; preserve the entire screen layout.
    redrawStatusIndicator();
    drawQuotaValues(page == 0 ? fiveHourQuota() : weeklyQuota(), page == 1);
  } else {
    drawConnectionPage();
  }
}

void setPage(uint8_t nextPage) {
  if (nextPage >= PAGE_COUNT || nextPage == page) return;
  if (!hasQuota() && nextPage != 2) return;
  const uint32_t now = millis();
  uiMotion.navigationFromX = 145 + page * 14;
  uiMotion.navigationToX = 145 + nextPage * 14;
  uiMotion.navigationStartedAt = now;
  uiMotion.navigationActive = true;
  uiMotion.headerSweepStartedAt = now;
  uiMotion.headerSweepActive = true;
  uiMotion.idleGlintActive = false;
  startStatusPulse();
  page = nextPage;
  drawPage();
}

void handleSwipe() {
  int16_t x = 0, y = 0;
  const bool down = touch.getXY(x, y);
  if (down && !touchHeld) {
    touchHeld = true;
    touchStartX = x;
    touchLastX = x;
  } else if (down && touchHeld) {
    touchLastX = x;
  } else if (!down && touchHeld) {
    touchHeld = false;
    const int16_t delta = touchLastX - touchStartX;
    if (abs(delta) >= 55) {
      if (hasQuota()) {
        if (delta < 0) setPage((page + 1) % PAGE_COUNT);
        else setPage((page + PAGE_COUNT - 1) % PAGE_COUNT);
      }
    } else if (page == 2 && linkState() == PanelLinkState::Error) {
      retryAuthorization();
    }
  }
}

void drawStartupProgress(const char *title, const char *firstLine, const char *secondLine) {
  display.fillScreen(INK);
  drawForcelLogo(124, 18);
  display.setTextDatum(MC_DATUM);
  display.setTextColor(GOLD, INK);
  display.drawString(title, 160, 113, 4);
  display.setTextColor(PAPER, INK);
  display.drawString(firstLine, 160, 153, 2);
  display.setTextColor(QUIET, INK);
  display.drawString(secondLine, 160, 181, 2);
  display.setTextDatum(TL_DATUM);
}
}  // namespace

void setup() {
  Serial.begin(115200);
  setCpuFrequencyMhz(80);
  Serial.printf("Forcel reset reason: %d\n", static_cast<int>(esp_reset_reason()));
  pinMode(21, OUTPUT);
  digitalWrite(21, LOW);
  display.init();
  digitalWrite(21, HIGH);
  display.setRotation(1);
  display.setSwapBytes(true);
  display.fillScreen(INK);

  touchBus.begin(25, 39, 32, 33);
  touch.init();
  TFT_eTouchBase::Calibation calibration = {233, 3785, 3731, 120, 2};
  touch.setCalibration(calibration);

  networkBegin(drawStartupProgress);
  page = hasQuota() ? 0 : 2;
  drawPage();
}

void loop() {
  networkTick();
  handleSwipe();
  const uint32_t now = millis();
  static uint32_t priorState = 255;
  static bool priorHasQuota = false;
  const uint32_t currentState = static_cast<uint32_t>(linkState());
  if (hasQuota() && !priorHasQuota) {
    priorHasQuota = true;
    page = 0;
    priorState = currentState;
    drawPage();
  } else if (currentState != priorState) {
    priorState = currentState;
    startStatusPulse();
    redrawLiveData();
  }
  if (hasQuota() && now - lastClockPaint >= 60000) {
    lastClockPaint = now;
    if (page < 2) {
      drawQuotaValues(page == 0 ? fiveHourQuota() : weeklyQuota(), page == 1);
    } else {
      drawConnectionValues();
    }
  }
  updateQuotaValueMotion();
  updateUiMotion();
  delay(8);
}
