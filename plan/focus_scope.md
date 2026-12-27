# Focus scopes: architecture and implementation plan

Issue: #224 — add focus scopes: modal dialogs, multi-window focus isolation, focus restoration.
Depends on: #221 — rework the focus system (stale focus on removal, focusable policy, Tab traversal).

## 1. Background

Currently the focus system is a single global focus pointer:

- `ruis::context` holds one `std::weak_ptr<widget> focused_widget` and a private
  `set_focused_widget()` which flips the `widget::focused` flag and calls
  `widget::on_focus_change()`.
- `ruis::gui::send_key()` delivers a key event to the focused widget; the event bubbles
  up the widget tree via `widget::on_key_internal()` until consumed or the root is
  reached; unconsumed events fall back to `gui::default_key_handler`.
- `ruis::gui::send_character_input()` delivers character input to the focused widget if
  it is a `character_input_widget`.
- Focus is grabbed ad-hoc: `text_input::on_mouse_button()`,
  `ruis::window::on_mouse_button()` (`move_to_top()` + `post_to_ui_thread(focus())`).

This works for a single-window application, but there is no way to express that a
subtree of the widget tree (a modal dialog, a popup, a second window) must own
keyboard input exclusively, nor a way to restore focus to where it was when such a
subtree goes away.

## 2. Goals and non-goals

### Goals

1. Isolate keyboard focus into *focus scopes*: subtrees that own keyboard focus
   exclusively while they are the active (topmost) scope.
2. Modal dialogs (`ruis::touch::dialog`, and user-made modals) trap keyboard input:
   keys go only to widgets of the modal scope, and when the dialog closes focus
   returns to the scope (and widget) that was focused before.
3. Multi-window support: each `ruis::window` is a scope; activating a window makes
   its scope the active one without disturbing the focus state of other windows;
   focus is restored per-window on re-activation.
4. Global keyboard shortcuts keep working: key events still bubble up to the root
   widget as they do today — the scope determines the *starting point* of routing,
   not a barrier.
5. Scope-local Tab traversal: Tab/Shift-Tab moves focus to the next/previous
   focusable widget *within the active scope* only.
6. Keep the design simple and testable; no changes to the rendering path.

### Non-goals

- Pointer capture / mouse event routing: scopes govern *keyboard* focus. Mouse events
  continue to be routed by hit-testing/z-order as today; modal dimming + click proxy
  in `touch::dialog` already blocks clicks to widgets behind a modal.
- Thread safety of focus APIs: cross-thread focus changes go through
  `context::post_to_ui_thread()`; no locking is added.
- Input method / IME composition scopes.

## 3. Architecture

### 3.1 Concepts

A **focus scope** is a focus domain anchored to a widget:

```
focus_scope
├── primary_focus         weak_ptr<widget>   (the widget that currently has keyboard focus within this scope)
├── is_modal              bool               (a modal scope owns input exclusively while it is on top of the stack)
└── owner                 weak_ptr<widget>   (the scope's root widget, e.g. the window or dialog widget)
```

The scope does **not** need to know its parent scope: the ordering of scopes is
given entirely by the stack, and focus restoration works because every scope simply
retains its own `primary_focus` while it is dormant.

The **root scope** is owned by `ruis::context` and is active when the scope stack is
empty; it corresponds to "the whole application".

The **scope stack** is maintained by `ruis::context`: the top of the stack is the
**active scope** — the only scope whose `primary_focus` receives key events. Scopes
below the top are *dormant*: they keep their `primary_focus` intact (so focus is
restored when they become active again) but receive no key events. The purpose of
the stack is exactly this: remember what needs to be focused when the topmost scope
is closed.

### 3.2 Scopes are standalone objects, not widgets

- Scopes are standalone objects, not widgets. A widget *hosts* a scope via
  `widget::get_focus_scope()`.
- Scopes can be opened/closed dynamically without touching widget lifetime: a modal
  dialog widget can host a scope that is pushed when the dialog is shown and popped
  when it is closed, while the dialog widget itself is removed from the tree later.
- Not every widget is a scope candidate; only containers that semantically own input
  (windows, dialogs, overlays, context menus) are.
