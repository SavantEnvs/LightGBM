// Fuzzes the LightGBM binary dataset format (DatasetLoader::LoadFromBinFile, Metadata::LoadFromMemory,
// BinMapper / FeatureGroup / Dense+Sparse bin deserialization), reached through
// LGBM_DatasetCreateFromFile, which detects it by its leading binary-file token.
#include "common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string path = WriteTempFile(data, size, "bin");
  if (path.empty()) return 0;
  DatasetHandle ds = nullptr;
  if (LGBM_DatasetCreateFromFile(path.c_str(), LGBM_FUZZ_BASE_PARAMS, nullptr, &ds) == 0) {
    int n = 0, f = 0;
    LGBM_DatasetGetNumData(ds, &n);
    LGBM_DatasetGetNumFeature(ds, &f);
    if (n > 0) {
      std::vector<int32_t> idx;
      for (int i = 0; i < n && i < 8; i += 2) idx.push_back(i);
      DatasetHandle sub = nullptr;
      if (LGBM_DatasetGetSubset(ds, idx.data(), static_cast<int32_t>(idx.size()), LGBM_FUZZ_BASE_PARAMS, &sub) == 0)
        LGBM_DatasetFree(sub);
      LGBM_DatasetDumpText(ds, "/dev/null");
    }
    LGBM_DatasetFree(ds);
  }
  RemoveTempFile(path);
  return 0;
}
