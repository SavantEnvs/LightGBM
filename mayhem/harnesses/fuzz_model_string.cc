// Fuzzes the text model format: LGBM_BoosterLoadModelFromString (gbdt_model_text.cpp, Tree(const char*)),
// then prediction of all kinds, model re-serialization and JSON dump on whatever loaded.
#include "common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // The loader takes a NUL-terminated C string (c_api.h: model_str).
  std::string model(reinterpret_cast<const char*>(data), size);
  BoosterHandle booster = nullptr;
  int iters = 0;
  if (LGBM_BoosterLoadModelFromString(model.c_str(), &iters, &booster) != 0) return 0;

  int nf = 0;
  LGBM_BoosterGetNumFeature(booster, &nf);
  if (nf > 0 && nf <= 4096) {
    const int nrow = 2;
    std::vector<double> rows(static_cast<size_t>(nrow) * nf);
    for (size_t i = 0; i < rows.size(); ++i) rows[i] = (i % 2 == 0) ? static_cast<double>(i) * 0.5 : -1.0;
    for (int ptype = C_API_PREDICT_NORMAL; ptype <= C_API_PREDICT_CONTRIB; ++ptype) {
      int64_t need = 0;
      if (LGBM_BoosterCalcNumPredict(booster, nrow, ptype, 0, -1, &need) != 0) continue;
      if (need <= 0 || need > (1 << 20)) continue;
      std::vector<double> out(static_cast<size_t>(need));
      int64_t out_len = 0;
      LGBM_BoosterPredictForMat(booster, rows.data(), C_API_DTYPE_FLOAT64, nrow, nf, 1, ptype, 0, -1,
                                LGBM_FUZZ_BASE_PARAMS, &out_len, out.data());
    }
    std::vector<double> imp(nf);
    LGBM_BoosterFeatureImportance(booster, -1, C_API_FEATURE_IMPORTANCE_SPLIT, imp.data());
    LGBM_BoosterFeatureImportance(booster, -1, C_API_FEATURE_IMPORTANCE_GAIN, imp.data());
  }

  // Two-call protocol: ask for the length, then fetch.
  for (int dump = 0; dump < 2; ++dump) {
    int64_t len = 0;
    char probe[1];
    int rc = dump ? LGBM_BoosterDumpModel(booster, 0, -1, 0, 1, &len, probe)
                  : LGBM_BoosterSaveModelToString(booster, 0, -1, 0, 1, &len, probe);
    if (rc != 0 || len <= 0 || len > (64 << 20)) continue;
    std::vector<char> buf(static_cast<size_t>(len));
    if (dump) LGBM_BoosterDumpModel(booster, 0, -1, 0, len, &len, buf.data());
    else LGBM_BoosterSaveModelToString(booster, 0, -1, 0, len, &len, buf.data());
  }
  LGBM_BoosterFree(booster);
  return 0;
}
