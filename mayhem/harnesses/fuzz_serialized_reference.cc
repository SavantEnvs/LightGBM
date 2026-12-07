// Fuzzes the serialized dataset schema read by LGBM_DatasetCreateFromSerializedReference
// (DatasetLoader::LoadFromSerializedReference), then streams a few rows into the result.
#include "common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size > INT32_MAX) return -1;
  const int64_t nrow = 4;
  DatasetHandle ds = nullptr;
  if (LGBM_DatasetCreateFromSerializedReference(data, static_cast<int32_t>(size), nrow, 1,
                                                LGBM_FUZZ_BASE_PARAMS, &ds) != 0)
    return 0;
  int nf = 0;
  if (LGBM_DatasetGetNumFeature(ds, &nf) == 0 && nf > 0 && nf <= 4096 &&
      LGBM_DatasetInitStreaming(ds, 0, 0, 0, 1, 1, -1) == 0) {
    std::vector<double> rows(static_cast<size_t>(nrow) * nf);
    for (size_t i = 0; i < rows.size(); ++i) rows[i] = static_cast<double>(i % 5) - 1.0;
    if (LGBM_DatasetPushRows(ds, rows.data(), C_API_DTYPE_FLOAT64, static_cast<int32_t>(nrow), nf, 0) == 0)
      LGBM_DatasetMarkFinished(ds);
  }
  LGBM_DatasetFree(ds);
  return 0;
}
