#include "reftest.h"

#include "fuzzy.h"
#include "image_compare.h"
#include "reference_picture.h"

#include "app/headless.h"
#include "app/page_file.h"
#include "base/ascii.h"
#include "base/utf8.h"
#include "dom/document.h"
#include "dom/element.h"
#include "dom/node.h"

#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace test {

namespace {

enum class Relation { match, mismatch };

struct Reference {
    std::filesystem::path page;
    Relation relation;
};

struct FuzzyFor {
    // None for any reference without its own.
    std::optional<std::filesystem::path> reference;
    Fuzzy fuzzy;
};

// What the test page says about its references, or what was wrong with it.
struct TestPage {
    std::vector<Reference> references;
    std::vector<FuzzyFor> fuzzies;
};

std::string utf8Of(const dom::Attribute* attribute) {
    return attribute != nullptr ? base::encodeUtf8(attribute->value) : std::string();
}

// A relative URL as the manifest's urljoin resolves it against the page, for local files in one tree.
std::filesystem::path resolved(const std::filesystem::path& page, std::string_view url) {
    return (page.parent_path() / std::filesystem::path(std::string(base::stripAsciiWhitespace(url))))
        .lexically_normal();
}

// SourceFile.references: <link> elements whose rel is exactly match or mismatch and that have an href.
void addReference(const dom::Element& element, const std::filesystem::path& page, TestPage& test) {
    const std::string rel = utf8Of(element.findAttribute(dom::Namespace::none, dom::LocalName::rel));
    const dom::Attribute* href = element.findAttribute(dom::Namespace::none, dom::LocalName::href);
    if ((rel != "match" && rel != "mismatch") || href == nullptr) {
        return;
    }
    test.references.push_back(
        {.page = resolved(page, utf8Of(href)), .relation = rel == "match" ? Relation::match : Relation::mismatch});
}

// SourceFile.fuzzy and parse_ref_keyed_meta: a prefix must name one of the page's references, each key once. Runs
// after every reference is known, as the manifest reads all links first.
std::optional<std::string> addFuzzy(const dom::Element& element, const std::filesystem::path& page, TestPage& test) {
    const std::expected<FuzzyMeta, std::string> meta =
        parseFuzzy(utf8Of(element.findAttribute(dom::Namespace::none, dom::LocalName::content)));
    if (!meta) {
        return meta.error();
    }
    FuzzyFor fuzzy{.reference = std::nullopt, .fuzzy = meta->fuzzy};
    if (meta->reference) {
        fuzzy.reference = resolved(page, *meta->reference);
        bool known = false;
        for (const Reference& reference : test.references) {
            known = known || reference.page == *fuzzy.reference;
        }
        if (!known) {
            return std::format("Key {} doesn't correspond to a reference", fuzzy.reference->generic_string());
        }
    }
    for (const FuzzyFor& other : test.fuzzies) {
        if (other.reference == fuzzy.reference) {
            return "Got multiple fuzzy values for key " +
                   (fuzzy.reference ? fuzzy.reference->generic_string() : std::string("None"));
        }
    }
    test.fuzzies.push_back(std::move(fuzzy));
    return std::nullopt;
}

bool isHtml(const dom::Element& element, dom::LocalName name) {
    return element.is(dom::Namespace::html, name);
}

// The page's references, then its fuzzy metas, in tree order (a template's contents are not in the tree).
std::expected<TestPage, std::string> readTestPage(const dom::Document& document, const std::filesystem::path& page) {
    TestPage test;
    std::vector<const dom::Element*> fuzzyMetas;
    for (const dom::Node* node = &document; node != nullptr; node = dom::nextInTreeOrder(*node, document)) {
        const dom::Element* element = node->as<dom::Element>();
        if (element == nullptr) {
            continue;
        }
        if (isHtml(*element, dom::LocalName::link)) {
            addReference(*element, page, test);
        } else if (isHtml(*element, dom::LocalName::meta) &&
                   utf8Of(element->findAttribute(dom::Namespace::none, dom::LocalName::name)) == "fuzzy") {
            fuzzyMetas.push_back(element);
        }
    }
    for (const dom::Element* meta : fuzzyMetas) {
        if (const std::optional<std::string> error = addFuzzy(*meta, page, test)) {
            return std::unexpected(*error);
        }
    }
    return test;
}

// get_fuzzy: the reference's own value, else the one without a prefix, else none.
std::optional<Fuzzy> fuzzyFor(const TestPage& test, const std::filesystem::path& reference) {
    for (const std::optional<std::filesystem::path>& key :
         {std::optional(reference), std::optional<std::filesystem::path>()}) {
        for (const FuzzyFor& fuzzy : test.fuzzies) {
            if (fuzzy.reference == key) {
                return fuzzy.fuzzy;
            }
        }
    }
    return std::nullopt;
}

std::expected<std::unique_ptr<dom::Document>, std::string> read(const std::filesystem::path& page,
                                                                const app::BrowserSettings& settings) {
    auto document = std::make_unique<dom::Document>();
    if (const std::optional<std::string> error = app::readPage(page.string(), settings.html, *document)) {
        return std::unexpected(*error);
    }
    return document;
}

std::string nameOf(const std::filesystem::path& page) {
    return page.filename().string();
}

// A reference whose relation did not hold, kept until the test is known to fail.
struct FailedPair {
    Reference reference;
    base::PixelBuffer picture;
    ImageComparison comparison;
};

// Each failed pair's pictures (the test's, the reference's and a heatmap) saved in failures, and a line each saying
// how far apart they were.
std::string reportFailures(const std::filesystem::path& page, const base::PixelBuffer& picture,
                           const std::vector<FailedPair>& failed, const std::filesystem::path& failures) {
    writePng(failures / (page.stem().string() + ".actual.png"), picture);
    std::string message;
    for (const FailedPair& pair : failed) {
        const std::string name = page.stem().string() + "." + pair.reference.page.stem().string();
        writePng(failures / (name + ".expected.png"), pair.picture);
        if (pair.comparison.sameSize) {
            writePng(failures / (name + ".diff.png"), pair.comparison.heatmap);
        }
        message += std::format("{}{} {} {}: largest difference {}, {} pixels differing; pictures in {}",
                               message.empty() ? "" : "\n", nameOf(page),
                               pair.reference.relation == Relation::match ? "should match" : "should differ from",
                               nameOf(pair.reference.page), pair.comparison.largestDifference,
                               pair.comparison.differingPixels, failures.string());
    }
    return message;
}

} // namespace

