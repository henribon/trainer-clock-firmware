// BearSSL simulado: a conexão segura é a mesma do HTTP simples, mais os ajustes que o firmware chama.
#pragma once
#include "Arduino.h"
#include "mock_state.h"
#include "ESP8266WiFi.h"

namespace BearSSL {
class X509List {
 public:
  void append(const uint8_t*, size_t) { count_++; }
  int count_ = 0;
};
class WiFiClientSecure : public WiFiClient {
 public:
  void setInsecure() { g_insecure_calls++; }
  void setTrustAnchors(X509List*) { g_trust_anchor_calls++; }
  void setBufferSizes(int, int) { g_buffer_calls++; }
  int getLastSSLError() { return g_ssl_error; }
};
}  // namespace BearSSL
