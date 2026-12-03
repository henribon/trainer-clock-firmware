// Informações de reinício do ESP8266 (rst_info), simuladas.
#pragma once
#include <stdint.h>

struct rst_info {
  uint32_t reason;
  uint32_t exccause;
  uint32_t epc1, epc2, epc3, excvaddr, depc;
};
