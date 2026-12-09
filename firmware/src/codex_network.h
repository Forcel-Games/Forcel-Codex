#pragma once
#include <Arduino.h>

struct UsageWindow {
  uint16_t durationMinutes = 0;
  float usedPercent = 0;
  uint32_t resetsAt = 0;
};

enum class PanelLinkState : uint8_t { WifiSetup, Linking, Ready, Offline, Error };

using NetworkProgressCallback = void (*)(const char *, const char *, const char *);
void networkBegin(NetworkProgressCallback progressCallback = nullptr);
void networkTick();
void retryAuthorization();
PanelLinkState linkState();
bool hasQuota();
bool quotaFresh();
const UsageWindow &fiveHourQuota();
const UsageWindow &weeklyQuota();
String pairingCode();
String wifiName();
String statusLabel();
String lastSyncLabel();
