#pragma once
#include <filesystem>
#include <vector>

namespace locus::converter {
enum class FileDialog { Source, Pack, LoadPreset, SavePreset, Directory };
std::vector<std::filesystem::path> ChooseSources();
std::filesystem::path ChooseDirectory();
std::filesystem::path ChooseFile(FileDialog kind,const std::filesystem::path& suggested={});
}