ReftestResult runReftest(const std::filesystem::path& page, const app::BrowserSettings& settings,
                         layout::FontFileSource& fonts, const std::filesystem::path& failures) {
    ReftestResult result;
    std::expected<std::unique_ptr<dom::Document>, std::string> document = read(page, settings);
    if (!document) {
        result.isTest = true;
        result.message = document.error();
        return result;
    }
    const std::expected<TestPage, std::string> test = readTestPage(**document, page);
    if (!test) {
        result.isTest = true;
        result.message = nameOf(page) + ": " + test.error();
        return result;
    }
    if (test->references.empty()) {
        return result;
    }
    result.isTest = true;
    const base::PixelBuffer picture = app::paintPage(std::move(*document), settings, fonts);
    bool anyMatchReference = false;
    bool anyMatched = false;
    bool allMismatchesDiffer = true;
    std::vector<FailedPair> failed;
    for (const Reference& reference : test->references) {
        std::expected<std::unique_ptr<dom::Document>, std::string> referenceDocument = read(reference.page, settings);
        if (!referenceDocument) {
            result.message = referenceDocument.error();
            return result;
        }
        base::PixelBuffer referencePicture = app::paintPage(std::move(*referenceDocument), settings, fonts);
        ImageComparison comparison = compareImages(referencePicture, picture);
        const bool equal = comparison.sameSize && equalWithin(fuzzyFor(*test, reference.page),
                                                              comparison.largestDifference, comparison.differingPixels);
        if (reference.relation == Relation::match) {
            anyMatchReference = true;
            anyMatched = anyMatched || equal;
        } else {
            allMismatchesDiffer = allMismatchesDiffer && !equal;
        }
        if (equal != (reference.relation == Relation::match)) {
            failed.push_back(
                {.reference = reference, .picture = std::move(referencePicture), .comparison = std::move(comparison)});
        }
    }
    result.passed = (!anyMatchReference || anyMatched) && allMismatchesDiffer;
    if (!result.passed) {
        result.message = reportFailures(page, picture, failed, failures);
    }
    return result;
}

} // namespace test
