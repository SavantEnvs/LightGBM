// Fuzzes prediction-time data files: LGBM_BoosterPredictForFile with a fixed model trained once at
// start-up on a tiny in-memory dataset (Predictor, Parser::CreateParser, TextReader, per-line parsing).
// byte0 picks has_header, byte1 the predict type; the rest is the data file. The model is read-only
// across inputs (prediction does not change it).
#include "common.h"
#include "tiny_data.h"

static BoosterHandle g_booster = nullptr;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
  TinyData tiny;
  DatasetHandle ds = nullptr;
  const char* p = LGBM_FUZZ_BASE_PARAMS " objective=binary min_data_in_leaf=1 min_data_in_bin=1 num_leaves=7";
  if (LGBM_DatasetCreateFromMat(tiny.x.data(), C_API_DTYPE_FLOAT64, TinyData::kRows, TinyData::kCols, 1, p, nullptr, &ds) != 0) abort();
  if (LGBM_DatasetSetField(ds, "label", tiny.y.data(), TinyData::kRows, C_API_DTYPE_FLOAT32) != 0) abort();
  if (LGBM_BoosterCreate(ds, p, &g_booster) != 0) abort();
  int finished = 0;
  for (int i = 0; i < 3; ++i) LGBM_BoosterUpdateOneIter(g_booster, &finished);
  // The booster keeps a pointer to its training data; keep ds alive for the process lifetime.
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 2) return -1;
  int has_header = data[0] & 1;
  int ptype = data[1] % 4;
  std::string in = WriteTempFile(data + 2, size - 2, "pred");
  if (in.empty()) return 0;
  LGBM_BoosterPredictForFile(g_booster, in.c_str(), has_header, ptype, 0, -1, LGBM_FUZZ_BASE_PARAMS, "/dev/null");
  RemoveTempFile(in);
  return 0;
}
