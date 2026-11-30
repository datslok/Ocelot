#include "test.h"

#include "dom/document.h"
#include "dom/option_element.h"
#include "dom/select_element.h"

#include <initializer_list>
#include <string>

// HTML's option and select steps, run by the DOM's insert, remove and attribute appends: each option's nearest select,
// which options the selectedness setting algorithm leaves selected, and the shortcut that skips its walk agreeing
// with the walk.

namespace {

struct NamedValue {
    dom::LocalName name;
    std::u16string value = {};
};

dom::Element& makeElement(dom::Document& document, dom::LocalName name, std::initializer_list<NamedValue> attributes) {
    dom::Element& element = document.createElement(dom::Namespace::html, name);
    for (const NamedValue& attribute : attributes) {
        element.appendAttribute({.localName = attribute.name, .value = attribute.value});
    }
    return element;
}

dom::Element& appendElement(dom::Node& parent, dom::LocalName name, std::initializer_list<NamedValue> attributes = {}) {
    dom::Element& element = makeElement(parent.nodeDocument(), name, attributes);
    dom::append(element, parent);
    return element;
}

// The selectedness of each option in the list, as "-x-" for the second of three selected.
std::string selectedPattern(const dom::Element& select) {
    std::string pattern;
    for (const dom::Element* option : dom::listOfOptions(select)) {
        pattern += dom::selectedness(*option) ? 'x' : '-';
    }
    return pattern;
}

} // namespace

// The nearest ancestor select: through one optgroup, not two, nor past a datalist, hr or option.
TEST(optionNearestAncestorSelect) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    dom::Element& direct = appendElement(select, dom::LocalName::option);
    dom::Element& optgroup = appendElement(select, dom::LocalName::optgroup);
    dom::Element& grouped = appendElement(optgroup, dom::LocalName::option);
    dom::Element& twiceGrouped =
        appendElement(appendElement(optgroup, dom::LocalName::optgroup), dom::LocalName::option);
    dom::Element& inDatalist = appendElement(appendElement(select, dom::LocalName::datalist), dom::LocalName::option);
    dom::Element& inHr = appendElement(appendElement(select, dom::LocalName::hr), dom::LocalName::option);
    dom::Element& inOption = appendElement(direct, dom::LocalName::option);
    dom::Element& inDiv = appendElement(appendElement(select, dom::LocalName::div), dom::LocalName::option);
    dom::Element& alone = appendElement(appendElement(document, dom::LocalName::div), dom::LocalName::option);

    CHECK(dom::nearestAncestorSelect(direct) == &select);
    CHECK(dom::nearestAncestorSelect(grouped) == &select);
    CHECK(dom::nearestAncestorSelect(twiceGrouped) == nullptr);
    CHECK(dom::nearestAncestorSelect(inDatalist) == nullptr);
    CHECK(dom::nearestAncestorSelect(inHr) == nullptr);
    CHECK(dom::nearestAncestorSelect(inOption) == nullptr);
    CHECK(dom::nearestAncestorSelect(inDiv) == &select);
    CHECK(dom::nearestAncestorSelect(alone) == nullptr);
    // The insertion steps cached each answer.
    CHECK(dom::cachedNearestAncestorSelect(direct) == &select);
    CHECK(dom::cachedNearestAncestorSelect(grouped) == &select);
    CHECK(dom::cachedNearestAncestorSelect(twiceGrouped) == nullptr);
    CHECK(dom::cachedNearestAncestorSelect(inDiv) == &select);
    // The list of options holds the same options, in tree order.
    CHECK(dom::listOfOptions(select) == (std::vector<dom::Element*>{&direct, &grouped, &inDiv}));
}

