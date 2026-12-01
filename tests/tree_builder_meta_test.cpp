#include "test.h"

#include "dom/document.h"
#include "html/tree_builder.h"

#include <optional>
#include <string_view>
#include <vector>

// The tree builder's meta step (https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inhead) and change
// the encoding's steps 1 to 4; steps 5 and 6 are ours: the head scan ran first, so a meta naming another encoding is
// one it missed, ignored with a warning (docs/research/LATE_META.md).

namespace {

using encoding::Encoding;
using html::Confidence;

struct Warned {
    html::ParseWarning warning;
    html::SourcePosition position;

    bool operator==(const Warned&) const = default;
};

struct Parsed {
    Confidence confidence;
    std::vector<Warned> warnings;
};

// Parses text as if decoded with encoding at confidence; without one, as text handed over directly.
Parsed parse(std::u16string_view text, std::optional<Encoding> encoding = Encoding::windows1252,
             Confidence confidence = Confidence::tentative) {
    dom::Document document;
    html::TreeBuilder builder(document, false);
    if (encoding) {
        builder.setEncoding(*encoding, confidence);
    }
    Parsed parsed{.confidence = Confidence::irrelevant, .warnings = {}};
    builder.setWarningReporter([&](html::ParseWarning warning, html::SourcePosition position) {
        parsed.warnings.push_back({.warning = warning, .position = position});
    });
    builder.appendInput(text);
    builder.closeInput();
    builder.run();
    parsed.confidence = builder.encodingConfidence();
    return parsed;
}

const html::ParseWarning tooLate = html::ParseWarning::encodingDeclaredTooLate;

} // namespace

// Step 4: the encoding in use, as the head scan found it: nothing may change it after.
TEST(metaNamingTheEncodingInUseMakesItCertain) {
    const Parsed parsed = parse(u"<meta charset=windows-1252><meta charset=koi8-r>");
    CHECK(parsed.confidence == Confidence::certain);
    CHECK(parsed.warnings.empty());
}

// Steps 5 and 6, ours: another encoding is ignored, with a warning where its tag starts.
TEST(metaNamingAnotherEncodingIsIgnoredWithAWarning) {
    const Parsed parsed = parse(u"<p>\n  <meta charset=koi8-r><meta charset=iso-8859-2>");
    CHECK(parsed.confidence == Confidence::certain);
    REQUIRE(parsed.warnings.size() == 1);
    CHECK((parsed.warnings[0] == Warned{.warning = tooLate, .position = {.line = 2, .column = 3}}));
}

// In head's rules, which after head, in body and in template use too; http-equiv Content-Type as charset.
TEST(metaStepRunsWhereverTheHeadsRulesDo) {
    CHECK(parse(u"<head><meta charset=koi8-r>").warnings.size() == 1);
    CHECK(parse(u"</head><meta charset=koi8-r>").warnings.size() == 1);
    CHECK(parse(u"<body><meta charset=koi8-r>").warnings.size() == 1);
    CHECK(parse(u"<template><meta charset=koi8-r></template>").warnings.size() == 1);
    CHECK(parse(u"<meta http-equiv=content-type content='text/html; charset=koi8-r'>").warnings.size() == 1);
    // In frameset, a meta is ignored as any other start tag.
    CHECK(parse(u"<frameset><meta charset=koi8-r>").warnings.empty());
}

// A meta naming no encoding leaves the confidence tentative.
TEST(metaNamingNoEncodingChangesNothing) {
    const Parsed parsed = parse(u"<meta charset=bogus><meta name=viewport><meta http-equiv=refresh content=1>");
    CHECK(parsed.confidence == Confidence::tentative);
    CHECK(parsed.warnings.empty());
}

// Only a tentative confidence lets a meta in.
TEST(metaStepNeedsATentativeConfidence) {
    CHECK(parse(u"<meta charset=koi8-r>", Encoding::windows1252, Confidence::certain).warnings.empty());
    const Parsed irrelevant = parse(u"<meta charset=koi8-r>", std::nullopt);
    CHECK(irrelevant.confidence == Confidence::irrelevant);
    CHECK(irrelevant.warnings.empty());
}

// Step 1: a UTF-16 page ignores any meta.
TEST(metaInAUtf16PageIsIgnored) {
    const Parsed parsed = parse(u"<meta charset=koi8-r>", Encoding::utf16le);
    CHECK(parsed.confidence == Confidence::certain);
    CHECK(parsed.warnings.empty());
}

// Steps 2 and 3: UTF-16 is UTF-8 and x-user-defined windows-1252 before step 4 compares.
TEST(metaMapsUtf16AndXUserDefinedFirst) {
    CHECK(parse(u"<meta charset=utf-16be>", Encoding::utf8).warnings.empty());
    CHECK(parse(u"<meta charset=x-user-defined>", Encoding::windows1252).warnings.empty());
    CHECK(parse(u"<meta charset=utf-16be>", Encoding::utf8).confidence == Confidence::certain);
}

// Without a listener, warnings are dropped.
TEST(metaWarningsNeedNoListener) {
    dom::Document document;
    html::TreeBuilder builder(document, false);
    builder.setEncoding(Encoding::windows1252, Confidence::tentative);
    builder.appendInput(u"<meta charset=koi8-r>");
    builder.closeInput();
    CHECK(builder.run());
    CHECK(builder.encodingConfidence() == Confidence::certain);
}
