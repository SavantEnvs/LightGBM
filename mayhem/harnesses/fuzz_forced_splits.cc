// Fuzzes the forced-splits JSON (json11 parser, GBDT forced_splits_json_, SerialTreeLearner::ForceSplits)
// by training two iterations on a fixed tiny dataset with forcedsplits_filename pointing at the input.
#include "common.h"
#include "tiny_data.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  static const TinyData tiny;
  std::string path = WriteTempFile(data, size, "forced");
  if (path.empty()) return 0;
  std::string params = std::string(LGBM_FUZZ_BASE_PARAMS " objective=binary min_data_in_leaf=1 min_data_in_bin=1 num_leaves=15 forcedsplits_filename=") + path;
  DatasetHandle ds = nullptr;
  if (LGBM_DatasetCreateFromMat(tiny.x.data(), C_API_DTYPE_FLOAT64, TinyData::kRows, TinyData::kCols, 1,
                                LGBM_FUZZ_BASE_PARAMS " min_data_in_bin=1", nullptr, &ds) == 0) {
    if (LGBM_DatasetSetField(ds, "label", tiny.y.data(), TinyData::kRows, C_API_DTYPE_FLOAT32) == 0) {
      BoosterHandle b = nullptr;
      if (LGBM_BoosterCreate(ds, params.c_str(), &b) == 0) {
        int finished = 0;
        for (int it = 0; it < 2 && !finished; ++it)
          if (LGBM_BoosterUpdateOneIter(b, &finished) != 0) break;
        LGBM_BoosterFree(b);
      }
    }
    LGBM_DatasetFree(ds);
  }
  unlink(path.c_str());
  return 0;
}