// The removing steps clear the cache, for the removed option and for each option below a removed node.
TEST(optionRemovedLeavesItsSelect) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    dom::Element& option = appendElement(select, dom::LocalName::option);
    dom::Element& optgroup = appendElement(select, dom::LocalName::optgroup);
    dom::Element& grouped = appendElement(optgroup, dom::LocalName::option);

    dom::remove(option);
    CHECK(dom::cachedNearestAncestorSelect(option) == nullptr);
    dom::remove(optgroup);
    CHECK(dom::cachedNearestAncestorSelect(grouped) == nullptr);
    // Removing the select itself keeps its options' select: still their nearest.
    dom::append(optgroup, select);
    dom::remove(select);
    CHECK(dom::cachedNearestAncestorSelect(grouped) == &select);
}

// The insertion steps run for each node below the one inserted: options in an optgroup built apart, then inserted.
TEST(optionsBelowAnInsertedNodeFindTheirSelect) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    dom::Element& optgroup = makeElement(document, dom::LocalName::optgroup, {});
    dom::Element& first = appendElement(optgroup, dom::LocalName::option);
    dom::Element& second = appendElement(optgroup, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    CHECK(dom::cachedNearestAncestorSelect(first) == nullptr);

    dom::append(optgroup, select);
    CHECK(dom::cachedNearestAncestorSelect(first) == &select);
    CHECK(dom::cachedNearestAncestorSelect(second) == &select);
    CHECK_EQUAL(selectedPattern(select), "-x");
}

// A fragment's children each run their insertion steps as they go in.
TEST(optionsInAnInsertedFragmentFindTheirSelect) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    dom::DocumentFragment& fragment = document.createDocumentFragment();
    dom::Element& first = appendElement(fragment, dom::LocalName::option);
    dom::Element& second = appendElement(fragment, dom::LocalName::option);

    dom::append(fragment, select);
    CHECK(dom::cachedNearestAncestorSelect(first) == &select);
    CHECK(dom::cachedNearestAncestorSelect(second) == &select);
    CHECK_EQUAL(selectedPattern(select), "x-");
}

// A selected attribute sets the selectedness when appended, through the option's attribute change steps.
TEST(optionSelectedAttributeSetsSelectedness) {
    dom::Document document;
    CHECK(!dom::selectedness(makeElement(document, dom::LocalName::option, {})));
    CHECK(dom::selectedness(makeElement(document, dom::LocalName::option, {{.name = dom::LocalName::selected}})));
    // Only an HTML option: the same attribute on a div sets nothing.
    dom::Element& div = makeElement(document, dom::LocalName::div, {{.name = dom::LocalName::selected}});
    CHECK(!dom::selectedness(div));
}

// With none selected and a display size of 1, the first option that is not disabled, itself or by its optgroup.
TEST(selectSelectsTheFirstEnabledOption) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::disabled}});
    dom::Element& optgroup = appendElement(select, dom::LocalName::optgroup, {{.name = dom::LocalName::disabled}});
    appendElement(optgroup, dom::LocalName::option);
    appendElement(select, dom::LocalName::option);
    appendElement(select, dom::LocalName::option);
    CHECK_EQUAL(selectedPattern(select), "--x-");
}

// Of several selected, the last stays selected.
TEST(selectKeepsTheLastSelectedOption) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    appendElement(select, dom::LocalName::option);
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    appendElement(select, dom::LocalName::option);
    CHECK_EQUAL(selectedPattern(select), "--x-");
}

// Tree order decides, not insertion order: a selected option inserted before the selected one is the one deselected.
TEST(selectKeepsTheLastSelectedInTreeOrder) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    dom::Element& first = appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    dom::insert(makeElement(document, dom::LocalName::option, {{.name = dom::LocalName::selected}}), select, &first);
    CHECK_EQUAL(selectedPattern(select), "-x");
}

// A multiple attribute leaves every selectedness as it is, and selects none.
TEST(selectWithMultipleLeavesSelectedness) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select, {{.name = dom::LocalName::multiple}});
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    appendElement(select, dom::LocalName::option);
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    CHECK_EQUAL(selectedPattern(select), "x-x");
    CHECK(dom::displaySize(select) == 4);
}

