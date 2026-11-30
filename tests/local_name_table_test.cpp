#include "test.h"

#include "dom/local_name_table.h"

#include <cstdint>
#include <stdexcept>
#include <string>

// A document's local names: the generated known names with fixed ids, and names the table lacks interned as met.

TEST(localNamesKnowTheGeneratedNames) {
    dom::LocalNameTable names;
    CHECK(names.intern(u"div") == dom::LocalName::div);
    CHECK(names.intern(u"foreignObject") == dom::LocalName::foreignObject);
    CHECK(names.text(dom::LocalName::template_) == u"template");
    CHECK(names.text(dom::LocalName::acceptCharset) == u"accept-charset");
    CHECK(names.text(dom::LocalName::annotationXml) == u"annotation-xml");
}

TEST(localNamesKnownTableIsSortedForItsBinarySearch) {
    for (std::size_t index = 1; index < dom::knownLocalNames.size(); ++index) {
        CHECK(dom::knownLocalNames[index - 1] < dom::knownLocalNames[index]);
    }
    // The first and last names, so a search reaching either end is checked too.
    dom::LocalNameTable names;
    CHECK(names.find(dom::knownLocalNames.front()) == dom::LocalName{0});
    CHECK(names.find(dom::knownLocalNames.back()) == dom::LocalName{dom::knownLocalNameCount - 1});
}

TEST(localNamesGiveAnUnknownNameOneIdPastTheKnown) {
    dom::LocalNameTable names;
    CHECK(!names.find(u"my-widget").has_value());
    const dom::LocalName widget = names.intern(u"my-widget");
    CHECK_EQUAL(static_cast<std::uint32_t>(widget), dom::knownLocalNameCount);
    CHECK(names.intern(u"my-widget") == widget);
    CHECK(names.find(u"my-widget") == widget);
    CHECK(names.text(widget) == u"my-widget");
    const dom::LocalName other = names.intern(u"other");
    CHECK_EQUAL(static_cast<std::uint32_t>(other), dom::knownLocalNameCount + 1);
}

TEST(localNamesAreCaseSensitive) {
    // The tokenizer lowers HTML names; SVG's camel case is its own name.
    dom::LocalNameTable names;
    CHECK(names.intern(u"DIV") != dom::LocalName::div);
    CHECK(names.intern(u"foreignobject") != dom::LocalName::foreignObject);
}

TEST(localNamesKeepAnUnknownNamesTextAsTheTableGrows) {
    // Short names live inside their strings; the table must not move them as it grows.
    dom::LocalNameTable names;
    const dom::LocalName first = names.intern(u"first");
    for (int index = 0; index < 1000; ++index) {
        names.intern(std::u16string{u'x', static_cast<char16_t>(0x100 + index)});
    }
    CHECK(names.text(first) == u"first");
    CHECK(names.find(u"first") == first);
}

TEST(localNamesRefuseAnIdNeverGiven) {
    dom::LocalNameTable names;
    bool threw = false;
    try {
        names.text(dom::LocalName{dom::knownLocalNameCount});
    } catch (const std::logic_error&) {
        threw = true;
    }
    CHECK(threw);
}
