#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <appmodel.h>
#include <atomic>
#include <new>
#include <string>
#include <vector>

// {E626D836-39F0-49B2-A62D-BB2A65E3B95C}
static const CLSID CLSID_MiuMenu = {0xe626d836,0x39f0,0x49b2,{0xa6,0x2d,0xbb,0x2a,0x65,0xe3,0xb9,0x5c}};
static std::atomic<long> objects{0};

static const wchar_t* title() {
    wchar_t locale[LOCALE_NAME_MAX_LENGTH]{};
    LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), locale, LOCALE_NAME_MAX_LENGTH, 0);
    struct Translation { const wchar_t* locale; const wchar_t* text; };
    static const Translation translations[] = {
        {L"ja",L"miuで開く"}, {L"en",L"Open with miu"}, {L"zh-TW",L"使用 miu 開啟"},
        {L"zh-HK",L"使用 miu 開啟"}, {L"zh-MO",L"使用 miu 開啟"}, {L"zh-Hant",L"使用 miu 開啟"}, {L"zh",L"使用 miu 打开"}, {L"ko",L"miu로 열기"},
        {L"de",L"Mit miu öffnen"}, {L"fr",L"Ouvrir avec miu"}, {L"es",L"Abrir con miu"},
        {L"it",L"Apri con miu"}, {L"pt",L"Abrir com miu"}, {L"ru",L"Открыть с помощью miu"},
        {L"nl",L"Openen met miu"}, {L"tr",L"miu ile aç"}, {L"vi",L"Mở bằng miu"},
        {L"uk",L"Відкрити за допомогою miu"}, {L"id",L"Buka dengan miu"}, {L"cs",L"Otevřít v miu"},
        {L"sv",L"Öppna med miu"}, {L"th",L"เปิดด้วย miu"}, {L"hi",L"miu से खोलें"},
        {L"ro",L"Deschide cu miu"}, {L"hu",L"Megnyitás miu használatával"}, {L"el",L"Άνοιγμα με το miu"},
        {L"da",L"Åbn med miu"}, {L"fi",L"Avaa miulla"}, {L"nb",L"Åpne med miu"},
        {L"nn",L"Opne med miu"}, {L"ms",L"Buka dengan miu"}, {L"pl",L"Otwórz za pomocą miu"}
    };
    for (const auto& entry : translations) {
        size_t n = wcslen(entry.locale);
        if (_wcsnicmp(locale, entry.locale, n) == 0 && (locale[n] == 0 || locale[n] == L'-')) return entry.text;
    }
    return L"Open with miu";
}

class Menu final : public IShellExtInit, public IContextMenu {
    std::atomic<ULONG> refs{1};
    std::vector<std::wstring> files;
public:
    Menu() { ++objects; }
    ~Menu() { --objects; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id == IID_IUnknown || id == IID_IShellExtInit) *out = static_cast<IShellExtInit*>(this);
        else if (id == IID_IContextMenu) *out = static_cast<IContextMenu*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG n = --refs; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE Initialize(PCIDLIST_ABSOLUTE, IDataObject* data, HKEY) override {
        files.clear(); if (!data) return E_INVALIDARG;
        FORMATETC fmt{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL}; STGMEDIUM medium{};
        HRESULT hr = data->GetData(&fmt, &medium); if (FAILED(hr)) return hr;
        HDROP drop = static_cast<HDROP>(medium.hGlobal);
        UINT count = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
        for (UINT i = 0; i < count; ++i) {
            UINT len = DragQueryFileW(drop, i, nullptr, 0);
            std::wstring path(len + 1, L'\0');
            if (DragQueryFileW(drop, i, path.data(), len + 1)) { path.resize(len); files.push_back(std::move(path)); }
        }
        ReleaseStgMedium(&medium); return files.empty() ? E_FAIL : S_OK;
    }
    HRESULT STDMETHODCALLTYPE QueryContextMenu(HMENU menu, UINT index, UINT first, UINT, UINT flags) override {
        if ((flags & CMF_DEFAULTONLY) || files.empty()) return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);
        if (!InsertMenuW(menu, index, MF_BYPOSITION | MF_STRING, first, title())) return HRESULT_FROM_WIN32(GetLastError());
        return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 1);
    }
    HRESULT STDMETHODCALLTYPE InvokeCommand(CMINVOKECOMMANDINFO* info) override {
        if (!info || HIWORD(info->lpVerb) || LOWORD(info->lpVerb) != 0) return E_INVALIDARG;
        UINT32 length = 0;
        LONG result = GetCurrentPackagePath(&length, nullptr);
        if (result != ERROR_INSUFFICIENT_BUFFER) return HRESULT_FROM_WIN32(result);
        std::wstring path(length, L'\0'); result = GetCurrentPackagePath(&length, path.data());
        if (result != ERROR_SUCCESS) return HRESULT_FROM_WIN32(result);
        path.resize(wcslen(path.c_str())); path += L"\\miu\\miu.exe";
        for (const auto& file : files) {
            std::wstring cmd = L"\"" + path + L"\" \"" + file + L"\"";
            STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
            if (!CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return HRESULT_FROM_WIN32(GetLastError());
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCommandString(UINT_PTR, UINT, UINT*, LPSTR, UINT) override { return E_NOTIMPL; }
};

class Factory final : public IClassFactory {
    std::atomic<ULONG> refs{1};
public:
    Factory() { ++objects; } ~Factory() { --objects; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        if (id != IID_IUnknown && id != IID_IClassFactory) return E_NOINTERFACE;
        *out = static_cast<IClassFactory*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG n = --refs; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID id, void** out) override {
        if (outer) return CLASS_E_NOAGGREGATION;
        auto obj = new (std::nothrow) Menu(); if (!obj) return E_OUTOFMEMORY;
        HRESULT hr = obj->QueryInterface(id, out); obj->Release(); return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override { if (lock) ++objects; else --objects; return S_OK; }
};
extern "C" HRESULT __stdcall DllGetClassObject(REFCLSID clsid, REFIID id, void** out) {
    if (clsid != CLSID_MiuMenu) return CLASS_E_CLASSNOTAVAILABLE;
    auto factory = new (std::nothrow) Factory(); if (!factory) return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(id, out); factory->Release(); return hr;
}
extern "C" HRESULT __stdcall DllCanUnloadNow() { return objects == 0 ? S_OK : S_FALSE; }
