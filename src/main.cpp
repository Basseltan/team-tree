// Team-Tree firmware.
//
// - WiFiManager (non-blocking) captive portal for WiFi + MQTT settings
// - MQTT over TLS to the shared broker; the retained message on TOPIC_STATE
//   defines what all trees show
// - NTP-synced clock so animations run in lock-step on every tree
// - Separate FreeRTOS task renders the LEDs, so animations stay smooth
//   during blocking network operations (TLS handshake, portal)
// - Last state is persisted, so the tree keeps glowing without network
// - Pull-based OTA via TOPIC_OTA
//
// BOOT button: short press = LEDs on/off, hold 2-5 s = open config portal,
// hold >= 5 s = factory reset (WiFi + settings; broker credentials stay).
// Also active during the boot-time WiFi search (last LED blinks orange).
// While held, the strip previews the action: last LED blue = portal, all red = reset.
//
// Broker credentials live in their own NVS namespace ("broker"). USB builds
// compile them in from include/secrets.h and write them there; release builds
// (env team-tree-release, used for OTA images that are published on GitHub)
// contain no credentials at all and rely on what is already stored.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <FastLED.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <sys/time.h>
#include <time.h>

#include <string>

#include "BoardPins.h"
#include "Config.h"
#include "Effects.h"
#include "LedOutput.h"
#include "Ota.h"
#include "TreeState.h"

#ifdef TREE_RELEASE_BUILD
// Public OTA image: no credentials compiled in.
#define MQTT_DEFAULT_PORT 8883
#else
#if __has_include("secrets.h")
#include "secrets.h"
#define TREE_HAS_SECRETS 1
#else
#error "Copy include/secrets.example.h to include/secrets.h and fill in the broker credentials"
#endif
#endif

// Embedded via board_build.embed_txtfiles (NUL-terminated).
extern const char kCaCert[] asm("_binary_certs_emqxsl_ca_crt_start");

namespace {

constexpr time_t kValidTimeThreshold = 1700000000;  // 2023-11, "clock is set"
constexpr uint32_t kWifiRetryIntervalMs = 30000;
constexpr uint32_t kWifiConnectTimeoutMs = 45000;  // at boot, before the portal opens
constexpr uint32_t kPortalTimeoutSec = 180;
constexpr uint32_t kPortalHoldMs = 2000;

// ---- Shared between loop task and LED task -------------------------------
CRGB gFrame[kNumLeds];  // effect output (perceptual colours)
CRGB gLeds[kNumLeds];   // values sent to the strip (see LedOutput.h)
TreeState gState;
SemaphoreHandle_t gStateMutex = nullptr;
volatile bool gLocalOff = false;
volatile bool gPortalActive = false;
volatile bool gWifiConnecting = false;  // boot-time connect loop in setupWifi()
// What releasing the held BOOT button would do (shown on the strip).
constexpr uint8_t kHoldNone = 0, kHoldPortal = 1, kHoldReset = 2;
volatile uint8_t gHoldStage = kHoldNone;

// ---- Loop task only ------------------------------------------------------
Preferences gPrefs;   // namespace "tree": name, last state (cleared by factory reset)
Preferences gBroker;  // namespace "broker": MQTT credentials (survive factory reset)
WiFiManager gWm;
WiFiClientSecure gNet;
PubSubClient gMqtt(gNet);

struct Settings {
  String treeName;
  String host;
  uint16_t port = MQTT_DEFAULT_PORT;
  String user;
  String pass;
} gSettings;

WiFiManagerParameter gParamName("tree_name", "Name des Baums", "", 32);
WiFiManagerParameter gParamHost("mqtt_host", "MQTT Host", "", 80);
WiFiManagerParameter gParamPort("mqtt_port", "MQTT Port", "", 6);
WiFiManagerParameter gParamUser("mqtt_user", "MQTT User", "", 32);
WiFiManagerParameter gParamPass("mqtt_pass", "MQTT Passwort (leer = unver&auml;ndert)", "", 64,
                                "type='password'");

String gDeviceId;     // "tree-<mac>"
String gStatusTopic;  // TOPIC_STATUS_PREFIX + gDeviceId
std::string gLastStateJson;

bool gSntpStarted = false;
bool gTimeValid = false;
bool gMqttConfigChanged = false;
uint32_t gLastMqttAttempt = 0;
uint32_t gLastStatus = 0;
uint32_t gLastWifiRetry = 0;

bool gOtaPending = false;
String gOtaUrl;
String gOtaSha;
String gOtaVersion;
String gOtaFailedVersion;

// ---------------------------------------------------------------------------

int64_t epochMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
}

