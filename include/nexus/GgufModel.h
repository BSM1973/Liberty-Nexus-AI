#pragma once
#include "nexus/LocalInference.h"
namespace nexus {
// Optional native llama.cpp adapter; built only with NEXUS_ENABLE_LLAMA.
std::unique_ptr<LocalModel> makeGgufModel();
}
