#include "css/preprocess.h"

#include "base/utf16.h"

namespace css {

std::u16string preprocess(std::u16string_view text) {
    std::u16string result;
    result.reserve(text.size());
    for (std::size_t at = 0; at < text.size(); ++at) {
        const char16_t unit = text[at];
        if (unit == u'\r') {
            // A CR LF pair is one LF: the CR becomes it and the LF is skipped.
            if (at + 1 < text.size() && text[at + 1] == u'\n') {
                ++at;
            }
            result += u'\n';
        } else if (unit == u'\f') {
            result += u'\n';
        } else if (unit == 0) {
            result += base::replacementCharacter;
        } else if (base::isHighSurrogate(unit) && at + 1 < text.size() && base::isLowSurrogate(text[at + 1])) {
            result += unit;
            result += text[++at];
        } else if (base::isHighSurrogate(unit) || base::isLowSurrogate(unit)) {
            result += base::replacementCharacter;
        } else {
            result += unit;
        }
    }
    return result;
}

} // namespace css
