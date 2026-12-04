#pragma once
// Implementação do ESP8266 simulado (incluído uma vez por suite, pelo harness.h): globais, relógio, memória, rotas do painel e GIF.
// Os cabeçalhos em test/mock dizem o que o firmware usa; aqui fica o comportamento.
#include "../mock/Arduino.h"
#include "../mock/mock_state.h"
#include "../mock/ESP8266WiFi.h"
#include "../mock/ESP8266WebServer.h"
#include "../mock/LittleFS.h"
#include "../mock/Updater.h"
#include "../mock/AnimatedGIF.h"
#include "../mock/lwip/tcp.h"
#include "../mock/user_interface.h"
#include <new>
#include <cstdlib>

// ----- globais -----
HardwareSerial Serial;
EspClass ESP;
WiFiClass WiFi;
UpdateClass Update;
LittleFSClass LittleFS;
struct tcp_pcb* tcp_tw_pcbs = nullptr;

uint32_t g_millis = 0;
time_t g_epoch = 0;
uint32_t g_free_heap = 33000, g_max_block = 20000, g_heap_frag = 10, g_free_sketch = 1000000;
std::vector<uint32_t> g_random_queue;
bool g_rtc_read_ok = true;
uint8_t g_rtc[512];
std::vector<uint32_t> g_rtc_write_blocks;
bool g_rst_present = true;
uint32_t g_rst_reason = 6, g_rst_exccause = 0, g_rst_epc1 = 0x40201234;
bool g_restarted = false;
int g_restart_count = 0;
int g_wifi_status = WL_CONNECTED;
int g_wifi_reconnects = 0;
std::string g_softap_ssid, g_softap_pass;
int g_softap_starts = 0;
std::string g_wifi_hostname, g_wifi_ssid_begun;
IPAddress g_local_ip, g_softap_ip;
std::map<std::string, std::shared_ptr<FsData>> g_fs;
std::vector<bool> g_fs_begin_results;
int g_fs_format_calls = 0;
bool g_fs_rename_ok = true;
bool g_fs_remove_ok = true;
bool g_fs_open_w_fail = false;
bool g_fs_write_fail = false;
NetHandler g_net;
std::vector<std::string> g_net_log;
bool g_http_begin_ok = true;
int g_ssl_error = 0;
int g_trust_anchor_calls = 0, g_insecure_calls = 0, g_buffer_calls = 0;
WebResp g_resp;
WebReq g_req;
bool g_update_begin_ok = true, g_update_write_ok = true, g_update_end_ok = true;
std::string g_update_err;
int g_update_begin_calls = 0, g_update_end_calls = 0, g_update_write_calls = 0;
size_t g_update_begin_size = 0;
bool g_update_running = false;
int g_tw_aborts = 0;
int g_dns_starts = 0, g_dns_process = 0;
bool g_fail_nothrow_alloc = false;
GifScript g_gif;
const time_t kDefaultEpoch = 1781535600;  // 2026-06-15 12:00 em Brasília (-03)

// ----- Arduino -----
uint32_t millis() { return g_millis; }
uint32_t micros() { return g_millis * 1000u; }
void delay(unsigned long ms) { g_millis += (uint32_t)ms; }
void yield() {}
void pinMode(uint8_t, uint8_t) {}
void analogWrite(uint8_t, int) {}
void analogWriteRange(uint32_t) {}
void configTime(const char*, const char*, const char*) {}
time_t mock_time_now(time_t* out) {
  if (out) *out = g_epoch;
  return g_epoch;
}

