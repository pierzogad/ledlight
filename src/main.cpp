#include <WiFi.h>
#include <SPI.h>
#include <ESPmDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
#include <Arduino.h>
#include <FastLED.h>
// #include <ld2410.h>
#include "MyLD2410.h"
#include "MyWifi.h"
// #include <DNSServer.h>
// #include <AsyncTCP.h>
// #include "ESPAsyncWebServer.h"
#include <WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "WifiEspNow.h"
#include "esp_mac.h"
#include "esp_now.h"

WebServer server(80);


#define LED_PIN     4      // GPIO pin connected to Data In (DI)
#define NUM_LEDS    300      // Number of LEDs in strip
#define BRIGHTNESS  255
#define LED_TYPE    WS2811  // WS2818 works with WS2811/WS2813 timing
#define COLOR_ORDER GRB

#define LD2410C_RX 0
#define LD2410C_TX 1
#define LD2410C_SIGNAL 3

#define MONITOR_SERIAL Serial
#define RADAR_SERIAL Serial1
#define RADAR_RX_PIN LD2410C_RX
#define RADAR_TX_PIN LD2410C_TX

#define ENHANCED_MODE

#ifndef SIMPLE_BOARD
int status = WL_IDLE_STATUS;
int LED = 8;
CRGB leds[NUM_LEDS];
#endif

// ld2410 radar;
#ifdef WITH_RADAR
MyLD2410 radar(RADAR_SERIAL);
#endif

char buf[256];
int c = 0;

MyWifi wifi;
unsigned long reading = 0;

int receiveCount = 0;
int sendCount = 0;
int failedCount = 0;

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

String niceMac(const u_int8_t *mac) {
  char buf[48];
  sprintf(buf, "0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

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
    json += "\"stationary\": " + String(radar.stationaryTargetDistance());
    
    json += "}";
#else
    String json = "{\"present\": 0}";
#endif
    server.send(200, "application/json", json);
   }
}

void getWiFiStatus() {
{
  char uptime[32];
  niceUptime(uptime);

    String json = "{";
    json += "\"wifi_on\": " + String(WiFi.status() == WL_CONNECTED ? "1" : "0") + ",";
    json += "\"ap_on\": " + String((WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) ? "1" : "0") + ",";
    json += "\"channel\": " + String(wifi.getChannel()) + ",";
    json += "\"ssid\": \"" + wifi.getSsid() + "\",";
    json += "\"hostname\": \"" + wifi.getHostname() + "\",";
    json += "\"ap_ssid\": \"" + wifi.getApSsid() + "\",";
    json += "\"ip\": \"" + WiFi.localIP().toString() + "\",";
    json += "\"ap_ip\": \"" + WiFi.softAPIP().toString() + "\",";
    json += "\"rssi\": " + String(WiFi.RSSI()) + ",";
    json += "\"espnow_mac\": \"" + String(WiFi.softAPmacAddress()) + "\",";
    json += "\"espnow_devicename\": \"" + String(wifi.getEspnNOWdevicename()) + "\",";
    json += "\"uptime\": \"" + String(uptime) + "\",";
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
    json += " \"mac\":\"" + niceMac(entry.second.mac) + "\"}";
  }
  json += "]}";

  server.send(200, "application/json", json);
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

  wifi.init();
  ArduinoOTA.setMdnsEnabled(false);


#ifdef WITH_RADAR

  pinMode(LD2410C_SIGNAL, INPUT);

  RADAR_SERIAL.begin(256000, SERIAL_8N1, LD2410C_RX, LD2410C_TX);

  delay(500);
  MONITOR_SERIAL.print(F("\nConnect LD2410 radar TX to GPIO:"));
  MONITOR_SERIAL.println(RADAR_RX_PIN);
  MONITOR_SERIAL.print(F("Connect LD2410 radar RX to GPIO:"));
  MONITOR_SERIAL.println(RADAR_TX_PIN);
  MONITOR_SERIAL.print(F("LD2410 radar sensor initialising: "));
#endif

  delay(2000); // safety delay
#ifndef SIMPLE_BOARD
  pinMode(LED_PIN, OUTPUT);
  FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS).setCorrection(TypicalLEDStrip);
  FastLED.setBrightness(BRIGHTNESS);
#endif

#ifdef WITH_RADAR
    while(!radar.begin())
    {
      if (++c > 10) {
        MONITOR_SERIAL.println(F("give up :("));  
        break;
      }
      MONITOR_SERIAL.println(F("radar not connected"));
      delay(500);
    }

#ifdef ENHANCED_MODE
  radar.enhancedMode();
#else
  radar.enhancedMode(false);
#endif
#endif
  LittleFS.begin(true);

  // // start the WiFi OTA library with internal (flash) based storage
  // ArduinoOTA.setHostname(hostname);
  // ArduinoOTA.setMdnsEnabled(true);
  // ArduinoOTA.begin();


  server.on("/", HTTP_GET, []() {
    server.sendHeader("Location", "/index.html", true);
    server.send(302, "text/plain", "");
  });
  server.on("/api/status/sensor", HTTP_GET, getRadarStatus);
  server.on("/api/status/wifi", HTTP_GET, getWiFiStatus);
  server.on("/api/status/networks", HTTP_GET, listNetworks);

  server.on("/api/config/wifi", HTTP_POST, setWiFiNetwork);
  server.on("/api/config/wifi_test", HTTP_POST, testWiFiNetwork);
  server.on("/api/config/wifi_test_result", HTTP_POST, testWiFiNetworkResult);
  server.on("/api/config/ap", HTTP_POST, setApName);
  server.on("/api/config/host", HTTP_POST, setHostname);
  server.on("/api/config/restart", HTTP_GET, restartEsp);
  server.on("/api/config/esp_broadcast", HTTP_POST, esp_broadcast);
  server.on("/api/config/esp_discover", HTTP_POST, esp_discover);
  server.on("/api/config/esp_discovered", HTTP_GET, esp_discovered);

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

