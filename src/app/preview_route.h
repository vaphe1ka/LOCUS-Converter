#pragma once

#include "core/timed_route.h"

namespace locus::converter {

// Render only the untraversed route. TimedRoute clips the first span at
// the exact player position, including inside a run or during preroll.
inline void PreparePreviewSpans(const core::TimedRoute& route,double seconds,
                                std::vector<core::TimedRouteSpan>& spans) {
    route.Window(seconds,seconds+2.75,spans);
}

} // namespace locus::converter
