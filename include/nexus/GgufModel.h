#pragma once
#include "nexus/LocalInference.h"
#include <atomic>
#include <functional>
namespace nexus {
enum class ComputeMode { automatic, cpu };
bool gpuOffloadAvailable();
// Optional native llama.cpp adapter; built only with NEXUS_ENABLE_LLAMA.
std::unique_ptr<LocalModel> makeGgufModel(std::shared_ptr<std::atomic_bool> cancelled = {}, std::function<void(std::string_view)> progress = {}, ComputeMode mode = ComputeMode::automatic, int maxTokens = 256);
// Grammar-constrained score plan, using the same model cache and cancellation.
std::unique_ptr<LocalModel> makeGgufQualityModel(std::shared_ptr<std::atomic_bool> cancelled = {}, ComputeMode mode = ComputeMode::automatic);
std::unique_ptr<LocalModel> makeGgufMasterModel(std::shared_ptr<std::atomic_bool> cancelled = {}, ComputeMode mode = ComputeMode::automatic);
std::unique_ptr<LocalModel> makeGgufSpatialModel(std::shared_ptr<std::atomic_bool> cancelled = {}, ComputeMode mode = ComputeMode::automatic);
std::unique_ptr<LocalModel> makeGgufMixModel(std::shared_ptr<std::atomic_bool> cancelled = {}, ComputeMode mode = ComputeMode::automatic);
std::unique_ptr<LocalModel> makeGgufInstrumentModel(std::shared_ptr<std::atomic_bool> cancelled = {}, ComputeMode mode = ComputeMode::automatic);
std::unique_ptr<LocalModel> makeGgufToneModel(std::shared_ptr<std::atomic_bool> cancelled = {}, ComputeMode mode = ComputeMode::automatic);
std::unique_ptr<LocalModel> makeGgufGenerationModel(std::shared_ptr<std::atomic_bool> cancelled = {}, ComputeMode mode = ComputeMode::automatic);
}


