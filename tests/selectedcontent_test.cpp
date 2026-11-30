#include "test.h"

#include "dom/document.h"
#include "dom/element_steps.h"
#include "dom/option_element.h"
#include "dom/select_element.h"
#include "dom/selectedcontent_element.h"
#include "dom/tree_printer.h"

#include <initializer_list>
#include <string>
#include <vector>

// The selectedcontent element: its disabledness and select, the copy of the selected option its own steps and the
// option's make, the microtask queue that runs the updates queued for later, and copies that never join a select.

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

void appendText(dom::Node& parent, std::u16string text) {
    dom::append(parent.nodeDocument().createText(std::move(text)), parent);
}

// A select in the document, its button holding a selectedcontent, as the WPT tests build it.
struct CustomSelect {
    dom::Element& select;
    dom::Element& selectedcontent;
};

CustomSelect makeCustomSelect(dom::Node& parent, std::initializer_list<NamedValue> attributes = {}) {
    dom::Element& select = appendElement(parent, dom::LocalName::select, attributes);
    dom::Element& selectedcontent =
        appendElement(appendElement(select, dom::LocalName::button), dom::LocalName::selectedcontent);
    return {.select = select, .selectedcontent = selectedcontent};
}

// An option with one text child, built apart and then inserted, so its post-connection steps see its child.
dom::Element& appendOption(dom::Node& parent, std::u16string text, std::initializer_list<NamedValue> attributes = {}) {
    dom::Element& option = makeElement(parent.nodeDocument(), dom::LocalName::option, attributes);
    appendText(option, std::move(text));
    dom::append(option, parent);
    return option;
}

} // namespace

// Microtasks run oldest first, those queued meanwhile in the same checkpoint, and a checkpoint inside one does nothing.
TEST(microtaskQueueRunsInOrder) {
    dom::MicrotaskQueue queue;
    std::string ran;
    queue.queue([&] {
        ran += 'a';
        queue.queue([&] { ran += 'c'; });
        // Refused: the rest wait until this one is done.
        queue.performCheckpoint();
        ran += 'A';
    });
    queue.queue([&] { ran += 'b'; });
    CHECK(queue.size() == 2);
    queue.performCheckpoint();
    CHECK_EQUAL(ran, "aAbc");
    CHECK(queue.size() == 0);
}

// The page's queue is its inert template document's too.
TEST(microtaskQueueSharedWithTemplateContents) {
    dom::Document document;
    dom::Element& templateElement = document.createElement(dom::Namespace::html, dom::LocalName::template_);
    dom::Document& inert = document.templateContents(templateElement)->nodeDocument();
    CHECK(&inert != &document);
    CHECK(&inert.microtaskQueue() == &document.microtaskQueue());
}

// Its select is the nearest; it is disabled inside an option, another selectedcontent or a second select.
TEST(selectedcontentDisabledness) {
    dom::Document document;
    dom::Element& body = appendElement(document, dom::LocalName::body);
    const CustomSelect custom = makeCustomSelect(body);
    CHECK(dom::cachedSelect(custom.selectedcontent) == &custom.select);
    CHECK(!dom::isSelectedcontentDisabled(custom.selectedcontent));

    dom::Element& inOption =
        appendElement(appendElement(custom.select, dom::LocalName::option), dom::LocalName::selectedcontent);
    CHECK(dom::isSelectedcontentDisabled(inOption));
    dom::Element& inSelectedcontent = appendElement(custom.selectedcontent, dom::LocalName::selectedcontent);
    CHECK(dom::isSelectedcontentDisabled(inSelectedcontent));
    dom::Element& inner = appendElement(custom.select, dom::LocalName::select);
    dom::Element& inInner = appendElement(inner, dom::LocalName::selectedcontent);
    CHECK(dom::isSelectedcontentDisabled(inInner));
    CHECK(dom::cachedSelect(inInner) == &inner);

    dom::Element& alone = appendElement(body, dom::LocalName::selectedcontent);
    CHECK(!dom::isSelectedcontentDisabled(alone));
    CHECK(dom::cachedSelect(alone) == nullptr);
    // The removing steps recalculate: out of the option, it is no longer disabled.
    dom::remove(inOption);
    CHECK(!dom::isSelectedcontentDisabled(inOption));
    CHECK(dom::cachedSelect(inOption) == nullptr);
}