TreeState getState() {
  xSemaphoreTake(gStateMutex, portMAX_DELAY);
  TreeState copy = gState;
  xSemaphoreGive(gStateMutex);
  return copy;
}

void setState(const TreeState& s) {
  xSemaphoreTake(gStateMutex, portMAX_DELAY);
  gState = s;
  xSemaphoreGive(gStateMutex);
}

void ledTask(void*) {
  TickType_t lastWake = xTaskGetTickCount();
  for (;;) {
    int8_t ota = gOtaProgress;
    uint8_t brightness;
    if (ota >= 0) {
      uint16_t lit = kNumLeds * ota / 100;
      for (uint16_t i = 0; i < kNumLeds; i++) gFrame[i] = i < lit ? CRGB::Green : CRGB::Black;
      brightness = 80;
    } else if (gLocalOff) {
      fill_solid(gFrame, kNumLeds, CRGB::Black);
      brightness = 0;
    } else {
      TreeState s = getState();
      renderEffect(s, gFrame, kNumLeds, epochMs());
      brightness = map(s.brightness, 0, 100, 0, 255);
    }
    if (gPortalActive && ota < 0) {
      // Blink the last LED blue while the config portal is open.
      gFrame[kNumLeds - 1] = (millis() / 500) % 2 ? CRGB::Blue : CRGB::Black;
      brightness = max<uint8_t>(brightness, 60);
    } else if (gWifiConnecting && ota < 0) {
      // Fast orange blink on the last LED while searching for the WiFi.
      gFrame[kNumLeds - 1] = (millis() / 250) % 2 ? CRGB(255, 96, 0) : CRGB::Black;
      brightness = max<uint8_t>(brightness, 60);
    }
    // While BOOT is held, preview what releasing it will do.
    uint8_t hold = gHoldStage;
    if (hold == kHoldReset) {
      fill_solid(gFrame, kNumLeds, CRGB::Red);
      brightness = 80;
    } else if (hold == kHoldPortal) {
      gFrame[kNumLeds - 1] = CRGB::Blue;
      brightness = max<uint8_t>(brightness, 60);
    }
    ledOutput(gFrame, gLeds, kNumLeds, brightness);
    FastLED.show();
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(kFrameIntervalMs));
  }
}

// ---- Settings -------------------------------------------------------------

// Preferences::getString() logs an error for missing keys, so check first.
String prefString(Preferences& prefs, const char* key) {
  return prefs.isKey(key) ? prefs.getString(key, "") : String();
}
String prefString(const char* key) { return prefString(gPrefs, key); }

#ifdef TREE_HAS_SECRETS
uint32_t fnv1a(const String& text, uint32_t hash = 2166136261u) {
  for (size_t i = 0; i < text.length(); i++) hash = (hash ^ static_cast<uint8_t>(text[i])) * 16777619u;
  return hash;
}
#endif

// Writes the compiled-in credentials to NVS - but only when they differ from
// the ones last provisioned, so values changed in the portal survive reboots
// until a USB build with other credentials is flashed.
void provisionBroker() {
  // Up to FW 1.2.4 portal values were kept in the "tree" namespace.
  for (const char* key : {"mqtt_host", "mqtt_port", "mqtt_user", "mqtt_pass"}) {
    if (gPrefs.isKey(key)) gPrefs.remove(key);
  }
#ifdef TREE_HAS_SECRETS
  uint32_t fingerprint = fnv1a(String(MQTT_DEFAULT_HOST) + "|" + MQTT_DEFAULT_PORT + "|" +
                               MQTT_DEFAULT_USER + "|" + MQTT_DEFAULT_PASS);
  if (gBroker.getUInt("provisioned", 0) == fingerprint) return;
  gBroker.putString("host", MQTT_DEFAULT_HOST);
  gBroker.putUShort("port", MQTT_DEFAULT_PORT);
  gBroker.putString("user", MQTT_DEFAULT_USER);
  gBroker.putString("pass", MQTT_DEFAULT_PASS);
  gBroker.putUInt("provisioned", fingerprint);
  Serial.println(F("[cfg] broker credentials stored in NVS"));
#endif
}

bool brokerConfigured() {
  return gSettings.host.length() > 0 && gSettings.user.length() > 0 && gSettings.pass.length() > 0;
}

