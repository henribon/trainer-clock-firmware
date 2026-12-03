// LittleFS simulado: arquivos ficam em memória (g_fs), com a API que o firmware usa.
#pragma once
#include "Arduino.h"
#include "mock_state.h"
#include <vector>

struct FSInfo {
  size_t totalBytes = 0, usedBytes = 0, blockSize = 0, pageSize = 0, maxOpenFiles = 0, maxPathLength = 0;
};

class File : public Stream, public Print {
 public:
  File() {}
  explicit operator bool() const { return (bool)node_; }
  void close() { node_.reset(); }
  size_t size() const { return node_ ? node_->size() : 0; }
  size_t position() const { return pos_; }
  bool seek(size_t p) {
    if (!node_ || p > node_->size()) return false;
    pos_ = p;
    return true;
  }
  int available() override { return node_ && pos_ < node_->size() ? (int)(node_->size() - pos_) : 0; }
  int read() override {
    if (!node_ || pos_ >= node_->size()) return -1;
    return (*node_)[pos_++];
  }
  int peek() override { return node_ && pos_ < node_->size() ? (*node_)[pos_] : -1; }
  int read(uint8_t* buf, size_t n) {
    if (!node_) return 0;
    size_t k = 0;
    while (k < n && pos_ < node_->size()) buf[k++] = (*node_)[pos_++];
    return (int)k;
  }
  size_t write(const uint8_t* buf, size_t n) override {
    if (!node_ || !writable_ || g_fs_write_fail) return 0;
    if (pos_ + n > node_->size()) node_->resize(pos_ + n);
    memcpy(node_->data() + pos_, buf, n);
    pos_ += n;
    return n;
  }

 public:
  using Print::write;

 private:
  friend class LittleFSClass;
  std::shared_ptr<FsData> node_;
  size_t pos_ = 0;
  bool writable_ = false;
};

class Dir {
 public:
  bool next() {
    if (i_ >= names_.size()) return false;
    cur_ = names_[i_++];
    return true;
  }
  String fileName() const { return String(cur_.c_str()); }
  std::vector<std::string> names_;

 private:
  size_t i_ = 0;
  std::string cur_;
};

class LittleFSClass {
 public:
  bool begin() {
    if (g_fs_begin_results.empty()) return true;
    bool r = g_fs_begin_results.front();
    g_fs_begin_results.erase(g_fs_begin_results.begin());
    return r;
  }
  bool format() { g_fs.clear(); g_fs_format_calls++; return true; }
  bool exists(const char* p) const { return g_fs.count(p) > 0; }
  bool exists(const String& p) const { return exists(p.c_str()); }
  bool remove(const char* p) { return g_fs_remove_ok && g_fs.erase(p) > 0; }
  bool remove(const String& p) { return remove(p.c_str()); }
  bool rename(const char* from, const char* to) {
    auto it = g_fs.find(from);
    if (!g_fs_rename_ok || it == g_fs.end()) return false;
    g_fs[to] = it->second;
    g_fs.erase(it);
    return true;
  }
  bool rename(const char* from, const String& to) { return rename(from, to.c_str()); }
  File open(const char* path, const char* mode) {
    File f;
    if (mode[0] == 'w') {
      if (g_fs_open_w_fail) return f;
      g_fs[path] = std::make_shared<FsData>();
      f.node_ = g_fs[path];
      f.writable_ = true;
    } else {
      auto it = g_fs.find(path);
      if (it == g_fs.end()) return f;
      f.node_ = it->second;
    }
    return f;
  }
  File open(const String& path, const char* mode) { return open(path.c_str(), mode); }
  Dir openDir(const char* path) {
    Dir d;
    std::string prefix = std::string(path) + "/";
    for (auto& kv : g_fs) {
      if (kv.first.compare(0, prefix.size(), prefix) != 0) continue;
      std::string rest = kv.first.substr(prefix.size());
      if (rest.find('/') == std::string::npos) d.names_.push_back(rest);
    }
    return d;
  }
  bool info(FSInfo& i) {
    i.totalBytes = 4 * 1024 * 1024;
    i.usedBytes = 0;
    for (auto& kv : g_fs) i.usedBytes += kv.second->size();
    return true;
  }
};
extern LittleFSClass LittleFS;
