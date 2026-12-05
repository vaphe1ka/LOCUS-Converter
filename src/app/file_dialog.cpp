#include "app/file_dialog.h"
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shobjidl.h>
#endif

namespace locus::converter {
std::vector<std::filesystem::path> ChooseSources() {
    std::vector<std::filesystem::path> sources;
#ifdef _WIN32
    std::vector<wchar_t> path(262144);
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=GetActiveWindow();
    dialog.lpstrFile=path.data();
    dialog.nMaxFile=static_cast<DWORD>(path.size());
    dialog.lpstrFilter=L"osu! sources (*.osu;*.osz)\0*.osu;*.osz\0";
    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_ALLOWMULTISELECT;
    if (GetOpenFileNameW(&dialog)) {
        const std::filesystem::path first(path.data());
        const wchar_t* entry=path.data()+first.native().size()+1;
        if (!*entry) sources.push_back(first);
        else while (*entry) {
            const std::filesystem::path name(entry);
            sources.push_back(first/name);
            entry+=name.native().size()+1;
        }
    }
#endif
    return sources;
}
std::filesystem::path ChooseDirectory() {
#ifdef _WIN32
    const auto initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized!=RPC_E_CHANGED_MODE) return {};
    std::filesystem::path result;
    IFileOpenDialog* dialog=nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&dialog)))) {
        FILEOPENDIALOGOPTIONS flags{};
        if (SUCCEEDED(dialog->GetOptions(&flags)) &&
            SUCCEEDED(dialog->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM)) &&
            SUCCEEDED(dialog->Show(GetActiveWindow()))) {
            IShellItem* item=nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR path=nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))) {
                    result=path;CoTaskMemFree(path);
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (SUCCEEDED(initialized)) CoUninitialize();
    return result;
#else
    return {};
#endif
}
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
