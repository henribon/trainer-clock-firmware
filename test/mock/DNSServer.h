// DNS do modo AP simulado: só conta as chamadas.
#pragma once
#include "Arduino.h"
#include "mock_state.h"

class DNSServer {
 public:
  void start(uint16_t, const String&, IPAddress) { g_dns_starts++; }
  void processNextRequest() { g_dns_process++; }
};
