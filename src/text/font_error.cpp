#include "text/font_error.h"

namespace text {

std::string_view nameOf(FontError error) {
    switch (error) {
    case FontError::TooShort:
        return "TooShort";
    case FontError::UnknownFormat:
        return "UnknownFormat";
    case FontError::BadCollection:
        return "BadCollection";
    case FontError::FontIndexOutOfRange:
        return "FontIndexOutOfRange";
    case FontError::BadTableCount:
        return "BadTableCount";
    case FontError::BadDirectory:
        return "BadDirectory";
    case FontError::TableOutsideFile:
        return "TableOutsideFile";
    case FontError::MissingTable:
        return "MissingTable";
    case FontError::BadHead:
        return "BadHead";
    case FontError::BadMaxp:
        return "BadMaxp";
    case FontError::BadHhea:
        return "BadHhea";
    case FontError::BadCmap:
        return "BadCmap";
    case FontError::NoUsableCmap:
        return "NoUsableCmap";
    case FontError::BadLoca:
        return "BadLoca";
    case FontError::BadHmtx:
        return "BadHmtx";
    case FontError::BadGlyph:
        return "BadGlyph";
    case FontError::GlyphTooComplex:
        return "GlyphTooComplex";
    case FontError::BadCoverage:
        return "BadCoverage";
    case FontError::BadClassDef:
        return "BadClassDef";
    case FontError::BadGdef:
        return "BadGdef";
    case FontError::BadLayoutTable:
        return "BadLayoutTable";
    case FontError::BadLookup:
        return "BadLookup";
    case FontError::BadKern:
        return "BadKern";
    }
    return "unknown FontError";
}

} // namespace text
