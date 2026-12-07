// Fuzzes training end to end on fuzzed numbers: LGBM_DatasetCreateFromMat (BinMapper::FindBin on
// NaN/inf/duplicate values), LGBM_BoosterCreate with an objective/boosting/linear_tree choice,
// a few LGBM_BoosterUpdateOneIter (tree learners, histograms, linear trees, score updates), then
// prediction and model text round-trip.
// Layout: byte0 nrow-1 (<=64), byte1 ncol-1 (<=8), byte2 objective, byte3 boosting/options, then one
// byte per row for the label ((b % 8) / 2: 0, 0.5, ... 3.5, so class labels and their invalid
// neighbours both occur), then nrow*ncol float64 features (raw bits: NaN, inf, denormals, duplicates),
// zero padded if short. Labels stay finite on purpose: the fuzzed doubles target binning and training.
#include "common.h"

#include <cmath>

static const char* const kObjective[] = {
    "objective=regression", "objective=binary", "objective=multiclass num_class=3",
    "objective=huber", "objective=poisson", "objective=quantile alpha=0.3",
    "objective=tweedie", "objective=regression_l1", "objective=cross_entropy", "objective=gamma",
};
static const char* const kBoost[] = {
    "boosting=gbdt", "boosting=gbdt linear_tree=true", "boosting=dart drop_rate=0.5",
    "boosting=rf bagging_freq=1 bagging_fraction=0.5", "data_sample_strategy=goss",
    "boosting=gbdt max_bin=3", "boosting=gbdt extra_trees=true", "boosting=gbdt linear_tree=true max_bin=4",
};

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 4) return -1;
  const int nrow = (data[0] % 64) + 1;
  const int ncol = (data[1] % 8) + 1;
  const char* obj = kObjective[data[2] % (sizeof(kObjective) / sizeof(kObjective[0]))];
  const char* boost = kBoost[data[3] % (sizeof(kBoost) / sizeof(kBoost[0]))];
  const uint8_t* p = data + 4;
  size_t left = size - 4;
  auto next = [&]() {
    double v = 0;
    if (left >= sizeof(double)) { memcpy(&v, p, sizeof(double)); p += sizeof(double); left -= sizeof(double); }
    else if (left > 0) { v = static_cast<double>(*p); ++p; --left; }
    return v;
  };
  std::vector<float> y(nrow);
  for (auto& v : y) {
    uint8_t b = 0;
    if (left > 0) { b = *p; ++p; --left; }
    v = static_cast<float>(b % 8) / 2.0f;
  }
  std::vector<double> x(static_cast<size_t>(nrow) * ncol);
  for (auto& v : x) v = next();

  std::string params = std::string(LGBM_FUZZ_BASE_PARAMS " min_data_in_leaf=1 min_data_in_bin=1 num_leaves=7 ") +
                       obj + " " + boost;
  DatasetHandle ds = nullptr;
  if (LGBM_DatasetCreateFromMat(x.data(), C_API_DTYPE_FLOAT64, nrow, ncol, 1, params.c_str(), nullptr, &ds) != 0)
    return 0;
  if (LGBM_DatasetSetField(ds, "label", y.data(), nrow, C_API_DTYPE_FLOAT32) == 0) {
    BoosterHandle b = nullptr;
    if (LGBM_BoosterCreate(ds, params.c_str(), &b) == 0) {
      int finished = 0;
      for (int it = 0; it < 3 && !finished; ++it) {
        if (LGBM_BoosterUpdateOneIter(b, &finished) != 0) break;
      }
      int64_t need = 0;
      if (LGBM_BoosterCalcNumPredict(b, nrow, C_API_PREDICT_NORMAL, 0, -1, &need) == 0 && need > 0 && need < (1 << 20)) {
        std::vector<double> out(need);
        int64_t out_len = 0;
        LGBM_BoosterPredictForMat(b, x.data(), C_API_DTYPE_FLOAT64, nrow, ncol, 1, C_API_PREDICT_NORMAL, 0, -1,
                                  LGBM_FUZZ_BASE_PARAMS, &out_len, out.data());
      }
      int64_t len = 0;
      char probe[1];
      if (LGBM_BoosterSaveModelToString(b, 0, -1, 0, 1, &len, probe) == 0 && len > 0 && len < (64 << 20)) {
        std::vector<char> buf(len);
        if (LGBM_BoosterSaveModelToString(b, 0, -1, 0, len, &len, buf.data()) == 0) {
          BoosterHandle b2 = nullptr;
          int iters = 0;
          if (LGBM_BoosterLoadModelFromString(buf.data(), &iters, &b2) == 0) LGBM_BoosterFree(b2);
        }
      }
      LGBM_BoosterFree(b);
    }
  }
  LGBM_DatasetFree(ds);
  return 0;
}
