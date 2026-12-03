// WiFi simulado (ESP8266WiFi): o estado de conexão vem de mock_state.h.
#pragma once
#include "Arduino.h"
#include "mock_state.h"

enum wl_status_t { WL_NO_SHIELD = 255, WL_IDLE_STATUS = 0, WL_NO_SSID_AVAIL = 1, WL_SCAN_COMPLETED = 2,
                   WL_CONNECTED = 3, WL_CONNECT_FAILED = 4, WL_CONNECTION_LOST = 5, WL_DISCONNECTED = 6 };
enum WiFiMode_t { WIFI_OFF = 0, WIFI_STA = 1, WIFI_AP = 2, WIFI_AP_STA = 3 };

class WiFiClient : public Stream {};

class WiFiClass {
 public:
  wl_status_t status() { return (wl_status_t)g_wifi_status; }
  void mode(WiFiMode_t) {}
  void persistent(bool) {}
  void hostname(const char* h) { g_wifi_hostname = h; }
  void begin(const char* ssid, const char*) { g_wifi_ssid_begun = ssid; }
  void softAP(const char* ssid, const char* pass = nullptr) {
    g_softap_starts++;
    g_softap_ssid = ssid;
    g_softap_pass = pass ? pass : "";
  }
  IPAddress localIP() { return g_local_ip; }
  IPAddress softAPIP() { return g_softap_ip; }
  void reconnect() { g_wifi_reconnects++; }
};
extern WiFiClass WiFi;
