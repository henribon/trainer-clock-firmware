// AnimatedGIF simulado: não decodifica nada. Chama os callbacks de arquivo e de desenho
// conforme g_gif (mock_state.h), como a biblioteca real faria.
#pragma once
#include "Arduino.h"
#include "mock_state.h"

#define GIF_PALETTE_RGB565_LE 1

struct GIFFILE {
  void* fHandle;
  int32_t iSize;
  int32_t iPos;
};
struct GIFDRAW {
  int iX, iY, y, iWidth;
  uint8_t* pPixels;
  uint16_t* pPalette;
  uint8_t ucHasTransparency, ucTransparent;
};
typedef void* (*GIF_OPEN_CALLBACK)(const char*, int32_t*);
typedef void (*GIF_CLOSE_CALLBACK)(void*);
typedef int32_t (*GIF_READ_CALLBACK)(GIFFILE*, uint8_t*, int32_t);
typedef int32_t (*GIF_SEEK_CALLBACK)(GIFFILE*, int32_t);
typedef void (*GIF_DRAW_CALLBACK)(GIFDRAW*);

class AnimatedGIF {
 public:
  void begin(int) {}
  bool open(const char* name, GIF_OPEN_CALLBACK pOpen, GIF_CLOSE_CALLBACK pClose, GIF_READ_CALLBACK pRead,
            GIF_SEEK_CALLBACK pSeek, GIF_DRAW_CALLBACK pDraw);
  void close();
  int playFrame(bool, int* delayMS, void* = nullptr);
  void reset();
  int getCanvasWidth() const { return g_gif.canvas_w; }
  int getCanvasHeight() const { return g_gif.canvas_h; }

 private:
  void* handle_ = nullptr;
  GIFFILE gf_{nullptr, 0, 0};
  GIF_CLOSE_CALLBACK cl_ = nullptr;
  GIF_READ_CALLBACK rd_ = nullptr;
  GIF_SEEK_CALLBACK sk_ = nullptr;
  GIF_DRAW_CALLBACK dr_ = nullptr;
};
