## FEATURE: lugha-gtk on Lugha v18: pinned handles, `direct` callbacks with sendable captures, and a GTK loop the program's pinned task drives, handing signals over as messages

## OBJECTIVE

lugha-gtk builds and its tests pass on lughac 0.18 (0.18.24 here). Today nothing compiles: every callback extern lacks `direct`/`spawned` (E0435), and every signal handler captures a `Ref`, a widget or a closure, which a `direct` callback may no longer do (E0475, PRP-249 in lugha: C may call a `direct` callback from a thread of its own, so its captures must be `Sendable`). The user chose to follow v18's model rather than change lughac. lugha-gtk 0.2.0, breaking.

```
import gtk { Application, Box, Button, Label, Window, run };

enum Msg { Add }

fun main(console: Console, fs: Fs, net: Net): i32 {
    run("org.lugha.counter", fs, net, fun(a: Application) {
        let window = Window.new(a, "Counter", 320, 160);
        let label = Label.new("0");
        let button = Button.new("add one");
        let count = Ref.new(0);                       // fine: only the loop's own code touches it
        let inbox = a.inbox(fun(m: Msg) {             // runs on the loop, not inside C: may capture anything
            count.update(fun(n) = n + 1);
            label.set_text("{count.get()}");
        });
        button.on_click(inbox, Msg.Add);              // GTK's handler only posts Msg.Add
        let content = Box.column([label, button]);
        content.margin(24);
        window.set_child(content);
        window.present();
    })
}
```

## CONTEXT

