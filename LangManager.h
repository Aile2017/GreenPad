// LangManager.h
// Runtime language manager: loads .lng text files and provides translations
// at runtime. Falls back to RC-compiled (English) strings when no translation
// is available.
//
// Uses PIMPL to avoid exposing STL headers to callers compiled with /EHs-c-.
#pragma once
#include <windows.h>

class LangManager {
public:
    static LangManager& Get();

    // Load a .lng file. Returns false if file not found or cannot be parsed.
    bool Load(const wchar_t* path);

    // Clear all loaded translations (revert to built-in English).
    void Reset();

    // Returns translated string for IDS_* resource id,
    // or nullptr if no translation is available.
    const wchar_t* GetString(UINT id) const;

    // Apply translations to a menu (recursive walk of all items/submenus).
    // Call after loading the base English menu from RC.
    void ApplyToMenu(HMENU hMenu) const;

    // Apply translations to a dialog's controls.
    // Called automatically by DlgImpl::MainProc after on_init().
    void ApplyToDialog(HWND hDlg, UINT dialogId) const;

    // Look up a single named-control translation for explicit on_init() use.
    // Returns nullptr when no translation is available (fall back to RC text).
    const wchar_t* GetDlgCtrlText(UINT dialogId, UINT ctrlId) const;
    const wchar_t* GetDlgText(UINT dialogId, const wchar_t* key) const;

    // Display name of current language (e.g., L"Japanese").
    const wchar_t* GetLanguageName() const;

    // Detect locale string from Windows UI language (e.g., L"ja_JP").
    // Returns nullptr if no known locale matches (i.e., use English).
    static const wchar_t* DetectLocale();

    // Find and load appropriate .lng file from langDir directory.
    // locale: e.g. L"ja_JP". Pass nullptr to auto-detect.
    // Returns true if a translation file was loaded.
    // A locale containing anything but [A-Za-z0-9_-] is ignored (auto-detect).
    static bool AutoLoad(const wchar_t* langDir, const wchar_t* locale = nullptr);

    // Expand a translated format string without trusting it: every %d, %u or
    // %s becomes arg, %% becomes %, anything else is copied as is.
    // Never writes more than cch characters (always null-terminated).
    // Use this instead of wsprintf() for any text that can come from a .lng file.
    static void Format(wchar_t* out, size_t cch, const wchar_t* fmt, const wchar_t* arg);
    static void Format(wchar_t* out, size_t cch, const wchar_t* fmt, int arg);

private:
    struct Impl;   // defined in LangManager.cpp; holds all STL containers
    Impl* pImpl_;

    LangManager();
    ~LangManager();
    LangManager(const LangManager&) = delete;
    LangManager& operator=(const LangManager&) = delete;

    void ApplyToMenuLevel(HMENU hMenu, const wchar_t* path) const;
};
