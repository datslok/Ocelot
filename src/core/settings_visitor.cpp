#include "core/settings_visitor.h"

namespace core {

namespace {

// ASCII only, so a key never depends on the C locale (std::isalnum's answer for bytes past 127 does).
bool isAsciiLetterOrDigit(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           (character >= '0' && character <= '9');
}

char asciiLower(char character) {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character - 'A' + 'a') : character;
}

char asciiUpper(char character) {
    return (character >= 'a' && character <= 'z') ? static_cast<char>(character - 'a' + 'A') : character;
}

} // namespace

/*
 * Words are runs of letters and digits; everything else only separates them. The first word is lowered whole, so an
 * abbreviation leading the label ("GPU validation") does not start the key in capitals; later words keep their case
 * apart from a capital first letter, so "Target FPS" stays readable as targetFPS.
 */
std::string settingKey(const char* label) {
    std::string key;
    bool inFirstWord = true;
    bool startOfWord = true;
    for (const char* character = label; *character != '\0'; ++character) {
        if (!isAsciiLetterOrDigit(*character)) {
            startOfWord = true;
            if (!key.empty()) {
                inFirstWord = false;
            }
            continue;
        }
        if (inFirstWord) {
            key += asciiLower(*character);
        } else if (startOfWord) {
            key += asciiUpper(*character);
        } else {
            key += *character;
        }
        startOfWord = false;
    }
    return key;
}

} // namespace core
