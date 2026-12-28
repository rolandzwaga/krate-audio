// Krate Demo host tests: the global allocation-operator replacements (specs/krate-demo-phase5 plan §7.1 "Executable
// rules"; FR-125; tasks.md T003 item 3). This is the ONLY translation unit of krate_demo_host_tests that includes
// allocation_operator_overrides.h (dsp/CLAUDE.md:230): without it every AllocationDetector count of the allocation
// case (alloc_test.cpp) reads 0 and its positive control cannot see the seeded new. Include it nowhere else.

#include <allocation_operator_overrides.h>
