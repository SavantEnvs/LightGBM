// Fuzzes the parameter-string surface: Config::Str2Map/KV2Map, alias transform, Config::Set and
// GetMembersFromString for every parameter, CheckParamConflict, constraint/list parsers, objective and
// metric factories — via LGBM_DatasetCreateFromMat, LGBM_BoosterCreate, one training iteration,
// LGBM_BoosterResetParameter and LGBM_DatasetUpdateParamChecking on a fixed tiny dataset.
//
// Parameters that open files, sockets or threads, or change logging, are dropped: they reach the
// file system / network rather than the parser and would make results depend on host state. The
// input is tokenized exactly as Config::Str2Map does (split on " \t\n\r", then '=', trim, strip
// quotes), and the kept pairs are re-emitted, so a dropped key cannot be smuggled back in.
#include "common.h"
#include "tiny_data.h"

#include <algorithm>
#include <cctype>

static std::string Trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \f\n\r\t\v"), e = s.find_last_not_of(" \f\n\r\t\v");
  return b == std::string::npos ? "" : s.substr(b, e - b + 1);
}
static std::string Unquote(std::string s) {
  s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return c == '\'' || c == '"'; }), s.end());
  return s;
}

static std::string Sanitize(const std::string& in) {
  static const char* const kBanned[] = {"file", "machine", "model", "port", "device", "thread", "output",
                                        "dir", "path", "verbos", "gpu", "cuda", "socket", "listen", "time_out",
                                        "platform", "snapshot", "save", "header", "column",
                                        "pred", "result", "convert"};
  // Aliases (config_auto.cpp) of file/network/task parameters that the substrings above miss.
  static const char* const kBannedExact[] = {"fs", "forced_splits", "mlist", "workers", "nodes", "train",
                                             "test", "data", "valid", "task", "task_type"};
  std::string out;
  size_t i = 0;
  while (i < in.size()) {
    size_t j = in.find_first_of(" \t\n\r", i);
    if (j == std::string::npos) j = in.size();
    std::string tok = Trim(in.substr(i, j - i));
    i = j + 1;
    size_t eq = tok.find('=');
    if (eq == std::string::npos || tok.find('=', eq + 1) != std::string::npos) continue;
    std::string key = Unquote(Trim(tok.substr(0, eq)));
    std::string val = Unquote(Trim(tok.substr(eq + 1)));
    if (key.empty() || val.empty()) continue;
    std::string lower = key;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
    bool ok = std::all_of(lower.begin(), lower.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
    for (const char* b : kBanned) ok = ok && lower.find(b) == std::string::npos;
    for (const char* b : kBannedExact) ok = ok && lower != b;
    if (!ok) continue;
    out += lower + "=" + val + " ";
  }
  return out;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  static const TinyData tiny;
  std::string fuzzed = Sanitize(std::string(reinterpret_cast<const char*>(data), size));
  // Fuzzed pairs first: Str2Map keeps the first value of a repeated key, so the trailing base params are
  // defaults; the safety keys (threads, verbosity) cannot be overridden because Sanitize removed them.
  std::string params = fuzzed + LGBM_FUZZ_BASE_PARAMS " min_data_in_leaf=1 min_data_in_bin=1";

  LGBM_DatasetUpdateParamChecking(LGBM_FUZZ_BASE_PARAMS " max_bin=255", params.c_str());

  DatasetHandle ds = nullptr;
  if (LGBM_DatasetCreateFromMat(tiny.x.data(), C_API_DTYPE_FLOAT64, TinyData::kRows, TinyData::kCols, 1,
                                params.c_str(), nullptr, &ds) != 0)
    return 0;
  if (LGBM_DatasetSetField(ds, "label", tiny.y.data(), TinyData::kRows, C_API_DTYPE_FLOAT32) == 0) {
    BoosterHandle b = nullptr;
    if (LGBM_BoosterCreate(ds, params.c_str(), &b) == 0) {
      int finished = 0;
      if (LGBM_BoosterUpdateOneIter(b, &finished) == 0) {
        LGBM_BoosterResetParameter(b, params.c_str());
        LGBM_BoosterUpdateOneIter(b, &finished);
      }
      LGBM_BoosterFree(b);
    }
  }
  LGBM_DatasetFree(ds);
  return 0;
}
