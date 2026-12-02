#include "app/converter.h"
#include "app/local_identity.h"
#include "app/taiko_tuning.h"
#include <nlohmann/json.hpp>
#include <fstream>

namespace locus::converter {
namespace fs=std::filesystem;
using nlohmann::json;

bool LoadPreset(const fs::path& path,core::TaikoOptions& options,std::string& error) {
    std::error_code ec;
    const auto size=fs::file_size(path,ec);
    if (ec || size==0 || size>16384) {
        error="Cannot read preset or preset is too large.";
        return false;
    }
    try {
        std::string bytes(static_cast<std::size_t>(size),'\0');
        std::ifstream in(path,std::ios::binary);
        if (!in.read(bytes.data(),static_cast<std::streamsize>(bytes.size())) ||
            in.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Preset could not be read.");
        const auto data=json::parse(bytes);
        auto field=[&](const char* key,int max) {
            const auto& value=data.at(key);
            if (!value.is_number_integer() || value<0 || value>max)
                throw std::runtime_error(std::string("Invalid preset field: ")+key);
            return value.get<int>();
        };
        if (field("version",1)!=1) throw std::runtime_error("Unsupported preset version.");
        core::TaikoOptions parsed;
        parsed.style=static_cast<core::TaikoStyle>(field("style",2));
        parsed.grid=static_cast<core::TaikoGrid>(field("grid",1));
        parsed.variation=static_cast<core::TaikoVariation>(field("variation",1));
        const auto& weights=data.at("weights");
        if (!weights.is_array() || weights.size()!=core::TaikoWeights::count)
            throw std::runtime_error("Invalid preset weight count.");
        for (int i=0;i<core::TaikoWeights::count;++i) {
            const auto value=weights.at(i).get<double>();
            if (!std::isfinite(value) || value<0 || value>core::TaikoWeights::maxValue)
                throw std::runtime_error("Invalid preset weight.");
            parsed.weights.Set(static_cast<core::TaikoWeight>(i),value);
        }
        options=parsed;
        error.clear();
        return true;
    } catch (const std::exception& e) {
        error=e.what();
        return false;
    }
}

bool SavePreset(const fs::path& path,const core::TaikoOptions& options,std::string& error) {
    json data={{"version",1},{"style",static_cast<int>(options.style)},
        {"grid",static_cast<int>(options.grid)},{"variation",static_cast<int>(options.variation)},
        {"weights",json::array()}};
    for (int i=0;i<core::TaikoWeights::count;++i)
        data["weights"].push_back(options.weights.Value(static_cast<core::TaikoWeight>(i)));
    auto stage=path;
    stage+="."+app::NewLocalId()+".tmp";
    std::ofstream out(stage,std::ios::binary | std::ios::trunc);
    out<<data.dump(2)<<'\n';
    out.close();
    std::error_code ec;
    if (out) fs::rename(stage,path,ec);
    if (!out || ec) {
        error="Cannot save preset.";
        fs::remove(stage,ec);
        return false;
    }
    error.clear();
    return true;
}
} // namespace locus::converter
