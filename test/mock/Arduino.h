// Substituto do núcleo Arduino/ESP8266 para compilar o firmware no computador (testes unitários).
// Só cobre o que o firmware usa; o comportamento de cada função fica em test/unit/mock_impl.cpp.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <string>
#include <type_traits>

#define PROGMEM
#define PGM_P const char*
#define PSTR(s) (s)
#define F(s) (reinterpret_cast<const __FlashStringHelper*>(s))
#define memcpy_P memcpy
#define strncpy_P strncpy
#define snprintf_P snprintf
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1

class __FlashStringHelper;

// strlcpy não existe no MinGW: mesma regra do libc do ESP8266 (copia e termina em \0).
inline size_t strlcpy(char* d, const char* s, size_t n) {
  size_t len = strlen(s);
  if (n) {
    size_t k = len < n - 1 ? len : n - 1;
    memcpy(d, s, k);
    d[k] = 0;
  }
  return len;
}

// localtime_r/gmtime_r (POSIX) não vêm no MinGW: mesma função, sem trava (o firmware não usa threads).
inline struct tm* localtime_r(const time_t* t, struct tm* out) { *out = *localtime(t); return out; }
inline struct tm* gmtime_r(const time_t* t, struct tm* out) { *out = *gmtime(t); return out; }

inline bool isDigit(int c) { return c >= '0' && c <= '9'; }
inline bool isUpperCase(int c) { return c >= 'A' && c <= 'Z'; }
inline bool isLowerCase(int c) { return c >= 'a' && c <= 'z'; }

