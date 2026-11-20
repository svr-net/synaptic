// operators/gpu.hpp -- the reasoning walk's steps on this process's GPU: every micro program a step wakes turned in one
// dispatch of compute's fused kernel (compute/qpu.hpp, Device::turns), where synaptic is built with compute's GPU
// (CMake: SYNAPTIC_QPU=ON) and the process has one (compute::qpu::shared(): a hardware GPU; QPU=any: a software one
// too; QPU=off: none). Elsewhere, and where a dispatch fails, each turn is the CPU's. The cap tests stay on the CPU, in
// doubles: the GPU only turns.
#pragma once

#include "operator.hpp"

#if defined(COMPUTE_QPU)
#include <cstdio>
#include "qpu.hpp"
static_assert(operators::kTurnFloats == compute::qpu::kernels::kTurnFloats, "a record as compute's kernel reads it");
#endif

namespace operators {

// The walk's device: this process's GPU where it has one (once), else none. What it is called, or empty.
inline std::string useGpu() {
#if defined(COMPUTE_QPU)
  compute::qpu::Device* d = compute::qpu::shared();
  if (!d) return {};
  turner() = [d](const std::vector<float>& records, const std::vector<std::uint32_t>& items, std::vector<float>& du) {
    du.resize(items.size() * 2);   // 4 floats an item, 2 words an item
    try {
      d->turns(records.data(), records.size() / kTurnFloats, items.data(), items.size() / 2, du.data());
      return true;
    } catch (const std::exception& e) {
      std::fprintf(stderr, "gpu: %s -- the walk's turns on the CPU\n", e.what());
      return false;
    }
  };
  return d->name();
#else
  return {};
#endif
}

}  // namespace operators