- **What v18 requires (lugha CHANGELOG, milestones 214–217; PRPs 246, 247, 249):**
  - Every callback says how it runs: `direct fun(…)` during C's call (may not wait), `spawned fun(…)` as a task in the registering scope, `realtime fun(…)`.
  - A `direct` or `spawned` callback's captures must be `Sendable`: no `Ref`, no plain `fun(…)` value, no pinned handle.
  - `extern type GtkWidget pinned;` keeps a handle on the thread that made it; it is never `Sendable`. `scope ui pinned { … }` keeps its body and tasks on one worker: the main thread when `main` opens it.
  - Process lockdown: C runs under the kernel limits of what `main` took. GTK needs files (fonts, icons, the display socket's path) and a socket (Wayland, D-Bus): `main` must take `fs: Fs` and `net: Net`, or GTK prints "Failed to open display".
  - `std.env` is gone (`Env` is a capability), `println` needs a `Console`, a variant in a pattern takes a leading dot. A plain `@test`'s `Env` is empty and its `Net` loopback-only, so tests needing a display are `@test(integration)` (`lughac test --integration`).
- **Why not `spawned`:** a spawned callback's task runs on the registering scope's worker, and GTK holds the main thread inside `g_application_run`, a C call, so the task would never run (lugha's TODO lists "guest mode for loop-owning frameworks" as later). And its captures must be `Sendable` too, so it gains nothing.
- **The consequence:** a GTK handler can never touch a widget it captured, nor shared state. The only shape left is the one kivuli already has: handlers post messages; code that owns the widgets applies them. That code runs in the pinned task, in Lugha, outside any C call, so it may capture anything.
- **Spike (scratchpad, lughac 0.18.24, GNOME Wayland, four workers):** `pinned` `GtkApplication`/`GtkWidget` in `scope ui pinned`; `g_application_register` + `g_application_activate`; a loop of `g_main_context_iteration(NULL, TRUE)` and `rx.try_recv()`; `activate`, `clicked` (emitted) and a `g_timeout_add_full` timer each posted through a `direct` callback capturing a `Sender`, carrying a string GTK gave; a task on another worker sending and calling `g_main_context_wakeup(NULL)` woke the blocked loop. All arrived, in order; the scope ended `Ok`; `LUGHA_LOCKDOWN=report`: "net held, proc refused, fs held".
- **A lughac bug found on the way (to report in lugha's BUGS.md):** `select { m = rx.recv() => m, default => None }` returning a received heap value (a built string, an enum carrying one) gives freed memory: garbage, then `panic: use of freed memory`. No C involved; using the value inside the arm works. lugha-gtk drains with `try_recv`, which is the right call anyway.
- **Changes:** `src/raw.la` (handles `pinned`, every callback `direct`, new loop externs), `src/app.la` (the loop, `inbox`), `src/widgets.la` (handlers post messages), C helpers where a callback captured a function value, every file in `test/`, `examples/`, `README.md`, `lugha.toml` (0.2.0). **Creates:** `src/c/loop.c`, `test/loop.la`.

## REQUIREMENTS

### Must Do

- **Handles pinned:** every GObject handle (`GtkApplication`, `GtkWidget`, `GtkTextBuffer`, `GMenu`, `GSimpleAction`, `GdkTexture`, …) is `pinned`, since GTK allows them only on the main thread. `GBytes` and `GMainContext`-free calls stay unpinned where GLib allows any thread.
- **Every callback `direct`:** `connect_widget`, `connect_app`, `connect_notify`, `connect_action`, `g_timeout_add_full`, `on_finalized`, `lgtk_*_on_*`, `gtk_callback_action_new`, `lgtk_file_dialog_choose` and the rest keep their shapes, with `direct` before `fun`. Their closures may capture only `Sendable` values; the documented way is an `Inbox`.
- **The loop (`gtk.app`):**
  - `run(id, fs, net, setup)`: `fs` and `net` are taken so `main` holds them (lockdown), and otherwise unused. Opens `scope ui pinned`, makes the application, registers it, activates it (or opens, with `G_APPLICATION_HANDLES_OPEN` and files given), calls `setup(app)` from Lugha on activation, then loops: one `g_main_context_iteration(NULL, TRUE)`, then every inbox drained, until the application ends. Returns the exit status.
  - It ends when `app.quit()` was called, or when it has no windows and no `hold` left once activation has run (GApplication's own rule, which its private use count enforces inside `g_application_run`; we keep it with `gtk_application_get_windows` and our own hold count).
  - A second instance (`g_application_get_is_remote`) forwards its activation or files to the first and returns 0 at once, as `g_application_run` does.
  - `app.inbox<M: Sendable>(handle: fun(M)): Inbox<M>`: a channel whose messages the loop hands to `handle`, in order, after each iteration. `Inbox<M>` is `Sendable` (a `Sender<M>`), so GTK handlers and other tasks capture it. `inbox.send(m)` never waits (unbounded) and wakes GLib's loop (`g_main_context_wakeup`, which GLib allows from any thread), so a message from a task on another worker is handled at once.
  - A panic in a `direct` callback fails the `ui` scope (v18's rule); `run` reports it as exit 101, as the old `g_application_run` path ended the program.
- **Widget methods (`gtk.widgets`):** `on_click(inbox, msg)` posts `msg`; `on_change(inbox)` and `on_activate(inbox)` post the text to an `Inbox<string>` (a `fun(string): M` parameter is a plain function value, never `Sendable`). Each wrapper implements `Widget` explicitly (v18: an interface is met only by `impl`), keeping a public `handle` of its own.
- **Tasks on other workers:** a `Scope` can't be captured, so `setup` can't start them. `Inbox<M>.new()` makes an inbox and its `Letters` before `run`; tasks started in a scope around `run` get the inbox, and `setup` attaches the letters with `app.receive(letters, handle)` (`inbox(handle)` is both at once).
- **`lgtk_window_on_front`, `lgtk_application_on_open`, `lgtk_file_dialog_choose`:** keep their C side; their Lugha callbacks become `direct` and post to an inbox in the tests and README.
- **Tests:** every display test becomes `@test(integration)` taking `env: Env, fs: Fs, net: Net`, skipping without `DISPLAY`/`WAYLAND_DISPLAY`. Synchronous checks inside `setup` keep their `Ref`s (setup is plain Lugha); every check that waited on a signal or timer receives it through an inbox. Tests that need no display stay plain.
- **Version 0.2.0**, the README's requirements (lughac 0.18, `allow = ["ffi"]`, `main` taking `fs` and `net`) and its examples rewritten; the coverage table gains a 0.2.0 line naming the break.

### Must NOT Do

- Change lughac: the user chose v18's model as it is.
- Use `spawned` callbacks or poll GTK without blocking (`g_main_context_iteration(NULL, FALSE)` in a spin): the loop blocks in GLib and is woken.
- Keep a compatibility layer for the old closure-taking signatures: they can't compile on v18.
- Migrate kivuli or Rapidkoi: their own PRPs, after this.

## DESIGN

- `src/c/loop.c`: `lgtk_loop_start(app, argv)` (register; remote → forward and say so; else activate or open), `lgtk_loop_iterate()` (one blocking iteration), `lgtk_loop_wake()` (`g_main_context_wakeup(NULL)`), `lgtk_application_window_count(app)`.
- `gtk.app`: `Application { ptr, quitting: Ref<bool>, held: Ref<i32>, drains: Ref<Drain[]> }`: not `Sendable`, never leaves the `ui` task. `inbox` pushes a drain `fun() { loop { match rx.try_recv() { .Ready(m) => handle(m), _ => break } } }`. Activation reaches the loop as a message on an internal inbox, so `setup` runs from the loop, never inside C.
- Messages a handler posts while the loop drains are handled in the same pass (drains repeat until all are empty), so a handler that emits a signal synchronously sees its effect before the next iteration blocks.
- The loop yields (`task.yield_now()`) before each blocking iteration: a `direct` callback's panic fails the scope, but its cancellation lands only at a pause, and a loop's turn alone isn't one here (found building: without it the program hung in GLib).
- `Posting` (`inbox.letter(msg)`): a `Sendable` interface value for a message bound for an inbox, so a generic function builds its callback in a plain one (`Button.on_click`): lughac 0.18.24 refuses any closure passed as a C callback inside a generic function (filed in lugha's BUGS.md).

## TESTS

- [x] `test/loop.la` (new): activation runs `setup` once, from the loop; a signal emitted from `setup` reaches its inbox; a GTK timer's message arrives; a task on another worker sends and the loop wakes within 100 ms with no GTK event; `quit()` ends `run` with 0; no windows and no hold ends it; a panic in a `direct` callback ends the program with 101 (checked by a scratch program: a test can't expect a panic).
- [x] Every existing test file, migrated, passing with `lughac test --integration`: 60 tests. Checks that a handler ran *during* a GTK call (finalization, notify, `toggled`) send on a plain channel and drain it right after the call, keeping their old expectations; the rest post to inboxes.
- [x] Lockdown: `run` from a `main` taking `fs` and `net` opens the display (`LUGHA_LOCKDOWN=report`: "net held, proc refused, fs held"); without them GTK prints "Failed to open display".
- [ ] By eye: `lughac run examples/counter.la` counts; `examples/greeter.la` greets. (Both start and stay up with no warnings; clicking is the user's check.)

## ACCEPTANCE

- [x] `lughac check src/lib.la` clean; `lughac test --integration` passes every file in `test/` (60 tests; plain `lughac test`: 3 pass, 57 skipped).
- [x] README and examples on the new API; 0.2.0 in `lugha.toml` and the table.
- [x] The `select` bug written up for lugha (BUGS.md there, with the repro), with the user's go; and the generic-closure bug found while building. On lugha's local branch `chore/bugs-select-value`, not merged.
- [ ] Tagged `v0.2.0` and pushed only with the user's go.
