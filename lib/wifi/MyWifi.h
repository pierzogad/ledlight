#ifndef MYWIFI_H
#define MYWIFI_H
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
class MyWifi {
public:
    MyWifi();
    ~MyWifi();

    void handle();
    void init();
    bool setCredentials(const char *ssid, const char *password);
    const String& getSsid() const { return ssid; }
    const String& getPassword() const { return password; }
    const String& getApSsid() const { return apName; }
    const bool isApMode() const { return apMode; }
    bool isConnected() const;
    bool isActive();

private:
    bool initialized = false;
    bool apMode;
    String ssid;
    String password;
    String apName;
    unsigned long lastConnectionAttempt = 0;
    unsigned long apPendingTimeout = 0;
    unsigned long recoverConnectionTime = 0;

    Preferences preferences;
    WiFiClient wifiClient;

    // Add private members as needed
    bool isSoftAPConfigured();
    bool isStaConfigured();
    void handleAPMode();
    void handleClientMode();

    bool attemptReconnect();

};

#endif // MYWIFI_H