// ----- ESP -----
uint32_t EspClass::getFreeHeap() { return g_free_heap; }
uint32_t EspClass::getMaxFreeBlockSize() { return g_max_block; }
uint32_t EspClass::getHeapFragmentation() { return g_heap_frag; }
String EspClass::getResetReason() { return String("Power on"); }
rst_info* EspClass::getResetInfoPtr() {
  if (!g_rst_present) return nullptr;
  static rst_info r;
  r.reason = g_rst_reason;
  r.exccause = g_rst_exccause;
  r.epc1 = g_rst_epc1;
  return &r;
}
uint32_t EspClass::getFlashChipRealSize() { return 4u * 1024 * 1024; }
uint32_t EspClass::getFlashChipSize() { return 4u * 1024 * 1024; }
uint32_t EspClass::getFreeSketchSpace() { return g_free_sketch; }
uint32_t EspClass::random() {
  if (!g_random_queue.empty()) {
    uint32_t v = g_random_queue.front();
    g_random_queue.erase(g_random_queue.begin());
    return v;
  }
  static uint32_t x = 2463534242u;  // xorshift determinístico
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  return x;
}
bool EspClass::rtcUserMemoryRead(uint32_t offset, uint32_t* data, size_t size) {
  if (!g_rtc_read_ok || offset * 4 + size > sizeof(g_rtc)) return false;
  memcpy(data, g_rtc + offset * 4, size);
  return true;
}
bool EspClass::rtcUserMemoryWrite(uint32_t offset, uint32_t* data, size_t size) {
  g_rtc_write_blocks.push_back(offset);
  if (offset * 4 + size > sizeof(g_rtc)) return false;
  memcpy(g_rtc + offset * 4, data, size);
  return true;
}
void EspClass::restart() {
  g_restarted = true;
  g_restart_count++;
}

// ----- lwIP -----
void tcp_abort(struct tcp_pcb* pcb) {
  g_tw_aborts++;
  if (tcp_tw_pcbs == pcb) tcp_tw_pcbs = pcb->next;
  delete pcb;
}

// ----- sistema de arquivos -----
std::string fs_key(const char* path) { return path; }
void fs_put(const std::string& path, const std::string& data) { fs_put_bytes(path, FsData(data.begin(), data.end())); }
void fs_put_bytes(const std::string& path, const std::vector<uint8_t>& data) {
  g_fs[path] = std::make_shared<FsData>(data);
}
bool fs_has(const std::string& path) { return g_fs.count(path) > 0; }
std::string fs_get(const std::string& path) {
  auto it = g_fs.find(path);
  if (it == g_fs.end()) return std::string();
  return std::string(it->second->begin(), it->second->end());
}