void loadSettings() {
  gSettings.treeName = prefString("tree_name");
  gSettings.host = prefString(gBroker, "host");
  gSettings.port = gBroker.getUShort("port", MQTT_DEFAULT_PORT);
  gSettings.user = prefString(gBroker, "user");
  gSettings.pass = prefString(gBroker, "pass");

  static char portText[6];
  snprintf(portText, sizeof(portText), "%u", gSettings.port);
  gParamName.setValue(gSettings.treeName.c_str(), 32);
  gParamHost.setValue(gSettings.host.c_str(), 80);
  gParamPort.setValue(portText, 6);
  gParamUser.setValue(gSettings.user.c_str(), 32);
}

void saveParams() {
  gPrefs.putString("tree_name", gParamName.getValue());
  gBroker.putString("host", gParamHost.getValue());
  int port = atoi(gParamPort.getValue());
  if (port > 0 && port < 65536) gBroker.putUShort("port", port);
  gBroker.putString("user", gParamUser.getValue());
  if (strlen(gParamPass.getValue()) > 0) gBroker.putString("pass", gParamPass.getValue());
  loadSettings();
  gMqttConfigChanged = true;
  Serial.println(F("[cfg] settings saved"));
}

void loadPersistedState() {
  String json = prefString("state");
  TreeState s = defaultTreeState();
  if (json.length() > 0 && parseTreeState(json.c_str(), json.length(), s)) {
    gLastStateJson = json.c_str();
    Serial.printf("[state] restored: %s\n", json.c_str());
  }
  setState(s);
}

// ---- MQTT -----------------------------------------------------------------

void publishStatus() {
  JsonDocument doc;
  doc["online"] = true;
  doc["name"] = gSettings.treeName;
  doc["fw"] = FW_VERSION;
  doc["rssi"] = WiFi.RSSI();
  doc["ip"] = WiFi.localIP().toString();
  doc["uptime"] = millis() / 1000;
  char buf[256];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  gMqtt.publish(gStatusTopic.c_str(), reinterpret_cast<const uint8_t*>(buf), n, true);
  gLastStatus = millis();
}

void handleStateMessage(const char* payload, size_t len) {
  TreeState s;
  if (!parseTreeState(payload, len, s)) {
    Serial.println(F("[state] invalid JSON, ignored"));
    return;
  }
  setState(s);
  std::string json(payload, len);
  Serial.printf("[state] %s\n", json.c_str());
  if (json != gLastStateJson) {
    gLastStateJson = json;
    gPrefs.putString("state", json.c_str());
  }
}

void handleOtaMessage(const char* payload, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len) != DeserializationError::Ok) return;
  String version = doc["version"] | "";
  String url = doc["url"] | "";
  String sha = doc["sha256"] | "";
  if (version.isEmpty() || url.isEmpty() || version == FW_VERSION || version == gOtaFailedVersion) {
    return;
  }
  Serial.printf("[ota] update %s -> %s announced\n", FW_VERSION, version.c_str());
  gOtaVersion = version;
  gOtaUrl = url;
  gOtaSha = sha;
  gOtaPending = true;  // handled in loop(), not inside the MQTT callback
}

void onMqttMessage(char* topic, uint8_t* payload, unsigned int len) {
  const char* text = reinterpret_cast<const char*>(payload);
  if (strcmp(topic, TOPIC_STATE) == 0) {
    handleStateMessage(text, len);
  } else if (strcmp(topic, TOPIC_OTA) == 0) {
    handleOtaMessage(text, len);
  }
}

void connectMqtt() {
  gMqtt.setServer(gSettings.host.c_str(), gSettings.port);

  JsonDocument will;
  will["online"] = false;
  will["name"] = gSettings.treeName;
  char willBuf[96];
  serializeJson(will, willBuf, sizeof(willBuf));

  Serial.printf("[mqtt] connecting to %s:%u as %s\n", gSettings.host.c_str(), gSettings.port,
                gDeviceId.c_str());
  if (!gMqtt.connect(gDeviceId.c_str(), gSettings.user.c_str(), gSettings.pass.c_str(),
                     gStatusTopic.c_str(), 1, true, willBuf)) {
    Serial.printf("[mqtt] connect failed, state %d\n", gMqtt.state());
    return;
  }
  Serial.println(F("[mqtt] connected"));
  publishStatus();
  gMqtt.subscribe(TOPIC_STATE, 1);
  gMqtt.subscribe(TOPIC_OTA, 1);
}

// ---- WiFi -----------------------------------------------------------------

String apName() { return "Team-Tree-" + gDeviceId.substring(gDeviceId.length() - 4); }

