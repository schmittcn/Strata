// src/qwen35/q36_main.cpp - strata-q36: the Qwen3.6 engine path on its own (the same entry point `strata` switches
// to for a qwen35moe model).
#include "strata/qwen35/engine.hpp"
#if defined(STRATA_USE_HIP) && defined(__linux__)
#include <cstdlib>
#include <sys/prctl.h>
#endif

int main(int argc, char** argv) {
#if defined(STRATA_USE_HIP) && defined(__linux__)
    // the kernel building huge pages under ROCm's pinned host memory makes the amdgpu driver stop the queues (0.6-5 s while loading)
    if (!std::getenv("STRATA_Q36_THP")) (void)prctl(PR_SET_THP_DISABLE, 1, 0, 0, 0);
#endif
    return strata::qwen35::run(argc, argv);
}
