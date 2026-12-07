// Fuzzes continued training from an untrusted model file through the `lightgbm` CLI's Application
// class: task=train input_model=<input> loads the model (Boosting::CreateBoosting ->
// LoadModelFromString), predicts init scores for the training data with it (Predictor), and, for the
// validation set, scores every loaded tree over the binned Dataset (GBDT::AddValidDataset ->
// ScoreUpdater::AddScore -> Tree::AddPredictionToScore, incl. linear and single-leaf trees), then
// trains one more iteration and saves to /dev/null.
//
// The training/validation data file is written once at start-up and only read afterwards.
#include "common.h"

#include <LightGBM/application.h>

#include <exception>

static std::string g_data;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
  // 64 rows, label + 5 features (the seed models were trained on 5 features).
  std::string tsv;
  for (int r = 0; r < 64; ++r) {
    tsv += std::to_string(r % 2);
    for (int c = 0; c < 5; ++c) tsv += "\t" + std::to_string(((r * (c + 3) + c * 7) % 17) - 4) + "." + std::to_string(r % 10);
    tsv += "\n";
  }
  g_data = WriteTempFile(reinterpret_cast<const uint8_t*>(tsv.data()), tsv.size(), "train");
  if (g_data.empty()) abort();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string model = WriteTempFile(data, size, "model");
  if (model.empty()) return 0;
  std::vector<std::string> args = {
      "lightgbm", "task=train", "data=" + g_data, "valid=" + g_data, "input_model=" + model,
      "num_iterations=1", "num_threads=1", "verbosity=-1", "deterministic=true", "output_model=/dev/null",
      "min_data_in_leaf=1", "min_data_in_bin=1", "metric=l2"};
  std::vector<char*> argv;
  for (auto& a : args) argv.push_back(&a[0]);
  try {
    // Errors are reported by Log::Fatal throwing, as in src/main.cpp.
    LightGBM::Application app(static_cast<int>(argv.size()), argv.data());
    app.Run();
  } catch (const std::exception&) {
  } catch (...) {
  }
  unlink(model.c_str());
  return 0;
}