- The scope *stack* mirrors activation order, not the widget tree; there is no scope
  tree and scopes hold no parent links.

This keeps ruis's widget tree unchanged: no new base class is forced on widgets.
It is similar in spirit to WPF's `FocusScope`/`FocusManager` and Flutter's
`FocusScopeNode`, but simpler: Flutter needs a scope tree because it routes focus
*down* the tree; ruis routes focus *up* (bubbling), so a flat stack suffices.

### 3.3 API surface

Additions to `ruis::context`:

```cpp
class context {
    // ...
public:
    /**
     * @brief Open (push) a new focus scope for a widget.
     * The scope becomes the active scope: subsequent key events are routed to the
     * scope's primary focus (or to the scope's root widget if it has none).
     * @param owner - the widget the scope is anchored to (window, dialog, ...);
     *                it becomes the scope's root widget.
     * @param modal - whether the scope owns input exclusively while on top of the
     *                stack (no other scope may be activated while a modal scope is
     *                on the stack).
     * @return the opened scope.
     */
    utki::shared_ref<focus_scope> open_focus_scope(
        const std::weak_ptr<widget>& owner, bool modal = false);

    /**
     * @brief Close a focus scope and remove it from the stack.
     * Called when the scope's owner is closed/destroyed (e.g. a dialog's close(),
     * a window's destruction). After removal the scope below becomes active and its
     * retained primary focus receives key events again.
     */
    void close_focus_scope(const utki::shared_ref<focus_scope>& scope);

    /**
     * @brief Bring a scope to the top of the stack (activate it).
     * Used when a window is re-activated: its scope goes back to the top without
     * being re-opened.
     */
    void activate_focus_scope(const utki::shared_ref<focus_scope>& scope);

    /**
     * @brief The currently active (topmost) focus scope; the root scope if the
     * stack is empty.
     */
    focus_scope& get_active_scope() noexcept;
};
```

