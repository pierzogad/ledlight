#include "MyWifi.h"
#include "esp_wifi.h"

MyWifi::MyWifi() {
    // Constructor implementation
}

MyWifi::~MyWifi() {
    // Destructor implementation
}


void MyWifi::init() {
    if (initialized) {
        return;
    }
    initialized = true;
    // Constructor implementation
    preferences.begin("wifi", false);
    channel = preferences.getInt("channel", 1);
    apMode = preferences.getBool("apMode", true);
    ssid = preferences.getString("ssid", "");
    password = preferences.getString("password", "");
    apPassword = preferences.getString("apPassword", "");

    String mac = WiFi.macAddress();
    mac.replace(":", "");
    mac.toLowerCase();
    String defHostname = "iot_" + mac.substring(mac.length() - 6) + ".local";
    String defApSsid = "iot_" + mac.substring(mac.length() - 6);
    String defEspNOWName = "esp_" + mac.substring(mac.length() - 6);

    hostname = preferences.getString("hostname", defHostname);
    apSsid = preferences.getString("apSsid", defApSsid);
    espnNOWdevicename = preferences.getString("espnow_dev", defEspNOWName);
    preferences.end();
    wifiActivated(false);
}

void MyWifi::handle() {
    init();
    if (apMode) {
        handleAPMode();
    } else {
        handleClientMode();
    }
}


void MyWifi::saveParam(const char *key, const String & value) {
    std::string key_s(key);
    auto it = customParams.find(key_s);
    if (it != customParams.end()) {
        if (it->second == value) {
            return;
        }
        it->second = String(value);
    } else {
        customParams.insert({key_s, String(value)});
    }


    preferences.begin("wifi", false);
    if (preferences.isKey(key)) {
        preferences.remove(key);
    }
    preferences.putString(key, value);
    preferences.end();
}


const String & MyWifi::getParam(const char *key) {
    std::string key_s(key);
    auto it = customParams.find(key_s);
    if (it != customParams.end()) {
        return it->second;
    } 
    
    preferences.begin("wifi", true);
    String value = preferences.getString(key);
    preferences.end();

    auto result = customParams.insert({key_s, value});

    return result.first->second;
}

bool MyWifi::setApSsid(const char * apSsid) {
    if (apSsid == nullptr) {
        return false;
    }

    this->apSsid = String(apSsid);
    preferences.begin("wifi", false);
    if (preferences.isKey("apSsid")) {
        preferences.remove("apSsid");
    }
    preferences.putString("apSsid", this->apSsid);
    preferences.end();
    return true;
}


bool MyWifi::setCredentials(const char *ssid, const char *password)
{
    this->ssid = String(ssid);
    this->password = String(password);
    apMode = this->ssid.isEmpty(); // Switch to AP mode if SSID is empty
    preferences.begin("wifi", false);
    if (preferences.isKey("ssid")) {
        preferences.remove("ssid");
    }
    preferences.putString("ssid", this->ssid);
    if (preferences.isKey("password")) {
        preferences.remove("password");
    }
    preferences.putString("password", this->password);
    if (preferences.isKey("apMode")) {
        preferences.remove("apMode");
    }
    preferences.putBool("apMode", apMode);
    preferences.end();
    Serial.println("Set creds for " + this->ssid + " and ap is " + apMode);
    return true;
}

bool MyWifi::setTempCredentials(const char *ssid, const char *password)
{
    this->ssid = String(ssid);
    this->password = String(password);
    apMode = this->ssid.isEmpty(); // Switch to AP mode if SSID is empty
    WiFi.disconnect();
    // force reconnect attempt
    recoverConnectionTime = millis(); 
    Serial.println("Set temp creds for " + this->ssid + " and ap is " + apMode);
    return true;
}

bool MyWifi::setHostname(const char *hostname)
{
    this->hostname = String(hostname);
    preferences.begin("wifi", false);
    if (preferences.isKey("hostname")) {
        preferences.remove("hostname");
    }
    preferences.putString("hostname", this->hostname);
    preferences.end();
    return true;
}

void MyWifi::setEspnNOWdevicename(const char *espnNOWdevicename)
{
    if (this->espnNOWdevicename.equals(espnNOWdevicename)) {
        return;
    }
    this->espnNOWdevicename = String(espnNOWdevicename);
    preferences.begin("wifi", false);
    if (preferences.isKey("espnow_dev")) {
        preferences.remove("espnow_dev");
    }
    preferences.putString("espnow_dev", this->espnNOWdevicename);
    preferences.end();
}


