#pragma once
#include "app/osu_source.h"
#include "app/song_set_manifest.h"
#include "core/chart_difficulty.h"
#include "core/osu_taiko.h"
#include <functional>
#include <memory>

namespace locus::converter {

using Progress = std::function<void(const std::string&)>;
using Selection = std::vector<std::size_t>;

struct SourceSet {
    app::OsuSource files;
    std::vector<core::TaikoBeatmap> maps;
    std::filesystem::path path;
};

struct GeneratedSet {
    app::SongSetManifest manifest;
    std::string audio, artwork;
    std::vector<core::LoadedChart> charts;
    std::vector<core::ChartDifficulty> ratings;
};

std::shared_ptr<SourceSet> Open(const std::filesystem::path& path, std::string& error,
                                const std::atomic<bool>* cancel = nullptr);
Selection SelectAll(std::size_t count);
// Suggested portable filename, never a path. A single selection includes its difficulty.
std::string SuggestedPackFilename(const GeneratedSet& set,const Selection& selection);
std::shared_ptr<GeneratedSet> Generate(const SourceSet& source, const Selection& selection,
    const core::TaikoOptions& options, std::string& error,
    const std::atomic<bool>* cancel = nullptr, const Progress& progress = {});
bool Export(const GeneratedSet& set, const Selection& selection,
    const std::filesystem::path& destination, std::string& error,
    const std::atomic<bool>* cancel = nullptr);
struct BatchItem {
    std::filesystem::path source, output;
    std::string error;
};
struct BatchResult {
    std::vector<BatchItem> items;
    std::string error;
    bool cancelled=false;
    std::size_t Succeeded() const noexcept;
};
// Processes one source at a time; all its supported difficulties go into
// one pack. Never overwrite an existing pack, including concurrent exports.
BatchResult ConvertBatch(const std::vector<std::filesystem::path>& sources,
    const std::filesystem::path& directory,const core::TaikoOptions& options,
    const std::atomic<bool>* cancel=nullptr,const Progress& progress={});
bool LoadPreset(const std::filesystem::path& path, core::TaikoOptions& options, std::string& error);
bool SavePreset(const std::filesystem::path& path, const core::TaikoOptions& options, std::string& error);

} // namespace locus::converter
