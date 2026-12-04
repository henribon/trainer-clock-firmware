// TFT_eSPI simulado: as chamadas de desenho não fazem nada (os testes não olham pixels).
#pragma once
#include "Arduino.h"

#define TFT_BLACK 0x0000
#define TFT_WHITE 0xFFFF
#define TL_DATUM 0
#define TR_DATUM 2
#define TC_DATUM 4
#define MC_DATUM 4

class TFT_eSPI {
 public:
  void init() {}
  void setRotation(uint8_t) {}
  void setSwapBytes(bool) {}
  void setTextFont(uint8_t) {}
  void fillScreen(uint32_t) {}
  void fillRect(int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void drawRect(int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void drawFastHLine(int32_t, int32_t, int32_t, uint32_t) {}
  void drawCircle(int32_t, int32_t, int32_t, uint32_t) {}
  void setTextSize(uint8_t) {}
  void setTextColor(uint16_t, uint16_t) {}
  void setTextDatum(uint8_t) {}
  int16_t drawString(const String&, int32_t, int32_t) { return 0; }
  void pushImage(int32_t, int32_t, uint32_t, uint32_t, uint16_t*) {}
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
};
