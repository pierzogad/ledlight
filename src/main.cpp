#include <WiFi.h>
#include <SPI.h>
#include <ESPmDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
#include <Arduino.h>
#include <FastLED.h>
#include "MyLD2410.h"
#include "MyWifi.h"
#include <WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "WifiEspNow.h"
#include "esp_mac.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "LedStatus.h"

#include <sstream>
#include <vector>
#include <string>

WebServer server(80);


#define LED_PIN     4      // GPIO pin connected to Data In (DI)
#define NUM_LEDS    240      // Number of LEDs in strip
#define BRIGHTNESS  255
#define LED_TYPE    WS2815  // WS2818 works with WS2811/WS2813 timing
#define COLOR_ORDER RGB

#define LD2410C_RX 1
#define LD2410C_TX 0
#define LD2410C_SIGNAL 3

#define MONITOR_SERIAL Serial
#define RADAR_SERIAL Serial1
#define RADAR_RX_PIN LD2410C_RX
#define RADAR_TX_PIN LD2410C_TX

#define ENHANCED_MODE

#ifndef SIMPLE_BOARD
int status = WL_IDLE_STATUS;
CRGB leds[NUM_LEDS];
LedStatus ledStatus;
#endif

char lastMsg[1024] = "empty msg";

// ld2410 radar;
#ifdef WITH_RADAR
MyLD2410 radar(RADAR_SERIAL);
#endif
int LED = 8;
int sensorPresence = 0;

char buf[256];
int c = 0;
int remoteSensor = 0;

MyWifi wifi;
unsigned long reading = 0;

int receiveCount = 0;
int sendCount = 0;
int failedCount = 0;

void onChannelChange(int channel);
void onWifi(bool isActive);


#ifndef SIMPLE_BOARD

std::vector<unsigned long> colors;
const char * on_effect [] = {
  "random",
  "none",
  "slide", 
  "head", 
  "boom",
  "color"
};
const int on_effect_size = sizeof(on_effect) / sizeof(const char *);

const char * while_on [] = {
  "random",
  "none",
  "ping"
};
const int while_on_size = sizeof(while_on) / sizeof(const char *);

String curr_on_effect = "head";
String curr_while_on = "none";


std::string serialize(const std::vector<unsigned long>& v)
{
    std::ostringstream os;

    for (size_t i = 0; i < v.size(); ++i) {
        if (i) os << ',';
        os << v[i];
    }

    return os.str();
}

std::vector<unsigned long> deserialize(const std::string& s)
{
    std::vector<unsigned long> v;
    std::istringstream is(s);
    std::string token;

    while (std::getline(is, token, ',')) {
        v.push_back(std::stol(token));
    }

    return v;
}

  
void flash(int channel) {

  for (int i = 0 ; i < (2 * channel) ; i++) {
    if (i % 2) {
      leds[0] = leds[1] = CRGB::Black;
    } else {
      leds[0] = leds[1] = CRGB::Yellow;
    }
    FastLED.show();
    delay(100);
  }
}

void onChannelChange(int channel) {
  flash(channel);
}

#endif



void niceUptime(char * buf) {
  unsigned long up = millis() / 1000;
  unsigned long months = up / (30*24*3600);
  up %= (30*24*3600);
  unsigned long days = up / (24*3600);
  up %= (24*3600);
  unsigned long hours = up / 3600;
  up %= 3600;
  unsigned long minutes = up / 60;
  up %= 60;
  unsigned long seconds = up;

  // 4d 7h 3m 3s
  buf[0] = 0;
  int idx = 0;
  if (months) {
    sprintf(buf, "%lumonths ", months);
    idx = strlen(buf);
  }

  if (days || idx) {
    sprintf(buf + idx, "%lud ", days);
    idx = strlen(buf);
  }

  if (hours || idx) {
    sprintf(buf + idx, "%luh ", hours);
    idx = strlen(buf);
  }
  if (minutes || idx) {
    sprintf(buf + idx, "%lum ", minutes);
    idx = strlen(buf);
  }

  sprintf(buf + idx, "%lus ", seconds);
}

