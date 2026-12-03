// Servidor web simulado: as rotas registradas valem para os pedidos feitos por web_request() (mock_state.h).
#pragma once
#include "Arduino.h"
#include "mock_state.h"
#include "LittleFS.h"
#include <functional>

enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_HEAD, HTTP_POST, HTTP_PUT, HTTP_PATCH, HTTP_DELETE, HTTP_OPTIONS };
enum HTTPAuthMethod { BASIC_AUTH, DIGEST_AUTH };
enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
struct HTTPUpload {
  HTTPUploadStatus status = UPLOAD_FILE_START;
  uint8_t* buf = nullptr;
  size_t currentSize = 0;
  String filename;
};

// Rotas: quem chama on()/onNotFound() define o que web_dispatch() executa (ver mock_impl.cpp).
void web_route_add(const std::string& uri, int method, std::function<void()> fn, std::function<void()> ufn);
void web_route_not_found(std::function<void()> fn);
bool web_dispatch();

class ESP8266WebServer {
 public:
  using THandlerFunction = std::function<void(void)>;
  explicit ESP8266WebServer(int) {}
  void on(const String& uri, HTTPMethod method, THandlerFunction fn, THandlerFunction ufn = THandlerFunction()) {
    web_route_add(uri.c_str(), method, fn, ufn);
  }
  void onNotFound(THandlerFunction fn) { web_route_not_found(fn); }
  void begin() {}
  void handleClient() { web_dispatch(); }
  void collectHeaders(const char*) {}
  bool authenticate(const char* u, const char* p) { return g_req.headers["Authorization"] == std::string(u) + ":" + p; }
  void requestAuthentication(HTTPAuthMethod, const char*) {
    g_resp.auth_requested = true;
    send(401, "text/plain", "auth");
  }
  bool hasArg(const String& n) const { return g_req.args.count(n.c_str()) > 0; }
  String arg(const String& n) const {
    auto it = g_req.args.find(n.c_str());
    return it == g_req.args.end() ? String() : String(it->second.c_str());
  }
  bool hasHeader(const String& n) const { return g_req.headers.count(n.c_str()) > 0; }
  String header(const String& n) const {
    auto it = g_req.headers.find(n.c_str());
    return it == g_req.headers.end() ? String() : String(it->second.c_str());
  }
  String hostHeader() const { return String(g_req.host.c_str()); }
  HTTPMethod method() const { return (HTTPMethod)g_req.method; }
  String uri() const { return String(g_req.uri.c_str()); }
  HTTPUpload& upload() {
    static HTTPUpload u;
    return u;
  }
  void send(int code, const String& type, const String& body) {
    g_resp.sent = true;
    g_resp.code = code;
    g_resp.type = type.c_str();
    g_resp.body = body.c_str();
  }
  void send(int code) { send(code, String("text/plain"), String()); }
  void send_P(int code, PGM_P type, PGM_P content) { send(code, String(type), String(content)); }
  void send_P(int code, PGM_P type, PGM_P content, size_t len) {
    send(code, String(type), String());
    g_resp.body.assign(content, len);  // binário (gzip): sem cortar no byte zero
  }
  void sendHeader(const String& name, const String& value, bool = false) {
    g_resp.headers.push_back(std::make_pair(std::string(name.c_str()), std::string(value.c_str())));
  }
  void sendContent(const String& s) { g_resp.body += s.c_str(); }
  void sendContent(const char* s) { g_resp.body += s; }
  void sendContent_P(PGM_P s) { g_resp.body += s; }
  void chunkedResponseModeStart(int code, const char* type) {
    g_resp.code = code;
    g_resp.type = type;
    g_resp.chunked = true;
  }
  void chunkedResponseFinalize() { g_resp.sent = true; }
  void streamFile(File& f, const String&) {
    g_resp.streamed = true;
    g_resp.sent = true;
    g_resp.code = 200;
    uint8_t buf[256];
    int k;
    while ((k = f.read(buf, sizeof(buf))) > 0) g_resp.body.append((const char*)buf, (size_t)k);
  }
};
