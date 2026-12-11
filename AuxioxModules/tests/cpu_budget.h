// cpu_budget.h: the module tests' CPU-time checks are budgets measured on a maintainer's computer.
// Shared build machines (the release pipeline's) are slower and noisy, so there, with the environment
// variable AUXIOX_CPU_ADVISORY set, a missed budget is printed as a note instead of failing the test.
// Everywhere else the budgets are enforced as written.
#pragma once

#include <cstdio>
#include <cstdlib>

inline bool cpuBudget(bool withinBudget)
{
    static const bool advisory = std::getenv("AUXIOX_CPU_ADVISORY") != nullptr;
    if (!withinBudget && advisory)
        std::printf("NOTE  the next CPU check missed its budget on this machine; advisory here (AUXIOX_CPU_ADVISORY)\n");
    return withinBudget || advisory;
}
