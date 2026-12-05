#include "app/converter.h"
#include "app/image_asset_file.h"
#include "app/local_identity.h"
#include "app/package_validation.h"
#include "app/pcm_decoder.h"
#include "app/song_archive.h"
#include "app/song_timing.h"
#include "app/taiko_audio.h"
#include "core/utf8.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <numeric>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace locus::converter {
namespace fs = std::filesystem;
using namespace app;
namespace {
bool Fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
bool CheckCancel(const std::atomic<bool>* cancel, std::string& error) {
    return !core::TaikoCancelled(cancel) || Fail(error,"Operation cancelled.");
}
bool Write(const fs::path& path, const std::string& bytes, std::string& error,
           const std::atomic<bool>* cancel) {
    std::ofstream out(path,std::ios::binary | std::ios::trunc);
    constexpr std::size_t block = 64 * 1024;
    for (std::size_t i=0; i<bytes.size(); i+=block) {
        if (!CheckCancel(cancel,error)) return false;
        out.write(bytes.data()+i,static_cast<std::streamsize>(std::min(block,bytes.size()-i)));
        if (!out) return Fail(error,"Cannot write staged asset.");
    }
    out.close();
    return out.good() || Fail(error,"Cannot finish staged asset.");
}
std::string Name(const std::string& value) {
    return core::utf8::ValidName(value,kMaxSongMetadataCharacters,kMaxSongMetadataBytes) ?
        value : std::string{};
}
std::string AssetKey(std::string name) {
    std::replace(name.begin(),name.end(),'\\','/');
    for (auto& c:name) if (c>='A' && c<='Z') c+='a'-'A';
    return name;
}
bool HasSelection(const Selection& selection, std::size_t size, std::string& error) {
    if (selection.empty()) return Fail(error,"Select at least one difficulty.");
    std::vector<bool> seen(size);
    for (const auto i:selection) {
        if (i>=size || seen[i]) return Fail(error,"Invalid difficulty selection.");
        seen[i]=true;
    }
    return true;
}
struct Stage {
    fs::path path;
    ~Stage() {
        if (path.empty()) return;
        std::error_code ec;
        fs::remove_all(path,ec);
    }
};
}

Selection SelectAll(std::size_t count) {
    Selection selection(count);
    std::iota(selection.begin(),selection.end(),std::size_t{0});
    return selection;
}

std::string SuggestedPackFilename(const GeneratedSet& set,const Selection& selection) {
    std::string label=set.manifest.title;
    if (selection.size()==1 && selection.front()<set.charts.size()) {
        const auto& difficulty=set.charts[selection.front()].title;
        if (!difficulty.empty() && difficulty!=label) label+=" ["+difficulty+"]";
    }
    std::string safe;
    std::size_t offset=0;
    while (offset<label.size()) {
        const auto start=offset;
        std::uint32_t cp=0;
        if (!core::utf8::Next(label,offset,cp)) break;
        const bool forbidden=core::utf8::IsControl(cp) ||
            (cp<128 && std::string_view("<>:\"/\\|?*").find(static_cast<char>(cp))!=std::string_view::npos);
        if (safe.size()+(forbidden?1:offset-start)>200) break;
        if (forbidden) safe+='-';
        else safe.append(label,start,offset-start);
    }
    while (!safe.empty() && (safe.back()=='.' || safe.back()==' ')) safe.pop_back();
    const auto first=safe.find_first_not_of(" .");
    if (first==std::string::npos) safe="LOCUS Pack";
    else safe.erase(0,first);
    // Windows device names are reserved even when followed by an extension.
    auto stem=safe.substr(0,safe.find('.'));
    while (!stem.empty() && stem.back()==' ') stem.pop_back();
    for (auto& ch:stem) if (ch>='a' && ch<='z') ch=static_cast<char>(ch-'a'+'A');
    if (stem=="CON" || stem=="PRN" || stem=="AUX" || stem=="NUL" || stem=="CONIN$" || stem=="CONOUT$" ||
        ((stem.rfind("COM",0)==0 || stem.rfind("LPT",0)==0) &&
         ((stem.size()==4 && stem[3]>='0' && stem[3]<='9') || stem.substr(3)==u8"¹" ||
          stem.substr(3)==u8"²" || stem.substr(3)==u8"³"))) safe.insert(0,"_");
    return safe+".locuspack";
}

std::shared_ptr<SourceSet> Open(const fs::path& path, std::string& error,
                                const std::atomic<bool>* cancel) {
    if (!CheckCancel(cancel,error)) return {};
    auto source=std::make_shared<SourceSet>();
    source->path=path;
    if (!source->files.Open(path,error)) return {};
    std::string bytes;
    for (const auto i:SelectAll(source->files.Charts().size())) {
        if (!CheckCancel(cancel,error) || !source->files.ReadChart(i,bytes,error)) return {};
        core::TaikoBeatmap map;
        if (!core::ParseOsuTaiko(bytes,map,error)) {
            if (source->files.Charts().size()>1 &&
                error=="Select a native osu!taiko (Mode: 1) map.") continue;
            return {};
        }
        source->maps.push_back(std::move(map));
    }
    if (source->maps.empty()) {
        error="No native osu!taiko difficulties in this source.";
        return {};
    }
    error.clear();
    return source;
}

