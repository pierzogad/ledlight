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

// static DNSServer dnsServer;
// static AsyncWebServer server(80);
WebServer server(80);


#define SECRET_SSID "Home-WiFi"
#define SECRET_PASS "Konrad01"

char ssid[] = SECRET_SSID;      // your network SSID (name)
char pass[] = SECRET_PASS;   // your network password
const char hostname[] = "light-client.local";

#define LED_PIN     48      // GPIO pin connected to Data In (DI)
#define NUM_LEDS    1      // Number of LEDs in strip
#define BRIGHTNESS  64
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

void getRadarStatus() {
{
    String json = "{";
    json += "\"present\": " + String(radar.presenceDetected() ? "1" : "0") + ",";
    json += "\"distance\": " + String(radar.detectedDistance()) + ",";
    json += "\"sensor\": " + String(radar.detectedDistance()) + ",";
    json += "\"moving_power\": " + String(radar.movingTargetSignal()) + ",";
    json += "\"moving_present\": " + String(radar.movingTargetDetected() ? "1" : "0") + ",";
    json += "\"moving\": " + String(radar.movingTargetDistance()) + ",";
    json += "\"stat_power\": " + String(radar.stationaryTargetSignal()) + ",";
    json += "\"stat_present\": " + String(radar.stationaryTargetDetected() ? "1" : "0") + ",";
    json += "\"stationary\": " + String(radar.stationaryTargetDistance()) + ",";
    json += "\"ssid\": \"" + wifi.getSsid() + "\",";
    json += "\"ap_ssid\": \"" + wifi.getApSsid() + "\",";
    json += "\"ip\": \"" + WiFi.localIP().toString() + "\",";
    json += "\"ap_ip\": \"" + WiFi.softAPIP().toString() + "\",";
    json += "\"rssi\": \"" + String(WiFi.RSSI()) + "\",";
    json += "\"wifi_on\": " + String(WiFi.status() == WL_CONNECTED ? "1" : "0") + ",";
    json += "\"ap_on\": " + String((WiFi.getMode() == WIFI_MODE_AP 
      || WiFi.getMode() == WIFI_MODE_APSTA) ? "1" : "0");
    json += "}";
    server.send(200, "application/json", json);
   }
}

class request_handler : public RequestHandler
{public:
  request_handler() {}
  bool canHandle(HTTPMethod method, String uri) override {
    return uri == "/go" && method == HTTP_POST;
  }
  bool handle(WebServer& server, HTTPMethod requestMethod, String requestUri) override {
    if (requestMethod == HTTP_GET) {
      getRadarStatus();
      return true;
    }
    return false;
  }
};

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
  server.on("/api/status", HTTP_GET, getRadarStatus);
  server.serveStatic("/", LittleFS, "/");

  // wifi.setCredentials(SECRET_SSID, SECRET_PASS);

  LittleFS.begin(true);
  // configureRadar();

  // server.begin();
  // for (int i = 0; i < 10; i++) {
  //   Serial.print(i);
  //   Serial.println(" Give it some time to connect to Serial Monitor...");
  //   delay(1000);
  //   Serial.print("Loaded values are: ");
  //   Serial.print(wifi.getSsid());
  //   Serial.print(" and ");    Serial.print(wifi.getPassword());
  //   Serial.print(" and ");    Serial.println(wifi.isApMode());
  //   if (i >= 7) {
  //     wifi.setCredentials(SECRET_SSID, SECRET_PASS);
  //   }
  // }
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
  // const MyLD2410::ValuesArray &mThr = radar.getMovingThresholds();
  // Serial.print(" moving ");
  // Serial.print("Resolution (gate-width): ");
  // Serial.print(radar.getResolution());
  // Serial.print("cm\nMax range: ");
  // Serial.print(radar.getRange_cm());
  // Serial.print("cm\nMoving thresholds    [0,");
  // Serial.print(mThr.N);
  // Serial.print("]:");
  // mThr.forEach(printValue);
  // Serial.println();
  // radar.debugOn();
  // radar.setResolution(flag);
  // radar.debugOff();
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
  if (wifi.isConnected()) {
    ArduinoOTA.handle();
  }

  // 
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
      Serial.print(" or ");
      Serial.println(WiFi.softAPIP());
    }
  }

  if (wifi.isActive()) {
    server.handleClient();
  }

  long r = random(254) + 1;
  long g = random(254) + 1;
  long b = random(254) + 1;

  long X = 255;

  long sum = r+g+b;
  long divider = (256 * X) / sum;
  long rn = (r * divider) / 256;
  long gn = (g * divider) / 256;
  long bn = (b * divider) / 256;

  // 7 -> 20
  // 7 * (20/7)

  long combined = (rn << 16) + (gn << 8) + bn;

  long total = rn + gn + bn;


  leds[0] = combined;
  FastLED.show();

  if (t < millis()) {
      if (radar.check() == MyLD2410::Response::DATA) {
        if (++fc > 3) {
          fc = 0;
          flag = !flag;
        }
        printData(flag);
      }
      
    t = millis() + 1000;
  }

  int signalValue = digitalRead(LD2410C_SIGNAL);
  if (signalValue != lastSignalValue) {
    Serial.print("Signal pin changed to: ");
    Serial.println(signalValue);
    lastSignalValue = signalValue;
    digitalWrite(LED, signalValue); // Set LED state based on signal pin
  }   
  // print your WiFi shield's IP address:
  // IPAddress ip = WiFi.localIP();
  // Serial.print("IP Address: ");
  // Serial.println(ip);

  // long rssi = WiFi.RSSI();
  // Serial.print("signal strength (RSSI):");
  // Serial.print(rssi);
  // Serial.println(" dBm");
  delay(100);
}