template <typename T> inline T min(T a, T b) { return a < b ? a : b; }
template <typename T> inline T max(T a, T b) { return a > b ? a : b; }
template <typename T> inline T constrain(T x, T a, T b) { return x < a ? a : (x > b ? b : x); }
inline long map(long x, long in_min, long in_max, long out_min, long out_max) {
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

// time(): o relógio do teste (mock_impl.cpp). O macro troca só as chamadas no firmware.
time_t mock_time_now(time_t* out);
#define time(x) mock_time_now(x)

// Funções de tempo e de hardware: implementadas em mock_impl.cpp, controladas pelos testes.
uint32_t millis();
uint32_t micros();
void delay(unsigned long ms);
void yield();
void pinMode(uint8_t pin, uint8_t mode);
void analogWrite(uint8_t pin, int value);
void analogWriteRange(uint32_t range);
void configTime(const char* tz, const char* server1, const char* server2);

// Arduino String, com a mesma API usada pelo firmware (apoiada em std::string).
class String {
 public:
  String() {}
  String(const char* s) : s_(s ? s : "") {}
  String(const __FlashStringHelper* f) : s_(reinterpret_cast<const char*>(f)) {}
  String(const String& o) : s_(o.s_) {}
  String(char c) : s_(1, c) {}
  String(int v) : s_(std::to_string(v)) {}
  String(unsigned int v) : s_(std::to_string(v)) {}
  String(long v) : s_(std::to_string(v)) {}
  String(unsigned long v) : s_(std::to_string(v)) {}
  String(float v) : s_(fmt2(v)) {}
  String(double v) : s_(fmt2(v)) {}

  String& operator=(const String& o) { s_ = o.s_; return *this; }
  String& operator=(const char* s) { s_ = s ? s : ""; return *this; }
  String& operator=(const __FlashStringHelper* f) { s_ = reinterpret_cast<const char*>(f); return *this; }

  String& operator+=(const String& o) { s_ += o.s_; return *this; }
  String& operator+=(const char* s) { s_ += s ? s : ""; return *this; }
  String& operator+=(const __FlashStringHelper* f) { s_ += reinterpret_cast<const char*>(f); return *this; }
  String& operator+=(char c) { s_ += c; return *this; }
  String& operator+=(int v) { s_ += std::to_string(v); return *this; }
  String& operator+=(unsigned int v) { s_ += std::to_string(v); return *this; }
  String& operator+=(long v) { s_ += std::to_string(v); return *this; }
  String& operator+=(unsigned long v) { s_ += std::to_string(v); return *this; }
  String& operator+=(float v) { s_ += fmt2(v); return *this; }
  String& operator+=(double v) { s_ += fmt2(v); return *this; }

  // String à esquerda com qualquer tipo à direita (como no Arduino). Texto à esquerda: ver abaixo.
  template <typename T> friend String operator+(const String& a, const T& b) { String r(a); r += b; return r; }
  friend String operator+(const char* a, const String& b) { String r(a); r += b; return r; }
  friend String operator+(const __FlashStringHelper* a, const String& b) { String r(a); r += b; return r; }

  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  bool operator<(const String& o) const { return s_ < o.s_; }
  bool operator>(const String& o) const { return s_ > o.s_; }
  bool equals(const String& o) const { return s_ == o.s_; }

  size_t length() const { return s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  const char* c_str() const { return s_.c_str(); }
  const char* begin() const { return s_.data(); }  // for (char c : str)
  const char* end() const { return s_.data() + s_.size(); }
  char operator[](size_t i) const { return i < s_.size() ? s_[i] : 0; }
  char charAt(size_t i) const { return (*this)[i]; }

  int indexOf(char c, size_t from = 0) const {
    size_t p = s_.find(c, from);
    return p == std::string::npos ? -1 : (int)p;
  }
  int indexOf(const String& t, size_t from = 0) const {
    size_t p = s_.find(t.s_, from);
    return p == std::string::npos ? -1 : (int)p;
  }
  int lastIndexOf(char c) const { return lastIndexOf(c, (int)s_.size() - 1); }
  int lastIndexOf(char c, int from) const {
    if (s_.empty()) return -1;
    if (from >= (int)s_.size()) from = (int)s_.size() - 1;
    if (from < 0) return -1;
    size_t p = s_.rfind(c, (size_t)from);
    return p == std::string::npos ? -1 : (int)p;
  }
  String substring(size_t from) const { return from >= s_.size() ? String() : String(s_.substr(from).c_str()); }
  String substring(size_t from, size_t to) const {
    if (to < from) { size_t t = from; from = to; to = t; }
    if (to > s_.size()) to = s_.size();
    if (from >= to) return String();
    return String(s_.substr(from, to - from).c_str());
  }
  bool startsWith(const String& p) const { return s_.compare(0, p.s_.size(), p.s_) == 0; }
  bool endsWith(const String& p) const {
    return p.s_.size() <= s_.size() && s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0;
  }
  String& trim() {
    const char* ws = " \t\r\n";
    size_t a = s_.find_first_not_of(ws);
    if (a == std::string::npos) { s_.clear(); return *this; }
    size_t b = s_.find_last_not_of(ws);
    s_ = s_.substr(a, b - a + 1);
    return *this;
  }
  // Destino de serialização do ArduinoJson (serializeJson(doc, String)).
  size_t write(uint8_t c) { s_ += (char)c; return 1; }
  size_t write(const uint8_t* b, size_t n) { s_.append((const char*)b, n); return n; }
  void reserve(size_t) {}
  void remove(size_t index) { if (index < s_.size()) s_.erase(index); }
  void remove(size_t index, size_t count) { if (index < s_.size()) s_.erase(index, count); }
  String& toLowerCase() { for (auto& c : s_) c = (char)tolower((unsigned char)c); return *this; }
  String& toUpperCase() { for (auto& c : s_) c = (char)toupper((unsigned char)c); return *this; }
  int toInt() const { return atoi(s_.c_str()); }
  float toFloat() const { return (float)atof(s_.c_str()); }

 private:
  static std::string fmt2(double v) {
    char b[32];
    snprintf(b, sizeof(b), "%.2f", v);
    return b;
  }
  std::string s_;
};

class IPAddress {
 public:
  IPAddress() {}
  IPAddress(const char* s) : s_(s) {}
  String toString() const { return String(s_.c_str()); }

 private:
  std::string s_ = "192.168.1.50";
};

// Fluxos (Stream/Print): base dos arquivos, do cliente HTTP e da serial.
class Stream {
 public:
  virtual ~Stream() {}
  virtual int available() { return 0; }
  virtual int read() { return -1; }
  virtual int peek() { return -1; }
  size_t readBytes(char* buf, size_t n) {
    size_t k = 0;
    for (; k < n; k++) { int c = read(); if (c < 0) break; buf[k] = (char)c; }
    return k;
  }
  size_t readBytes(uint8_t* buf, size_t n) { return readBytes((char*)buf, n); }
  String readString() {
    std::string s;
    int c;
    while ((c = read()) >= 0) s += (char)c;
    return String(s.c_str());
  }
};

class Print {
 public:
  virtual ~Print() {}
  virtual size_t write(const uint8_t* buf, size_t n) = 0;
  size_t write(uint8_t c) { return write(&c, 1); }
  size_t print(char c) { return write((const uint8_t*)&c, 1); }
  size_t print(const char* s) { return write((const uint8_t*)s, strlen(s)); }
  size_t print(const __FlashStringHelper* f) { return print(reinterpret_cast<const char*>(f)); }
  size_t print(const String& s) { return print(s.c_str()); }
  size_t print(int v) { return print(std::to_string(v).c_str()); }
  size_t print(unsigned int v) { return print(std::to_string(v).c_str()); }
  size_t print(long v) { return print(std::to_string(v).c_str()); }
  size_t print(unsigned long v) { return print(std::to_string(v).c_str()); }
  size_t println(const char* s) { return print(s) + write((const uint8_t*)"\n", 1); }
  size_t println(const __FlashStringHelper* f) { return print(f) + write((const uint8_t*)"\n", 1); }
  size_t println(const String& s) { return print(s) + write((const uint8_t*)"\n", 1); }
  size_t println() { return write((const uint8_t*)"\n", 1); }
  size_t printf_P(const char* fmt, ...) {
    char buf[600];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return n > 0 ? write((const uint8_t*)buf, (size_t)n) : 0;
  }
};

class HardwareSerial : public Print {
 public:
  void begin(unsigned long) {}
  size_t write(const uint8_t*, size_t n) override { return n; }  // a saída da serial é descartada nos testes
};
extern HardwareSerial Serial;

// Helpers de ESP8266 (objeto global ESP).
struct rst_info;
class EspClass {
 public:
  uint32_t getFreeHeap();
  uint32_t getMaxFreeBlockSize();
  uint32_t getHeapFragmentation();
  String getResetReason();
  rst_info* getResetInfoPtr();
  uint32_t getFlashChipRealSize();
  uint32_t getFlashChipSize();
  uint32_t getFreeSketchSpace();
  uint32_t random();
  bool rtcUserMemoryRead(uint32_t offset, uint32_t* data, size_t size);
  bool rtcUserMemoryWrite(uint32_t offset, uint32_t* data, size_t size);
  void restart();
};
extern EspClass ESP;
