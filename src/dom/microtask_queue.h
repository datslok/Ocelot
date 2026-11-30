#pragma once

#include <cstddef>
#include <deque>
#include <functional>
#include <utility>

namespace dom {

// https://html.spec.whatwg.org/multipage/webappapis.html#microtask-queue, for one page: its document and the inert
// document of its template contents share it. A stand-in until the event loop (page/, phase 7) owns the queue; until
// then whoever ends a task performs the checkpoint (html::parseDocument, when parsing ends). Microtasks never run JS
// yet, so nothing they do can reach the page's script.
class MicrotaskQueue {
public:
    // https://html.spec.whatwg.org/multipage/webappapis.html#queue-a-microtask
    void queue(std::function<void()> microtask) {
        microtasks.push_back(std::move(microtask));
    }

    // https://html.spec.whatwg.org/multipage/webappapis.html#perform-a-microtask-checkpoint: every microtask, those
    // queued meanwhile too, oldest first; a checkpoint inside one does nothing, as the spec's flag says. The steps
    // between the loop and clearing the flag (rejected promises, IndexedDB, cleaning up) come with JS.
    void performCheckpoint();

    std::size_t size() const {
        return microtasks.size();
    }

private:
    std::deque<std::function<void()>> microtasks;
    bool performingCheckpoint = false;
};

} // namespace dom
