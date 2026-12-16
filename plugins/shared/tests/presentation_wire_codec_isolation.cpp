// ==============================================================================
// Krate Demo Phase 3 (SC-011): the Presentation API wire codec header compiles with nothing but the standard library
// and the contract header.
// ==============================================================================
// Built as the OBJECT library presentation_wire_codec_isolation (plugins/shared/tests/CMakeLists.txt): one TU, one
// include directory (plugins/shared/src), never linked. An SDK, VSTGUI or JSON-library include in the header fails
// this compile.
// ==============================================================================

#include "presentation/presentation_wire_codec.h"   // the only include

// NOLINTNEXTLINE(misc-use-internal-linkage): compiled in an OBJECT library that is never linked; internal linkage would make it an unused function (-Wunused-function / C4505)
void presentationWireCodecIsolationProbe() {}