// ----- nothrow: o teste pode fazer a alocação falhar (new (std::nothrow) devolve nullptr) -----
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
  if (g_fail_nothrow_alloc) return nullptr;
  return malloc(n ? n : 1);
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
  if (g_fail_nothrow_alloc) return nullptr;
  return malloc(n ? n : 1);
}
void operator delete(void* p, const std::nothrow_t&) noexcept { free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { free(p); }

// ----- painel web -----
namespace {
struct Route {
  std::string uri;
  int method;
  std::function<void()> fn, ufn;
};
std::vector<Route> g_routes;
std::function<void()> g_not_found;
}  // namespace

void web_route_reset() {
  g_routes.clear();
  g_not_found = nullptr;
}

void web_route_add(const std::string& uri, int method, std::function<void()> fn, std::function<void()> ufn) {
  for (auto& r : g_routes) {
    if (r.uri == uri && r.method == method) { r.fn = fn; r.ufn = ufn; return; }
  }
  g_routes.push_back(Route{uri, method, fn, ufn});
}

void web_route_not_found(std::function<void()> fn) { g_not_found = fn; }

bool web_dispatch() {
  if (!g_req.pending) return false;
  g_req.pending = false;
  const Route* found = nullptr;
  for (auto& r : g_routes) {
    if (r.uri == g_req.uri && (r.method == HTTP_ANY || r.method == g_req.method)) { found = &r; break; }
  }
  if (!found) {
    if (g_not_found) g_not_found();
    else { g_resp.sent = true; g_resp.code = 404; }
    return true;
  }
  // a rota é cópia: o handler pode mexer nas rotas
  Route r = *found;
  if (r.ufn) {
    ESP8266WebServer dummy(80);
    HTTPUpload& up = dummy.upload();
    for (auto& c : g_req.upload) {
      up.status = (HTTPUploadStatus)c.status;
      up.buf = (uint8_t*)c.data.data();
      up.currentSize = c.data.size();
      r.ufn();
      if (c.status == UPLOAD_FILE_ABORTED) break;
    }
  }
  r.fn();
  return true;
}

void web_request(int method, const std::string& uri, const std::map<std::string, std::string>& args,
                 const std::map<std::string, std::string>& headers, const std::vector<WebReq::Chunk>& upload,
                 const std::string& host) {
  g_resp = WebResp();
  g_req = WebReq();
  g_req.pending = true;
  g_req.method = method;
  g_req.uri = uri;
  g_req.host = host;
  g_req.args = args;
  g_req.headers = headers;
  g_req.upload = upload;
  web_dispatch();
}

// ----- GIF -----
bool AnimatedGIF::open(const char* name, GIF_OPEN_CALLBACK pOpen, GIF_CLOSE_CALLBACK pClose, GIF_READ_CALLBACK pRead,
                       GIF_SEEK_CALLBACK pSeek, GIF_DRAW_CALLBACK pDraw) {
  g_gif.opens++;
  g_gif.last_path = name;
  if (!g_gif.open_ok) return false;
  int32_t size = 0;
  void* h = pOpen(name, &size);
  if (!h) return false;
  handle_ = h;
  gf_ = GIFFILE{h, size, 0};
  cl_ = pClose;
  rd_ = pRead;
  sk_ = pSeek;
  dr_ = pDraw;
  uint8_t header[6];
  sk_(&gf_, 0);
  rd_(&gf_, header, 6);
  return true;
}

void AnimatedGIF::close() {
  g_gif.closes++;
  if (g_gif.heap_on_close) g_free_heap = g_gif.heap_on_close;
  if (cl_ && handle_) cl_(handle_);
  handle_ = nullptr;
}

int AnimatedGIF::playFrame(bool, int* delayMS, void*) {
  g_gif.frames++;
  for (int n : g_gif.frame_reads) {
    if (n < 0) continue;
    std::vector<uint8_t> buf(n ? n : 1);
    rd_(&gf_, buf.data(), n);
  }
  if (g_gif.seek_on_frame) sk_(&gf_, 0);
  static uint16_t palette[256];
  for (int i = 0; i < 256; i++) palette[i] = (uint16_t)(i * 257);
  for (auto& d : g_gif.draws) {
    GIFDRAW gd{d.x, 0, d.y, d.w, nullptr, palette, 0, 0};
    std::vector<uint8_t> px = d.pixels;
    gd.pPixels = px.data();
    gd.ucHasTransparency = d.transparent ? 1 : 0;
    gd.ucTransparent = d.t_index;
    dr_(&gd);
  }
  if (delayMS) *delayMS = g_gif.frame_delay;
  return g_gif.frame_result;
}

void AnimatedGIF::reset() { g_gif.resets++; }

// ----- estado geral -----
void mock_reset() {
  g_millis = 0;
  g_epoch = kDefaultEpoch;
  g_free_heap = 33000;
  g_max_block = 20000;
  g_heap_frag = 10;
  g_free_sketch = 1000000;
  g_random_queue.clear();
  g_rtc_read_ok = true;
  memset(g_rtc, 0, sizeof(g_rtc));
  g_rtc_write_blocks.clear();
  g_rst_present = true;
  g_rst_reason = 6;
  g_rst_exccause = 0;
  g_rst_epc1 = 0x40201234;
  g_restarted = false;
  g_restart_count = 0;
  g_wifi_status = WL_CONNECTED;
  g_wifi_reconnects = 0;
  g_softap_ssid.clear();
  g_softap_pass.clear();
  g_softap_starts = 0;
  g_wifi_hostname.clear();
  g_wifi_ssid_begun.clear();
  g_local_ip = IPAddress("192.168.1.50");
  g_softap_ip = IPAddress("192.168.4.1");
  g_fs.clear();
  g_fs_begin_results.clear();
  g_fs_format_calls = 0;
  g_fs_rename_ok = true;
  g_fs_remove_ok = true;
  g_fs_open_w_fail = false;
  g_fs_write_fail = false;
  g_net = nullptr;
  g_net_log.clear();
  g_http_begin_ok = true;
  g_ssl_error = 0;
  g_trust_anchor_calls = g_insecure_calls = g_buffer_calls = 0;
  g_resp = WebResp();
  g_req = WebReq();
  g_update_begin_ok = g_update_write_ok = g_update_end_ok = true;
  g_update_err.clear();
  g_update_begin_calls = g_update_end_calls = g_update_write_calls = 0;
  g_update_begin_size = 0;
  g_update_running = false;
  g_tw_aborts = 0;
  g_dns_starts = g_dns_process = 0;
  g_fail_nothrow_alloc = false;
  g_gif = GifScript();
  web_route_reset();
  for (auto p = tcp_tw_pcbs; p;) {  // conexões em TIME_WAIT de um teste anterior
    auto next = p->next;
    delete p;
    p = next;
  }
  tcp_tw_pcbs = nullptr;
}
