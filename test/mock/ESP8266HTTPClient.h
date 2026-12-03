// HTTPClient simulado: cada pedido passa por g_net (o teste decide a resposta).
#pragma once
#include "Arduino.h"
#include "mock_state.h"
#include "ESP8266WiFi.h"

class HTTPClient {
 public:
  void useHTTP10(bool) {}
  void setTimeout(int) {}
  void setUserAgent(const String&) {}
  bool begin(WiFiClient&, const String& url) {
    url_ = url.c_str();
    return g_http_begin_ok;
  }
  void addHeader(const String& name, const String& value) { headers_.push_back(name.c_str() + std::string(": ") + value.c_str()); }
  int GET() { return sendRequest("GET", String()); }
  int sendRequest(const char* method, const String& body) {
    g_net_log.push_back(std::string(method) + " " + url_);
    NetResp r = g_net ? g_net(method, url_, body.c_str()) : NetResp();
    g_ssl_error = r.ssl_error;
    stream_.data = r.body;
    stream_.pos = 0;
    return r.code;
  }
  Stream& getStream() { return stream_; }
  void end() { stream_.data.clear(); stream_.pos = 0; }
  std::vector<std::string> headers_;

 private:
  class MemStream : public Stream {
   public:
    std::string data;
    size_t pos = 0;
    int available() override { return (int)(data.size() - pos); }
    int read() override { return pos < data.size() ? (uint8_t)data[pos++] : -1; }
    int peek() override { return pos < data.size() ? (uint8_t)data[pos] : -1; }
  };
  std::string url_;
  MemStream stream_;
};