#ifdef IS_ESP_NOW_SENDER
uint8_t sender[] = {0xAC, 0xA7, 0x04, 0xBC, 0xDC, 0x3D};
uint8_t receiver[] = {0xDC, 0x54, 0x75, 0xDF, 0x1D, 0x3C};
#else
uint8_t receiver[] = {0xAC, 0xA7, 0x04, 0xBC, 0xDC, 0x3C};
uint8_t sender[] = {0xDC, 0x54, 0x75, 0xDF, 0x1D, 0x3D};
#endif

// uint8_t downstairs[] = {0xAC, 0xA7, 0x04, 0xBC, 0xDC, 0x3C};
// uint8_t upstairs[] = {0xDC, 0x54, 0x75, 0xDF, 0x1D, 0x3C};
// uint8_t upstairs[] = {0xAC, 0xA7, 0x04, 0xBC, 0xDC, 0x3C};

char received[128];

// void dump_peers() {
//   int n = 0;
//   esp_now_peer_info_t peer;
//   for (esp_err_t e = esp_now_fetch_peer(true, &peer); e == ESP_OK;
//        e = esp_now_fetch_peer(false, &peer)) {
//       Serial.printf(" peer %d\n", n);
//       Serial.printf("   mac:     %s\n", niceMac(peer.peer_addr).c_str());
//       Serial.printf("   channel: %d\n", peer.channel);
//       Serial.printf("   encrypt: %d\n", peer.encrypt);
//       Serial.printf("   ifidx:   %d\n", peer.ifidx);
//     ++n;
//   }
// }

bool wasSent = false;

void esp_send() {
  #ifdef IS_ESP_NOW_SENDER
  char buf[20];
  sprintf(buf, "X %d", millis() / 1000);

  WifiEspNow.send(receiver, reinterpret_cast<uint8_t *>(buf), strlen(buf));
  #endif
}

void esp_receive() {
}


void on_send(const uint8_t *mac_addr, esp_now_send_status_t status) {
  ++sendCount;
  if (status == ESP_NOW_SEND_FAIL) ++failedCount;
  Serial.printf(" ###### %d sent to %s : >> %d <<\n", sendCount, niceMac(mac_addr).c_str(), status);
}

void on_received(const uint8_t mac[WIFIESPNOW_ALEN], const uint8_t* buf, size_t count, void* arg) {
  ++receiveCount;
  int c = (count >  100) ? 100 : count;
  char b[128];
  memcpy(b, buf, c);
  b[c] = 0;
  Serial.printf("****** %d  Received %d bytes from %s : >>%s<<\n", receiveCount, count, niceMac(mac).c_str(), b);
}

void esp_init_sender() {
  
  bool res = WifiEspNow.begin();  
  esp_err_t ret = esp_now_register_send_cb(on_send); 
  res = WifiEspNow.addPeer(receiver, WiFi.channel(), nullptr, ESP_IF_WIFI_AP);
  WifiEspNow.onReceive(on_received, nullptr);
}

int ldc = 0;
int ldd = 1;


void loop() {

  wifi.handle();
  WifiEspNow.handle();
  if (wifi.isConnected()) {
    if (!otaStarted) {
      
      MDNS.begin(wifi.getHostname());
      // ArduinoOTA.setHostname(wifi.getHostname().c_str());
      ArduinoOTA.setMdnsEnabled(false);
      ArduinoOTA.begin();
      otaStarted = true;
      esp_init_sender();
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
      esp_send();
#endif
  }

  if (wifi.isActive()) {
    server.handleClient();
  }

  long r = random(16);
  long g = random(16);
  long b = random(16);

  long X = 60 + random(30);

  long sum = r+g+b;
  if (!sum) {
    sum = 1;
  }
  long divider = (256 * X) / sum;
  long rn = (r * divider) / 256;
  long gn = (g * divider) / 256;
  long bn = (b * divider) / 256;

  // 7 -> 20
  // 7 * (20/7)

  long combined = (rn << 16) + (gn << 8) + bn;

  long total = rn + gn + bn;


#ifndef SIMPLE_BOARD

CRGB parts[] = {
CRGB::GreenYellow,
CRGB::Green,
CRGB::Magenta,
CRGB::Blue
};

  ldc += 1;

  if (ldc >= 10) {
    int idx = ldc * (sizeof(parts) / sizeof(CRGB)) / NUM_LEDS;
    if (idx < 0) {
      idx = 0;
    }
    if (idx >= 4 ) {
      idx = 3;
    }
    leds[ldc - 10] = parts[idx];
  }
  if (ldc < NUM_LEDS) {
    leds[ldc] = combined;
    // leds[ldc] = CRGB::White;
  }
  if (ldc > (NUM_LEDS + 10)) {
    ldc = 0;
  }

  // // leds[ldc] = 0;
  // if (ldc == 0) {
  //   ldd = 1;
  // }

  // if (ldc == (NUM_LEDS - 1)) {
  //   ldd = -1;
  // }
  // ldc += ldd;

  // leds[ldc] = combined;
  // FastLED.show();

  FastLED.show();

  int signalValue = digitalRead(LD2410C_SIGNAL);
  digitalWrite(LED, signalValue); // Set LED state based on signal pin
#endif
  // print your WiFi shield's IP address:
  // IPAddress ip = WiFi.localIP();
  // Serial.print("IP Address: ");
  // Serial.println(ip);

  // long rssi = WiFi.RSSI();
  // Serial.print("signal strength (RSSI):");
  // Serial.print(rssi);
  // Serial.println(" dBm");
  delay(10);
}