String espMac(const u_int8_t *mac) {
  char buf[48];
  sprintf(buf, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

void toggleRadarResolution() {
#ifdef WITH_RADAR
  int res = radar.getResolution();
  radar.setResolution(res > 50);
#endif
  server.send(200, "application/json", "{}");
}

void getEnabledFeatures() {
  String json = "{";
#ifdef WITH_RADAR
  json += "\"sensor\": 1,";
#else
  json += "\"sensor\": 0,";
#endif
#ifdef ESPNOW_SENDER
  json += "\"esp_now\": 1,";
#else
  json += "\"esp_now\": 0,";
#endif
#ifndef SIMPLE_BOARD
  json += "\"leds\": 1";
#else
  json += "\"leds\": 0";
#endif
  json += "}";
  server.send(200, "application/json", json);
}

#ifndef SIMPLE_BOARD

void readColors();

void getColors() {
  readColors();
  String json = "{ \"colors\": [";
  for (int i = 0; i < colors.size(); i++) {
    if (i) {
      json += ",";
    }
    json += String(colors.at(i));
  }

  json += "], \"effects\": { \"available\": [";
  for (int i = 0; i < on_effect_size; i++) {
    if (i) {
      json += ",";
    }
    json += String("\"") + on_effect[i] + "\"";
  }
  json += String("], \"selected\":\"") + curr_on_effect + "\" },";

  json += "\"while_on\": { \"available\": [";
  for (int i = 0; i < while_on_size; i++) {
    if (i) {
      json += ",";
    }
    json += String("\"") + while_on[i] + "\"";
  }
  json += String("], \"selected\":\"") + curr_while_on + "\" }";
  json += "}";
  server.send(200, "application/json", json);
}

void setColors() {
  JsonDocument doc;
  // Parse JSON
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  
  if (error) {
    server.send(200, "application/json", "{\"resut\":\"failed\"}");
    return;
  }

  colors.clear();
  JsonArray jsonColors = doc["colors"];

  for (JsonVariant v : jsonColors) {
      uint32_t color = v.as<uint32_t>();
      colors.push_back(color);
  }
  JsonVariant effect = doc["effects"];
  curr_on_effect = String((const char *)effect["selected"]);
  JsonVariant on_effect = doc["while_on"];
  curr_while_on = String((const char *)on_effect["selected"]);

  wifi.saveParam("colors", serialize(colors).c_str());
  wifi.saveParam("effect", curr_on_effect);
  wifi.saveParam("while_on", curr_while_on);
  
  ledStatus.refresh();

  server.send(200, "application/json", "{\"resut\":\"OK\"}");
}

#endif

void getRadarStatus() {
{

#ifdef WITH_RADAR
    if (reading + 1000 < millis()) {
      reading = millis();
      if (radar.check() != MyLD2410::Response::DATA) {
        server.send(500, "application/json", "{\"error\":\"no data\"}");
      }
      Serial.println("refreshed");
    } else {
      Serial.println("reused");
    }


    String json = "{";
    json += "\"present\": " + String(radar.presenceDetected() ? "1" : "0") + ",";
    json += "\"distance\": " + String(radar.detectedDistance()) + ",";
    json += "\"sensor\": " + String(radar.detectedDistance()) + ",";
    json += "\"moving_power\": " + String(radar.movingTargetSignal()) + ",";
    json += "\"moving_present\": " + String(radar.movingTargetDetected() ? "1" : "0") + ",";
    json += "\"moving\": " + String(radar.movingTargetDistance()) + ",";
    json += "\"stat_power\": " + String(radar.stationaryTargetSignal()) + ",";
    json += "\"stat_present\": " + String(radar.stationaryTargetDetected() ? "1" : "0") + ",";
    json += "\"range\": " + String(radar.getRange_cm()) + ",";
    json += "\"stationary\": " + String(radar.stationaryTargetDistance());
    
    json += "}";
#else
    String json = "{\"present\": 0}";
#endif
    server.send(200, "application/json", json);
   }
}

void getLedsStatus() {

  String json = "{";

#ifndef SIMPLE_BOARD
  LedStats stats = ledStatus.getStats();
  json += "\"remote\": " + String(stats.remote ? "1" : "0") + ",";
  json += "\"local\": " + String(stats.local ? "1" : "0") + ",";
  json += "\"on\": " + String(stats.on ? "1" : "0") + ",";
  json += "\"remaining\": " + String(stats.left);
#endif

  json += "}";
  
  server.send(200, "application/json", json);
}

void getWiFiStatus() {
{
  char uptime[32];
  niceUptime(uptime);
  wifi_config_t wifi_config;
  esp_err_t ret = esp_wifi_get_config(WIFI_IF_AP, &wifi_config);
  

  String json = "{";
    json += "\"wifi_on\": " + String(WiFi.status() == WL_CONNECTED ? "1" : "0") + ",";
    json += "\"ap_on\": " + String((WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) ? "1" : "0") + ",";
    json += "\"channel\": \"" + String(lastMsg) + "\",";
    json += "\"ssid\": \"" + wifi.getSsid() + "\",";
    json += "\"hostname\": \"" + wifi.getHostname() + "\",";
    json += "\"ap_ssid\": \"" + wifi.getApSsid() + "\",";
    json += "\"ip\": \"" + WiFi.localIP().toString() + "\",";
    json += "\"ap_ip\": \"" + WiFi.softAPIP().toString() + "\",";
    json += "\"rssi\": " + String(WiFi.RSSI()) + ",";
    json += "\"uptime\": \"" + String(uptime) + "\",";
#ifndef SIMPLE_BOARD
    json += "\"leds\": true,";
#else    
    json += "\"leds\": false,";
#endif
    json += "\"espnow_mac\": \"" + String(WiFi.softAPmacAddress()) + "\",";
    json += "\"espnow_devicename\": \"" + String(wifi.getEspnNOWdevicename()) + "\",";
    json += "\"espnow_ext_device_name\": \"" + wifi.getParam("esp_dev_name") + "\",";
    json += "\"espnow_ext_device_mac\": \"" + wifi.getParam("esp_dev_mac") + "\",";
    json += "\"esp_now_sent_total\": " + String(sendCount) + ",";
    json += "\"esp_now_sent_errors\": " + String(failedCount) + ",";
    json += "\"esp_now_received\": " + String(receiveCount);
    json += "}";
    server.send(200, "application/json", json);
   }
}



enum WIFI_TEST_T {
  CONNECTED,
  FAILED,
  NOCHANGE,
  BADINPUT
};

struct creds_t {
  String ssid;
  String password;
  WIFI_TEST_T status;
};

bool getCreds(creds_t & creds) {
  
  JsonDocument doc;
  // Parse JSON
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  
  if (error) {
    String errorMsg = "JSON parse failed: ";
    errorMsg += error.f_str();
    Serial.println(errorMsg);
    return false;
  }

  String s = doc[ "ssid"];
  creds.ssid = s;
  String p = doc["password"];
  creds.password = p;
  return true;
}

WIFI_TEST_T wiFiNetwork(const creds_t & creds) {

  if (creds.ssid == wifi.getSsid() && creds.password == wifi.getPassword()) {
    if (wifi.isConnected()) {
      return NOCHANGE;
    }
    return FAILED;
  }

  String oldSsid = wifi.getSsid();
  String oldPassword = wifi.getPassword();

  wifi.setTempCredentials(creds.ssid.c_str(), creds.password.isEmpty() ? nullptr : creds.password.c_str());
  unsigned long maxTime = millis() + 10000;
  
  WIFI_TEST_T result = FAILED;
  while (millis() < maxTime) {
    delay(200);
    wifi.handle();
    if (wifi.isConnected()) {
      result = CONNECTED;
      break;
    }
  }

  wifi.setTempCredentials(oldSsid.c_str(), oldPassword.isEmpty() ? nullptr : oldPassword.c_str());
  maxTime = millis() + 10000;

  Serial.println("Waiting for " + creds.ssid);
  while (millis() < maxTime) {
    delay(200);
    wifi.handle();
    if (wifi.isConnected()) {
      Serial.println("connected to " + oldSsid + " or " + wifi.getSsid());
      break;
    }
  }

  return result;
}

void setWiFiNetwork() {

  creds_t creds;
  if (!getCreds(creds)) {
    server.send(200, "application/json", "{\"result\":\"bad data\"}");
    return;
  }

  wifi.setCredentials(creds.ssid.c_str(), creds.password.isEmpty() ? nullptr : creds.password.c_str());
  server.send(200, "application/json", "{\"result\":\"saved\"}");
}



std::vector<creds_t> results;

void testWiFiNetworkResult() {
  creds_t creds;
  if (!getCreds(creds)) {
    server.send(200, "application/json", "{\"test_result\":\"bad data\"}");
    return;
  }

  Serial.println("checking " + creds.ssid + " with " + creds.password);
  for (const auto& result : results) {
    Serial.println(" - found " + result.ssid + " with " + result.password);
    if (result.ssid == creds.ssid && result.password == creds.password) {
      if (result.status == CONNECTED || result.status == NOCHANGE) {
        server.send(200, "application/json", "{\"test_result\":\"OK\"}");
        return;
      }
      server.send(200, "application/json", "{\"test_result\":\"ERROR\"}");
      return;
    }
  }
  server.send(200, "application/json", "{\"test_result\":\"NOT_FOUND\"}");
}


void setApName() {
  JsonDocument doc;
  // Parse JSON
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  
  if (error) {
    String errorMsg = "JSON parse failed: ";
    errorMsg += error.f_str();
    Serial.println(errorMsg);
    server.send(200, "application/json", "{\"result\":\"" + errorMsg + "\"}");
  }

  String apSsid = doc[ "ap_ssid"];
  if (wifi.setApSsid(apSsid.c_str())) {
    server.send(200, "application/json", "{\"result\":\"saved\"}");
    return;
  }

  server.send(200, "application/json", "{\"result\":\"could not save\"}");
}


void setHostname() {
  JsonDocument doc;
  // Parse JSON
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  
  if (error) {
    String errorMsg = "JSON parse failed: ";
    errorMsg += error.f_str();
    Serial.println(errorMsg);
    server.send(200, "application/json", "{\"result\":\"" + errorMsg + "\"}");
  }

  String hostname = doc["hostname"];
  if (wifi.setHostname(hostname.c_str())) {
    server.send(200, "application/json", "{\"result\":\"saved\"}");
    return;
  }

  server.send(200, "application/json", "{\"result\":\"could not save\"}");
}

void restartEsp() {
  ESP.restart();
}

void testWiFiNetwork() {

  creds_t creds;
  if (!getCreds(creds)) {
    server.send(200, "application/json", "{\"test_result\":\"bad data\"}");
    return;
  }

  WIFI_TEST_T outcome = wiFiNetwork(creds);
  creds.status = outcome;
  String result = "OK";
  if (outcome == FAILED) {
    result = "FAIL";
  }

  bool found = false;
  for (auto& result : results) {
    if (result.ssid == creds.ssid && result.password == creds.password) {
      result.status = outcome;
      found = true;
    }
  }
  if (!found) {
    results.push_back(creds);
  }

  if (outcome == NOCHANGE) {
    server.send(200, "application/json", "{\"test_result\":\"OK\"}");
  } // otherwise connection was lost 
  return;
}

void listNetworks() {
  int count = WiFi.scanNetworks();

  String json = "{\"networks\": [";
  for (int i = 0 ; i < count ; i++) {
    if (i) {json += ",";}
    json += "{ \"ssid\":\"" + WiFi.SSID(i) + "\",";
    json += " \"rssi\":" + String(WiFi.RSSI(i)) + ",";
    json += " \"open\":" + String((WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? "1" : "0") + "}";
  }
  json += "]}";

  server.send(200, "application/json", json);
}

void esp_discover() {
  Serial.println("Starting discovery");
  WifiEspNow.startDiscovery();
  server.send(200, "application/json", "{\"result\":\"OK\"}");
}

void esp_discovered() {
  auto map = WifiEspNow.getDiscovered();

  String json = "{\"espnow_devices\": [";
  bool comma = false;
  for (auto entry : map) {
    if (comma) {json += ",";}
    comma = true;
    json += "{ \"name\":\"" + String(entry.first.c_str()) + "\",";
    json += " \"mac\":\"" + espMac(entry.second.mac) + "\"}";
  }
  json += "]}";

  server.send(200, "application/json", json);
}

void esp_add_device() {
  JsonDocument doc;
  // Parse JSON
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  if (error) {
    String errorMsg = "JSON parse failed: ";
    errorMsg += error.f_str();
    server.send(200, "application/json", "{\"result\":\"" + errorMsg + "\"}");
  }

  String esp_dev_mac = doc["mac"];
  String esp_dev_name = doc["esp_name"];
  wifi.saveParam("esp_dev_mac", esp_dev_mac);
  wifi.saveParam("esp_dev_name", esp_dev_name);
  server.send(200, "application/json", "{\"result\":\"saved\"}");
}

void esp_broadcast() {
  JsonDocument doc;
  // Parse JSON
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  
  if (error) {
    String errorMsg = "JSON parse failed: ";
    errorMsg += error.f_str();
    server.send(200, "application/json", "{\"result\":\"" + errorMsg + "\"}");
  }

  String espnow_devicename = doc["espnow_devicename"];
  wifi.setEspnNOWdevicename(espnow_devicename.c_str());
  WifiEspNow.startBroadast(espnow_devicename.c_str(), 30000);
  server.send(200, "application/json", "{\"result\":\"OK\"}");
}

void setup() {
  Serial.begin(115200);

  ArduinoOTA.setMdnsEnabled(false);

  WiFi.disconnect(true, true);
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.mode(WIFI_MODE_APSTA);


#ifdef WITH_RADAR

  pinMode(LD2410C_SIGNAL, INPUT);

  RADAR_SERIAL.begin(256000, SERIAL_8N1, LD2410C_RX, LD2410C_TX);

#endif

#ifndef SIMPLE_BOARD
  pinMode(LED_PIN, OUTPUT);
  FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setBrightness(BRIGHTNESS);
  FastLED.setMaxRefreshRate(0);
#endif

#ifdef WITH_RADAR
  radar.begin();
    // while(!radar.begin())
    // {
    //   if (++c > 10) {
    //     MONITOR_SERIAL.println(F("give up :("));  
    //     break;
    //   }
    //   MONITOR_SERIAL.println(F("radar not connected"));
    //   delay(500);
    // }

  radar.enhancedMode();
#endif 

  LittleFS.begin(true);

  server.on("/", HTTP_GET, []() {
    server.sendHeader("Location", "/index.html", true);
    server.send(302, "text/plain", "");
  });
  server.on("/api/features", HTTP_GET, getEnabledFeatures);
  server.on("/api/status/sensor", HTTP_GET, getRadarStatus);
  server.on("/api/status/wifi", HTTP_GET, getWiFiStatus);
  server.on("/api/status/networks", HTTP_GET, listNetworks);

  server.on("/api/status/leds", HTTP_GET, getLedsStatus);
#ifndef SIMPLE_BOARD
  server.on("/api/status/colors", HTTP_GET, getColors);
  server.on("/api/status/colors", HTTP_POST, setColors);
#endif

  server.on("/api/config/wifi", HTTP_POST, setWiFiNetwork);
  server.on("/api/config/wifi_test", HTTP_POST, testWiFiNetwork);
  server.on("/api/config/wifi_test_result", HTTP_POST, testWiFiNetworkResult);
  server.on("/api/config/ap", HTTP_POST, setApName);
  server.on("/api/config/host", HTTP_POST, setHostname);
  server.on("/api/config/restart", HTTP_GET, restartEsp);
  server.on("/api/config/esp_broadcast", HTTP_POST, esp_broadcast);
  server.on("/api/config/esp_discover", HTTP_POST, esp_discover);
  server.on("/api/config/esp_discovered", HTTP_GET, esp_discovered);
  server.on("/api/config/esp_add_device", HTTP_POST, esp_add_device);
  server.on("/api/config/toggle_sensor", HTTP_GET, toggleRadarResolution);
  server.serveStatic("/", LittleFS, "/");
}

long n = 1;
int led = 1;
long t = 0;

#ifdef WITH_RADAR

uint32_t lastReading = 0;
bool radarConnected = false;

void printValue(const byte &val) {
  Serial.print(' ');
  Serial.print(val);
}
void printParameters(bool first = false) {
  radar.configMode();
  radar.requestParameters();
  if (first) {
    Serial.print("Firmware: ");
    Serial.println(radar.getFirmware());
    Serial.print("Protocol version: ");
    Serial.print(radar.getVersion());
    Serial.print(". Bluetooth MAC address: ");
    Serial.println(radar.getMACstr());
  }
  const MyLD2410::ValuesArray &mThr = radar.getMovingThresholds();
  const MyLD2410::ValuesArray &sThr = radar.getStationaryThresholds();

  Serial.print("Resolution (gate-width): ");
  Serial.print(radar.getResolution());
  Serial.print("cm\nMax range: ");
  Serial.print(radar.getRange_cm());
  Serial.print("cm\nMoving thresholds    [0,");
  Serial.print(mThr.N);
  Serial.print("]:");
  mThr.forEach(printValue);
  Serial.print("\nStationary thresholds[0,");
  Serial.print(sThr.N);
  Serial.print("]:");
  sThr.forEach(printValue);
  Serial.print("\nNo-one window: ");
  Serial.print(radar.getNoOneWindow());
  Serial.println('s');

  radar.configMode(false);
}

void printData(bool flag) {
    // Serial.print("Firmware: ");
    // Serial.println(radar.getFirmware());
    // Serial.print("Protocol version: ");
    // Serial.print(radar.getVersion());
    // Serial.print(". Bluetooth MAC address: ");
    // Serial.println(radar.getMACstr());

  // Serial.print(WiFi.localIP().toString().c_str());
  Serial.print(" ts: ");
  Serial.print(radar.getTimestamp());
  if (radar.presenceDetected()) {
    Serial.print(" presence: ");
    radar.debugOn();
    Serial.print(radar.detectedDistance());
    radar.debugOff();
    Serial.print("cm");
  }
  if (radar.movingTargetDetected()) {
    Serial.print(" move = ");
    Serial.print(radar.movingTargetSignal());
    Serial.print("@");
    Serial.print(radar.movingTargetDistance());
    Serial.print("cm ");
  }
  if (radar.stationaryTargetDetected()) {
    Serial.print(" stat = ");
    Serial.print(radar.stationaryTargetSignal());
    Serial.print("@");
    Serial.print(radar.stationaryTargetDistance());
    Serial.print("cm ");
  }

  if (radar.inEnhancedMode() && (radar.getFirmwareMajor() > 1)) {
    Serial.print(" light: ");
    Serial.print(radar.getLightLevel());
    Serial.print("/");
    Serial.print(radar.getLightThreshold());
    Serial.print(" output: ");
    Serial.print((radar.getOutLevel()) ? "HIGH" : "LOW");
  }

  Serial.println();
}

int fc = 0;
bool flag = false;
int lastSignalValue = LOW;

void configureRadar() {
  if (flag) {
    return;
  }
  byte res = radar.getResolution();
  if (res == 75) {
    radar.setResolution(true);
    flag = true;
  } else if (res == 20) {
    flag = true;
  }
}

#endif

bool serverStarted = false;
bool otaStarted = false;

uint8_t receiver[6];

char received[128];

bool wasSent = false;

bool isConfiguredMac(uint8_t *mac_addr) {
    String mac = wifi.getParam("esp_dev_mac");

    unsigned int values[6];

    if (sscanf(mac.c_str(),
               "%02X:%02X:%02X:%02X:%02X:%02X",
               &values[0], &values[1], &values[2],
               &values[3], &values[4], &values[5]) != 6) {
        return false;
    }

    for (int i = 0; i < 6; ++i) {
        mac_addr[i] = static_cast<uint8_t>(values[i]);
    }

    return true;
}

void esp_send() {
  #ifdef IS_ESP_NOW_SENDER
  char buf[20];
  sprintf(buf, "%d", sensorPresence);
  if (isConfiguredMac(receiver)) {
    WifiEspNow.send(receiver, reinterpret_cast<uint8_t *>(buf), strlen(buf));
  }
  String s = "s - mode: " + String(WiFi.getMode()) + ", ch: " + WiFi.channel() + ", connected: " + String(WiFi.isConnected());
  strcpy(lastMsg, s.c_str());

  #endif
}

void esp_receive() {
}


void on_send(const uint8_t *mac_addr, esp_now_send_status_t status) {
  ++sendCount;
  String s = "os - mode: " + String(WiFi.getMode()) + ", ch: " + WiFi.channel() + ", connected: " + String(WiFi.isConnected()) + ", res: " + String(status);
  strcpy(lastMsg, s.c_str());
  if (status == ESP_NOW_SEND_FAIL) {
    ++failedCount;
    wifi_config_t wifi_config;
    esp_wifi_get_config(WIFI_IF_AP, &wifi_config);
    if (wifi_config.ap.channel != WiFi.channel()) {
      wifi_config.ap.channel = WiFi.channel();
      esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    }
  }
  Serial.printf(" ###### %d sent to %s : >> %d <<\n", sendCount, espMac(mac_addr).c_str(), status);
}

void on_received(const uint8_t mac[WIFIESPNOW_ALEN], const uint8_t* buf, size_t count, void* arg) {
  ++receiveCount;
  int c = (count >  100) ? 100 : count;
  char b[128];
  memcpy(b, buf, c);
  b[c] = 0;
  Serial.printf("****** %d  Received %d bytes from %s : >>%s<<\n", receiveCount, count, espMac(mac).c_str(), b);
  sprintf(lastMsg, "got: '%s', %dB", b, count);
  remoteSensor = atoi(b);
}

void esp_init_sender() {
  
  wifi_config_t wifi_config;
  esp_wifi_get_config(WIFI_IF_AP, &wifi_config);
  if (wifi_config.ap.channel != WiFi.channel()) {
    wifi_config.ap.channel = WiFi.channel();
    esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
  }

  bool res = WifiEspNow.begin();
  esp_err_t ret = esp_now_register_send_cb(on_send);
  int channel = WiFi.channel();
  
#ifdef ESPNOW_SENDER
  if (isConfiguredMac(receiver)) {
    res = WifiEspNow.addPeer(receiver);
  }
#endif
  WifiEspNow.onReceive(on_received, nullptr);
}


// void onWifi(bool isActive) {
//   if (isActive) {
//     esp_init_sender();
//     flash(5);
//   }
// }


int ldc = 0;
int ldd = 1;

unsigned long toSend = 0;
int lastPresence = 0;

unsigned long toFlip = 0;
bool flipFlop = true;

int effect_width = 10;
int effect_r = 254;
int effect_g = 215;
int effect_b = 0;


CRGB randColor() {
  long r = random(32);
  long g = random(32);
  long b = random(32);

  long X = 100;

  long sum = r+g+b;
  if (!sum) {
    sum = 1;
  }
  long divider = (256 * X) / sum;
  long rn = (r * divider) / 256;
  long gn = (g * divider) / 256;
  long bn = (b * divider) / 256;

  return bn + (rn << 8) + (gn << 16);
}

#ifndef SIMPLE_BOARD

void readColors() {
  if (colors.empty()) {
    CRGB c = CRGB(123, 159, 36);
    uint32_t v = c.as_uint32_t() & 0xFFFFFF;
    colors = deserialize(wifi.getParam("colors").c_str());
    curr_on_effect = wifi.getParam("effect");
    curr_while_on = wifi.getParam("while_on");
  }
}


unsigned long transitionColor(CRGB starting, CRGB ending, int inPart, int partLen) {
  if (starting == ending) {
    return (starting.red << 16) | (starting.green << 8) | starting.blue;
  }
  int dr = (int)starting.red - (int)ending.red;
  int dg = (int)starting.green - (int)ending.green;
  int db = (int)starting.blue - (int)ending.blue;

  dr = dr * inPart / partLen;
  dg = dg * inPart / partLen;
  db = db * inPart / partLen;

  CRGB combined = CRGB(starting.red - dr, starting.green - dg, starting.blue - db);
  return combined.as_uint32_t();
  // return ((starting.red - dr) << 16) | ((starting.green - dg) << 8) | (starting.blue - db);
}

void fromDown(bool directtion) {
    for (int i = i ; i < NUM_LEDS ; i++) {
      leds[i] = CRGB::Black;
    }
    readColors();
    FastLED.show(100);
    CRGB color;
    int parts = colors.size() ? colors.size() : 1;
    int partLen = NUM_LEDS / parts;

    int num = directtion ? 0 : NUM_LEDS - 1;
    int delta = directtion ? 1 : -1;
    int cnt = 0;
    while(cnt < NUM_LEDS){
      int part = num / partLen;
      int next = part + 1;
      CRGB starting = colors.at(part);

      CRGB ending = next >= colors.size() ? starting : colors.at(next);
      int inPart = num % partLen;
      color = transitionColor(starting, ending, inPart, partLen);
      leds[num] = color;
      
      FastLED.show();
      ++cnt;
      num += delta;
    }
}

CRGB head[] = { CRGB(0,0,0), CRGB(0,0,0), CRGB(15,0,0), CRGB(35,0,0), CRGB(150,0,0), CRGB(255,0,0)};
int headSize = sizeof(head) / sizeof(CRGB);

void withHead(bool directtion) {
    for (int i = i ; i < NUM_LEDS ; i++) {
      leds[i] = CRGB(8,8,8);
    }
    readColors();
    FastLED.show(100);
    CRGB color;
    int parts = colors.size() ? colors.size() : 1;
    int partLen = NUM_LEDS / parts;

    int num = directtion ? 0 : NUM_LEDS - 1;
    int delta = directtion ? 1 : -1;
    int cnt = 0;
    while(cnt < NUM_LEDS){
      int part = num / partLen;
      int next = part + 1;
      CRGB starting = colors.at(part);

      CRGB ending = next >= colors.size() ? starting : colors.at(next);
      int inPart = num % partLen;
      color = transitionColor(starting, ending, inPart, partLen);
      // switch (num % 4) {
      //   case 0:
      //     color = CRGB(163, 159, 6);
      //     break;

      //   case 1:
      //     color = CRGB(163, 0, 0);
      //     break;
      //   case 2:
      //     color = CRGB(0, 159, 0);
      //     break;
      //   case 3:
      //     color = CRGB(0, 0, 6);
      //     break;
      // }
      
      leds[num] = color;
      for (int i = 0 ; i < headSize ; i++) {
          int n = num + ((i + 1) * delta);
          if (n >= 0 && n < NUM_LEDS) {
            leds[n] = head[i];
          }
      }

      
      FastLED.show();
      ++cnt;
      num += delta;
    }
}

void byColor() {
    for (int i = i ; i < NUM_LEDS ; i++) {
      leds[i] = CRGB::Black;
    }
    readColors();
    FastLED.show(100);
    int32_t color;
    int parts = colors.size() ? colors.size() : 1;
    int partLen = NUM_LEDS / parts;

    int masks[] = {0xFF, 0xFFFF, 0xFFFFFF};
    int andmasks[] = {0x0, 0xFF, 0xFFFF};
    int shifts[] = {0, 8, 16};

    for (int clr = 0 ; clr < 3; clr++) {
      for (int val = 7 ; val < 256 ; val+=4) {
        for (int cnt = 0 ; cnt < NUM_LEDS ; cnt++) {
          int part = cnt / partLen;
          int next = part + 1;
          CRGB starting = colors.at(part);
          CRGB ending = next >= colors.size() ? starting : colors.at(next);
          int inPart = cnt % partLen;
          color = transitionColor(starting, ending, inPart, partLen);
          color &= masks[clr];
          int cp = color >> shifts[clr];
          if (cp > val) {
            cp = val;
          }
          color &= andmasks[clr];
          color |= cp << shifts[clr];
          leds[cnt] = color;
        }
        FastLED.show();
      }
    }
}

void none() {
    readColors();
    int32_t color;
    int parts = colors.size() ? colors.size() : 1;
    int partLen = NUM_LEDS / parts;
    

    for (int cnt = 0 ; cnt < NUM_LEDS ; cnt++) {
      int part = cnt / partLen;
      int next = part + 1;
      CRGB starting = colors.at(part);
      CRGB ending = next >= colors.size() ? starting : colors.at(next);
      int inPart = cnt % partLen;
      color = transitionColor(starting, ending, inPart, partLen);
      leds[cnt] = color;
    }
    FastLED.show();
}


int32_t extract(int32_t color, int t, int s) {
    int shifts[] = {0, 8, 16};

    int32_t full = (color >> shifts[t]) & 0xff;
    int32_t part = (color >> shifts[s]) & 0xff;
    part >>= 1;

    return full << shifts[t] | part << shifts[s];
}

void boom() {
    for (int i = i ; i < NUM_LEDS ; i++) {
      leds[i] = CRGB::Black;
    }
    readColors();
    int r = 0;
    int g = 0;
    int b = 0;

    for (int i = 0 ; i < colors.size() ; i++) {
      CRGB c(colors.at(i));
      r += c.r;
      g += c.g;
      b += c.b;
    }
    int t, s, m;

    // Top
    if (r >= g && r >= b)
        t = 0;
    else if (g >= b)
        t = 1;
    else
        t = 2;

    // Bottom
    if (r <= g && r <= b)
        s = 0;
    else if (g <= b)
        s = 1;
    else
        s = 2;

    // Middle
    m = 3 - t - s;

    FastLED.show(100);
    int32_t color1, color2;
    int parts = colors.size() ? colors.size() : 1;
    int partLen = NUM_LEDS / parts;
    

    for (int cnt = 0, last = NUM_LEDS - 1 ; cnt < NUM_LEDS ; cnt++, last--) {
          int part = cnt / partLen;
          int next = part + 1;
          CRGB starting = colors.at(part);
          CRGB ending = next >= colors.size() ? starting : colors.at(next);
          int inPart = cnt % partLen;
          color1 = transitionColor(starting, ending, inPart, partLen);

          part = last / partLen;
          next = part + 1;
          starting = colors.at(part);
          ending = next >= colors.size() ? starting : colors.at(next);
          inPart = last % partLen;
          color2 = transitionColor(starting, ending, inPart, partLen);

          if (cnt < last) {
            color1 = extract(color1, t, s);
            leds[cnt] = color1;
            color2 = extract(color2, m, s);
            leds[last] = color2;
          } else {
            leds[cnt] = color1;
            leds[last] = color2;
          }
      FastLED.show();
    }
}

void ping() {
    readColors();
    int32_t color;
    int delta = (rand() % 2) ? 1 : -1;
    CRGB clr = (rand() % 2) ? CRGB::White : CRGB::Black;
    int parts = colors.size() ? colors.size() : 1;
    int partLen = NUM_LEDS / parts;
    
    int off = delta > 0 ? 0: NUM_LEDS - 1;
    for (int cnt = 0 ; cnt < NUM_LEDS ; cnt++) {
      int part = off / partLen;
      int next = part + 1;
      CRGB starting = colors.at(part);
      CRGB ending = next >= colors.size() ? starting : colors.at(next);
      int inPart = off % partLen;
      color = transitionColor(starting, ending, inPart, partLen);
      leds[off] = color;
      for (int i = 0 ; i < 3 ; i++) {
        int n = off + ((i + 1) * delta);
        if ((n < NUM_LEDS) && (n >= 0)) {
          leds[n] = clr;
        }
      }
      off += delta;
      FastLED.show();
    }
}



void startLed(bool direction) {
  int curr;
  for (curr = 0 ; curr < on_effect_size ; curr++) {
    if (curr_on_effect.equals(on_effect[curr])) {
      break;
    }
  }
  if (curr == on_effect_size) {
    curr = 0;
  }
  if (!curr) {
    curr = 1 + (rand() % (on_effect_size - 1));
  }
  switch (curr) 
  {
    case 1: // "none"
      none();
      break;

    case 2: // "slide", 
      fromDown(direction);
      break;
  
    case 3: // "head", 
      withHead(direction);
      break;

    case 4: // "boom"
      boom();
      break;

    case 5: // "color"
      byColor();
      break;

    default:
      fromDown(direction);
      break;
  }
}

void startToyOn() {
  int curr;
  for (curr = 0 ; curr < while_on_size ; curr++) {
    if (curr_while_on.equals(while_on[curr])) {
      break;
    }
  }
  if (curr == while_on_size) {
    curr = 0;
  }
  if (!curr) {
    curr = 2 + (rand() % (while_on_size - 2));
  }
  switch (curr) 
  {
    case 1: // "none"
      break;

    case 2: // "slide", 
      ping();
      break;
  
    default:
      break;
  }
}

#endif

unsigned long slow = 0;

void loop() {

  wifi.handle();
  WifiEspNow.handle();
  if (wifi.isConnected()) {
    if (!otaStarted) {
      
      MDNS.begin(wifi.getHostname());
      // ArduinoOTA.setHostname(wifi.getHostname().c_str());
      ArduinoOTA.setMdnsEnabled(false);
      ArduinoOTA.begin();
      esp_init_sender();
      otaStarted = true;
    }
    ArduinoOTA.handle();
  }

  // 
   if (t < millis()) {
    Serial.print("a qq " + ArduinoOTA.getHostname() + " ");
    Serial.println(millis() / 1000);
    t = millis() + 1000;

    if (!serverStarted && 
      ((WiFi.status() == WL_CONNECTED) || (WiFi.softAPIP() != IPAddress(0,0,0,0)))) {
      serverStarted = true;
      server.begin();
      Serial.print("Web server started ");
      Serial.println(serverStarted);
    } else {
      if (!serverStarted) {
        Serial.println("Web server not started yet");
      }
      else {
        Serial.print("Web server running at: ");
        Serial.print(WiFi.localIP());
        Serial.print(" on ");
        Serial.print(WiFi.SSID());
        Serial.print(" or ");
        Serial.println(WiFi.softAPIP());
      }
    }
#ifdef ESPNOW_SENDER      
      sensorPresence = digitalRead(LD2410C_SIGNAL);
      if (toSend < millis() || lastPresence != sensorPresence) {
        digitalWrite(LED, sensorPresence); // Set LED state based on signal pin
        esp_send();
        lastPresence = sensorPresence;
        toSend = millis() + 30000;
      }
#endif
  }

  if (slow < millis()) {
    slow = millis() + 20000;
    String s = "Mode: " + String(WiFi.getMode()) + ", ch: " + WiFi.channel() + ", connected: " + String(WiFi.isConnected());
  }

  if (wifi.isActive()) {
    server.handleClient();
  }

#ifndef SIMPLE_BOARD

  


  int signalValue = digitalRead(LD2410C_SIGNAL);
  digitalWrite(LED, signalValue); // Set LED state based on signal pin

  LedAction action = ledStatus.check(signalValue, remoteSensor);
  switch (action) {
    case LED_ACTION_ON_LOCAL:
      startLed(true);
      break;

    case LED_ACTION_ON_REMOTE:
      startLed(false);
      break;

    case LED_ACTION_OFF_LOCAL:
    case LED_ACTION_OFF_REMOTE:
      memset(leds, 0, sizeof(leds));
      FastLED.show();
      break;

    case LED_ACTION_ON_TOY:
      startToyOn();
      break;
  }


  #endif

  delay(10);
}
