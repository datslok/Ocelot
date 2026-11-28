#include "core/settings_visitor.h"

#include "base/ascii.h"

namespace core {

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
        if (!base::isAsciiAlphanumeric(*character)) {
            startOfWord = true;
            if (!key.empty()) {
                inFirstWord = false;
            }
            continue;
        }
        if (inFirstWord) {
            key += base::asciiLower(*character);
        } else if (startOfWord) {
            key += base::asciiUpper(*character);
        } else {
            key += *character;
        }
        startOfWord = false;
    }
    return key;
}

} // namespace core
