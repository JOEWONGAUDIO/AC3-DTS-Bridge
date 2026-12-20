#pragma once
#include <initializer_list>
#include <string>
#include <vector>

namespace ac3 {
namespace i18n {

struct LanguageOption {
    const wchar_t* code;
    const wchar_t* name;
};

// Ten supported UI languages (code + native display name).
const std::vector<LanguageOption>& languageOptions();

// Setting value is "system" (follow Windows UI language) or a language code.
bool isValidSetting(const std::wstring& setting);
std::wstring normalizeSetting(const std::wstring& setting);

void setLanguage(const std::wstring& setting);
const std::wstring& languageSetting();
std::wstring effectiveLanguage();
const wchar_t* displayName(const std::wstring& setting);

// Look up the translation of a Simplified Chinese source literal.
const wchar_t* tr(const wchar_t* source);
// Template translation with {0}, {1}, ... placeholders.
std::wstring tf(const wchar_t* sourceTemplate, std::initializer_list<std::wstring> args);

} // namespace i18n
} // namespace ac3
