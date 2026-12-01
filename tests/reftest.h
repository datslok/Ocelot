#pragma once

#include "app/browser_settings.h"
#include "layout/font_cache.h"

#include <filesystem>
#include <string>

namespace test {

struct ReftestResult {
    // The page names references (rel=match or rel=mismatch); a page naming none is only a reference.
    bool isTest = false;
    bool passed = false;
    // Why it failed, naming the pages and the differences; empty when it passed.
    std::string message;
};

/*
 * A page of a folder of reference tests (docs/research/REFTESTS.md): its <link rel=match|mismatch href> references
 * found as WPT's manifest finds them (tools/manifest/sourcefile.py, SourceFile.references: the rel exactly, the href
 * stripped and resolved against the page), the page and each reference painted (app::paintPage) in fonts' faces and
 * compared (test::compareImages). It passes as WPT's docs say: with match references, at least one matches; with
 * mismatch ones, all differ. Matching is within the page's <meta name=fuzzy> (test/fuzzy.h): the one for that
 * reference, else the one without a prefix, else exact. A failing pair's pictures and heatmap are saved in failures.
 * Chains (a reference's own references) and reftest-wait are not followed yet.
 */
ReftestResult runReftest(const std::filesystem::path& page, const app::BrowserSettings& settings,
                         layout::FontFileSource& fonts, const std::filesystem::path& failures);

} // namespace test
