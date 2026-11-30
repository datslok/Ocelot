#include "dom/microtask_queue.h"

namespace dom {

void MicrotaskQueue::performCheckpoint() {
    // Step 1.
    if (performingCheckpoint) {
        return;
    }
    // Step 2.
    performingCheckpoint = true;
    // Step 3. The currently running task is the event loop's, which does not exist yet.
    while (!microtasks.empty()) {
        std::function<void()> oldestMicrotask = std::move(microtasks.front());
        microtasks.pop_front();
        oldestMicrotask();
    }
    // The flag cleared, the checkpoint's last step.
    performingCheckpoint = false;
}

} // namespace dom
