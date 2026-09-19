#ifndef MYWIFI_H
#define MYWIFI_H
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <map>
#include <vector>

typedef void (*channelChangeType)(int newChannel);
typedef void (*wifiActivatedType)(bool isActive);

class MyWifi {
public:
    MyWifi();
    ~MyWifi();

    void handle();
    void saveParam(const char *key, const String &value);
    const String & getParam(const char *);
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
    void onChannelChange(channelChangeType callback) {
        channelChangeList.push_back(callback);
    }
    void onWifiActivated(wifiActivatedType callback) {
        wifiActivatedList.push_back(callback);
    }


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
    std::map<std::string, String> customParams;
    std::vector<channelChangeType> channelChangeList;
    std::vector<wifiActivatedType> wifiActivatedList;

    Preferences preferences;
    WiFiClient wifiClient;

    // Add private members as needed
    bool isSoftAPConfigured();
    bool isStaConfigured();
    void handleAPMode();
    void handleClientMode();

    bool attemptReconnect();

    void channelChanged(int newChannel) {
        for(auto callback : channelChangeList) {
            callback(newChannel);
        }
    }
    void wifiActivated(bool isActive) {
        for(auto callback : wifiActivatedList) {
            callback(isActive);
        }
        if (isActive) {
            channelChanged(channel);
        }
    }

};

#endif // MYWIFI_H