Note there is deliberately **no deactivate operation**: deactivating a window does
nothing to the stack (the window's scope stays where it is, dormant or not); only
activation (push/bring-to-top) and close/destruction (remove) mutate the stack.

Additions to `ruis::widget`:

```cpp
class widget {
public:
    /**
     * @brief Whether this widget can receive keyboard focus.
     * Checked by widget::focus() and by Tab traversal; prevents decorative or
     * non-interactive widgets from stealing focus. This subsumes the focusable
     * policy item of #221.
     */
    bool is_focusable = true; // or a policy enum if finer granularity is needed later

    /**
     * @brief Get the focus scope hosted by this widget.
     * Default implementation returns the scope of the nearest ancestor widget that
     * hosts one, or the root scope. Widgets that act as scope owners (window,
     * dialog, overlay, context menu) override this to return their own scope.
     */
    virtual utki::shared_ref<focus_scope> get_focus_scope() const;
};
```

Focus changes stay widget-centric: `widget::focus()`/`unfocus()` remain the public
API, but their implementation changes: instead of writing the single
`context::focused_widget`, they locate the widget's hosting scope
(`get_focus_scope()`) and set that scope's `primary_focus`. Focusing a widget that
does not belong to the active scope is a no-op in release builds and asserts in
debug builds (this prevents background windows from stealing focus).

### 3.4 Key event routing

`gui::send_key()` becomes:

1. Resolve the active scope `S = ctx().get_active_scope()`.
2. Resolve the focus target: `S.primary_focus.lock()`; if the scope has no focused
   widget (or it is dead), the target is the scope's root widget (`S.owner`).
3. Deliver the key event to the target widget via the existing `on_key_internal()`
   bubbling, **unchanged**: the event bubbles up through parents as usual, all the
   way to the root widget. The scope is not a barrier — this allows applications to
   catch and handle global keyboard shortcuts at the window/root level.
4. Unconsumed events fall back to `gui::default_key_handler` (unchanged).

**Tab handling:** the Tab key is handled by the active scope's root widget (its
default `on_key()` implementation, or the root scope's equivalent): it moves focus
to the next/previous focusable widget *within the scope* (tree order, wrapping
around, skipping non-focusable/invisible widgets). Since bubbling reaches the root
widget anyway, no special routing is needed — Tab simply isn't consumed by inner
widgets.

`gui::send_character_input()` does **not** bubble: it is delivered directly to the
active scope's focused widget (if it is a `character_input_widget`), and discarded
otherwise. Character input has no meaningful recipient above the focused widget.
The `dynamic_cast<character_input_widget*>` check stays as is (acceptable for event
frequency; see issue notes).

Mouse events are unchanged (hit-test based). Note for the future: a modal scope could
optionally also suppress mouse hit-testing outside its owner widget, but that is a
separate concern handled today by the dialog's dimming background + click proxy.

### 3.5 Scope lifecycle and ownership

- Scopes are held by `utki::shared_ref` by the opener (the widget that opened them,
  e.g. `window` or `dialog`) and by the context's stack as `weak_ptr`s. This avoids
  reference cycles (scope → owner widget → ... ) and lets the context cope with a
  scope being closed early: a stale stack entry is simply ignored/skipped (and cleaned
  up lazily).
- **Window lifecycle:**
  - on activation (first click / `move_to_top()`): push the window's scope onto the
    stack (or bring it to the top with `activate_focus_scope()` if it is already on
    the stack);
  - on deactivation (another window is activated): **do nothing** — the scope stays
    on the stack, dormant, keeping its `primary_focus`;
  - on close/destruction: remove the scope from the stack; the scope below becomes
    active and its retained `primary_focus` receives key events again.
- **Modal dialog lifecycle:** `touch::dialog` pushes a modal scope when shown and
  removes it in `close()`. When the modal scope is removed, focus automatically goes
  to the scope below with its retained focus — no explicit restoration bookkeeping
  is needed, because each scope remembers its own focus.
- While a modal scope is on the stack, activating other scopes (windows) is denied
  (`open_focus_scope`/`activate_focus_scope` on a non-modal owner is rejected or
  deferred until the modal is closed) — this is what makes the dialog modal.
- **Destruction safety:** all widget references in scopes are `weak_ptr`s, consistent
  with the existing focus storage. Widget destruction must clear its scope's
  `primary_focus` (this overlaps with the stale-focus-on-removal work in #221; the
  `widget::on_parent_change()` / `container::on_children_change()` hooks are the
  integration points). If the focused widget of the active scope dies, routing falls
  back to the scope's root widget (per §3.4 step 2).
- **Stack consistency:** if a window widget is destroyed while its scope is on the
  stack, the scope is removed during widget teardown (the window's destructor or
  `on_parent_change()` closes it), so the stack never holds dead scopes longer than
  one event dispatch.

### 3.6 Integration points

| Widget | Scope behaviour |
|---|---|
| root (dummy widget) | hosts the root scope, always present; handles Tab for the root scope |
| `ruis::window` | hosts a scope; pushed on activation (integrated with the existing `move_to_top()` + focus path in `window::on_mouse_button()`), brought to top on re-activation, removed on close/destruction; deactivation does nothing |
| `ruis::touch::dialog` | hosts a **modal** scope; pushed when shown, removed in `close()`; Escape handling stays via its key proxy; focus returns to the scope below when closed |
| `ruis::overlay` | optional: can host a scope for transient overlays (popups, completers) |
| context menu (`ruis::context_menu`, touch variant) | optional: modal scope while shown; first iteration can keep current behaviour |
| `ruis::gui` | routing changes in `send_key()`/`send_character_input()`; probe command `for_active_scope` for testing |

### 3.7 Interaction with #221

#221 (focus system rework) is blocked by this issue. Once scopes exist, #221 items
land on top of the scope model:

- **Focusable policy** (#221 §2): resolved here — a `is_focusable` flag on `widget`
  (see §3.3), enforced by `widget::focus()` and by Tab traversal.
- **Tab traversal** (#221 §3): resolved here — Tab is handled by the active scope's
  root widget and moves focus within the scope only (§3.4).
- **Stale focus on removal** (#221 §1): scope `primary_focus` is cleared when the
  widget is removed from the tree — the same hook that fixes the global-focus case
  fixes the per-scope case, since focus now lives in scopes.

## 4. Implementation plan

### Phase 1: scope infrastructure (no behaviour change)

1. New header/source `src/ruis/focus_scope.hpp/.cpp` (add via the add-new-source-file
   skill): `focus_scope` class with `primary_focus`, `is_modal`, `owner`.
2. `widget`: add `is_focusable` flag and `get_focus_scope()` virtual (default:
   enclosing scope / root scope).
3. `context`: scope stack, `open_focus_scope()`, `close_focus_scope()`,
   `activate_focus_scope()`, `get_active_scope()`; root scope created in the context
   constructor.
4. Unit tests: stack push/remove/bring-to-top, nesting, stale entries, root scope
   default, modal rejection of activation.
   (Harness: `tests/harness/util/dummy_context` may need a root-scope accessor.)

### Phase 2: routing through scopes

5. Rework `context::set_focused_widget()` internals: focus now sets the *hosting
   scope's* `primary_focus` via `widget::get_focus_scope()`; `widget::focus()`
   checks `is_focusable` and the active scope. Keep the public
   `focus()`/`unfocus()`/`is_focused()` API unchanged.
6. `gui::send_key()`: route via the active scope's focus (fallback: scope root
   widget); bubbling up to the root widget stays as is; `default_key_handler`
   fallback unchanged. `gui::send_character_input()`: deliver directly to the active
   scope's focused widget, no bubbling.
7. Tab handling: scope root widget moves focus to the next/previous focusable widget
   within the scope, with wrap-around.
8. Probe: `for_active_scope` command; extend `for_focused` to report the active
   scope's primary focus (keeps `tests/unit/src/probe/*` working).
9. Unit tests: keys go to the active scope's focus; bubbling reaches root (global
   shortcut scenario); character input is direct-only; Tab stays within scope;
   fallback to scope root widget when no focus.

### Phase 3: window scopes

10. `ruis::window`: host a scope; push on activation (integrate with the existing
    `move_to_top()` + focus path in `window::on_mouse_button()`); bring to top on
    re-activation; remove on close/destruction; deactivation does nothing.
11. Tests: two windows, focus isolated per window, keys routed per activated window,
    per-window focus retention across activation switches.

### Phase 4: modal dialogs

12. `ruis::touch::dialog`: host a modal scope pushed on show, removed in `close()`.
13. Verify focus returns to the scope below (and its retained widget) after close.
14. Tests: dialog traps keys; Escape still closes; focus returns after close; nested
    dialogs (modal over modal); activation of other windows denied while modal is up.

### Phase 5: documentation and cleanup

15. Document in `doc/` (new page `focus_scopes.md` linked from `doc/README.adoc`)
    and cross-reference from the wiki if applicable.
16. Remove now-dead single-focus assumptions if any remain; run lint and full tests.

Each phase is independently mergeable; phases 1–2 change no visible behaviour for
single-window apps, which keeps regression risk low.

## 5. Testing strategy

- Unit tests under `tests/unit/src/` (new `focus_scope.cpp`), using the existing
  harness (`tests/harness/util/dummy_context`).
- Probe-based tests (`tests/unit/src/probe/`) for `for_active_scope` and focus
  state after open/close.
- Manual verification with an example app if one exists in the monorepo
  (`apps/`): two windows + a modal dialog.

## 6. Open questions

1. Should `open_focus_scope()` be callable by user code directly, or only by
   framework widgets (window/dialog)? Proposal: public API — user-made modals need
   it; framework widgets use it internally.
2. Should a modal scope also block *mouse* hit-testing outside its owner? Out of
   scope for now (dimming + click proxy covers `touch::dialog`), but worth revisiting
   if user-made modals appear.
3. Scope stack entries as `weak_ptr` vs `shared_ref`: proposal is `weak_ptr` in the
   stack with lazy cleanup; revisit if lifetime bugs appear in testing.
4. `is_focusable`: bool vs a policy enum (Qt-style NoFocus/TabFocus/StrongFocus/
   ClickFocus)? Proposal: start with a bool, extend to an enum only if a use case
   appears.