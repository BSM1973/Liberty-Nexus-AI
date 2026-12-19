#include "nexus/LocalInference.h"
#include <cassert>
#include <stdexcept>
int main() {
    using namespace nexus;
    auto backend = std::make_shared<LocalInference>(nullptr);
    assert(!backend->available());
    bool rejected = false;
    try { backend->load("missing-model"); } catch (const std::exception&) { rejected = true; }
    assert(rejected);
    auto result = submitLocal(backend, {"Compose", {"composer"}}).get();
    assert(result.status == TaskStatus::unavailable);
    assert(!backend->available());
}