// Many ESP32-C3 Super Mini boards have a poorly matched antenna: at full TX
// power phones fail to associate with the config portal, so the portal runs
// at 8.5 dBm. As a station that is too weak, though: reboot tests against
// the router showed the fewest rejected attempts at 15 dBm.
void applyTxPower() {
  WiFi.setTxPower(gWm.getConfigPortalActive() ? WIFI_POWER_8_5dBm : WIFI_POWER_15dBm);
}

void startPortal() {
  Serial.printf("[wifi] config portal '%s' opened\n", apName().c_str());
  gWm.setConfigPortalTimeout(gWm.getWiFiIsSaved() ? kPortalTimeoutSec : 0);
  gWm.startConfigPortal(apName().c_str());
  gPortalActive = true;
  applyTxPower();
}

void handleButton();

bool portalRequested() { return gWm.getConfigPortalActive(); }

// delay() that keeps polling the BOOT button (debounce needs repeated calls).
void waitWithButton(uint32_t ms) {
  uint32_t start = millis();
  while (millis() - start < ms) {
    handleButton();
    delay(10);
  }
}

void setupWifi() {
  WiFi.onEvent(
      [](WiFiEvent_t, WiFiEventInfo_t info) {
        Serial.printf("[wifi] disconnected, reason %u\n", info.wifi_sta_disconnected.reason);
      },
      ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  applyTxPower();
  WiFi.setHostname(gDeviceId.c_str());

  gWm.setConfigPortalBlocking(false);
  gWm.setConnectTimeout(20);
  gWm.setTitle("Team-Tree");
  gWm.addParameter(&gParamName);
  gWm.addParameter(&gParamHost);
  gWm.addParameter(&gParamPort);
  gWm.addParameter(&gParamUser);
  gWm.addParameter(&gParamPass);
  gWm.setSaveParamsCallback(saveParams);
  // Without saved WiFi the portal must stay open until someone configures it.
  gWm.setConfigPortalTimeout(gWm.getWiFiIsSaved() ? kPortalTimeoutSec : 0);

  bool connected = false;
  if (gWm.getWiFiIsSaved()) {
    // Connect ourselves instead of via autoConnect(): right after a reset
    // the router often rejects the first attempt (reason 202 AUTH_FAIL,
    // then 39 TIMEOUT). WiFiManager then opens the portal at once, and the
    // core's auto-reconnect ignores exactly these reasons. So: retry.
    // The BOOT button stays active meanwhile: holding it 2-5 s opens the
    // portal at once, >= 5 s resets (both used to be ignored for 45 s).
    gWifiConnecting = true;
    uint32_t start = millis();
    while (!connected && millis() - start < kWifiConnectTimeoutMs) {
      WiFi.begin();
      applyTxPower();
      uint32_t attempt = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - attempt < 8000 && !portalRequested()) {
        waitWithButton(100);
      }
      connected = WiFi.status() == WL_CONNECTED;
      if (connected || portalRequested()) break;
      WiFi.disconnect();
      waitWithButton(500);
      if (portalRequested()) break;
    }
    gWifiConnecting = false;
    if (!connected && !gWm.getConfigPortalActive()) startPortal();
  } else {
    connected = gWm.autoConnect(apName().c_str());  // opens the portal
  }
  applyTxPower();  // the AP may have been (re)started
  // Modem sleep causes interrupt latency spikes that can disturb the LED
  // signal (same setting as in the QLock project). USB powered, so the
  // extra current doesn't matter.
  WiFi.setSleep(false);
  if (connected) {
    Serial.printf("[wifi] connected, IP %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.printf("[wifi] not connected, portal '%s' running\n", apName().c_str());
  }
}

void maintainWifi() {
  gWm.process();
  bool portal = gWm.getConfigPortalActive();
  if (portal != gPortalActive) applyTxPower();  // back to station power when it closes
  gPortalActive = portal;

  if (WiFi.status() == WL_CONNECTED) return;
  if (gPortalActive || !gWm.getWiFiIsSaved()) return;
  if (millis() - gLastWifiRetry < kWifiRetryIntervalMs) return;
  gLastWifiRetry = millis();
  Serial.println(F("[wifi] reconnecting..."));
  WiFi.begin();  // uses the stored credentials
}

// ---- Button ---------------------------------------------------------------

void factoryReset() {
  Serial.println(F("[btn] factory reset"));
  gWm.resetSettings();
  gPrefs.clear();  // the "broker" namespace is kept: OTA images can't restore it
  delay(300);
  ESP.restart();
}

void handleButton() {
  static bool lastRaw = HIGH;
  static bool stable = HIGH;
  static uint32_t lastChange = 0;
  static uint32_t pressedAt = 0;

  bool raw = digitalRead(PIN_BUTTON_BOOT);
  if (raw != lastRaw) {
    lastRaw = raw;
    lastChange = millis();
  }
  if (stable == LOW) {
    uint32_t heldSoFar = millis() - pressedAt;
    gHoldStage = heldSoFar >= kLongPressMs   ? kHoldReset
                 : heldSoFar >= kPortalHoldMs ? kHoldPortal
                                              : kHoldNone;
  }
  if (millis() - lastChange < kDebounceMs || raw == stable) return;
  stable = raw;

  if (stable == LOW) {
    pressedAt = millis();
    digitalWrite(PIN_ONBOARD_LED, LOW);
    return;
  }
  digitalWrite(PIN_ONBOARD_LED, HIGH);
  uint32_t held = millis() - pressedAt;
  if (held < kLongPressMs) gHoldStage = kHoldNone;  // reset: stay red until restart
  if (held >= kLongPressMs) {
    factoryReset();
  } else if (held >= kPortalHoldMs) {
    if (!gWm.getConfigPortalActive()) startPortal();
  } else {
    gLocalOff = !gLocalOff;
    Serial.printf("[btn] LEDs %s\n", gLocalOff ? "off" : "on");
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(500);  // let the native USB CDC connection come up

  // getEfuseMac() packs the MAC little-endian; print the bytes in the usual
  // order so the ID matches the MAC shown by routers and esptool.
  uint64_t efuseMac = ESP.getEfuseMac();
  uint8_t mac[6];
  memcpy(mac, &efuseMac, sizeof(mac));
  char id[20];
  snprintf(id, sizeof(id), "tree-%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4],
           mac[5]);
  gDeviceId = id;
  gStatusTopic = String(TOPIC_STATUS_PREFIX) + gDeviceId;
  Serial.printf("=== Team-Tree %s (%s) ===\n", FW_VERSION, gDeviceId.c_str());

  pinMode(PIN_BUTTON_BOOT, INPUT_PULLUP);
  pinMode(PIN_ONBOARD_LED, OUTPUT);
  digitalWrite(PIN_ONBOARD_LED, HIGH);  // active-low, off

  gPrefs.begin("tree", false);
  gBroker.begin("broker", false);
  provisionBroker();
  loadSettings();
  if (!brokerConfigured()) {
    Serial.println(F("[cfg] no broker credentials - set them in the portal (hold BOOT 2-5 s)"));
  }

  gStateMutex = xSemaphoreCreateMutex();
  loadPersistedState();

  FastLED.addLeds<WS2812B, PIN_LED_DATA, GRB>(gLeds, kNumLeds);
  FastLED.setMaxPowerInVoltsAndMilliamps(5, kMaxMilliamps);
  // Brightness and dithering are done in ledOutput().
  FastLED.setBrightness(255);
  FastLED.setDither(DISABLE_DITHER);
  FastLED.clear(true);
  xTaskCreate(ledTask, "leds", 4096, nullptr, 2, nullptr);

  gNet.setCACert(kCaCert);
  gMqtt.setBufferSize(1024);
  gMqtt.setKeepAlive(kMqttKeepAliveSec);
  gMqtt.setCallback(onMqttMessage);

  setupWifi();
}

void loop() {
  maintainWifi();
  handleButton();

  if (WiFi.status() == WL_CONNECTED) {
    if (!gSntpStarted) {
      configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
      gSntpStarted = true;
    }
    if (!gTimeValid && time(nullptr) > kValidTimeThreshold) {
      gTimeValid = true;
      Serial.println(F("[time] synced"));
    }
    if (gMqttConfigChanged) {
      gMqttConfigChanged = false;
      gMqtt.disconnect();
      gLastMqttAttempt = 0;
    }

    // TLS certificate validation needs a valid clock.
    if (gTimeValid && brokerConfigured()) {
      if (!gMqtt.connected()) {
        if (gLastMqttAttempt == 0 || millis() - gLastMqttAttempt > kMqttRetryIntervalMs) {
          gLastMqttAttempt = millis();
          connectMqtt();
        }
      } else {
        gMqtt.loop();
        if (millis() - gLastStatus > kStatusIntervalMs) publishStatus();
      }
    }

    if (gOtaPending) {
      gOtaPending = false;
      gMqtt.disconnect();  // free the TLS session memory for the download
      if (!performOta(gOtaUrl, gOtaSha)) gOtaFailedVersion = gOtaVersion;
    }
  }

  delay(5);
}
