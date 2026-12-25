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

1. Isolate keyboard focus into *focus scopes*: subtrees that own keyboard input
   exclusively while they are the active scope.
2. Modal dialogs (`ruis::touch::dialog`, and user-made modals) trap keyboard input:
   keys never reach widgets behind the dialog, and focus returns to the previously
   focused widget when the dialog closes.
3. Multi-window support: each `ruis::window` is a scope; activating a window moves
   keyboard focus into that window's scope without disturbing the focus state of
   other windows; per-window focus restoration on re-activation.
4. Scope-local Tab traversal: Tab/Shift-Tab navigation (once implemented, #221) is
   confined to the active scope.
5. Keep the design simple and testable; no changes to the rendering path.

### Non-goals

- Pointer capture / mouse event routing: scopes govern *keyboard* focus. Mouse events
  continue to be routed by hit-testing/z-order as today; modal dimming + click proxy
  in `touch::dialog` already blocks clicks to widgets behind a modal.
- Thread safety of focus APIs: cross-thread focus changes go through
  `context::post_to_ui_thread()`; no locking is added.
- Input method / IME composition scopes.

## 3. Architecture

### 3.1 Concepts

A **focus scope** is an isolated focus domain anchored to a widget:

```
focus_scope
├── parent_scope          weak_ptr<focus_scope>   (null for the root scope)
├── primary_focus         weak_ptr<widget>        (the widget that currently has keyboard focus within this scope)
├── is_modal              bool                    (a modal scope traps input and blocks scopes below it)
└── owner                 weak_ptr<widget>        (the widget the scope is anchored to, e.g. the window or dialog)
```

The **root scope** is owned by `ruis::context` and is always active when the scope
stack is empty; it corresponds to "the whole application".

The **scope stack** is maintained by `ruis::context`: a `std::vector` of
`utki::shared_ref<focus_scope>` (or `weak_ptr`s — see §3.5 ownership). The top of the
stack is the **active scope**: the only scope that receives keyboard input. Scopes
below the top of the stack are *dormant*: they retain their `primary_focus` (so focus
can be restored) but receive no key events.

### 3.2 Scope tree vs widget tree

The scope tree mirrors (a subtree of) the widget tree, but is **not** the same thing:

- Scopes are standalone objects, not widgets. A widget *hosts* a scope via
  `widget::get_focus_scope()`.
- Scopes can be opened/closed dynamically without touching widget lifetime: a modal
  dialog widget can host a scope that is pushed when the dialog is shown and popped
  when it is closed, while the dialog widget itself is removed from the tree later.
- Not every widget is a scope candidate; only containers that semantically own input
  (windows, dialogs, overlays, context menus) are.

This mirrors WPF's `FocusScope` (attached to a visual but logically separate) and
Flutter's `FocusScopeNode` (a separate tree node). It also keeps ruis's widget tree
unchanged: no new base class is forced on widgets.

### 3.3 API surface

Additions to `ruis::context`:

```cpp
class context {
    // ...
public:
    /**
     * @brief Open (push) a new focus scope for a widget.
     * The scope becomes the active scope: subsequent key events are routed to the
     * scope's primary focus, bubbling up within the scope only.
     * @param owner - the widget the scope is anchored to (window, dialog, ...).
     * @param modal - whether the scope traps keyboard input exclusively; modal
     *                scopes block all scopes below them in the stack.
     * @return the opened scope.
     */
    utki::shared_ref<focus_scope> open_focus_scope(
        const std::weak_ptr<widget>& owner, bool modal = false);

    /**
     * @brief Close (pop) a focus scope.
     * The scope must be at the top of the stack. On close, focus is restored to the
     * widget that was focused in the parent scope when the scope was opened.
     */
    void close_focus_scope(const utki::shared_ref<focus_scope>& scope);

    /**
     * @brief The currently active (topmost) focus scope; the root scope if the
     * stack is empty.
     */
    focus_scope& get_active_scope() noexcept;
};
```

Additions to `ruis::widget`:

```cpp
class widget {
public:
    /**
     * @brief Get the focus scope hosted by this widget, if any.
     * Default implementation returns the widget's enclosing scope (the scope of the
     * nearest ancestor widget that hosts one, or the root scope). Widgets that act
     * as scope boundaries (window, dialog, overlay, context menu) override this to
     * return their own scope.
     */
    virtual utki::shared_ref<focus_scope> get_focus_scope() const;

    /**
     * @brief Resolve the widget that owns keyboard focus within a given scope:
     * the scope's primary focus if set and alive, otherwise nullptr.
     */
    // internal helper used by gui routing
};
```

Focus changes stay widget-centric: `widget::focus()`/`unfocus()` remain the public
API, but their implementation changes: instead of writing the single
`context::focused_widget`, they locate the widget's hosting scope
(`get_focus_scope()`) and set that scope's `primary_focus`. Focusing a widget that
does not belong to the active scope tree is a no-op in release builds and asserts in
debug builds (this prevents background windows from stealing focus).

### 3.4 Key event routing

`gui::send_key()` becomes:

1. Resolve the active scope `S = ctx().get_active_scope()`.
2. Resolve the focus target: `S.primary_focus.lock()`; if null, the event goes to the
   root scope's default handler path (see step 5).
3. Deliver the key event to the target widget via `on_key_internal()`-style bubbling,
   **stopping at the boundary of `S`**: the walk goes target → parent → ... → the
   widget hosting `S` (inclusive). It never continues above the scope boundary.
4. If consumed, done. If not consumed, continue bubbling? No — per the scope model,
   bubbling stops at the scope boundary; unconsumed events go to step 5.
5. Unconsumed events fall back to `gui::default_key_handler` (unchanged).

`gui::send_character_input()` follows the same resolution: the active scope's primary
focus; the `dynamic_cast<character_input_widget*>` check stays as is (see #224 issue
notes — acceptable for event frequency).

Mouse events are unchanged (hit-test based). Note for the future: a modal scope could
optionally also suppress mouse hit-testing outside its owner widget, but that is a
separate concern handled today by the dialog's dimming background + click proxy.

### 3.5 Scope lifecycle and ownership

- Scopes are held by `utki::shared_ref` by the opener (the widget that opened them,
  e.g. `window` or `dialog`) and by the context's stack as `weak_ptr`s. This avoids
  reference cycles (scope → owner widget → ... ) and lets the context cope with a
  scope being closed early: a stale stack entry is simply ignored/skipped (and cleaned
  up lazily).
- `open_focus_scope()` pushes onto the stack; `close_focus_scope()` pops. Closing a
  non-top scope is an error (assert in debug; no-op + error log in release) to keep
  the stack invariant simple. In practice widgets always close their own scope in
  reverse order.
- **Focus restoration:** when scope `S` is pushed, `S` records the parent scope's
  `primary_focus` (the "restore slot"). When `S` is popped, the restore slot's widget
  is re-focused if still alive and attached to the tree; otherwise focus falls back to
  the parent scope's traversal default (or nothing).
- **Destruction safety:** all widget references in scopes are `weak_ptr`s, consistent
  with the existing focus storage. Widget destruction must clear its scope's
  `primary_focus` (this overlaps with the stale-focus-on-removal work in #221; the
  `widget::on_parent_change()` / `container::on_children_change()` hooks are the
  integration points).
- **Stack consistency on window close:** if a window widget is destroyed while its
  scope is on the stack, the scope is popped during widget teardown (the window's
  destructor or `on_parent_change()` closes it), so the stack never holds dead scopes
  longer than one event dispatch.

### 3.6 Integration points

| Widget | Scope behaviour |
|---|---|
| root (dummy widget) | hosts the root scope, always present |
| `ruis::window` | hosts a scope; opened when the window is activated (first click / `move_to_top()`), closed when the window is hidden or closed; focus restored per-window on re-activation |
| `ruis::touch::dialog` | hosts a **modal** scope; opened in the constructor/`on_add` (when shown), closed in `close()`; Escape handling stays via its key proxy, but all other keys are trapped by the scope |
| `ruis::overlay` | optional: can host a scope for transient overlays (popups, completers) |
| context menu (`ruis::context_menu`, touch variant) | optional: modal scope while shown; first iteration can keep current behaviour |
| `ruis::gui` | routing changes in `send_key()`/`send_character_input()`; probe command `for_active_scope` for testing |

### 3.7 Interaction with #221

#221 (focus system rework) is blocked by this issue. Once scopes exist, #221 items
land on top of the scope model:

- **Focusable policy** (#221 §2): enforced at `widget::focus()`; a non-focusable
  widget cannot become a scope's `primary_focus`.
- **Tab traversal** (#221 §3): the traversal chain is computed *within the active
  scope*; Tab never crosses a scope boundary.
- **Stale focus on removal** (#221 §1): scope `primary_focus` is cleared when the
  widget is removed from the tree — the same hook that fixes the global-focus case
  fixes the per-scope case, since focus now lives in scopes.

## 4. Implementation plan

### Phase 1: scope infrastructure (no behaviour change)

1. New header/source `src/ruis/focus_scope.hpp/.cpp` (add via the add-new-source-file
   skill): `focus_scope` class with `parent_scope`, `primary_focus`, `is_modal`,
   `owner`, `restore_focus` slot.
2. `context`: scope stack, `open_focus_scope()`, `close_focus_scope()`,
   `get_active_scope()`; root scope created in the context constructor.
3. `widget::get_focus_scope()` virtual (default: enclosing scope / root scope).
4. Unit tests: stack push/pop, nesting, stale entries, root scope default.
   (Harness: `tests/harness/util/dummy_context` may need a root-scope accessor.)

### Phase 2: routing through scopes

5. Rework `context::set_focused_widget()` internals: focus now sets the *active
   scope's* `primary_focus` via the widget's hosting scope; `widget::focus()`
   resolves its scope first. Keep the public `focus()`/`unfocus()`/`is_focused()`
   API unchanged.
6. `gui::send_key()` / `send_character_input()`: route via the active scope with
   bubbling bounded at the scope boundary; `default_key_handler` fallback unchanged.
7. Probe: `for_active_scope` command; extend `for_focused` to report the active
   scope's primary focus (keeps `tests/unit/src/probe/*` working).
8. Unit tests: keys go only to the active scope's focus; bubbling stops at boundary;
   character input routing; fallback handler.

### Phase 3: window scopes

9. `ruis::window`: host a scope; open on activation (integrate with the existing
   `move_to_top()` + focus path in `window::on_mouse_button()`), close on hide/close;
   per-window focus restoration.
10. Tests: two windows, focus isolated per window, keys trapped in the activated
    window, restoration on re-activation.

### Phase 4: modal dialogs

11. `ruis::touch::dialog`: host a modal scope opened on show, closed in `close()`.
12. Focus restoration to the widget focused before the dialog opened.
13. Tests: dialog traps keys; Escape still closes; focus returns after close; nested
    dialogs (modal over modal).

### Phase 5: documentation and cleanup

14. Document in `doc/` (new page `focus_scopes.md` linked from `doc/README.adoc`)
    and cross-reference from the wiki if applicable.
15. Remove now-dead single-focus assumptions if any remain; run lint and full tests.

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
4. Naming: `focus_scope` vs `input_scope` vs `keyboard_scope`. `focus_scope` matches
   WPF/Flutter terminology.