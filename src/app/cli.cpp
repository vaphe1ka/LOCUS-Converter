#include "app/converter.h"
#include <charconv>
#include <iostream>

namespace {
int Run(const std::vector<std::string>& args) {
    using namespace locus::converter;
    namespace fs=std::filesystem;
    if (args.size()<2 || args[1]=="--help") {
        std::cout<<"locus-convert list SOURCE.osu|SOURCE.osz\n"
                 <<"locus-convert convert SOURCE OUTPUT.locuspack [--preset FILE.json] [--difficulty INDEX]...\n"
                 <<"locus-convert batch OUTPUT_DIRECTORY SOURCE.osu|SOURCE.osz... [--preset FILE.json]\n";
        return args.size()==2 ? 0 : 2;
    }
    if (args[1]=="batch") {
        if (args.size()<4) {std::cerr<<"Batch needs an output directory and sources.\n";return 2;}
        locus::core::TaikoOptions options;
        std::vector<fs::path> sources;
        std::string error;
        for (std::size_t i=3;i<args.size();++i) {
            if (args[i]=="--preset") {
                if (++i==args.size()) return 2;
                if (!LoadPreset(fs::u8path(args[i]),options,error)) {std::cerr<<error<<'\n';return 1;}
            } else if (args[i].rfind("--",0)==0) return 2;
            else sources.push_back(fs::u8path(args[i]));
        }
        const auto result=ConvertBatch(sources,fs::u8path(args[2]),options,nullptr,
            [](const std::string& phase){std::cerr<<phase<<'\n';});
        if (!result.error.empty()) std::cerr<<result.error<<'\n';
        for (const auto& item:result.items) {
            if (item.output.empty()) std::cerr<<item.source.u8string()<<": "<<item.error<<'\n';
            else std::cout<<item.output.u8string()<<'\n';
        }
        return !sources.empty() && result.Succeeded()==sources.size() && !result.cancelled && result.error.empty()?0:1;
    }
    if ((args[1]!="list" && args[1]!="convert") ||
        (args[1]=="list" && args.size()!=3) ||
        (args[1]=="convert" && args.size()<4)) {
        std::cerr<<"Invalid command. Run with --help.\n";
        return 2;
    }
    std::string error;
    const auto source=Open(fs::u8path(args[2]),error);
    if (!source) { std::cerr<<error<<'\n'; return 1; }
    if (args[1]=="list") {
        for (const auto i:SelectAll(source->maps.size()))
            std::cout<<i<<"\t"<<source->maps[i].title<<"\n";
        return 0;
    }
    locus::core::TaikoOptions options;
    Selection selection;
    for (std::size_t i=4; i<args.size(); i+=2) {
        if (i+1==args.size()) { std::cerr<<"Option requires a value.\n"; return 2; }
        if (args[i]=="--preset") {
            if (!LoadPreset(fs::u8path(args[i+1]),options,error)) { std::cerr<<error<<'\n'; return 1; }
        } else if (args[i]=="--difficulty") {
            std::size_t index=0;
            const auto& value=args[i+1];
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),index);
            if (parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size()) {
                std::cerr<<"Expected an integer difficulty index.\n";
                return 2;
            }
            selection.push_back(index);
        } else { std::cerr<<"Unknown option: "<<args[i]<<'\n'; return 2; }
    }
    if (selection.empty()) selection=SelectAll(source->maps.size());
    const auto converted=Generate(*source,selection,options,error,nullptr,
        [](const std::string& phase){std::cerr<<phase<<'\n';});
    if (!converted || !Export(*converted,SelectAll(converted->charts.size()),fs::u8path(args[3]),error)) {
        std::cerr<<error<<'\n';
        return 1;
    }
    for (const auto i:SelectAll(converted->charts.size()))
        std::cout<<converted->charts[i].title<<"\t"<<converted->ratings[i].overall<<"\n";
    return 0;
}
}

#ifdef _WIN32
int wmain(int argc,wchar_t** argv) {
    std::vector<std::string> args;
    for (int i=0;i<argc;++i) args.push_back(std::filesystem::path(argv[i]).u8string());
#else
int main(int argc,char** argv) {
    std::vector<std::string> args(argv,argv+argc);
#endif
    try { return Run(args); }
    catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