// An option inserted with its children: its post-connection steps copy them, at once.
TEST(selectedcontentCopiesTheSelectedOption) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document);
    dom::Element& option = makeElement(document, dom::LocalName::option, {});
    appendText(option, u"x");
    appendText(appendElement(option, dom::LocalName::b), u"y");
    dom::append(option, custom.select);
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"x\"\n| <b>\n|   \"y\"\n");
    // A copy, not the option's own nodes.
    CHECK(custom.selectedcontent.firstChild() != option.firstChild());
}

// The copy leaves out scripts, SVG scripts, frames, iframes, embeds and objects, wherever they are in it.
TEST(selectedcontentCopyLeavesOutScriptsAndFrames) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document);
    dom::Element& option = makeElement(document, dom::LocalName::option, {});
    appendText(option, u"a");
    for (dom::LocalName name : {dom::LocalName::script, dom::LocalName::frame, dom::LocalName::iframe,
                                dom::LocalName::embed, dom::LocalName::object}) {
        appendElement(option, name);
    }
    dom::Element& div = appendElement(option, dom::LocalName::div);
    dom::Element& svg = document.createElement(dom::Namespace::svg, dom::LocalName::svg);
    dom::append(svg, div);
    dom::append(document.createElement(dom::Namespace::svg, dom::LocalName::script), svg);
    appendElement(div, dom::LocalName::script);
    appendText(option, u"b");
    dom::append(option, custom.select);
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"a\"\n| <div>\n|   <svg svg>\n| \"b\"\n");
}

// With no option selected, the selectedcontent is emptied.
TEST(selectedcontentClearedWithoutASelectedOption) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    appendOption(select, u"x", {{.name = dom::LocalName::disabled}});
    dom::Element& button = makeElement(document, dom::LocalName::button, {});
    dom::Element& selectedcontent = appendElement(button, dom::LocalName::selectedcontent);
    appendText(selectedcontent, u"old");
    dom::insert(button, select, select.firstChild());
    CHECK(selectedcontent.firstChild() == nullptr);
}

// A multiple select updates no selectedcontent.
TEST(selectedcontentLeftAloneInAMultipleSelect) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document, {{.name = dom::LocalName::multiple}});
    appendText(custom.selectedcontent, u"old");
    appendOption(custom.select, u"x", {{.name = dom::LocalName::selected}});
    document.microtaskQueue().performCheckpoint();
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"old\"\n");
}

// A disabled selectedcontent among the select's descendants is left as it is when the others are updated.
TEST(selectedcontentDisabledOneLeftAlone) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document);
    dom::Element& option = makeElement(document, dom::LocalName::option, {});
    appendText(option, u"x");
    dom::Element& inOption = appendElement(option, dom::LocalName::selectedcontent);
    appendText(inOption, u"keep");
    dom::append(option, custom.select);
    CHECK(dom::isSelectedcontentDisabled(inOption));
    CHECK_EQUAL(dom::printTree(inOption), "| \"keep\"\n");
}

// A select without a selectedcontent queues nothing when its selection changes.
TEST(selectedcontentNothingQueuedWithoutOne) {
    dom::Document document;
    dom::Element& select = appendElement(document, dom::LocalName::select);
    dom::Element& first = appendOption(select, u"a");
    appendOption(select, u"b");
    dom::remove(first);
    CHECK(document.microtaskQueue().size() == 0);
}

