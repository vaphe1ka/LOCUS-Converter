#include "app/file_dialog.h"
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#endif

namespace locus::converter {
std::filesystem::path ChooseFile(FileDialog kind,const std::filesystem::path& suggested) {
#ifdef _WIN32
    wchar_t path[32768]{};
    if (kind==FileDialog::Pack) {
        const auto name=suggested.filename().wstring();
        std::copy_n(name.begin(),std::min(name.size(),std::size_t{32767}),path);
    }
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=GetActiveWindow();
    dialog.lpstrFile=path;
    dialog.nMaxFile=sizeof(path)/sizeof(*path);
    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
    if (kind==FileDialog::Source) {
        dialog.lpstrFilter=L"osu! sources (*.osu;*.osz)\0*.osu;*.osz\0";
    } else if (kind==FileDialog::Pack) {
        dialog.lpstrFilter=L"LOCUS Pack (*.locuspack)\0*.locuspack\0";
        dialog.lpstrDefExt=L"locuspack";
    } else {
        dialog.lpstrFilter=L"Converter preset (*.json)\0*.json\0";
        dialog.lpstrDefExt=L"json";
    }
    const bool save=kind==FileDialog::Pack || kind==FileDialog::SavePreset;
    dialog.Flags|=save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST;
    if (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) return path;
#else
    (void)kind;
    (void)suggested;
#endif
    return {};
}
}
