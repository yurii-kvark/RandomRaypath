# Known bug: freeze on window close

**Status:** open, not currently reproducible. Parked pending a stable repro.

## Symptom

Pressing the window close button (X) does not shut the app down. The window stays on screen and
stops repainting, the process never exits, and it has to be killed.

The close signal itself is wired correctly — `glfwWindowShouldClose` (`src/graphics/window/window.cpp`)
makes `draw_window` return `false`, `tick` returns `false`, and the loop in `logical_thread::operator()`
(`src/engine/logical_loop.cpp`) exits. The stall is in the teardown that follows. Because `main()`
parks in an unconditional `worker_t.join()`, a stalled worker hangs the whole process with no escape.

Everything — GLFW event pump, logic, Vulkan submit/present — runs on one `std::jthread`. There is
no thread pool and no `condition_variable` in `src/`, so the stall is a GPU/driver wait, not a CPU lock.

## Repro status

Not reproducible at time of writing, **including on the unmodified commit where it was first seen**
(`4a8543e`). The trigger is environment/timing dependent. Treat non-repro as expected for this bug
class, not as evidence that nothing is wrong.

## What is established vs. hypothesis

Established:
- The freeze happened, with the symptom above.
- It stopped happening. On both modified and unmodified code.

**Never established** — do not treat as settled:
- Which change, if any, stopped it. No single-variable bisect was ever run.
- Whether `4a8543e` (present mode → `IMMEDIATE`, `imageCount >= 3`) introduced it. The regression
  window was never bisected. It is a plausible trigger because the previous FIFO + 2-image setup
  made acquire block on vblank, which serialised frames and would mask candidate 1 below.

## Candidate causes

Ranked by how well they match the symptom, all unproven.

1. **`render_finished` indexed per frame slot instead of per swapchain image**
   (`src/graphics/rhi/renderer.h`, used in `draw_frame`). The `in_flight` fence proves the *submit*
   retired, never the *present* that waits on the same semaphore. With `k_frames_in_flight = 2` and
   ≥3 swapchain images, a frame slot is reused while the older present is still pending, which
   breaks the signal/wait pairing. A present then waits on a signal that never arrives, the queue
   never drains, and `vkDeviceWaitIdle` in `renderer::destroy()` blocks forever. This matches the
   symptom exactly — window up, process alive.
   *Addressed in code: `render_finished` is now a vector sized per swapchain image.*

2. **Scene cleanup destroys GPU objects that are still in flight.**
   `logic->cleanup()` in `src/engine/logical_loop.cpp` runs immediately after the loop exits, while
   the last submitted frame may still be executing. It reaches `pipeline_manager::destroy_pipeline`
   → `~object_2d_pipeline` → `destroy_pipeline()` / `destroy_buffers()`, none of which wait for the
   device. The only `vkDeviceWaitIdle` is later, inside `renderer::destroy()`, by which point those
   objects are gone. Violates VUID-vkDestroyPipeline-pipeline-00765 and the equivalents for
   `vkDestroyBuffer` / `vkDestroyDescriptorPool` / `vkDestroyImageView`.
   **Still open.** Real spec violation independent of the freeze; unproven as its cause. Fixing it
   needs a device drain reachable *before* `logic->cleanup()` — `renderer::destroy()` cannot provide
   it, because it is private and only runs from `~renderer`, which by scoping happens after cleanup.

3. **Swapchain result codes ignored.** `VK_SUBOPTIMAL_KHR` from acquire returned early *after* the
   semaphore was signalled, leaking a signalled `image_available` with no waiter; the next acquire on
   that slot then reused an already-signalled semaphore. `vkQueuePresentKHR`'s result was discarded
   entirely, so an out-of-date swapchain never recovered.
   *Addressed in code: SUBOPTIMAL falls through and marks `swapchain_dirty`; present result checked;
   recreate deferred to the next frame boundary.*

Also found and fixed while investigating, unrelated to the freeze but real: `pQueueFamilyIndices`
pointed at a block-scoped array already dead when `vkCreateSwapchainKHR` read it (fires only when
graphics and present queue families differ); `create_sync` ignored all return codes;
`recreate_swapchain` left stale `frame_submitted[]` / `frame_index`.

## Ruled out

`glfwWaitEvents()` in `window::draw_window` is **not** the X-button path. `glfwWindowShouldClose` is
checked before the zero-size check, and an X press both sets that flag and delivers an event, so the
wait always escapes.

It is a genuine bug for a different trigger: while iconified the worker never re-reaches the
`stop_t.stop_requested()` check, so nothing can stop it — remote `shutdown` and `signal_terminate()`
both fail. Nothing in the engine posts an empty event to break a blocking wait.
*Addressed in code: `glfwWaitEventsTimeout` instead of `glfwWaitEvents`.*

## How to hunt it next time

1. **Enable validation layers first.** There is a `// TODO: add vulkan debug module` in
   `src/graphics/rhi/renderer.cpp`. Wiring `VK_LAYER_KHRONOS_validation` into debug builds turns this
   whole class of bug from a timing-dependent hang into a deterministic error naming the exact call,
   every run, whether or not it hangs. All three candidates above are things the layer reports
   directly. This removes the need for the hang to reproduce at all, and is the single highest-value
   step.

2. **Record device and swapchain state on any occurrence.** These lines are already logged and are
   the most likely explanation for why it reproduced then and not now — this is a hybrid-graphics
   machine and the selected device varies between runs:
   ```
   renderer: Seleced GPU device [...]
   renderer: swapchain present mode ..., N images ..., extent ...
   ```

3. **Stress the suspected trigger** instead of closing an idle window. Candidate 1 needs frame-slot
   reuse while a present is pending, which is far likelier under a resize storm at high frame rate:
   resize continuously, or minimize/restore repeatedly, and close mid-resize.

4. **Localize the stall.** Either works:
   - Temporary teardown log markers at each step (loop exit → device drain → scene cleanup →
     each `renderer::destroy` substep → window destroy → join). A deadlock leaves the last line
     written sitting at the stall point; a hang produces no stacktrace on its own.
   - A debugger backtrace of the hung process. Where `kernel.yama.ptrace_scope` is `1`, attaching to
     a running process needs elevation — launch under the debugger instead.
