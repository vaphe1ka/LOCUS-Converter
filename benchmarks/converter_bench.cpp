#include "core/osu_taiko.h"
#include <chrono>
#include <iostream>

int main() {
    using namespace locus::core;
    std::string source="osu file format v14\n[General]\nMode:1\n[Metadata]\nVersion:Benchmark\n"
        "[TimingPoints]\n0,400,4,0,0,100,1,0\n[HitObjects]\n";
    for (int i=0;i<4096;++i)
        source+="0,0,"+std::to_string(600+100*i)+",1,"+std::to_string(i%4==0?4:(i%4==2?8:0))+"\n";
    TaikoBeatmap map;
    LoadedChart chart;
    std::string error;
    if (!ParseOsuTaiko(source,map,error)) { std::cerr<<error<<'\n'; return 1; }
    const auto start=std::chrono::steady_clock::now();
    if (!ConvertOsuTaiko(map,{},chart,error)) { std::cerr<<error<<'\n'; return 1; }
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start);
    std::cout<<chart.route.turns.size()<<" notes in "<<elapsed.count()<<" ms\n";
}