// The post-connection steps run only for nodes in a document: an update pending on a select outside one waits for
// the checkpoint, though an option is inserted meanwhile.
TEST(selectedcontentPostConnectionOnlyWhenConnected) {
    dom::Document document;
    dom::DocumentFragment& fragment = document.createDocumentFragment();
    const CustomSelect custom = makeCustomSelect(fragment);
    dom::Element& first = appendOption(custom.select, u"a");
    dom::remove(first);
    CHECK(document.microtaskQueue().size() == 1);
    appendOption(custom.select, u"b");
    CHECK(custom.selectedcontent.firstChild() == nullptr);
    document.microtaskQueue().performCheckpoint();
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"b\"\n");
}

// The parser runs the option's children parsed steps when it pops it, which copy the children it gave the option
// since the option went in.
TEST(selectedcontentCopiesWhenTheOptionsChildrenAreParsed) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document);
    dom::Element& option = appendElement(custom.select, dom::LocalName::option);
    appendText(option, u"x");
    CHECK(custom.selectedcontent.firstChild() == nullptr);
    dom::runChildrenParsedSteps(option);
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"x\"\n");
}

// Removing the selected option queues one update, as a microtask: the copy changes at the checkpoint, not before.
TEST(selectedcontentUpdatesAtTheCheckpointAfterARemoval) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document);
    dom::Element& first = appendOption(custom.select, u"a");
    dom::Element& second = appendOption(custom.select, u"b");
    appendOption(custom.select, u"c");
    document.microtaskQueue().performCheckpoint();
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"a\"\n");

    dom::remove(first);
    CHECK(document.microtaskQueue().size() == 1);
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"a\"\n");
    // The pending update covers a second removal: no second microtask.
    dom::remove(second);
    CHECK(document.microtaskQueue().size() == 1);
    document.microtaskQueue().performCheckpoint();
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"c\"\n");
}

// Nothing is copied while the select is not in a document; inserting it copies.
TEST(selectedcontentWaitsUntilConnected) {
    dom::Document document;
    dom::DocumentFragment& fragment = document.createDocumentFragment();
    const CustomSelect custom = makeCustomSelect(fragment);
    appendOption(custom.select, u"x");
    CHECK(document.microtaskQueue().size() == 0);
    CHECK(custom.selectedcontent.firstChild() == nullptr);
    dom::append(fragment, appendElement(document, dom::LocalName::body));
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"x\"\n");
}

// A selected attribute appended late resets the select, which updates the copy.
TEST(selectedcontentUpdatesOnAReset) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document);
    appendOption(custom.select, u"a");
    dom::Element& second = appendOption(custom.select, u"b");
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"a\"\n");
    second.appendAttribute({.localName = dom::LocalName::selected});
    CHECK_EQUAL(dom::printTree(custom.selectedcontent), "| \"b\"\n");
}

// Ours: an option inside a selectedcontent joins no select, so an option nested in the selected one is copied once,
// leaves the selection as it was, and queues no further copy.
TEST(selectedcontentCopiesNeverJoinTheSelect) {
    dom::Document document;
    const CustomSelect custom = makeCustomSelect(document);
    dom::Element& outer = makeElement(document, dom::LocalName::option, {{.name = dom::LocalName::selected}});
    dom::Element& div = appendElement(outer, dom::LocalName::div);
    appendOption(div, u"x", {{.name = dom::LocalName::selected}});
    dom::append(outer, custom.select);
    document.microtaskQueue().performCheckpoint();

    const dom::Element* copied = custom.selectedcontent.firstChild()->firstChild()->as<dom::Element>();
    REQUIRE(copied != nullptr);
    CHECK(dom::nearestAncestorSelect(*copied) == nullptr);
    CHECK(dom::listOfOptions(custom.select) == (std::vector<dom::Element*>{&outer}));
    CHECK(dom::selectedness(outer));
    CHECK(document.microtaskQueue().size() == 0);
}
