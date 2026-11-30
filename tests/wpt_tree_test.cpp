#include "test.h"

#include "dom/document.h"
#include "dom/tree_printer.h"
#include "encoding/utf8_decoder.h"
#include "file_names.h"
#include "html/tree_builder.h"
#include "tree_tests.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// WPT's tree construction tests (tools/fetch_wpt_tree_tests.py), each parsed as a document or a fragment and its tree
// compared. The runs that pass are listed in tests/data/wpt_tree_passing.txt (all of them now; a newer WPT may bring
// failing ones): a listed run failing is a regression, and a new pass must be added to the list, so the list only
// grows. The list this run found is saved in the build folder to copy from.

namespace {

constexpr std::string_view folder = "build/third_party/wpt-tree-tests";
constexpr std::string_view listFile = "tests/data/wpt_tree_passing.txt";
constexpr std::size_t maximumReported = 20;

// The .dat files sorted by name, so the runs' order does not depend on the file system.
std::vector<std::string> fileNames() {
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::path(OCELOT_SOURCE_DIR) / folder)) {
        if (entry.path().extension() == ".dat") {
            names.push_back(test::utf8Of(entry.path().filename()));
        }
    }
    std::ranges::sort(names);
    return names;
}

// A fragment test's context element, named as "#document-fragment" gives it: "svg name", "math name" or an HTML name,
// alone in a no-quirks document.
dom::Element& contextElement(std::string_view context, dom::Document& document) {
    dom::Namespace namespaceUri = dom::Namespace::html;
    std::string_view localName = context;
    if (localName.starts_with("svg ")) {
        namespaceUri = dom::Namespace::svg;
        localName.remove_prefix(4);
    } else if (localName.starts_with("math ")) {
        namespaceUri = dom::Namespace::mathml;
        localName.remove_prefix(5);
    }
    const std::u16string name(localName.begin(), localName.end());
    return document.createElement(namespaceUri, document.localNames().intern(name));
}

// A test's data parsed as a document, or with a fragment context as that element's children, and its tree compared.
bool passes(const test::TreeTest& tree, bool scripting) {
    const std::span bytes(reinterpret_cast<const std::uint8_t*>(tree.data.data()), tree.data.size());
    const std::u16string text = encoding::utf8DecodeWithoutBom(bytes);
    dom::Document document;
    if (tree.fragmentContext) {
        dom::Element& context = contextElement(*tree.fragmentContext, document);
        return dom::printTree(html::parseFragment(text, context, scripting)) == tree.document;
    }
    html::parseDocument(text, document, scripting);
    return dom::printTree(document) == tree.document;
}

std::vector<std::string> listedRuns() {
    const std::string text = test::readSourceFile(listFile);
    std::vector<std::string> runs;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        if (end > start) {
            runs.push_back(text.substr(start, end - start));
        }
        start = end + 1;
    }
    return runs;
}

void saveRuns(const std::vector<std::string>& runs) {
    std::ofstream file(std::filesystem::path(OCELOT_BINARY_DIR) / "wpt_tree_passing.txt", std::ios::binary);
    for (const std::string& run : runs) {
        file << run << '\n';
    }
}

} // namespace

TEST(wptTreeTestsPassAsListed) {
    const std::vector<std::string> files = fileNames();
    CHECK_EQUAL(files.size(), 62u);
    std::size_t testCount = 0;
    std::vector<std::string> passing;
    for (const std::string& file : files) {
        const std::vector<test::TreeTest> tests =
            test::readTreeTests(test::readSourceFile(std::string(folder) + "/" + file));
        testCount += tests.size();
        for (const test::TreeTest& tree : tests) {
            for (const bool scripting : test::scriptingRuns(tree.scripting)) {
                if (passes(tree, scripting)) {
                    passing.push_back(test::runName(file, tree.number, scripting));
                }
            }
        }
    }
    CHECK_EQUAL(testCount, 1973u);
    std::ranges::sort(passing);
    const std::vector<std::string> differences = test::listDifferences(passing, listedRuns());
    if (differences.empty()) {
        return;
    }
    saveRuns(passing);
    for (std::size_t index = 0; index < std::min(differences.size(), maximumReported); ++index) {
        test::recordFailure(__FILE__, __LINE__, differences[index]);
    }
    test::recordFailure(__FILE__, __LINE__,
                        std::format("{} differences from {}; this run's list is {}/wpt_tree_passing.txt",
                                    differences.size(), listFile, OCELOT_BINARY_DIR));
}
