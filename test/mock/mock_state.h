// Estado simulado do ESP8266 para os testes: relógio, memória, Wi-Fi, sistema de arquivos,
// rede, painel web e GIF. Os testes mexem nestas variáveis; reset() volta tudo ao padrão.
#pragma once
#include "Arduino.h"
#include <functional>
#include <map>
#include <memory>
#include <vector>

// ----- relógio -----
extern uint32_t g_millis;   // millis()
extern time_t g_epoch;      // time(nullptr); 0 = hora não sincronizada (vira 1970)

// ----- memória e chip -----
extern uint32_t g_free_heap, g_max_block, g_heap_frag, g_free_sketch;
extern std::vector<uint32_t> g_random_queue;  // ESP.random() devolve estes valores primeiro
extern bool g_rtc_read_ok;                    // ESP.rtcUserMemoryRead/Write devolvem falso se 0
extern uint8_t g_rtc[512];                    // RTC de usuário (blocos de 4 bytes)
extern std::vector<uint32_t> g_rtc_write_blocks;  // bloco inicial de cada escrita (para conferir os blocos 0..31)
extern bool g_rst_present;                    // getResetInfoPtr() devolve ponteiro?
extern uint32_t g_rst_reason, g_rst_exccause, g_rst_epc1;
extern bool g_restarted;                      // ESP.restart() foi chamado
extern int g_restart_count;

// ----- Wi-Fi -----
extern int g_wifi_status;        // wl_status_t
extern int g_wifi_reconnects;
extern std::string g_softap_ssid, g_softap_pass;
extern int g_softap_starts;
extern std::string g_wifi_hostname;
extern std::string g_wifi_ssid_begun;
extern IPAddress g_local_ip, g_softap_ip;

// ----- sistema de arquivos (LittleFS) -----
using FsData = std::vector<uint8_t>;
extern std::map<std::string, std::shared_ptr<FsData>> g_fs;
extern std::vector<bool> g_fs_begin_results;  // próximos resultados de LittleFS.begin(); vazio = sucesso
extern int g_fs_format_calls;
extern bool g_fs_rename_ok;
extern bool g_fs_remove_ok;
extern bool g_fs_open_w_fail;  // LittleFS.open(caminho, "w") devolve falso
extern bool g_fs_write_fail;   // File.write() não grava (disco cheio)

// ----- rede (HTTPS/HTTP do ESP8266) -----
struct NetResp {
  int code = -1;          // código HTTP; negativo = erro de conexão
  std::string body;       // corpo da resposta
  int ssl_error = 0;      // erro TLS (getLastSSLError)
};
using NetHandler = std::function<NetResp(const std::string& method, const std::string& url, const std::string& body)>;
extern NetHandler g_net;                // sem handler: código -1
extern std::vector<std::string> g_net_log;  // "MÉTODO url" de cada chamada
extern bool g_http_begin_ok;            // HTTPClient::begin devolve falso se 0
extern int g_ssl_error;
extern int g_trust_anchor_calls;
extern int g_insecure_calls;
extern int g_buffer_calls;

// ----- painel web (ESP8266WebServer) -----
struct WebResp {
  bool sent = false;               // send(...) ou chunkedResponseFinalize()
  int code = 0;
  std::string type;
  std::string body;               // conteúdo enviado (inclusive em pedaços)
  std::vector<std::pair<std::string, std::string>> headers;
  bool auth_requested = false;
  bool streamed = false;          // streamFile
  bool chunked = false;
};
extern WebResp g_resp;

struct WebReq {
  bool pending = false;
  int method = 0;                 // HTTPMethod
  std::string uri, host;
  std::map<std::string, std::string> args;
  std::map<std::string, std::string> headers;  // nomes como chegam (X-Relogio, Authorization, ...)
  struct Chunk { int status; std::string data; };  // status: 0 início, 1 pedaço, 2 fim, 3 abortado
  std::vector<Chunk> upload;
};
extern WebReq g_req;

// ----- Updater (atualização pelo Wi-Fi) -----
extern bool g_update_begin_ok, g_update_write_ok, g_update_end_ok;
extern std::string g_update_err;
extern int g_update_begin_calls, g_update_end_calls, g_update_write_calls;
extern size_t g_update_begin_size;
extern bool g_update_running;

// ----- lwip: conexões em TIME_WAIT -----
extern int g_tw_aborts;

// ----- DNS do modo AP -----
extern int g_dns_starts, g_dns_process;

// ----- alocação nothrow (new (std::nothrow)) -----
extern bool g_fail_nothrow_alloc;

// ----- AnimatedGIF -----
struct GifDraw {  // um trecho de linha que a biblioteca "desenha"
  int x, y, w;                    // x do trecho, linha, largura
  bool transparent;               // usa transparência?
  uint8_t t_index;                // índice transparente
  std::vector<uint8_t> pixels;    // índices de paleta (tamanho w)
};
struct GifScript {
  bool open_ok = true;                 // open() dá certo?
  bool open_fails_on_missing = true;   // open() falha se o arquivo não existe no FS
  int canvas_w = 64, canvas_h = 64;
  int frame_result = 1;                // playFrame: 1 = quadro, 0 = fim, -1 = erro
  int frame_delay = 40;                // iDelayMS devolvido
  std::vector<GifDraw> draws;          // desenhados em cada playFrame
  std::vector<int> frame_reads;        // tamanhos pedidos ao pRead em cada playFrame (-1 = pular)
  bool seek_on_frame = false;
  int opens = 0, closes = 0, resets = 0, frames = 0;
  std::string last_path;
  int32_t open_size = 0;               // tamanho reportado pelo pOpen
  uint32_t heap_on_close = 0;          // 0 = memória não muda; senão, a memória livre depois de fechar o GIF
};
extern GifScript g_gif;

// Zera todo o estado simulado (chamado no setUp de cada teste).
void mock_reset();
// Caminho de arquivo como o LittleFS guarda (chave de g_fs).
std::string fs_key(const char* path);
// Escreve um arquivo direto no FS simulado (para preparar cenários).
void fs_put(const std::string& path, const std::string& data);
void fs_put_bytes(const std::string& path, const std::vector<uint8_t>& data);
bool fs_has(const std::string& path);
std::string fs_get(const std::string& path);
// Simula um pedido HTTP ao painel e roda o handler registrado (ou o de "não encontrado").
// Authorization: o teste manda "usuário:senha"; a senha do painel confere se for igual.
void web_request(int method, const std::string& uri, const std::map<std::string, std::string>& args = {},
                 const std::map<std::string, std::string>& headers = {},
                 const std::vector<WebReq::Chunk>& upload = {}, const std::string& host = "192.168.1.50");
// Apaga as rotas registradas (ESP8266WebServer::on).
void web_route_reset();
// Relógio simulado de "agora" (epoch) usado como padrão pelos testes.
extern const time_t kDefaultEpoch;
