// Atualização pelo Wi-Fi simulada: cada etapa devolve o resultado que o teste escolheu.
#pragma once
#include "Arduino.h"
#include "mock_state.h"

#define U_FLASH 0

class UpdateClass {
 public:
  bool begin(size_t size, int = 0) {
    g_update_begin_calls++;
    g_update_begin_size = size;
    return g_update_begin_ok;
  }
  size_t write(uint8_t*, size_t n) {
    g_update_write_calls++;
    return g_update_write_ok ? n : 0;
  }
  bool end(bool = false) {
    g_update_end_calls++;
    return g_update_end_ok;
  }
  bool isRunning() const { return g_update_running; }
  String getErrorString() const { return String(g_update_err.c_str()); }
};
extern UpdateClass Update;
