#include "app/view_source_command.h"

#include "app/page_file.h"
#include "dom/document.h"

#include <memory>
#include <utility>

namespace app {

void addViewSourceCommand(core::CommandRegistry& registry, Picture& picture, std::optional<std::string> address,
                          const html::HtmlSettings& settings) {
    registry.add("view-source", "view-source", "Toggles the window between the page and its source.",
                 [&picture, &settings, shown = std::move(address)](const core::CommandArguments& arguments) mutable {
                     if (!arguments.empty()) {
                         return core::commandError("view-source takes nothing");
                     }
                     if (!shown) {
                         return core::commandError("No page is shown");
                     }
                     std::string next = toggledViewSource(*shown);
                     auto document = std::make_unique<dom::Document>();
                     if (const std::optional<std::string> error = readPage(next, settings, *document)) {
                         return core::commandError(*error);
                     }
                     picture.showPage(std::move(document));
                     shown = std::move(next);
                     return core::commandOk("Showing " + *shown);
                 });
}

} // namespace app
