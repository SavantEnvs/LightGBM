// Shared helpers for the LightGBM fuzz harnesses (C API only).
#pragma once
#include <LightGBM/c_api.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

// Every call runs single-threaded and quiet so each input's result depends only on that input.
#define LGBM_FUZZ_BASE_PARAMS "num_threads=1 verbosity=-1 deterministic=true"

// Writes data to a fresh mkstemp file under $TMPDIR (fallback /tmp) and returns its path, or "".
static inline std::string WriteTempFile(const uint8_t* data, size_t size, const char* tag) {
  const char* dir = getenv("TMPDIR");
  if (dir == nullptr || *dir == '\0') dir = "/tmp";
  std::string path = std::string(dir) + "/lgbm_" + tag + "_XXXXXX";
  std::vector<char> buf(path.begin(), path.end());
  buf.push_back('\0');
  int fd = mkstemp(buf.data());
  if (fd < 0) return "";
  size_t off = 0;
  while (off < size) {
    ssize_t n = write(fd, data + off, size - off);
    if (n <= 0) { close(fd); unlink(buf.data()); return ""; }
    off += static_cast<size_t>(n);
  }
  close(fd);
  return std::string(buf.data());
}

// LightGBM auto-loads side files next to a data file (<file>.weight/.query/.init/.position/.bin);
// remove the file and anything a run may have created beside it.
static inline void RemoveTempFile(const std::string& path) {
  if (path.empty()) return;
  unlink(path.c_str());
  for (const char* ext : {".weight", ".query", ".init", ".position", ".bin"}) {
    unlink((path + ext).c_str());
  }
}
