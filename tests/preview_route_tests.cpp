#include "app/preview_route.h"
#include <cmath>
#include <iostream>

int main() {
    using namespace locus::core;
    Chart chart;
    chart.bpm=120;
    chart.lengthBeats=16;
    chart.turns={{2,Heading::Up,1000},{4,Heading::Left,2000}};
    TimedRoute route;
    if (!route.Compile(chart,0.0)) return 1;
    std::vector<TimedRouteSpan> spans;
    const auto near=[](double a,double b){return std::abs(a-b)<1e-8;};
    // Preroll, the middle of a straight run, exact turn, after a turn,
    // a backward seek and the end of the route all use the same clipping.
    for (double seconds : {-0.25,0.4,1.0,1.4,2.1,0.4,route.EndSeconds()-0.1}) {
        locus::converter::PreparePreviewSpans(route,seconds,spans);
        const auto player=route.PositionAt(seconds);
        if (spans.empty() || !near(spans.front().fromSeconds,seconds) ||
            !near(spans.front().from.x,player.x) ||
            !near(spans.front().from.y,player.y)) {
            std::cerr<<"Preview does not begin at player at "<<seconds<<'\n';
            return 1;
        }
        for (const auto& span:spans) {
            if (span.fromSeconds<seconds || span.toSeconds<=span.fromSeconds ||
                span.toSeconds>seconds+2.75) {
                std::cerr<<"Preview includes a traversed or invalid span\n";
                return 1;
            }
        }
    }
    for (double seconds : {route.EndSeconds(),route.EndSeconds()+1.0}) {
        locus::converter::PreparePreviewSpans(route,seconds,spans);
        if (!spans.empty()) return 1;
    }
    return 0;
}
