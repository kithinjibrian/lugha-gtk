# lugha-gtk

GTK 4 for [Lugha](https://github.com/kithinjibrian/lugha): windows and widgets as Lugha types with methods, and a loop driven from Lugha that hands what GTK's handlers post to the code that owns the widgets.

```
import gtk { Application, Box, Button, Label, Window, run };

enum Msg {
    Add,
}

fun main(fs: Fs, net: Net): i32 {
    run("org.lugha.counter", fs, net, fun(a: Application) {
        let window = Window.new(a, "Counter", 320, 160);
        let label = Label.new("0");
        let button = Button.new("add one");
        let count = Ref.new(0);
        let inbox = a.inbox(fun(m: Msg) {
            match m {
                .Add => {
                    count.update(fun(n) = n + 1);
                    label.set_text("{count.get()}");
                }
            }
        });
        button.on_click(inbox, Msg.Add);
        let content = Box.column([label, button]);
        content.margin(24);
        window.set_child(content);
        window.present();
    })
}
```

## How it runs (0.2.0, Lugha v18)

- **Handlers post, the loop reacts.** A GTK handler is a `direct` callback, and Lugha v18 lets one capture only `Sendable` values: never a widget (GTK's handles are `pinned` to the main thread), a `Ref` or a closure. So a handler posts a message to an `Inbox`, and `run`'s loop hands it to the inbox's handler, which may touch anything.
- **`setup` and inbox handlers are plain Lugha,** run by the loop in a pinned scope on the main thread, never inside a GTK call: they may capture widgets and `Ref`s. A message is handled after the GTK call that posted it returns.
- **The loop:** one blocking iteration of GLib's main context, then every inbox drained, until the application is quit or has no window and no `hold`. `inbox.send` wakes it from any thread.
- **Tasks on other workers** get an inbox made before `run` (`Inbox<M>.new()` gives it and its `Letters`), started in a scope around `run`; `setup` attaches the letters with `a.receive(letters, handle)`.
- **`main` takes `fs: Fs` and `net: Net`,** and passes them to `run`: GTK reads files (fonts, icons) and talks over sockets (Wayland, D-Bus), which Lugha's process lockdown refuses to a program that didn't take them.
- **A panic in a handler** fails the loop's scope: `run` panics with it, and the program ends with 101.
- **Generic code** can't pass a closure as a `direct` callback on lughac 0.18.24 (filed in lugha's BUGS.md): build the callback in a plain function that captures a `Posting` (`inbox.letter(msg)`), as `Button.on_click` does.

## Requirements

- `lughac` 0.18 (Lugha v18: pinned handles, `direct` callbacks, `scope … pinned`, process lockdown). lugha-gtk 0.1.x is for v17.
- GTK 4's development files and `pkg-config`. On Ubuntu:

```sh
sudo apt install libgtk-4-dev pkgconf
```

## Using it

List it in your program's `lugha.toml`, and let it run C:

```toml
allow = ["ffi"]

[packages]
gtk = { git = "https://github.com/kithinjibrian/lugha-gtk", version = "0.2" }
```

The package's own `lugha.toml` links GTK through `pkg-config`, so your program needs no `[link]` table.

Inside this repository, the examples import the package by name:

```sh
lughac run examples/counter.la
lughac run examples/greeter.la
lughac run test/smoke.la      # builds widgets, prints their text, quits without a window
lughac test --integration     # every test; the display ones need a display, so are integration tests
```

## What's covered (0.2.0)

| Module | Items |
| --- | --- |
| `gtk` | the entry (`src/lib.la`): `run`, `Application` and the widgets below, re-exported, so `import gtk { run, Window, … };` is all a program needs (0.1.3); `gtk.raw` re-exported too, so `import gtk;` reaches `gtk.raw.…` (0.1.4); every `gtk.raw` item also by its own name: `import gtk { GtkWidget, gtk_box_new };` (0.1.8, lughac milestone 100); `gtk_box_set_spacing`/`get_spacing`, `gtk_widget_set_halign`/`valign` (and `get_`), `gtk_widget_set_size_request`, `gtk_widget_get_margin_start`/`top` (0.1.9); Pango attributes (`PangoAttrList`, `pango_attr_list_new`/`insert`/`unref`/`to_string`, `pango_attr_weight_new`, `pango_attr_size_new`), `gtk_label_set_attributes`/`get_attributes`, `gtk_widget_add_css_class`/`remove_css_class`/`has_css_class` (0.1.10); `gtk_widget_set_sensitive`/`get_sensitive` (0.1.11); GLib timers `g_timeout_add_full` (a closure, kept until it returns 0) and `g_source_remove`, clocks `g_get_real_time`/`g_get_monotonic_time`, `g_application_hold`/`release`, `gtk_window_get_title` (0.1.12); `gtk_entry_set_placeholder_text`/`get_placeholder_text` (0.1.13); `gtk_editable_get_position`/`set_position`, `on_finalized` (`g_object_weak_ref`, for tests and checks) (0.1.14); `GtkTextView`/`GtkTextBuffer`: `gtk_text_view_new`, `get_buffer`, `set_wrap_mode`/`get_wrap_mode`, `gtk_text_buffer_set_text`, `connect_buffer`, and C helpers `lgtk_text_get` (an `OwnedText`: read with `lgtk_cstring_text`, free with `g_free`), `lgtk_text_cursor`, `lgtk_text_place_cursor` (0.1.15); labels' `wrap`, `wrap_mode`, `ellipsize`, `lines`, `max_width_chars`, `selectable` (set and get), `gtk_widget_set_tooltip_text`/`get_tooltip_text`, `gtk_check_button_new` and `set_child`/`get_child` (0.1.16); shortcuts: `gtk_shortcut_controller_new`/`set_scope`/`add_shortcut`/`remove_shortcut`, `gtk_widget_add_controller`, `gtk_shortcut_new`, `gtk_shortcut_trigger_parse_string`, `gtk_callback_action_new` (a closure; works off screen), `gtk_activate_action_get`, `gtk_shortcut_action_activate`; focus: `gtk_widget_grab_focus`, `gtk_root_get_focus`, `gtk_widget_is_ancestor` (0.1.17); `gtk_shortcut_get_trigger`/`get_action`, `gtk_shortcut_trigger_to_string` (0.1.18); drop-downs and string lists (`gtk_string_list_new`/`append`/`unref`, `gtk_drop_down_new`/`set_model`/`set_selected`/`get_selected`, `connect_notify` for `notify::selected`) and scales (`gtk_scale_new_with_range`, `set_digits`, `set_draw_value`, `gtk_range_set_value`/`get_value`/`set_range`/`set_increments`/`set_round_digits`) (0.1.19); reading a drop-down's list back: `gtk_drop_down_get_model`, `gtk_string_list_get_n_items`, `gtk_string_list_get_string` (0.1.20); `gtk_widget_ref`/`gtk_widget_unref`, holding a widget alive (0.1.21); theme icons (`gtk_image_new_from_icon_name`, `set_from_icon_name`/`get_icon_name`, `set_pixel_size`/`get_pixel_size`), pictures (`gtk_picture_new_for_filename`, `set_filename`, `set_content_fit`/`get_content_fit`, `get_file` with `GFile` and `g_file_get_path`), `gtk_button_set_child`/`get_child`, `gtk_widget_set_visible`/`get_visible` (0.1.22); app-wide styles (`GtkCssProvider`: `gtk_css_provider_new`, `load_from_string`, `to_string`; `gtk_style_context_add_provider_for_display`, `GdkDisplay`, `gtk_widget_get_display`), C helpers `lgtk_remove_css_classes_with_prefix` and `lgtk_widget_rgba`, `gtk_window_maximize`/`is_maximized`, `gtk_window_set_titlebar`/`get_titlebar`, header bars (`gtk_header_bar_new`, `set_title_widget`/`get_title_widget`, `pack_start`, `pack_end`, `remove`, `set_show_title_buttons`/`get_show_title_buttons`) (0.1.23); `gtk_widget_set_overflow`/`get_overflow` (0.1.24); images from bytes: `GBytes` (`g_bytes_new`, copying, `g_bytes_unref`), `GdkTexture` (`gdk_texture_new_from_bytes` with a `GError` out-parameter and `g_error_free`, `get_width`/`get_height`, `gdk_texture_unref`, `on_texture_finalized`), `gtk_picture_new`, `gtk_picture_set_paintable`/`get_paintable`, `gtk_image_set_from_paintable`/`get_paintable` (0.1.25); flow boxes (`gtk_flow_box_new`, `insert`, `remove`, `get_child_at_index`, `gtk_flow_box_child_get_child`, `set_homogeneous`, `set_row_spacing`/`set_column_spacing`, `set_max_children_per_line`, `set_selection_mode`, and their getters), `gtk_widget_set_focusable`/`get_focusable`, `gtk_widget_get_parent` (0.1.26); overlays (`gtk_overlay_new`, `set_child`/`get_child`, `add_overlay`, `remove_overlay`) (0.1.27); context menus: `GMenu` (`g_menu_new`, `append`, `append_section`), `GSimpleAction` (`new`, `set_enabled`, `g_action_activate`, `connect_action`), `GSimpleActionGroup` with `g_action_map_add_action` and `gtk_widget_insert_action_group`, `gtk_popover_menu_new_from_model`/`set_menu_model`, `gtk_popover_set_pointing_to` (`GdkRectangle`), `set_has_arrow`, `popup`/`popdown`, `gtk_widget_set_parent`/`unparent`, `get_width`/`get_height`, click and long-press gestures (`connect_click`, `connect_long_press`, `gtk_gesture_single_set_button`) and `lgtk_emit_pressed` (0.1.28); `GdkRectangle`'s fields public, so other packages can build one (0.1.29); `gtk_widget_measure`, and a clamp keeping one child's size within limits (`lgtk_clamp_new`, `set_child`/`get_child`, `set_limits`; `src/c/clamp.c`: GTK has minimum sizes only) (0.1.30); `gtk_window_set_focus` (`None` clears the focus) (0.1.31); the colour scheme widgets and `prefers-color-scheme` follow: `lgtk_set_color_scheme`, `lgtk_reset_color_scheme` (the system's own), `lgtk_color_scheme` (`src/c/settings.c`: `g_object_set` is variadic) (0.1.32); `lgtk_css_provider_new_for_scheme` (a provider whose `prefers-color-scheme` follows the colour scheme; an app's otherwise stays "default") and `lgtk_css_provider_color_scheme` (0.1.33); reduced motion: the same provider follows `prefers-reduced-motion`, `lgtk_set_reduced_motion`, `lgtk_reset_reduced_motion`, `lgtk_reduced_motion`, `lgtk_css_provider_reduced_motion` (0.1.34); `gtk_label_set_xalign`/`get_xalign`, `gtk_label_set_justify`/`get_justify` (0.1.35); switches: `gtk_switch_new`, `set_active`/`get_active` (0.1.36); menu items: `GMenuItem`, `g_menu_item_new`, `g_menu_append_item`, `g_menu_item_unref`, `lgtk_menu_item_set_string` (`src/c/menu.c`), `g_menu_append_submenu`, `gtk_popover_menu_new_from_model_full`/`get_flags`, `gtk_event_controller_set_propagation_phase`, `gtk_gesture_set_state` (0.1.37); stateful actions: `g_simple_action_new_stateful`, `g_simple_action_set_state`, `g_variant_new_boolean`/`_string`, `g_variant_type_new`/`_free`, `lgtk_variant_string`, `lgtk_action_state_bool`/`_string`, `g_menu_item_set_action_and_target_value` (0.1.38); progress bars: `gtk_progress_bar_new`, `set_fraction`/`get_fraction` (0.1.39); `gtk_widget_set_can_target`/`get_can_target`, `gtk_widget_set_can_focus`/`get_can_focus` (0.1.40); drop-downs in groups: `GtkGroups`, `lgtk_groups_new`/`add`/`unref`, `lgtk_drop_down_set_groups`/`clear_groups`, `lgtk_drop_down_label`/`heading` (`src/c/groups.c`) (0.1.41); `gtk_scale_get_draw_value` (0.1.42); SVG pictures (GTK 4.22's `GtkSvg`): `lgtk_svg_load` (system fonts only, set before the bytes are read; `None` on a syntax error), `gtk_svg_unref`, `gtk_svg_get_features`, `gtk_svg_get_intrinsic_width`/`height`, `gtk_picture_set_svg`, `gtk_image_set_from_svg`, `lgtk_picture_get_svg`, `lgtk_image_get_svg` (`src/c/svg.c`) (0.1.43); popovers of any content: `gtk_popover_new`, `set_child`/`get_child`, `set_position`/`get_position`, `get_has_arrow` (0.1.44); `gtk_scrolled_window_set_propagate_natural_height`/`_width` and their getters (0.1.45); `lgtk_scroll_to` (`src/c/scrolling.c`: the nearest viewport scrolled to a widget) (0.1.46); `gtk_widget_pick` (0.1.47); `gtk_window_is_active` (0.1.48); `gtk_scrolled_window_set_policy`, `lgtk_scrolled_window_policy` (0.1.49); a clip (`lgtk_clip_new`, `set_child`/`get_child`, `lgtk_clip_overflow`, the `overflow-changed` signal; `src/c/clip.c`) and `gtk_widget_allocate` with `GskTransform` (0.1.50); accessibility: `lgtk_accessible_set_role`, `gtk_accessible_get_accessible_role`, `lgtk_accessible_set_label`/`_checked`/`_selected`, `gtk_accessible_reset_state`/`_property`, and for tests `gtk_test_accessible_has_state`/`_property`, `lgtk_accessible_state_is`, `lgtk_accessible_label_is` (`src/c/accessible.c`) (0.1.51); the clipboard: `GdkClipboard`, `gdk_display_get_clipboard`, `gdk_clipboard_set_text`, `lgtk_clipboard_local_text` (`src/c/clipboard.c`) (0.1.52); opening from outside: `lgtk_application_on_open`, `lgtk_application_opened_count`/`opened`, and argument vectors `lgtk_argv_new`/`set`, `g_strfreev` (`src/c/opening.c`) (0.1.53); a clamp places its child by its alignment (`lgtk_clamp_set_align`), `gtk_widget_set_direction`, `gtk_widget_compute_bounds` with `GrapheneRect` (0.1.54); a clamp takes the pointer only where its child is, `gtk_widget_contains`, `lgtk_widget_own_contains` (a widget's own answer, mapped or not, for tests) (0.1.55); a fit, a row showing the children that fit and a "more" after them (`lgtk_fit_new`, `set_row`/`get_row`, `set_more`/`get_more`, `lgtk_fit_hidden`, the `hidden-changed` signal; `src/c/fit.c`), `gtk_widget_get_child_visible` (0.1.56); `gtk_widget_get_root` (0.1.57); `lgtk_drop_down_popover` (a drop-down's private list), `gtk_widget_activate_action_variant` (0.1.58); whether a window is the one in front, apart from keyboard focus, so its own popovers don't count: `lgtk_window_is_front`, `lgtk_window_on_front` (`src/c/front.c`: the toplevel's `GDK_TOPLEVEL_STATE_FOCUSED`, while shown) (0.1.59); the file dialog (GTK 4.10, the portal's chooser where there is one): `GtkFileDialog` (`gtk_file_dialog_new`, `unref`, `set_title`/`get_title`, `set_modal`/`get_modal`, `set_initial_name`/`get_initial_name`), `GtkFileFilter` (`gtk_file_filter_new`, `unref`, `set_name`/`get_name`, `add_pattern`), `lgtk_file_dialog_add_filter`, `lgtk_file_dialog_filter_count`/`filter`, `lgtk_file_dialog_choose` (open, save or a folder, its closure called exactly once with the local path or `None`; an already-cancelled `GCancellable` shows nothing), `GCancellable` (`g_cancellable_new`, `cancel`, `unref`) (`src/c/choosing.c`) (0.1.60); a clamp never measures its child for less than the child's minimum the other way, even past its own maximum (GTK warned "Trying to measure … but it needs at least …"), `g_log_set_always_fatal` (for tests) (0.1.61); a clip never measures its child for less than the child's minimum the other way (0.1.62); **Lugha v18 (PRP-002), breaking:** GTK's object handles `pinned`, every callback `direct` (capturing only `Sendable` values), the loop driven from Lugha (`lgtk_loop_start`, `lgtk_loop_iterate`, `lgtk_loop_wake`, `lgtk_loop_finish`, `lgtk_application_window_count`; `src/c/loop.c`), `gtk_window_destroy`, `gtk_widget_get_name` (0.2.0) |
| `gtk.app` | `run(id, fs, net, setup)`, `run_opening(id, files, fs, net, setup, open)`; `Application` (`handle`, `inbox`, `receive`, `hold`, `release`, `quit`); `Inbox<M>` (`new`, `send`, `letter`), `Letters<M>`, `Posting` (0.2.0) |
| `gtk.widgets` | the `Widget` interface; `Window` (`new`, `set_child`, `present`); `Box` (`row`, `column`, `append`, `margin`); `Button` (`new`, `label`, `set_label`, `on_click`, `margin`); `Label` (`new`, `text`, `set_text`, `margin`); `Entry` (`new`, `text`, `set_text`, `on_change`, `on_activate`, `margin`); each `impl Widget` explicitly, and signals post to an `Inbox`: `on_click(inbox, msg)`, `on_change(inbox)`, `on_activate(inbox)` (0.2.0) |
| `gtk.raw` | the GTK and GLib functions above as `public` externs, typed handles (`GtkApplication`, `GtkWidget`), and `connect_app`/`connect_widget` for any signal whose handler takes its object; `gtk_box_remove` and `gtk_box_insert_child_after` (0.1.1); `emit_widget(widget, signal)`, emitting a no-argument signal such as `clicked` (0.1.2); `GtkCheckButton`: `gtk_check_button_new_with_label`, `get_active`/`set_active` (`gboolean` as `i32`), `get_label`/`set_label` (0.1.5); `gtk_widget_set_hexpand`/`vexpand` (and `get_`), `gtk_orientable_get_orientation`, `gtk_separator_new`, `gtk_scrolled_window_new`/`set_child`/`get_child` (a child that can't scroll itself, such as a label, comes back wrapped in a `GtkViewport`) (0.1.6); `gtk_box_reorder_child_after`, `gtk_widget_get_first_child`/`get_next_sibling` (0.1.7) |

Anything not wrapped yet can be declared next to your program the way `gtk.raw` does, or added here.

## License

GPL-3.0-only, like Lugha. GTK itself is LGPL-2.1-or-later.