std::shared_ptr<GeneratedSet> Generate(const SourceSet& source, const Selection& selection,
    const core::TaikoOptions& options, std::string& error,
    const std::atomic<bool>* cancel, const Progress& progress) {
    if (!CheckCancel(cancel,error) || !HasSelection(selection,source.maps.size(),error)) return {};
    // The full set determines shared timing and audio, independent of which
    // difficulties participate in a given generation run.
    const auto& first=source.maps.front();
    auto result=std::make_shared<GeneratedSet>();
    auto& manifest=result->manifest;
    const auto extension=OsuSource::Extension(fs::u8path(first.audioFile));
    const auto format=core::DetectMusicFileType(extension);
    if (format==core::MusicFileType::Unsupported) {
        error="LOCUS supports WAV, MP3 and OGG Vorbis audio.";
        return {};
    }
    for (const auto& map:source.maps) {
        if (AssetKey(map.audioFile)==AssetKey(first.audioFile)) continue;
        error="Source difficulties refer to different audio files.";
        return {};
    }
    manifest.id=NewLocalId();
    manifest.title=Name(first.songTitle);
    if (manifest.title.empty()) manifest.title=Name(source.path.stem().u8string());
    if (manifest.title.empty()) manifest.title="Converted osu! set";
    manifest.artist=Name(first.artist);
    manifest.mapper=Name(first.creator);
    auto tags=ParseSongSetTags(first.tags);
    if (ValidSongSetTags(tags)) manifest.tags=std::move(tags);
    manifest.audioFile="audio"+extension;
    manifest.previewStartMs=std::clamp(first.previewMs,0,kMaxSongPreviewStartMs);
    for (const auto& marker:first.timing) {
        const core::TempoMarker current{static_cast<std::int64_t>(std::llround(marker.startMs)),
                                       60000.0/marker.beatMs};
        if (!manifest.tempoMap.empty() && manifest.tempoMap.back().timeMs==current.timeMs)
            manifest.tempoMap.back()=current;
        else manifest.tempoMap.push_back(current);
    }
    if (!core::ValidTempoMap(manifest.tempoMap,error)) return {};
    manifest.bpm=manifest.tempoMap.front().bpm;
    manifest.offsetMs=static_cast<int>(manifest.tempoMap.front().timeMs);
    if (progress) progress("Reading source audio");
    if (!source.files.ReadAsset(first.audioFile,kMaxPackageAssetBytes,result->audio,error)) return {};
    auto decoder=OpenPcmDecoder(result->audio,format);
    if (!decoder) {
        error="Cannot decode source audio.";
        return {};
    }
    const double duration=static_cast<double>(decoder->TotalFrames())/decoder->SampleRate();
    decoder.reset();
    if (!CheckCancel(cancel,error)) return {};
    core::TaikoAudio audio;
    if (options.UsesAudio()) {
        if (progress) progress("Analyzing audio");
        audio=AnalyzeTaikoAudio(result->audio,format,86400000,cancel);
    }
    if (!CheckCancel(cancel,error)) return {};
    for (const auto& map:source.maps) {
        const auto ext=OsuSource::Extension(fs::u8path(map.backgroundFile));
        if (ext!=".jpg" && ext!=".jpeg" && ext!=".png") continue;
        if (!source.files.ReadAsset(map.backgroundFile,kMaxImageAssetBytes,result->artwork,error)) return {};
        const auto actual=ImageAssetExtension(result->artwork);
        if (actual.empty()) {
            error="Unsupported osu! background image data.";
            return {};
        }
        manifest.backgroundFile="background"+std::string(actual);
        break;
    }
    for (std::size_t position=0; position<selection.size(); ++position) {
        if (!CheckCancel(cancel,error)) return {};
        if (progress) progress("Generating "+std::to_string(position+1)+" / "+std::to_string(selection.size()));
        core::LoadedChart chart;
        if (!core::ConvertOsuTaiko(source.maps[selection[position]],options,chart,error,audio,cancel)) return {};
        chart.difficultyId=NewLocalId();
        chart.audioPath=manifest.audioFile;
        if (!ApplySongTiming(chart,manifest.tempoMap,error) ||
            !core::PrepareChartForSong(chart,duration,error)) return {};
        result->ratings.push_back(core::CalculateChartDifficulty(chart.route,chart.offsetSeconds));
        result->charts.push_back(std::move(chart));
    }
    error.clear();
    return result;
}