// The display size: the size attribute when it parses, else 1, or 4 with multiple; only 1 selects an option.
TEST(selectDisplaySize) {
    dom::Document document;
    const auto sizeOf = [&](std::initializer_list<NamedValue> attributes) {
        return dom::displaySize(makeElement(document, dom::LocalName::select, attributes));
    };
    CHECK(sizeOf({}) == 1);
    CHECK(sizeOf({{.name = dom::LocalName::size, .value = u"3"}}) == 3);
    CHECK(sizeOf({{.name = dom::LocalName::size, .value = u" 0"}}) == 0);
    CHECK(sizeOf({{.name = dom::LocalName::size, .value = u"x"}}) == 1);
    CHECK(sizeOf({{.name = dom::LocalName::size, .value = u"-2"}, {.name = dom::LocalName::multiple}}) == 4);

    dom::Element& listBox =
        appendElement(document, dom::LocalName::select, {{.name = dom::LocalName::size, .value = u"3"}});
    appendElement(listBox, dom::LocalName::option);
    appendElement(listBox, dom::LocalName::option);
    CHECK_EQUAL(selectedPattern(listBox), "--");
    // A walk of the whole list, forced by a late attribute's reset, selects nothing either.
    dom::listOfOptions(listBox).front()->appendAttribute({.localName = dom::LocalName::disabled});
    CHECK_EQUAL(selectedPattern(listBox), "--");
}

// Removing the selected option selects the first enabled one left; removing another changes nothing.
TEST(selectRemovingTheSelectedOption) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::disabled}});
    dom::Element& second = appendElement(select, dom::LocalName::option);
    dom::Element& third = appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    appendElement(select, dom::LocalName::option);
    CHECK_EQUAL(selectedPattern(select), "--x-");

    dom::remove(second);
    CHECK_EQUAL(selectedPattern(select), "-x-");
    dom::remove(third);
    CHECK_EQUAL(selectedPattern(select), "-x");
    // The removed option keeps its selectedness.
    CHECK(dom::selectedness(third));
}

// A selected option moved to another select: the select it left selects its first enabled option, the one it joined
// deselects the option that was selected.
TEST(selectedOptionMovedBetweenSelects) {
    dom::Document document;
    dom::Element& from = appendElement(document, dom::LocalName::select);
    appendElement(from, dom::LocalName::option);
    dom::Element& moved = appendElement(from, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    dom::Element& to = appendElement(document, dom::LocalName::select);
    appendElement(to, dom::LocalName::option);
    CHECK_EQUAL(selectedPattern(from), "-x");
    CHECK_EQUAL(selectedPattern(to), "x");

    dom::append(moved, to);
    CHECK_EQUAL(selectedPattern(from), "x");
    CHECK_EQUAL(selectedPattern(to), "-x");
}

// The shortcut's walk: a list with no enabled option selects the first enabled option that joins later.
TEST(selectSelectsAnEnabledOptionJoiningLate) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::disabled}});
    appendElement(select, dom::LocalName::option, {{.name = dom::LocalName::disabled}});
    CHECK_EQUAL(selectedPattern(select), "--");
    appendElement(select, dom::LocalName::option);
    appendElement(select, dom::LocalName::option);
    CHECK_EQUAL(selectedPattern(select), "--x-");
}

// A selected attribute appended to an option already in a select: the attribute change steps reset the select, so the
// option selected before is deselected.
TEST(optionSelectedAttributeAppendedLate) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    appendElement(select, dom::LocalName::option);
    dom::Element& second = appendElement(select, dom::LocalName::option);
    CHECK_EQUAL(selectedPattern(select), "x-");
    second.appendAttribute({.localName = dom::LocalName::selected});
    CHECK_EQUAL(selectedPattern(select), "-x");
}
