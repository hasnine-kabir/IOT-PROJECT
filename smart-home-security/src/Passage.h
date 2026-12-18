#pragma once
#include "Types.h"
// Direction detection with TWO IR obstacle sensors mounted one behind the other along the walking path:
//   OUTSIDE sensor first, then INSIDE sensor  => ENTRY
//   INSIDE  sensor first, then OUTSIDE sensor => EXIT
namespace Passage {
enum class Dir : uint8_t { NONE, ENTRY, EXIT };
Dir poll();     // call every loop; returns ENTRY/EXIT once per completed pass
}