void MyWifi::setChannel(int channel)
{
    if (this->channel == channel) {
        return;
    }
    this->channel = channel;
    preferences.begin("wifi", false);
    if (preferences.isKey("channel")) {
        preferences.remove("channel");
    }
    preferences.putInt("channel", this->channel);
    preferences.end();
    channelChanged(channel);
}

bool MyWifi::isSoftAPConfigured() {
    
    wifi_mode_t mode = WiFi.getMode();

    return (mode == WIFI_AP || mode == WIFI_AP_STA);
}

bool MyWifi::isStaConfigured()
{
    return !ssid.isEmpty();
}

void MyWifi::handleAPMode() {
    if (isStaConfigured()) {
        if (attemptReconnect()) {
            return;
        }
    }

    if (isSoftAPConfigured()) {
        IPAddress ip = WiFi.softAPIP();
        if (ip != IPAddress(0,0,0,0)) {
           // SoftAP is running
           apPendingTimeout = 0; // Clear pending timeout if AP is already running
           return;
        }
    }

    if (apPendingTimeout > 0 && millis() < apPendingTimeout) {
        // Still within the pending timeout, do not attempt to start AP yet
        return;
    }

    if (isStaConfigured()) {
        WiFi.disconnect();
        WiFi.mode(WIFI_MODE_APSTA);
    } else {
        WiFi.mode(WIFI_MODE_APSTA);
    }

    apPendingTimeout = millis() + 30000; // Set a pending timeout of 30 seconds before retrying
    Serial.print("Start access point with SSID: ");
    Serial.println(apSsid);
    if (!WiFi.softAP(apSsid.c_str(), __null, channel)) {
        Serial.println("Failed to start access point");
    } else {
        Serial.println("Access point started");
        apPendingTimeout = millis() + 30000; // Clear pending timeout on successful start
    }
}

void MyWifi::handleClientMode() {
    // Handle Client mode
    if (ssid.isEmpty()) {
        Serial.println("SSID is not set. Cannot connect to WiFi.");
        apMode = true; // Switch to AP mode if SSID is not set
        return;
    }

    if (!isConnected()) {
        if (recoverConnectionTime == 0) {
            recoverConnectionTime = millis();
        }
        if (recoverConnectionTime > 0 && millis() < recoverConnectionTime + 31000) {
            if (attemptReconnect()) {
                recoverConnectionTime = 0; // Clear recover connection time on successful reconnection
                return;
            }
        } else {
            recoverConnectionTime = 0; // Clear recover connection time after timeout
            apMode = true; // Switch to AP mode after failed reconnection attempts
            Serial.println("Failed to reconnect to WiFi. Switching to AP mode.");
        }
    }
}

bool MyWifi::attemptReconnect()
{

    if (lastConnectionAttempt > 0 && millis() < lastConnectionAttempt + 10000) {
        // Still within the cooldown period, do not attempt to reconnect yet
        return false;
    }
    lastConnectionAttempt = millis();
    wl_status_t status = WiFi.status(); // Update WiFi status
    Serial.print("Attempting to reconnect to WiFi. Current status: ");
    Serial.println(status);
    if (status == WL_CONNECTED) {
        Serial.println("Reconnected to WiFi successfully.");
        lastConnectionAttempt = 0; // Clear last connection attempt time on successful connection
        apMode = false; // Switch to client mode if connection is successful
        WiFi.softAPdisconnect(false); // Disconnect any existing SoftAP
        setChannel(WiFi.channel());
        wifi_config_t wifi_config;
        esp_wifi_get_config(WIFI_IF_AP, &wifi_config);
        wifi_config.ap.channel = WiFi.channel();
        esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
        wifiActivated(true);
        return true;
    }

    WiFi.disconnect();
    wifiActivated(false);
    WiFi.mode(WIFI_MODE_APSTA);
    WiFi.begin(ssid.c_str(), password.isEmpty() ? nullptr : password.c_str());
    
    return false;
}

bool MyWifi::isConnected() const {
 
    wl_status_t status = WiFi.status();
    if (status == WL_CONNECTED) {
        return true;
    }
    return false;
}

bool MyWifi::isActive() {
    return isConnected() || isSoftAPConfigured();
}