#pragma once
#include "nexus/LocalInference.h"
#include <atomic>
#include <functional>
namespace nexus {
enum class ComputeMode { automatic, cpu };
bool gpuOffloadAvailable();
// Optional native llama.cpp adapter; built only with NEXUS_ENABLE_LLAMA.
std::unique_ptr<LocalModel> makeGgufModel(std::shared_ptr<std::atomic_bool> cancelled = {}, std::function<void(std::string_view)> progress = {}, ComputeMode mode = ComputeMode::automatic, int maxTokens = 256);
}
