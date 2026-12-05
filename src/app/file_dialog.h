#pragma once
#include <filesystem>

namespace locus::converter {
enum class FileDialog { Source, Pack, LoadPreset, SavePreset };
std::filesystem::path ChooseFile(FileDialog kind,const std::filesystem::path& suggested={});
}
