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

WebServer server(80);


#define SECRET_SSID "Home-WiFi"
#define SECRET_PASS "Konrad01"

char ssid[] = SECRET_SSID;      // your network SSID (name)
char pass[] = SECRET_PASS;   // your network password
const char hostname[] = "light-client.local";

#define LED_PIN     48      // GPIO pin connected to Data In (DI)
#define NUM_LEDS    1      // Number of LEDs in strip
#define BRIGHTNESS  16
#define LED_TYPE    WS2811  // WS2818 works with WS2811/WS2813 timing
#define COLOR_ORDER GRB

#define LD2410C_RX 12
#define LD2410C_TX 13
#define LD2410C_SIGNAL 11

#define MONITOR_SERIAL Serial
#define RADAR_SERIAL Serial2
#define RADAR_RX_PIN LD2410C_RX
#define RADAR_TX_PIN LD2410C_TX

#define ENHANCED_MODE

int status = WL_IDLE_STATUS;
int LED = 48;
CRGB leds[NUM_LEDS];

// ld2410 radar;
MyLD2410 radar(RADAR_SERIAL);

char buf[256];
int c = 0;

MyWifi wifi;
unsigned long reading = 0;

void getRadarStatus() {
{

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
    server.send(200, "application/json", json);
   }
}

void getWiFiStatus() {
{
    String json = "{";
    json += "\"wifi_on\": " + String(WiFi.status() == WL_CONNECTED ? "1" : "0") + ",";
    json += "\"ap_on\": " + String((WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) ? "1" : "0") + ",";
    json += "\"ssid\": \"" + wifi.getSsid() + "\",";
    json += "\"hostname\": \"" + wifi.getHostname() + "\",";
    json += "\"ap_ssid\": \"" + wifi.getApSsid() + "\",";
    json += "\"ip\": \"" + WiFi.localIP().toString() + "\",";
    json += "\"ap_ip\": \"" + WiFi.softAPIP().toString() + "\",";
    json += "\"rssi\": " + String(WiFi.RSSI());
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

WIFI_TEST_T wiFiNetwork(const creds_t & creds, bool testOnly) {

  Serial.print("Changing network parameters to wifi: ");
  Serial.print(creds.ssid);
  Serial.print(" password: ");
  Serial.println(creds.password);

  if (creds.ssid == wifi.getSsid() && creds.password == wifi.getPassword()) {
    Serial.println("NO CHANGE");
    if (wifi.isConnected()) {
    Serial.println("OK");
      return NOCHANGE;
    }
    Serial.println("NOPE");
    return FAILED;
  }

  String oldSsid = wifi.getSsid();
  String oldPassword = wifi.getPassword();

  wifi.setTempCredentials(creds.ssid.c_str(), creds.password.isEmpty() ? nullptr : creds.password.c_str());
  unsigned long maxTime = millis() + 10000;
  
  WIFI_TEST_T result = FAILED;
  Serial.println("Waiting for " + creds.ssid);
  while (millis() < maxTime) {
    delay(200);
    wifi.handle();
    if (wifi.isConnected()) {
      Serial.println("connected to " + creds.ssid + " or " + wifi.getSsid());
      result = CONNECTED;
      break;
    }
    Serial.println("waiting ...");
  }
  if (result == FAILED) {
    Serial.println("timeout...");
  }

  if (testOnly) {
    Serial.println("Restoring " + oldSsid);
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
    Serial.println("done waiting");
  } else {
    wifi.setCredentials(creds.ssid.c_str(), creds.password.isEmpty() ? nullptr : creds.password.c_str());
  }
  return result;
}

void setWiFiNetwork() {

    Serial.println(">>>>>>");
  creds_t creds;
  if (!getCreds(creds)) {
    Serial.println(":<");
    server.send(200, "application/json", "{\"result\":\"bad data\"}");
    return;
  }

  wifi.setCredentials(creds.ssid.c_str(), creds.password.isEmpty() ? nullptr : creds.password.c_str());
  server.send(200, "application/json", "{\"result\":\"saved\"}");
}



std::vector<creds_t> results;

void testWiFiNetworkResult() {
  Serial.println(">>>>>>");
  creds_t creds;
  if (!getCreds(creds)) {
    Serial.println(":<");
    server.send(200, "application/json", "{\"test_result\":\"bad data\"}");
    return;
  }

  Serial.println("checking " + creds.ssid + " with " + creds.password);
  for (const auto& result : results) {
    Serial.println(" - found " + result.ssid + " with " + result.password);
    if (result.ssid == creds.ssid && result.password == creds.password) {
      if (result.status == CONNECTED || result.status == NOCHANGE) {
        Serial.println(":>");
        server.send(200, "application/json", "{\"test_result\":\"OK\"}");
        return;
      }
      Serial.println(":<");
      server.send(200, "application/json", "{\"test_result\":\"ERROR\"}");
      return;
    }
  }
  Serial.println(":¬ :~");
  server.send(200, "application/json", "{\"test_result\":\"NOT_FOUND\"}");
}

void testWiFiNetwork() {

  Serial.println("In test...");
  creds_t creds;
  if (!getCreds(creds)) {
    server.send(200, "application/json", "{\"test_result\":\"bad data\"}");
    return;
  }

  WIFI_TEST_T outcome = wiFiNetwork(creds, true);
  creds.status = outcome;
  String result = "OK";
  if (outcome == FAILED) {
    result = "FAIL";
  }
  Serial.println("Test completed with " + result);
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

void setup() {
  Serial.begin(115200);

  wifi.init();

  // pinMode(LD2410C_TX, OUTPUT);
  pinMode(LED, OUTPUT);
  pinMode(LD2410C_SIGNAL, INPUT);
  RADAR_SERIAL.begin(256000, SERIAL_8N1, LD2410C_RX, LD2410C_TX);

  delay(500);
  MONITOR_SERIAL.print(F("\nConnect LD2410 radar TX to GPIO:"));
  MONITOR_SERIAL.println(RADAR_RX_PIN);
  MONITOR_SERIAL.print(F("Connect LD2410 radar RX to GPIO:"));
  MONITOR_SERIAL.println(RADAR_TX_PIN);
  MONITOR_SERIAL.print(F("LD2410 radar sensor initialising: "));

  delay(2000); // safety delay
  FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS).setCorrection(TypicalLEDStrip);
  FastLED.setBrightness(BRIGHTNESS);

    while(!radar.begin())
    {
      if (++c > 10) {
        MONITOR_SERIAL.println(F("give up :("));  
        break;
      }
      MONITOR_SERIAL.println(F("radar not connected"));
      delay(1000);
    }

#ifdef ENHANCED_MODE
  radar.enhancedMode();
#else
  radar.enhancedMode(false);
#endif

  LittleFS.begin(true);

  // // start the WiFi OTA library with internal (flash) based storage
  // ArduinoOTA.setHostname(hostname);
  // ArduinoOTA.setMdnsEnabled(true);
  // ArduinoOTA.begin();


  server.on("/go", HTTP_GET, []() {
    String message = "There are " + String(server.args()) + " arguments:<br><ul>";
    for (uint8_t i = 0; i < server.args(); i++) {
      message += "<li>" + server.argName(i) + ": " + server.arg(i) + "</li>";
    }
    message += "</ul>";
    server.send(200, "text/html", "<p>" + message + "</p>");
  });

    server.on("/go", HTTP_POST, []() {
    String message = "POSTED " + String(server.args()) + " arguments:<br><ul>";
    for (uint8_t i = 0; i < server.args(); i++) {
      message += "<li>" + server.argName(i) + ": " + server.arg(i) + "</li>";
    }
    message += "</ul>";
    server.send(200, "text/html", "<p>" + message + "</p>");
  });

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
  server.serveStatic("/", LittleFS, "/");

  // configureRadar();
}

long n = 1;
int led = 1;
long t = 0;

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

bool serverStarted = false;

void loop() {

  wifi.handle();
  // if (wifi.isConnected()) {
  //   ArduinoOTA.handle();
  // }

  // 
   if (t < millis()) {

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


  leds[0] = combined;
  // FastLED.show();

  FastLED.show();

  if (t < millis()) {
      // Serial.printf("R: %d, G:%d, B:%d => %d, %d, %d => %06X\n", r,g,b,rn,gn,bn,combined);
      
    t = millis() + 1000;
  }

  int signalValue = digitalRead(LD2410C_SIGNAL);
  digitalWrite(LED, signalValue); // Set LED state based on signal pin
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
