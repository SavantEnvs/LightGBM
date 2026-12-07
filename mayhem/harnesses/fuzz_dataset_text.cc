// Fuzzes text training data (CSV / TSV / LibSVM) loaded by LGBM_DatasetCreateFromFile: parser.cpp
// format detection, DatasetLoader::LoadFromFile, sampling, BinMapper::FindBin, Dataset::Construct.
// The first byte picks a loader parameter set; the rest is the file.
#include "common.h"

static const char* const kParams[] = {
    "",
    "header=true",
    "max_bin=7 min_data_in_bin=1",
    "categorical_feature=0,1,2 min_data_in_bin=1",
    "zero_as_missing=true use_missing=true",
    "two_round=true",
    "header=true label_column=name:y",
    "max_bin=3 min_data_in_bin=1 enable_bundle=false",
    "use_missing=false feature_pre_filter=false",
    "header=true ignore_column=0 weight_column=1",
    "linear_tree=true min_data_in_bin=1",
    "max_bin_by_feature=2,3,4 min_data_in_bin=1",
};

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) return -1;
  std::string params = std::string(LGBM_FUZZ_BASE_PARAMS " ") + kParams[data[0] % (sizeof(kParams) / sizeof(kParams[0]))];
  std::string path = WriteTempFile(data + 1, size - 1, "data");
  if (path.empty()) return 0;
  DatasetHandle ds = nullptr;
  if (LGBM_DatasetCreateFromFile(path.c_str(), params.c_str(), nullptr, &ds) == 0) {
    int n = 0, f = 0;
    LGBM_DatasetGetNumData(ds, &n);
    LGBM_DatasetGetNumFeature(ds, &f);
    LGBM_DatasetFree(ds);
  }
  RemoveTempFile(path);
  return 0;
}
