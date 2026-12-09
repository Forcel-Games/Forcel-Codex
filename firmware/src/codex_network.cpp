#include "codex_network.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <time.h>
#include <memory>
#include <mbedtls/base64.h>

namespace {
constexpr char CLIENT_ID[] = "app_EMoamEEZ73f0CkXaXp7hrann";
constexpr char ACCOUNT_BASE[] = "https://auth.openai.com/api/accounts";
constexpr char USAGE_URL[] = "https://chatgpt.com/backend-api/wham/usage";
constexpr char REDIRECT_URI[] = "https://auth.openai.com/deviceauth/callback";
constexpr char TOKEN_URL[] = "https://auth.openai.com/oauth/token";
constexpr uint32_t USAGE_POLL_MS = 60000;

#include "trusted_roots.h"

Preferences prefs;
UsageWindow quota5h;
UsageWindow quotaWeek;
PanelLinkState state = PanelLinkState::WifiSetup;
String accessToken;
String refreshToken;
String accountId;
String deviceAuthId;
String userCode;
String verifier;
String authorizationCode;
String wifiSsid;
String status = "Connecting";
uint32_t accessExpiresAt = 0;
uint32_t lastTokenRefreshAt = 0;
uint32_t nextUsageAttemptAt = 0;
uint32_t usageRetryDelayMs = 15000;
uint32_t nextDevicePollAt = 0;
uint32_t devicePollSeconds = 5;
uint32_t lastQuotaAt = 0;
uint32_t nextRecoveryAt = 0;
uint32_t nextRefreshAttemptAt = 0;
uint32_t nextWifiReconnectAt = 0;
bool quotaAvailable = false;
NetworkProgressCallback startupProgress = nullptr;

String readStoredString(const char *key) {
  return prefs.isKey(key) ? prefs.getString(key, "") : String();
}

void removeStoredKey(const char *key) {
  if (prefs.isKey(key)) prefs.remove(key);
}

void clearPendingAuth() {
  deviceAuthId = "";
  userCode = "";
  verifier = "";
  authorizationCode = "";
  removeStoredKey("device_id");
  removeStoredKey("user_code");
  removeStoredKey("code_verifier");
  removeStoredKey("auth_code");
}

void clearSavedTokens() {
  accessToken = "";
  refreshToken = "";
  accountId = "";
  accessExpiresAt = 0;
  removeStoredKey("access");
  removeStoredKey("refresh");
  removeStoredKey("account");
  removeStoredKey("expires");
}

bool persistPendingAuth() {
  prefs.putString("device_id", deviceAuthId);
  prefs.putString("user_code", userCode);
  prefs.putString("code_verifier", verifier);
  prefs.putString("auth_code", authorizationCode);
  return prefs.getString("device_id", "") == deviceAuthId &&
         prefs.getString("user_code", "") == userCode &&
         prefs.getString("code_verifier", "") == verifier &&
         prefs.getString("auth_code", "") == authorizationCode;
}

bool epochReady() { return time(nullptr) > 1700000000; }

bool deadlineReached(uint32_t deadline) {
  return static_cast<int32_t>(millis() - deadline) >= 0;
}

void scheduleUsageRetry() {
  nextUsageAttemptAt = millis() + usageRetryDelayMs;
  usageRetryDelayMs = min<uint32_t>(usageRetryDelayMs * 2, 300000);
}

String oauthErrorCode(const String &body) {
  DynamicJsonDocument doc(512);
  if (deserializeJson(doc, body)) return "respuesta-no-json";
  JsonVariantConst error = doc["error"];
  if (error.is<JsonObjectConst>()) {
    const char *code = error["code"] | error["type"] | "";
    return *code ? String(code) : String("error-without-code");
  }
  if (error.is<const char *>()) return String(error.as<const char *>());
  const char *detail = doc["detail"] | "";
  return *detail ? String("detail-without-code") : String("no-code");
}

String urlEncode(const String &input) {
  String out;
  out.reserve(input.length() * 3);
  const char *hex = "0123456789ABCDEF";
  for (size_t i = 0; i < input.length(); ++i) {
    const uint8_t c = static_cast<uint8_t>(input[i]);
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

int request(const char *url, const String &method, const String &body,
            const char *contentType, String &response, bool usage = false) {
  WiFiClientSecure tls;
  // Keep certificate verification enabled while trusting the current roots
  // used by both auth.openai.com and chatgpt.com.
  if (!epochReady()) {
    status = "Syncing clock";
    return -2;
  }
  tls.setCACert(OPENAI_TRUSTED_ROOTS);
  HTTPClient http;
  http.setConnectTimeout(12000);
  http.setTimeout(15000);
  if (!http.begin(tls, url)) return -1;
  http.addHeader("Accept", "application/json");
  if (contentType && *contentType) http.addHeader("Content-Type", contentType);
  if (usage) {
    http.addHeader("Authorization", "Bearer " + accessToken);
    http.addHeader("ChatGPT-Account-Id", accountId);
    http.addHeader("Origin", "https://chatgpt.com");
    http.addHeader("Referer", "https://chatgpt.com/");
    http.addHeader("User-Agent", "Codex/1.0 (Forcel Games Usage Panel)");
  }
  const int code = method == "GET" ? http.GET() : http.POST(body);
  Serial.printf("Forcel request status: %d\n", code);
  if (code < 0) {
    char tlsError[128] = {};
    if (tls.lastError(tlsError, sizeof(tlsError)))
      Serial.printf("Forcel TLS transport error: %s\n", tlsError);
  }
  if (code > 0) response = http.getString();
  http.end();
  return code;
}

bool requestUserCode() {
  DynamicJsonDocument input(512);
  input["client_id"] = CLIENT_ID;
  String body;
  serializeJson(input, body);
  String response;
  const int code = request((String(ACCOUNT_BASE) + "/deviceauth/usercode").c_str(),
                           "POST", body, "application/json", response);
  if (code != 200) {
    Serial.printf("Forcel device-code request failed: HTTP %d\n", code);
    status = "Couldn't start sign-in";
    state = PanelLinkState::Error;
    nextRecoveryAt = millis() + 30000;
    return false;
  }
  DynamicJsonDocument result(1024);
  if (deserializeJson(result, response)) {
    state = PanelLinkState::Error;
    status = "Invalid sign-in response";
    nextRecoveryAt = millis() + 30000;
    return false;
  }
  deviceAuthId = result["device_auth_id"] | "";
  userCode = result["user_code"] | result["usercode"] | "";
  devicePollSeconds = result["interval"] | 5;
  verifier = "";
  authorizationCode = "";
  if (deviceAuthId.isEmpty() || userCode.isEmpty()) {
    state = PanelLinkState::Error;
    status = "Sign-in code unavailable";
    nextRecoveryAt = millis() + 30000;
    return false;
  }
  if (!persistPendingAuth()) {
    Serial.println("Forcel could not persist pending device authorization");
    state = PanelLinkState::Error;
    status = "Couldn't save sign-in";
    nextRecoveryAt = millis() + 30000;
    return false;
  }
  prefs.putUInt("poll_secs", devicePollSeconds);
  state = PanelLinkState::Linking;
  status = "Authorize Codex";
  nextDevicePollAt = millis() + 1000;
  return true;
}

bool extractAccountId(const String &jwt, String &out) {
  const int first = jwt.indexOf('.');
  const int second = jwt.indexOf('.', first + 1);
  if (first < 0 || second < 0) return false;
  String payload = jwt.substring(first + 1, second);
  payload.replace('-', '+');
  payload.replace('_', '/');
  while ((payload.length() % 4) != 0) payload += '=';
  const size_t decodedCapacity = (payload.length() * 3) / 4 + 4;
  std::unique_ptr<uint8_t[]> decoded(new uint8_t[decodedCapacity]);
  size_t decodedLength = 0;
  if (mbedtls_base64_decode(decoded.get(), decodedCapacity, &decodedLength,
                            reinterpret_cast<const unsigned char *>(payload.c_str()),
                            payload.length()) != 0) return false;
  DynamicJsonDocument claims(8192);
  const DeserializationError parseError = deserializeJson(claims, decoded.get(), decodedLength);
  if (parseError) {
    Serial.printf("Forcel identity token parse failed: %s (%u bytes)\n",
                  parseError.c_str(), static_cast<unsigned>(decodedLength));
    return false;
  }
  JsonObject auth = claims["https://api.openai.com/auth"];
  out = auth["chatgpt_account_id"] | "";
  if (out.isEmpty()) Serial.println("Forcel identity token has no ChatGPT account id claim");
  return !out.isEmpty();
}

bool storeTokens(DynamicJsonDocument &tokenDoc) {
  accessToken = tokenDoc["access_token"] | "";
  refreshToken = tokenDoc["refresh_token"] | refreshToken;
  const String identityToken = tokenDoc["id_token"] | "";
  if (accessToken.isEmpty() || refreshToken.isEmpty()) {
    Serial.printf("Forcel token response incomplete (access=%u refresh=%u)\n",
                  accessToken.length(), refreshToken.length());
    return false;
  }
  if (accountId.isEmpty()) {
    if (identityToken.isEmpty()) {
      Serial.println("Forcel initial sign-in response has no identity token");
      return false;
    }
    if (!extractAccountId(identityToken, accountId) && !extractAccountId(accessToken, accountId)) {
      Serial.println("Forcel could not read account id from returned tokens");
      return false;
    }
  }
  const uint32_t now = static_cast<uint32_t>(time(nullptr));
  const uint32_t expiresIn = tokenDoc["expires_in"] | 3600;
  accessExpiresAt = now + expiresIn;
  prefs.putString("access", accessToken);
  prefs.putString("refresh", refreshToken);
  prefs.putString("account", accountId);
  prefs.putUInt("expires", accessExpiresAt);
  const bool accessSaved = prefs.getString("access", "") == accessToken;
  const bool refreshSaved = prefs.getString("refresh", "") == refreshToken;
  const bool accountSaved = prefs.getString("account", "") == accountId;
  const bool expirySaved = prefs.getUInt("expires", 0) == accessExpiresAt;
  if (!accessSaved || !refreshSaved || !accountSaved || !expirySaved) {
    Serial.printf("Forcel token persistence failed: access=%d refresh=%d account=%d expiry=%d; lengths=%u/%u/%u\n",
                  accessSaved, refreshSaved, accountSaved, expirySaved,
                  accessToken.length(), refreshToken.length(), accountId.length());
    return false;
  }
  clearPendingAuth();
  nextRefreshAttemptAt = 0;
  lastTokenRefreshAt = millis();
  Serial.printf("Forcel session saved: now=%lu expires_in=%lu access_exp=%lu\n",
                static_cast<unsigned long>(now), static_cast<unsigned long>(expiresIn),
                static_cast<unsigned long>(accessExpiresAt));
  status = "Session active";
  state = PanelLinkState::Ready;
  return true;
}

bool exchangeDeviceCode() {
  String response;
  if (authorizationCode.isEmpty()) {
    DynamicJsonDocument poll(512);
    poll["device_auth_id"] = deviceAuthId;
    poll["user_code"] = userCode;
    String body;
    serializeJson(poll, body);
    const int code = request((String(ACCOUNT_BASE) + "/deviceauth/token").c_str(),
                             "POST", body, "application/json", response);
    if (code == 403) {
      const String error = oauthErrorCode(response);
      Serial.printf("Forcel device authorization poll: HTTP 403 (%s)\n", error.c_str());
      if (error.indexOf("authorization_pending") >= 0 || error == "pending") {
        state = PanelLinkState::Linking;
        status = "Authorize Codex";
        return false;
      }
      if (error.indexOf("slow_down") >= 0) {
        devicePollSeconds = min<uint32_t>(devicePollSeconds + 5, 30);
        prefs.putUInt("poll_secs", devicePollSeconds);
        return false;
      }
      if (error.indexOf("user_code_expired") >= 0 ||
          error.indexOf("authorization_expired") >= 0 ||
          error.indexOf("expired_token") >= 0) {
        Serial.println("Forcel device code expired; starting one fresh pairing attempt");
        clearPendingAuth();
        state = PanelLinkState::Error;
        status = "Refreshing code";
        nextRecoveryAt = millis() + 1000;
        return false;
      }
      if (error.indexOf("access_denied") >= 0 || error.indexOf("expired_token") >= 0 ||
          error.indexOf("invalid_grant") >= 0 || error.indexOf("invalid_request") >= 0) {
        clearPendingAuth();
      }
      state = PanelLinkState::Error;
      status = "Authorization not confirmed; tap to retry";
      nextRecoveryAt = 0;
      return false;
    }
    if (code == 404 || code == 410) {
      clearPendingAuth();
      state = PanelLinkState::Error;
      status = "Refreshing code";
      nextRecoveryAt = millis() + 1000;
      Serial.printf("Forcel device authorization expired: HTTP %d\n", code);
      return false;
    }
    if (code != 200) {
      Serial.printf("Forcel device authorization poll failed: HTTP %d\n", code);
      state = PanelLinkState::Error;
      status = "Retrying authorization";
      nextRecoveryAt = millis() + 30000;
      return false;
    }
    DynamicJsonDocument deviceResult(1536);
    if (deserializeJson(deviceResult, response)) return false;
    authorizationCode = deviceResult["authorization_code"] | "";
    verifier = deviceResult["code_verifier"] | "";
    if (authorizationCode.isEmpty() || verifier.isEmpty()) {
      state = PanelLinkState::Error;
      status = "Invalid sign-in response";
      nextRecoveryAt = millis() + 30000;
      return false;
    }
    if (!persistPendingAuth()) {
      Serial.println("Forcel could not persist authorization exchange");
      state = PanelLinkState::Error;
      status = "Couldn't save sign-in";
      nextRecoveryAt = millis() + 30000;
      return false;
    }
  }
  if (authorizationCode.isEmpty() || verifier.isEmpty()) {
    state = PanelLinkState::Error;
    status = "Invalid sign-in response";
    nextRecoveryAt = millis() + 30000;
    return false;
  }
  String form = "grant_type=authorization_code&client_id=" + urlEncode(CLIENT_ID) +
                "&code=" + urlEncode(authorizationCode) +
                "&code_verifier=" + urlEncode(verifier) +
                "&redirect_uri=" + urlEncode(REDIRECT_URI);
  const int tokenCode = request(TOKEN_URL,
                                "POST", form, "application/x-www-form-urlencoded", response);
  if (tokenCode != 200) {
    Serial.printf("Forcel token exchange failed: HTTP %d\n", tokenCode);
    state = PanelLinkState::Error;
    if (tokenCode == 400 || tokenCode == 401 || tokenCode == 403) {
      clearPendingAuth();
      status = "Sign-in expired; tap to retry";
      nextRecoveryAt = 0;
    } else {
      status = "Retrying sign-in";
      nextRecoveryAt = millis() + 30000;
    }
    return false;
  }
  DynamicJsonDocument tokenDoc(8192);
  const DeserializationError tokenParseError = deserializeJson(tokenDoc, response);
  if (tokenParseError) {
    Serial.printf("Forcel token response parse failed: %s (%u bytes)\n",
                  tokenParseError.c_str(), static_cast<unsigned>(response.length()));
    clearPendingAuth();  // Authorization codes are single-use; do not replay after HTTP 200.
    state = PanelLinkState::Error;
    status = "Session not saved; tap to retry";
    nextRecoveryAt = 0;
    return false;
  }
  if (!storeTokens(tokenDoc)) {
    clearPendingAuth();  // The one-time authorization code has already been consumed.
    state = PanelLinkState::Error;
    status = "Session not saved; tap to retry";
    nextRecoveryAt = 0;
    return false;
  }
  return true;
}

bool refreshAccessToken() {
  if (refreshToken.isEmpty()) return false;
  const String form = "grant_type=refresh_token&client_id=" + urlEncode(CLIENT_ID) +
                      "&refresh_token=" + urlEncode(refreshToken);
  String response;
  const int code = request(TOKEN_URL,
                           "POST", form, "application/x-www-form-urlencoded", response);
  if (code != 200) {
    const String error = oauthErrorCode(response);
    Serial.printf("Forcel token refresh failed: HTTP %d (%s)\n", code, error.c_str());
    const bool invalidRefresh = code == 401 || error.indexOf("invalid_grant") >= 0 ||
                                error.indexOf("invalid_refresh_token") >= 0 ||
                                error.indexOf("refresh_token_expired") >= 0 ||
                                error.indexOf("refresh_token_invalidated") >= 0;
    if (invalidRefresh) {
      clearSavedTokens();
      state = PanelLinkState::Error;
      status = "Session expired; tap to reauthorize";
      nextRecoveryAt = 0;
    } else {
      state = PanelLinkState::Ready;
      status = "Retrying sync";
      nextRefreshAttemptAt = millis() + 60000;
    }
    return false;
  }
  DynamicJsonDocument tokenDoc(8192);
  const DeserializationError parseError = deserializeJson(tokenDoc, response);
  if (parseError) {
    Serial.printf("Forcel refresh response parse failed: %s (%u bytes)\n",
                  parseError.c_str(), static_cast<unsigned>(response.length()));
    state = PanelLinkState::Ready;
    status = "Retrying sync";
    nextRefreshAttemptAt = millis() + 60000;
    return false;
  }
  if (!storeTokens(tokenDoc)) {
    state = PanelLinkState::Ready;
    status = "Retrying sync";
    nextRefreshAttemptAt = millis() + 60000;
    return false;
  }
  return true;
}

void parseWindow(JsonVariantConst raw, UsageWindow &out) {
  if (raw.isNull()) return;
  out.usedPercent = constrain(static_cast<float>(raw["used_percent"] | 0.0), 0.0f, 100.0f);
  const uint32_t seconds = raw["limit_window_seconds"] | 0;
  out.durationMinutes = seconds ? static_cast<uint16_t>(seconds / 60) : 0;
  out.resetsAt = raw["reset_at"] | 0;
}

bool fetchUsage() {
  String response;
  const int code = request(USAGE_URL, "GET", "", "", response, true);
  if (code == 401) {
    const String error = oauthErrorCode(response);
    Serial.printf("Forcel usage authorization rejected: HTTP 401 (%s); now=%lu access_exp=%lu\n",
                  error.c_str(), static_cast<unsigned long>(time(nullptr)),
                  static_cast<unsigned long>(accessExpiresAt));
    const bool refreshCooldownElapsed = lastTokenRefreshAt == 0 ||
        static_cast<uint32_t>(millis() - lastTokenRefreshAt) >= 60000;
    if (refreshCooldownElapsed && deadlineReached(nextRefreshAttemptAt) && refreshAccessToken())
      return fetchUsage();
    if (state == PanelLinkState::Ready) {
      status = "Usage unavailable";
      scheduleUsageRetry();
    }
    return false;
  }
  if (code != 200) {
    Serial.printf("Forcel usage read failed: HTTP %d\n", code);
    if (code == -2) {
      scheduleUsageRetry();
      return false;
    }
    if (code == 403) status = "Usage unavailable";
    else if (code >= 500 || code < 0) status = "Retrying sync";
    else status = "No usage data";
    scheduleUsageRetry();
    return false;
  }

  DynamicJsonDocument doc(4096);
  if (deserializeJson(doc, response)) {
    status = "Invalid usage response";
    scheduleUsageRetry();
    return false;
  }
  JsonVariantConst limits = doc["rate_limit"];
  if (limits.isNull()) {
    status = "Usage data unavailable";
    scheduleUsageRetry();
    return false;
  }
  UsageWindow first, second;
  parseWindow(limits["primary_window"], first);
  parseWindow(limits["secondary_window"], second);
  quota5h = {};
  quotaWeek = {};
  for (const UsageWindow *window : {&first, &second}) {
    if (window->durationMinutes == 0) continue;
    if (window->durationMinutes >= 2880) quotaWeek = *window;
    else quota5h = *window;
  }
  quotaAvailable = quota5h.durationMinutes > 0 || quotaWeek.durationMinutes > 0;
  if (!quotaAvailable) {
    status = "Usage data unavailable";
    scheduleUsageRetry();
    return false;
  }
  lastQuotaAt = millis();
  nextUsageAttemptAt = lastQuotaAt + USAGE_POLL_MS;
  usageRetryDelayMs = 15000;
  nextRecoveryAt = 0;
  status = "Synced";
  state = PanelLinkState::Ready;
  return true;
}
}  // namespace

void networkBegin(NetworkProgressCallback progressCallback) {
  startupProgress = progressCallback;
  if (startupProgress)
    startupProgress("FORCEL CODEX", "CONNECTING TO WI-FI", "PLEASE WAIT");
  prefs.begin("forcel-codex", false);
  accessToken = readStoredString("access");
  refreshToken = readStoredString("refresh");
  accountId = readStoredString("account");
  // Remove the identity token written by older firmware; it is only needed
  // temporarily while completing a new authorization.
  removeStoredKey("idtoken");
  accessExpiresAt = prefs.isKey("expires") ? prefs.getUInt("expires", 0) : 0;
  deviceAuthId = readStoredString("device_id");
  userCode = readStoredString("user_code");
  verifier = readStoredString("code_verifier");
  authorizationCode = readStoredString("auth_code");
  devicePollSeconds = prefs.isKey("poll_secs") ? prefs.getUInt("poll_secs", 5) : 5;

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFiManager manager;
  // WiFiManager's debug output includes the saved network name. Keep serial
  // diagnostics free of personal network details in public builds.
  manager.setDebugOutput(false);
  manager.setTitle("FORCEL GAMES · CODEX");
  manager.setCustomHeadElement(
      "<meta name='theme-color' content='#080c10'><style>"
      "*{box-sizing:border-box}body{margin:0;background:#080c10!important;color:#fff3d8!important;"
      "font-family:Inter,-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif}"
      ".wrap{max-width:520px;margin:22px auto!important;padding:24px!important;"
      "background:#12121b!important;border:1px solid #343441;border-radius:18px;"
      "box-shadow:0 18px 60px #0008}h1,h2{color:#fbcd09!important;letter-spacing:.04em}"
      "h1{font-size:1.5rem}.msg{border-radius:10px!important}"
      "button,.btn{background:#fbcd09!important;color:#12121b!important;border:0!important;"
      "border-radius:999px!important;font-weight:800!important;padding:12px 20px!important;"
      "box-shadow:0 6px 22px #fbcd0930}input,select{background:#1b1b26!important;"
      "color:#fff3d8!important;border:1px solid #4b4a58!important;border-radius:10px!important;"
      "min-height:42px;padding:8px 12px!important}a{color:#ffc13c!important}"
      "label{color:#d4d1d0!important}</style>");
  manager.setConfigPortalTimeout(0);
  manager.setConnectTimeout(25);
  manager.setAPCallback([](WiFiManager *) {
    state = PanelLinkState::WifiSetup;
    status = "Set up Wi-Fi";
    if (startupProgress)
      startupProgress("WI-FI SETUP", "CONNECT PHONE TO", "FORCEL-CODEX / 2.4 GHz");
    Serial.println("Forcel Wi-Fi setup portal active; phone setup is required");
  });
  if (!manager.autoConnect("FORCEL-CODEX")) {
    state = PanelLinkState::Error;
    status = "Set up Wi-Fi";
    return;
  }
  wifiSsid = WiFi.SSID();
  Serial.printf("Forcel Wi-Fi connected: RSSI %d dBm, channel %d\n", WiFi.RSSI(), WiFi.channel());
  if (startupProgress)
    startupProgress("FORCEL CODEX", "WI-FI CONNECTED", "SYNCING USAGE");
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
  const uint32_t waitStart = millis();
  while (!epochReady() && millis() - waitStart < 8000) delay(100);

  if (!authorizationCode.isEmpty() || (!deviceAuthId.isEmpty() && !userCode.isEmpty())) {
    state = PanelLinkState::Linking;
    status = authorizationCode.isEmpty() ? "Pairing pending" : "Finishing sign-in";
    nextDevicePollAt = millis() + 1000;
  } else if (accessToken.isEmpty() || refreshToken.isEmpty() || accountId.isEmpty()) {
    requestUserCode();
  } else {
    state = PanelLinkState::Ready;
    status = "Session active";
    if ((accessExpiresAt == 0 || time(nullptr) + 120 >= accessExpiresAt) &&
        millis() >= nextRefreshAttemptAt) refreshAccessToken();
    if (state == PanelLinkState::Ready) fetchUsage();
  }
}

void networkTick() {
  if (WiFi.status() != WL_CONNECTED) {
    state = PanelLinkState::Offline;
    status = "Wi-Fi offline";
    if (millis() >= nextWifiReconnectAt) {
      WiFi.reconnect();
      nextWifiReconnectAt = millis() + 10000;
    }
    return;
  }
  if (state == PanelLinkState::Error && nextRecoveryAt && deadlineReached(nextRecoveryAt)) {
    if (!authorizationCode.isEmpty() || (!deviceAuthId.isEmpty() && !userCode.isEmpty())) {
      state = PanelLinkState::Linking;
      status = authorizationCode.isEmpty() ? "Pairing pending" : "Retrying sign-in";
      nextDevicePollAt = millis();
    } else {
      requestUserCode();
    }
    return;
  }
  if (state == PanelLinkState::Offline) {
    if (nextRecoveryAt && !deadlineReached(nextRecoveryAt)) return;
    nextRecoveryAt = 0;
    if (!deviceAuthId.isEmpty()) {
      state = PanelLinkState::Linking;
      status = "Authorize Codex";
      nextDevicePollAt = millis();
    } else if (!accessToken.isEmpty()) {
      state = PanelLinkState::Ready;
      status = "Reconnecting";
      nextUsageAttemptAt = millis();
    } else {
      requestUserCode();
      return;
    }
  }
  if (state == PanelLinkState::Linking && millis() >= nextDevicePollAt) {
    exchangeDeviceCode();
    nextDevicePollAt = millis() + max<uint32_t>(devicePollSeconds, 3) * 1000;
    if (state == PanelLinkState::Ready) fetchUsage();
  }
  if (state == PanelLinkState::Ready && deadlineReached(nextUsageAttemptAt)) {
    if ((accessExpiresAt == 0 || (epochReady() && time(nullptr) + 120 >= accessExpiresAt)) &&
        millis() >= nextRefreshAttemptAt) refreshAccessToken();
    if (state == PanelLinkState::Ready) fetchUsage();
  }
}

void retryAuthorization() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!authorizationCode.isEmpty() || (!deviceAuthId.isEmpty() && !userCode.isEmpty())) {
    state = PanelLinkState::Linking;
    status = authorizationCode.isEmpty() ? "Pairing pending" : "Finishing sign-in";
    nextDevicePollAt = millis();
    return;
  }
  requestUserCode();
}

PanelLinkState linkState() { return state; }
bool hasQuota() { return quotaAvailable; }
bool quotaFresh() { return quotaAvailable && millis() - lastQuotaAt < 120000; }
const UsageWindow &fiveHourQuota() { return quota5h; }
const UsageWindow &weeklyQuota() { return quotaWeek; }
String pairingCode() { return userCode; }
String wifiName() { return wifiSsid; }
String statusLabel() { return status; }
String lastSyncLabel() {
  if (!lastQuotaAt) return "--";
  const uint32_t seconds = (millis() - lastQuotaAt) / 1000;
  if (seconds < 60) return String(seconds) + " s";
  return String(seconds / 60) + " min";
}
