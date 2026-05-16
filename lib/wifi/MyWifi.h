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
    bool setApSsid(const char *apSsid);
    void init();
    bool setCredentials(const char *ssid, const char *password);
    bool setTempCredentials(const char *ssid, const char *password);
    bool setHostname(const char *hostname);
    void setChannel(int channel);
    void setEspnNOWdevicename(const char *espnNOWdevicename);
    const String &getSsid() const { return ssid; }
    const String & getPassword() const { return password; }
    const String & getHostname() const { return hostname; }
    const String & getApSsid() const { return apSsid; }
    const String & getApPassword() const { return apPassword; }
    const String & getEspnNOWdevicename() const { return espnNOWdevicename; }
    
    const int getChannel() const { return channel; }
    const bool isApMode() const { return apMode; }
    bool isConnected() const;
    bool isActive();

private:
    bool initialized = false;
    bool apMode;
    int channel;
    String ssid;
    String password;
    String hostname;
    String apSsid;
    String apPassword;
    String espnNOWdevicename;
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