bool Export(const GeneratedSet& set, const Selection& selection, const fs::path& destination,
            std::string& error,const std::atomic<bool>* cancel) {
    if (!CheckCancel(cancel,error) || !HasSelection(selection,set.charts.size(),error)) return false;
    if (OsuSource::Extension(destination)!=".locuspack") return Fail(error,"Use a .locuspack destination.");
    for (const auto i:selection)
        if (core::FirstReversal(set.charts[i].route))
            return Fail(error,"Cannot export a chart with a 180-degree reversal. Regenerate it first.");
    std::error_code ec;
    const auto target=fs::absolute(destination,ec);
    if (ec) return Fail(error,"Cannot resolve export destination.");
    const auto temporary=fs::temp_directory_path(ec);
    if (ec) return Fail(error,"Cannot locate a staging directory.");
    const auto directory=temporary/("locus-converter-"+NewLocalId());
    if (!fs::create_directory(directory,ec) || ec) return Fail(error,"Cannot allocate staging directory.");
    Stage stage{directory};
    std::string bytes;
    if (!EncodeSongSetManifest(set.manifest,bytes,error) ||
        !Write(stage.path/"set.locus.json",bytes,error,cancel) ||
        !Write(stage.path/fs::u8path(set.manifest.audioFile),set.audio,error,cancel)) return false;
    if (!set.manifest.backgroundFile.empty() &&
        !Write(stage.path/fs::u8path(set.manifest.backgroundFile),set.artwork,error,cancel)) return false;
    std::vector<fs::path> files;
    for (const auto i:selection) {
        const auto& chart=set.charts[i];
        const auto path=stage.path/(chart.difficultyId+".locus.json");
        if (!core::SerializeChartJson(chart,bytes,error) || !Write(path,bytes,error,cancel)) return false;
        files.push_back(path);
    }
    ValidatedPackage checked;
    if (!CheckCancel(cancel,error) || !ValidateStagedPackage(stage.path,checked,error)) return false;
    return ExportSongSetArchive(stage.path,files,target,error,cancel);
}

std::size_t BatchResult::Succeeded() const noexcept {
    return static_cast<std::size_t>(std::count_if(items.begin(),items.end(),
        [](const BatchItem& item){return !item.output.empty();}));
}

BatchResult ConvertBatch(const std::vector<fs::path>& sources,const fs::path& directory,
    const core::TaikoOptions& options,const std::atomic<bool>* cancel,const Progress& progress) {
    BatchResult result;
    std::error_code ec;
    if (sources.empty()) {result.error="Select at least one source.";return result;}
    if (!fs::is_directory(directory,ec) || ec) {
        result.error="Choose an existing output directory.";return result;
    }
    // Stage under the destination, on the same filesystem. Commit without
    // replacing any existing filename (Windows rename or POSIX hard link).
    Stage stage{directory/(".locus-batch-"+NewLocalId())};
    if (!fs::create_directory(stage.path,ec) || ec) {
        stage.path.clear();result.error="Cannot create batch staging directory.";return result;
    }
    const auto packed=stage.path/"result.locuspack";
    for (std::size_t i=0;i<sources.size();++i) {
        if (core::TaikoCancelled(cancel)) {result.cancelled=true;break;}
        BatchItem item;item.source=sources[i];
        const auto report=[&](const std::string& phase) {
            if (progress) progress(std::to_string(i+1)+"/"+std::to_string(sources.size())+" "+
                item.source.filename().u8string()+": "+phase);
        };
        try {
            report("Reading source");
            const auto source=Open(item.source,item.error,cancel);
            if (source) {
                const auto generated=Generate(*source,SelectAll(source->maps.size()),options,item.error,cancel,report);
                if (generated) {
                    const auto selection=SelectAll(generated->charts.size());
                    report("Exporting pack");
                    if (Export(*generated,selection,packed,item.error,cancel) && !core::TaikoCancelled(cancel)) {
                        const auto base=fs::u8path(SuggestedPackFilename(*generated,selection));
                        for (unsigned suffix=1;suffix<=100000;++suffix) {
                            if (core::TaikoCancelled(cancel)) break;
                            const auto name=suffix==1 ? base :
                                fs::u8path(base.stem().u8string()+" ("+std::to_string(suffix)+").locuspack");
                            const auto target=directory/name;
                            ec.clear();
#ifdef _WIN32
                            // No REPLACE_EXISTING: also works on FAT/exFAT.
                            if (!MoveFileExW(packed.c_str(),target.c_str(),0)) {
                                const auto failure=GetLastError();
                                ec=(failure==ERROR_FILE_EXISTS || failure==ERROR_ALREADY_EXISTS) ?
                                    std::make_error_code(std::errc::file_exists) :
                                    std::error_code(static_cast<int>(failure),std::system_category());
                            }
#else
                            fs::create_hard_link(packed,target,ec);
#endif
                            if (!ec) {item.output=target;item.error.clear();break;}
                            if (ec!=std::errc::file_exists) {
                                item.error="Cannot publish pack without overwriting: "+ec.message();break;
                            }
                        }
                        if (item.output.empty() && item.error.empty())
                            item.error="No unused output filename available.";
                    }
                }
            }
        } catch (const std::exception& e) {item.error=e.what();}
        ec.clear();fs::remove(packed,ec);
        if (core::TaikoCancelled(cancel) && item.output.empty()) {
            result.cancelled=true;break;
        }
        result.items.push_back(std::move(item));
    }
    return result;
}

} // namespace locus::converter
