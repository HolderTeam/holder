from __future__ import annotations

from contextlib import closing
import os
import signal
import subprocess
import time
from typing import Callable, Optional

from dogtail import rawinput

from .base import FrontendDriver, launch_environment


class LinuxDogtailDriver(FrontendDriver):
    """Dogtail adapter for the Linux GTK frontend."""

    def __init__(self, app_path: str) -> None:
        self.app_path = app_path
        self.proc: Optional[subprocess.Popen] = None
        self._app = None
        self._window = None

    def launch(self) -> None:
        if self.proc is not None and self.proc.poll() is None:
            self._current_window()
            return

        if not os.path.exists(self.app_path):
            raise RuntimeError(f"App not found: {self.app_path}")

        env = os.environ.copy()
        env.setdefault("NO_AT_BRIDGE", "0")
        env.setdefault("GTK_A11Y", "atspi")
        env.setdefault("GSETTINGS_BACKEND", "memory")
        env.setdefault("GTK_USE_PORTAL", "0")
        schema_dir = os.path.join(os.path.dirname(self.app_path), "data")
        if os.path.exists(os.path.join(schema_dir, "gschemas.compiled")):
            env.setdefault("GSETTINGS_SCHEMA_DIR", schema_dir)

        app_log = os.environ.get("HOLDER_INTEGRATION_APP_LOG")
        if app_log:
            with open(app_log, "w", encoding="utf-8") as output:
                self.proc = subprocess.Popen(
                    [self.app_path],
                    env=launch_environment(env),
                    stdout=output,
                    stderr=subprocess.STDOUT,
                )
        else:
            self.proc = subprocess.Popen(
                [self.app_path],
                env=launch_environment(env),
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )

        # Lazy import so non-linux clients can still import package safely.
        from dogtail import tree  # pylint: disable=import-outside-toplevel

        app = self._wait_for(lambda: self._find_launched_app(tree), timeout=40.0)
        window = self._wait_for(lambda: self._find_window(app), timeout=30.0)
        self._app = app
        self._window = window

    def shutdown(self) -> None:
        if self.proc is None:
            return
        if self.proc.poll() is None:
            self.proc.send_signal(signal.SIGTERM)
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(timeout=5)
        self.proc = None
        self._app = None
        self._window = None

    def create_card(self) -> None:
        window = self._current_window()
        button = self._wait_for(
            lambda: self._find_named(window, "Create a new card"),
            timeout=20.0,
        )
        self._click_node(button)
        # The sidebar can show the new card while the editor still has the
        # previous card loaded. Wait for the toolbar-created card's heading.
        self._wait_for(
            lambda: True if self._editor_text().partition("\n")[0] == "# Untitled" else None
        )

    def create_project(self, name: str) -> None:
        self._click_named_control("Create a new project")
        dialog = self._wait_for(lambda: self._find_dialog("New Project"), timeout=10.0)
        entries = self._text_entries(dialog)
        if not entries:
            raise RuntimeError("New Project dialog did not expose a project name entry")
        self._set_text(entries[0], name)
        create = self._wait_for(lambda: self._find_named(dialog, "Create"), timeout=10.0)
        self._click_node(create)
        self._wait_for(
            lambda: True if self._find_named(self._current_window(), name) is not None else None,
            timeout=20.0,
            interval=0.2,
        )

    def has_project_named(self, name: str) -> bool:
        return self._has_visible_named(name, timeout=10.0)

    def select_project(self, name: str) -> None:
        project = self._wait_for(
            lambda: self._find_visible_named(self._current_window(), name),
            timeout=20.0,
            interval=0.2,
        )
        item = self._ancestor_with_role(project, ("list item",))
        if item is None:
            raise RuntimeError(f"Project row not found for: {name}")
        item.select()
        self._wait_for(
            lambda: True if (
                (item := self._ancestor_with_role(
                    self._find_visible_named(self._current_window(), name), ("list item",)
                )) is not None and item.selected
            ) else None,
            timeout=10.0,
            interval=0.2,
        )

    def has_card_titled_prefix(self, prefix: str) -> bool:
        window = self._current_window()
        try:
            found = self._wait_for(
                lambda: True if window.findChildren(
                    lambda node: (getattr(node, "name", "") or "").startswith(prefix)
                ) else None,
                timeout=10.0,
                interval=0.2,
            )
            return found is True
        except RuntimeError:
            return False

    def replace_editor_text(self, text: str) -> None:
        editor = self._wait_for(lambda: self._find_editor_text_node(), timeout=20.0)
        self._set_text(editor, text)

    def save_state_is_visible(self, text: str) -> bool:
        return self._has_visible_named(text, timeout=20.0)

    def search_cards(self, query: str) -> None:
        search_entry = self._wait_for(lambda: self._find_search_entry(), timeout=20.0)
        self._set_text(search_entry, query)
        rawinput.pressKey("Enter")

    def has_search_result(self, text: str) -> bool:
        try:
            return self._wait_for(
                lambda: True if self._find_search_result_title(text) is not None else None,
                timeout=20.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def open_search_result(self, title: str) -> None:
        label = self._wait_for(lambda: self._find_search_result_title(title))
        x, y = label.position
        width, height = label.size
        rawinput.doubleClick(int(x + width / 2), int(y + height / 2))

    def assert_only_search_result(self, query: str, expected: str, excluded: str) -> None:
        # GTK publishes card results before PDF results. Wait for the PDF row
        # before checking the final count and the other project's title.
        self._wait_for(lambda: self._find_search_result_title(expected))
        assert self._find_search_result_title(excluded) is None, f"Unexpected search result: {excluded}"
        summary = f'1 result(s) for "{query}"'
        assert self._has_visible_named(summary), f"Missing search summary: {summary}"

    def _focus_file_chooser(self, chooser) -> None:
        # Xvfb has no window manager to focus the portal dialog after GTK restarts.
        if os.environ.get("GDK_BACKEND") != "x11" or chooser.findChildren(lambda node: node.focused):
            return
        from Xlib import X, display

        with closing(display.Display()) as connection:
            def visible_dialog():
                for window in connection.screen().root.query_tree().children:
                    if window.get_wm_name() == chooser.name and window.get_attributes().map_state == X.IsViewable:
                        return window
                return None

            dialog = self._wait_for(visible_dialog)
            dialog.set_input_focus(X.RevertToParent, X.CurrentTime)
            connection.sync()

    def attach_pdf(self, path: str) -> None:
        from dogtail import tree

        window = self._current_window()
        if self._find_visible_named(window, "Attach File…") is None:
            self.click_pdf_control("Toggle Asset Preview")
        self.click_pdf_control("Attach File…")

        def file_chooser():
            # The system file portal can present the chooser in a separate app.
            return next((child for app in tree.root.children for child in app.children
                         if child.name == "Attach File"), None)

        try:
            chooser = self._wait_for(file_chooser)
        except RuntimeError as exc:
            windows = [(child.name, child.roleName) for app in tree.root.children for child in app.children]
            raise AssertionError(f"Attach File chooser did not open. Visible windows: {windows!r}") from exc

        self._focus_file_chooser(chooser)
        rawinput.keyCombo("<Control>l")
        location = self._wait_for(lambda: next((
            entry for entry in self._text_entries(chooser)
            if entry.showing and entry.focused
        ), None))
        self._set_text(location, path)

        def ready_to_open():
            button = self._find_visible_named(chooser, "Open")
            return button if button is not None and button.sensitive else None

        self._click_node(self._wait_for(ready_to_open))
        self._wait_for(lambda: True if file_chooser() is None else None)

    def wait_for_pdf_label(self, text: str) -> None:
        window = self._current_window()
        try:
            self._wait_for(lambda: self._find_visible_named(window, text))
        except RuntimeError as exc:
            raise AssertionError(
                f"Expected PDF label {text!r}. Visible labels: {self._visible_labels(window)!r}"
            ) from exc

    def click_pdf_control(self, name: str) -> None:
        window = self._current_window()

        def ready_control():
            control = self._find_visible_named(window, name)
            return control if control is not None and control.sensitive else None

        self._click_node(self._wait_for(ready_control))

    def wait_for_pdf_text(self, text: str) -> None:
        window = self._current_window()

        def visible_text():
            return [node.queryText().getText(0, -1) for node in self._text_entries(window)
                    if node.showing and node.visible]

        expected = " ".join(text.casefold().split())
        try:
            self._wait_for(lambda: next((
                content for content in visible_text() if expected in " ".join(content.casefold().split())
            ), None))
        except RuntimeError as exc:
            raise AssertionError(
                f"Expected PDF text {text!r}. Visible text: {visible_text()!r}. "
                f"Visible labels: {self._visible_labels(window)!r}"
            ) from exc

    def wait_for_pdf_highlight(self, page: str, word: str) -> None:
        window = self._current_window()
        offset = page.lower().index(word.lower())

        def highlighted():
            for node in self._text_entries(window):
                if not node.showing or not node.visible:
                    continue
                text = node.queryText()
                if text.getText(0, -1) != page:
                    continue
                attributes, start, end = text.getAttributeRun(offset, False)
                assert (start, end) == (offset, offset + len(word)), (attributes, start, end)
                assert any(attr.startswith("bg-color:") for attr in attributes), attributes
                return True

        self._wait_for(highlighted)

    @staticmethod
    def _visible_labels(window):
        return [node.name for node in window.findChildren(
            lambda node: node.roleName == "label" and node.showing and node.visible
        ) if node.name]

    def preview_french_pdf_translation(self) -> None:
        self.click_pdf_control("Translate to English")
        window = self._current_window()
        dropdown = self._wait_for(lambda: self._find_named_with_role_containing(
            window, "Select Language", "combo"
        ))
        self._click_node(dropdown)
        self._wait_for(lambda: self._find_visible_named(dropdown, "French"))
        rawinput.typeText("French")
        self._wait_for(lambda: self._visible_labels(dropdown) == ["Select Language", "French"])
        rawinput.pressKey("Down")
        rawinput.pressKey("Return")
        self._wait_for(lambda: self._find_named_with_role_containing(window, "French", "combo"))
        self.click_pdf_control("Preview Translation")

    def open_sidebar_card(self, text: str) -> None:
        search_entry = self._find_search_entry()
        sidebar_right = search_entry.position[0] if search_entry is not None else 290

        def card_row():
            matches = self._current_window().findChildren(
                lambda node: (
                    getattr(node, "name", "") == text
                    and getattr(node, "showing", True)
                    and getattr(node, "visible", True)
                )
            )
            for node in matches:
                if node.position[0] < sidebar_right:
                    row = self._ancestor_with_role(node, ("list item",))
                    if row is not None:
                        return row
            return None

        row = self._wait_for(card_row, timeout=20.0)
        row.select()
        clear_search = self._find_visible_named(self._current_window(), "Clear search")
        if clear_search is not None:
            self._click_node(clear_search)
        self._wait_for(lambda: self._find_editor_text_node(), timeout=20.0)

    def replace_all_in_editor(self, find_text: str, replace_text: str) -> None:
        search_entry = self._wait_for(lambda: self._find_search_entry(), timeout=20.0)
        self._set_text(search_entry, "")
        rawinput.pressKey("Enter")
        self._wait_for(lambda: self._find_editor_text_node(), timeout=20.0)
        self.open_find_replace_panel()
        find_entry, replace_entry = self._find_replace_entries()
        self._set_text(find_entry, find_text)
        self._set_text(replace_entry, replace_text)
        self._click_named_control("Replace All")
        self._wait_for(
            lambda: True if self._find_named(self._current_window(), "Replaced 1 matches.") is not None else None,
            timeout=10.0,
            interval=0.2,
        )

    def editor_text_contains(self, text: str) -> bool:
        try:
            return self._wait_for(
                lambda: True if text in self._editor_text() else None,
                timeout=10.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def editor_text_excludes(self, text: str) -> bool:
        try:
            return self._wait_for(
                lambda: True if text not in self._editor_text() else None,
                timeout=10.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def open_find_replace_panel(self) -> None:
        if not self.find_replace_panel_is_visible():
            self.toggle_find_replace_panel()
        self._wait_for(
            lambda: True if self._find_visible_named(self._current_window(), "Replace All") is not None else None,
            timeout=10.0,
            interval=0.2,
        )

    def toggle_find_replace_panel(self) -> None:
        self._activate_window_action("find-replace")

    def find_replace_panel_is_visible(self) -> bool:
        try:
            return self._wait_for(
                lambda: True if self._find_visible_named(self._current_window(), "Replace All") is not None else None,
                timeout=5.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def find_replace_panel_is_hidden(self) -> bool:
        try:
            return self._wait_for(
                lambda: True if self._find_visible_named(self._current_window(), "Replace All") is None else None,
                timeout=5.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def open_preferences(self) -> None:
        self._activate_window_action("show-preferences")
        self._wait_for(lambda: self._find_dialog("Preferences"), timeout=10.0)

    def preferences_options_are_visible(self) -> bool:
        dialog = self._find_dialog("Preferences")
        if dialog is None:
            return False
        expected = (
            "Appearance",
            "Theme",
            "Editor Theme",
            "Editor",
            "Privacy",
        )
        return all(self._find_named(dialog, name) is not None for name in expected)

    def open_troubleshooting(self) -> None:
        self._activate_window_action("show-about")
        dialog = self._wait_for(lambda: self._find_dialog("About Holder"), timeout=10.0)
        row = self._wait_for(lambda: self._find_visible_named(dialog, "Troubleshooting"), timeout=10.0)
        self._click_node(row)

    def close_about(self) -> None:
        dialog = self._wait_for(lambda: self._find_dialog("About Holder"), timeout=10.0)
        self._click_node(self._wait_for(lambda: self._find_sensitive_named(dialog, "Close"), timeout=10.0))
        self._wait_for(
            lambda: True if self._find_dialog("About Holder") is None else None,
            timeout=10.0,
            interval=0.2,
        )

    def close_preferences(self) -> None:
        dialog = self._wait_for(lambda: self._find_dialog("Preferences"), timeout=10.0)
        close = self._find_sensitive_named(dialog, "Close")
        if close is None:
            close = self._find_named(dialog, "Close")
        if close is None:
            raise RuntimeError("Preferences dialog did not expose a Close control")
        self._click_node(close)
        self._wait_for(
            lambda: True if self._find_dialog("Preferences") is None else None,
            timeout=10.0,
            interval=0.2,
        )

    def preferences_are_closed(self) -> bool:
        try:
            return self._wait_for(
                lambda: True if self._find_dialog("Preferences") is None else None,
                timeout=5.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def can_see_text(self, text: str) -> bool:
        return self._has_visible_named(text, timeout=10.0)

    def history_diff_contains(self, text: str) -> bool:
        def has_history_text() -> bool:
            for node in self._text_entries(self._current_window()):
                if getattr(node, "name", "") != "Saved version":
                    continue
                try:
                    node_text = node.text
                except Exception:
                    try:
                        node_text = node.queryText().getText(0, -1)
                    except Exception:
                        node_text = ""
                if text in node_text:
                    return True
            return False

        try:
            return self._wait_for(
                lambda: True if has_history_text() else None,
                timeout=20.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def has_app_shell(self) -> bool:
        expected = (
            "Holder",
            "Projects",
            "Cards",
            "Create a new card",
            "Clear search",
        )
        return all(self._has_visible_named(name, timeout=10.0) for name in expected)

    def toggle_toolbox_panel(self) -> None:
        self._click_toolbox_toggle(self._current_window())

    def open_toolbox_panel(self) -> None:
        if not self._has_toolbox_label(self._current_window()):
            self.toggle_toolbox_panel()
        self._wait_for(
            lambda: self._current_window() if self._has_toolbox_label(self._current_window()) else None,
            timeout=10.0,
            interval=0.2,
        )

    def toolbox_shell_is_visible(self) -> bool:
        self.open_toolbox_panel()
        window = self._current_window()
        return self._find_named_with_role(window, "Terminals", "page tab") is not None

    def flowboard_has_card(self, title: str) -> bool:
        self.open_project_place("Flowboard")
        try:
            return self._wait_for(
                lambda: True if self._find_flowboard_card_title(title) is not None else None,
                timeout=20.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def create_child_card_from_flowboard(self, parent_title: str) -> None:
        self.open_project_place("Flowboard")
        self._wait_for(
            lambda: self._find_flowboard_card_title(parent_title),
            timeout=20.0,
            interval=0.2,
        )
        rawinput.keyCombo("<Control><Alt>n")
        try:
            self._wait_for(
                lambda: True if self._editor_text().lstrip().startswith("# Untitled") else None,
                timeout=3.0,
                interval=0.2,
            )
        except RuntimeError:
            self._activate_window_action("flowboard-new-child-card")
            self._wait_for(
                lambda: True if self._editor_text().lstrip().startswith("# Untitled") else None,
                timeout=20.0,
                interval=0.2,
            )

    def connections_show_parent_relation(self, parent_title: str) -> bool:
        self.open_card_details("Links")
        try:
            return self._wait_for(
                lambda: True if (
                    self._visible_text_contains("Project:")
                    and self._visible_text_contains("Parent:")
                    and self._visible_text_contains(parent_title)
                    and self._find_visible_named(self._current_window(), "Links to") is not None
                    and self._find_visible_named(self._current_window(), "Linked from") is not None
                    and self._find_visible_named(self._current_window(), "In the text") is not None
                    and self._find_sensitive_named(self._current_window(), "Add Link…") is not None
                ) else None,
                timeout=20.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def add_graph_link_from_selected_card_to(self, target_title: str) -> None:
        self.open_card_details("Links")
        self._wait_for(
            lambda: self._find_sensitive_named(self._current_window(), "Add Link…"),
            timeout=20.0,
            interval=0.2,
        )
        self._click_named_control("Add Link…")
        dialog = self._wait_for(lambda: self._find_visible_named(self._current_app(), "Add Link"), timeout=10.0)
        self._select_dropdown_option(dialog, "Target card", target_title)
        self._select_dropdown_option(dialog, "Kind", "Related to")
        add = self._wait_for(lambda: self._find_sensitive_named(dialog, "Add"), timeout=10.0)
        self._click_node(add)
        self._wait_for(
            lambda: True if self._find_visible_named(self._current_app(), "Add Link") is None else None,
            timeout=10.0,
            interval=0.2,
        )

    def connections_graph_link_is_visible(self, target_title: str) -> bool:
        self.open_card_details("Links")
        try:
            return self._wait_for(
                lambda: True if (
                    self._visible_text_contains(f"Related to: {target_title}")
                ) else None,
                timeout=20.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def _card_details(self):
        return self._find_visible_named(self._current_window(), "Card Details pages")

    def open_card_details(self, page: str) -> None:
        """Open Card Details beside the card, on Links, Tags or History."""
        if self._card_details() is None:
            self._click_named_control("Card Details")
        pages = self._wait_for(self._card_details, timeout=10.0)
        tab = self._wait_for(
            lambda: self._find_named_with_role(pages, page, "page tab"),
            timeout=10.0,
        )
        self._click_node(tab)

    def _saved_versions(self) -> list:
        versions = self._find_visible_named(self._current_window(), "Saved versions")
        if versions is None:
            return []
        return versions.findChildren(lambda node: getattr(node, "roleName", "") == "list item")

    def pick_saved_version(self, position: int) -> None:
        def version():
            rows = self._saved_versions()
            return rows[position - 1] if len(rows) >= position else None

        self._click_node(self._wait_for(version, timeout=20.0))
        self._wait_for(
            lambda: self._find_visible_named(self._current_window(), "Back to the Card"),
            timeout=10.0,
        )

    def go_back_to_the_card(self) -> None:
        self._click_named_control("Back to the Card")
        self._wait_for(lambda: self._find_editor_text_node(), timeout=10.0)

    def switch_toolbox_tool(self, tool_name: str) -> None:
        self.open_toolbox_panel()
        window = self._current_window()
        tab = self._wait_for(
            lambda: self._find_named_with_role(window, tool_name, "page tab"),
            timeout=20.0,
            interval=0.2,
        )
        self._click_node(tab)

    # One of the open project's places, listed under it on the left.
    def open_project_place(self, name: str) -> None:
        button = self._wait_for(
            lambda: self._find_named_with_role(self._current_window(), name, "toggle button"),
            timeout=20.0,
            interval=0.2,
        )
        self._click_node(button)

    def add_url_resource(self, label: str, uri: str) -> None:
        self.open_project_place("Resources")
        self._click_named_control("Add resource")
        dialog = self._wait_for(lambda: self._find_dialog("Add Resource"), timeout=10.0)
        entries = self._text_entries(dialog)
        if len(entries) < 2:
            raise RuntimeError("Add Resource dialog did not expose URI and Label entries")
        self._set_text(entries[0], uri)
        self._set_text(entries[1], label)
        save = self._wait_for(lambda: self._find_named(dialog, "Save"), timeout=10.0)
        self._click_node(save)
        self._wait_for(
            lambda: True if self._find_named(self._current_window(), label) is not None else None,
            timeout=10.0,
            interval=0.2,
        )

    def filter_resources(self, query: str) -> None:
        self.open_project_place("Resources")
        # The search over all cards stays at the top of the window.
        search_entry = self._find_search_entry()
        entries = [
            node for node in self._text_entries(self._current_window())
            if search_entry is None or self._node_y(node) > self._node_y(search_entry)
        ]
        if not entries:
            raise RuntimeError("Resources view did not expose a filter entry")
        self._set_text(entries[0], query)

    def delete_resource(self, label: str) -> None:
        self.open_project_place("Resources")
        self.filter_resources(label)
        self._wait_for(
            lambda: True if self._find_named(self._current_window(), label) is not None else None,
            timeout=10.0,
            interval=0.2,
        )
        delete_button = self._wait_for(
            lambda: self._find_sensitive_named(self._current_window(), "Delete"),
            timeout=10.0,
            interval=0.2,
        )
        self._click_node(delete_button)
        dialog = self._wait_for(lambda: self._find_dialog("Delete Resource"), timeout=10.0)
        delete = self._wait_for(lambda: self._find_named(dialog, "Delete"), timeout=10.0)
        self._click_node(delete)
        self._wait_for(lambda: True if self._find_dialog("Delete Resource") is None else None, timeout=10.0)
        self.filter_resources("")
        self._wait_for(
            lambda: True if self._find_named(self._current_window(), "No resources in this project.") is not None else None,
            timeout=10.0,
            interval=0.2,
        )

    def move_card_to_trash(self, title: str) -> None:
        if not self.has_card_titled_prefix(title):
            raise RuntimeError(f"Card is not visible before moving to Trash: {title}")
        self._activate_window_action("move-selected-card-to-trash")
        dialog = self._wait_for(lambda: self._find_dialog("Move to Trash"), timeout=10.0)
        confirm = self._wait_for(lambda: self._find_sensitive_named(dialog, "Move to Trash"), timeout=10.0)
        self._click_node(confirm)
        self._wait_for(
            lambda: True if self._find_dialog("Move to Trash") is None else None,
            timeout=10.0,
            interval=0.2,
        )
        self._wait_for(
            lambda: True if self._visible_text_contains("Moved", scope=self._current_window()) else None,
            timeout=20.0,
            interval=0.2,
        )

    def trash_has_card(self, title: str) -> bool:
        self.open_project_place("Trash")
        try:
            return self._wait_for(
                lambda: True if (
                    self._visible_text_contains("Card")
                    and self._visible_text_contains(title)
                    and self._find_sensitive_named(self._current_window(), "Restore") is not None
                ) else None,
                timeout=20.0,
                interval=0.2,
            ) is True
        except RuntimeError:
            return False

    def restore_card_from_trash(self, title: str) -> None:
        self.open_project_place("Trash")
        self._wait_for(
            lambda: True if self._visible_text_contains(title) else None,
            timeout=20.0,
            interval=0.2,
        )
        restore = self._wait_for(lambda: self._find_sensitive_named(self._current_window(), "Restore"), timeout=10.0)
        self._click_node(restore)
        self._wait_for(
            lambda: True if self._find_named(self._current_window(), "No deleted items in this project.") is not None else None,
            timeout=20.0,
            interval=0.2,
        )
        self._activate_window_action("refresh")
        self._wait_for(
            lambda: True if self.has_card_titled_prefix(title) else None,
            timeout=20.0,
            interval=0.2,
        )

    def toggle_ai_panel(self) -> None:
        self._click_named_control("Toggle Intelligence panel")

    def search_panel_is_visible(self) -> bool:
        return self._has_visible_named("Clear search", timeout=10.0)

    def ai_panel_is_visible(self) -> bool:
        expected = ("Intelligence", "Assistant", "Config", "Send", "New Thread")
        return all(self._has_visible_named(name, timeout=10.0) for name in expected)

    def toolbox_panel_is_visible(self) -> bool:
        window = self._current_window()
        visible = self._wait_for(
            lambda: window if self._has_toolbox_label(window) else None,
            timeout=10.0,
            interval=0.2,
        )
        return visible is not None

    def toolbox_panel_is_hidden(self) -> bool:
        window = self._current_window()
        hidden = self._wait_for(
            lambda: window if not self._has_toolbox_label(window) else None,
            timeout=10.0,
            interval=0.2,
        )
        return hidden is not None

    def _current_app(self):
        if self._app is not None:
            return self._app

        from dogtail import tree  # pylint: disable=import-outside-toplevel

        self._app = self._wait_for(lambda: self._find_launched_app(tree), timeout=20.0)
        return self._app

    def _current_window(self):
        if self._window is not None:
            return self._window

        app = self._current_app()
        self._window = self._wait_for(lambda: self._find_window(app), timeout=20.0)
        return self._window

    def _find_dialog(self, title: str):
        app = self._current_app()
        for child in app.children:
            try:
                name = getattr(child, "name", "") or ""
                role = getattr(child, "roleName", "") or ""
                if title in name and role in ("dialog", "frame", "window", "alert"):
                    return child
            except Exception:
                pass
        matches = app.findChildren(lambda node: title in (getattr(node, "name", "") or ""))
        return matches[0] if matches else None

    def _find_app(self, tree_module):
        for app_name in ("team.holder.Holder", "Holder", "holder-desktop", "holder-linux"):
            try:
                app = tree_module.root.application(app_name)
                if app is not None:
                    return app
            except Exception:
                pass

        for child in getattr(tree_module.root, "children", []):
            try:
                if getattr(child, "roleName", "") == "application" and self._find_window(child) is not None:
                    return child
            except Exception:
                pass
        return None

    def _find_launched_app(self, tree_module):
        if self.proc is not None:
            exit_code = self.proc.poll()
            if exit_code is not None:
                raise RuntimeError(
                    f"App exited before appearing in accessibility tree: "
                    f"{self.app_path} exited with code {exit_code}"
                )
        return self._find_app(tree_module)

    @staticmethod
    def _find_window(app):
        for child in app.children:
            if child.roleName in ("frame", "window"):
                return child
        return None

    @staticmethod
    def _find_named(scope, name: str):
        matches = scope.findChildren(lambda node: getattr(node, "name", "") == name)
        return matches[0] if matches else None

    @staticmethod
    def _find_visible_named(scope, name: str):
        matches = scope.findChildren(lambda node: getattr(node, "name", "") == name)
        for node in matches:
            if getattr(node, "showing", True) and getattr(node, "visible", True):
                return node
        return None

    @staticmethod
    def _find_named_with_role(scope, name: str, role_name: str):
        matches = scope.findChildren(
            lambda node: (
                getattr(node, "name", "") == name
                and getattr(node, "roleName", "") == role_name
            )
        )
        return matches[0] if matches else None

    @staticmethod
    def _find_sensitive_named(scope, name: str):
        matches = scope.findChildren(lambda node: getattr(node, "name", "") == name)
        if not matches:
            return None
        action_roles = ("push button", "button", "toggle button", "page tab", "menu item")
        actionable = [
            node for node in matches
            if (getattr(node, "roleName", "") or "") in action_roles
        ]
        candidates = actionable if actionable else matches
        visible_candidates = [
            node for node in candidates
            if (
                getattr(node, "sensitive", True)
                and getattr(node, "showing", True)
                and getattr(node, "visible", True)
                and LinuxDogtailDriver._node_area(node) > 0
            )
        ]
        if visible_candidates:
            candidates = visible_candidates
        for node in candidates:
            if getattr(node, "sensitive", True):
                return node
        return candidates[0]

    @staticmethod
    def _text_entries(scope):
        return scope.findChildren(
            lambda node: (
                (
                    "text" in (getattr(node, "roleName", "") or "").lower()
                    or (getattr(node, "roleName", "") or "").lower() == "entry"
                )
                and "label" not in (getattr(node, "roleName", "") or "").lower()
            )
        )

    def _find_search_entry(self):
        clear_button = self._find_named(self._current_window(), "Clear search")
        if clear_button is not None:
            parent = getattr(clear_button, "parent", None)
            if parent is not None:
                entries = self._text_entries(parent)
                if entries:
                    return entries[0]

        entries = self._text_entries(self._current_window())
        if not entries:
            return None
        return min(entries, key=self._node_area)

    def _find_editor_text_node(self):
        window = self._current_window()
        search_entry = self._find_search_entry()
        entries = [
            node for node in self._text_entries(window)
            if node is not search_entry
        ]
        if not entries:
            return None
        return max(entries, key=self._node_area)

    def _editor_text(self) -> str:
        editor = self._find_editor_text_node()
        if editor is None:
            return ""
        try:
            return editor.text
        except Exception:
            pass
        try:
            return editor.queryText().getText(0, -1)
        except Exception:
            return ""

    def _find_replace_entries(self):
        window = self._current_window()
        named_find = self._find_named(window, "Find text")
        named_replace = self._find_named(window, "Replacement text")
        if named_find is not None and named_replace is not None:
            return named_find, named_replace

        search_entry = self._find_search_entry()
        editor = self._find_editor_text_node()
        entries = [
            node for node in self._text_entries(window)
            if node is not search_entry and node is not editor
        ]
        entries.sort(key=lambda node: (self._node_y(node), self._node_x(node)))
        if len(entries) < 2:
            raise RuntimeError("Find/Replace bar did not expose find and replace entries")
        return entries[0], entries[1]

    def _find_flowboard_card_title(self, title: str):
        window = self._current_window()
        cells = window.findChildren(
            lambda node: (
                (getattr(node, "name", "") or "").startswith(title)
                and getattr(node, "roleName", "") == "table cell"
                and getattr(node, "showing", True)
                and getattr(node, "visible", True)
            )
        )
        if cells:
            return max(cells, key=self._node_area)
        matches = window.findChildren(
            lambda node: (
                getattr(node, "name", "") == title
                and getattr(node, "showing", True)
                and getattr(node, "visible", True)
            )
        )
        if not matches:
            return None
        return max(matches, key=self._node_area)

    def _find_search_result_title(self, title: str):
        window = self._current_window()
        search_entry = self._find_search_entry()
        if search_entry is None:
            return None
        search_x, _ = search_entry.position
        matches = window.findChildren(
            lambda node: (
                getattr(node, "name", "") == title
                and getattr(node, "roleName", "") == "label"
                and getattr(node, "showing", True)
                and getattr(node, "visible", True)
            )
        )
        for node in matches:
            if (
                node.position[0] >= search_x
                and self._ancestor_with_role(node, ("list item",)) is not None
            ):
                return node
        return None

    def _activate_list_item_for_child(self, node) -> None:
        list_item = self._ancestor_with_role(node, ("list item",))
        if list_item is not None:
            for action_name in ("activate", "click", "press", "select"):
                try:
                    list_item.doActionNamed(action_name)
                    return
                except Exception:
                    pass
            self._click_node(list_item)
            return
        self._click_node(node)

    @staticmethod
    def _ancestor_with_role(node, role_names: tuple[str, ...]):
        current = node
        wanted = {role.lower() for role in role_names}
        for _ in range(8):
            role = (getattr(current, "roleName", "") or "").lower()
            if role in wanted:
                return current
            current = getattr(current, "parent", None)
            if current is None:
                break
        return None

    def _visible_text_contains(self, text: str, scope=None) -> bool:
        search_scope = scope if scope is not None else self._current_window()
        matches = search_scope.findChildren(
            lambda node: (
                text in (getattr(node, "name", "") or "")
                and getattr(node, "showing", True)
                and getattr(node, "visible", True)
            )
        )
        return bool(matches)

    def _select_dropdown_option(self, scope, dropdown_name: str, option_text: str) -> None:
        dropdown = self._find_named_with_role_containing(scope, dropdown_name, "combo")
        if dropdown is None:
            # GTK exposes these dropdowns under their selected value, so locate
            # the control immediately following its visible field label.
            label = self._find_named_with_role_containing(scope, dropdown_name, "label")
            if label is not None:
                siblings = list(label.parent.children)
                index = siblings.index(label) + 1
                if index < len(siblings):
                    control = siblings[index]
                    if "combo" in control.roleName.lower():
                        dropdown = control
                    else:
                        matches = control.findChildren(
                            lambda node: "combo" in node.roleName.lower()
                        )
                        dropdown = matches[0] if matches else None
        if dropdown is None:
            raise RuntimeError(f"Dropdown {dropdown_name!r} not found")
        if option_text in (dropdown.name or ""):
            return
        self._click_node(dropdown)
        option = self._wait_for(
            lambda: self._find_visible_text_containing(dropdown, option_text),
            timeout=5.0,
            interval=0.2,
        )
        self._click_node(option)

    @staticmethod
    def _find_named_with_role_containing(scope, name: str, role_fragment: str):
        matches = scope.findChildren(
            lambda node: (
                getattr(node, "name", "") == name
                and role_fragment in (getattr(node, "roleName", "") or "").lower()
            )
        )
        return matches[0] if matches else None

    @staticmethod
    def _find_visible_text_containing(scope, text: str):
        matches = scope.findChildren(
            lambda node: (
                text in (getattr(node, "name", "") or "")
                and getattr(node, "showing", True)
                and getattr(node, "visible", True)
            )
        )
        if not matches:
            return None
        return max(matches, key=LinuxDogtailDriver._node_area)

    @staticmethod
    def _node_x(node) -> int:
        try:
            x, _y = node.position
            return int(x)
        except Exception:
            return 0

    @staticmethod
    def _node_y(node) -> int:
        try:
            _x, y = node.position
            return int(y)
        except Exception:
            return 0

    @staticmethod
    def _node_area(node) -> int:
        try:
            width, height = node.size
            return int(width) * int(height)
        except Exception:
            return 0

    @staticmethod
    def _set_text(node, text: str) -> None:
        try:
            node.text = ""
            node.text = text
            return
        except Exception:
            pass
        node.grabFocus()
        rawinput.keyCombo("<Control>a")
        rawinput.pressKey("BackSpace")
        rawinput.typeText(text)

    def _click_named_control(self, name: str) -> None:
        window = self._current_window()
        node = self._wait_for(
            lambda: self._find_sensitive_named(window, name),
            timeout=20.0,
            interval=0.2,
        )
        self._click_node(node)

    def _click_app_named_control(self, name: str, timeout: float = 20.0) -> None:
        node = self._wait_for(
            lambda: self._find_sensitive_named(self._current_app(), name),
            timeout=timeout,
            interval=0.2,
        )
        self._click_node(node)

    def _activate_window_action(self, action_name: str) -> None:
        candidates = (
            "/team/holder/Holder/window/1",
            "/team/holder/Holder/window/0",
            "/team/holder/Holder",
        )
        errors = []
        for object_path in candidates:
            proc = subprocess.run(
                [
                    "gdbus",
                    "call",
                    "--session",
                    "--dest",
                    "team.holder.Holder",
                    "--object-path",
                    object_path,
                    "--method",
                    "org.gtk.Actions.Activate",
                    action_name,
                    "[]",
                    "{}",
                ],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
                text=True,
                check=False,
            )
            if proc.returncode == 0:
                return
            errors.append(f"{object_path}: {proc.stderr.strip()}")
        raise RuntimeError(
            "Could not activate GTK action '%s': %s"
            % (action_name, "; ".join(errors))
        )

    @staticmethod
    def _click_center(node) -> None:
        x, y = node.position
        width, height = node.size
        rawinput.click(int(x + width / 2), int(y + height / 2))

    def _has_visible_named(self, name: str, timeout: float = 10.0) -> bool:
        window = self._current_window()
        try:
            found = self._wait_for(
                lambda: True if self._find_named(window, name) is not None else None,
                timeout=timeout,
                interval=0.2,
            )
            return found is True
        except RuntimeError:
            return False

    @staticmethod
    def _click_node(node) -> None:
        for action_name in ("click", "press", "activate"):
            try:
                node.doActionNamed(action_name)
                return
            except Exception:
                pass
        try:
            node.click()
            return
        except Exception:
            pass
        try:
            node.grabFocus()
            rawinput.pressKey("space")
            return
        except Exception:
            pass
        raise RuntimeError(f"Cannot click node: {getattr(node, 'name', '<unnamed>')}")

    def _click_toolbox_toggle(self, window) -> None:
        buttons = window.findChildren(
            lambda node: "button" in getattr(node, "roleName", "").lower()
        )

        for button in buttons:
            name = (getattr(button, "name", "") or "").lower()
            if "toolbox" in name:
                self._click_node(button)
                return

        toggle_buttons = [
            button for button in buttons
            if getattr(button, "roleName", "").lower() == "toggle button"
        ]
        if len(toggle_buttons) >= 2:
            self._click_node(toggle_buttons[-1])
            return
        if toggle_buttons:
            self._click_node(toggle_buttons[0])
            return
        raise RuntimeError("Could not find toolbox toggle button in accessibility tree")

    @staticmethod
    def _has_toolbox_label(window) -> bool:
        expected_names = (
            "Toolbox",
            "AI Catalog",
            "New Terminal",
            "Refresh Catalog",
        )
        for child in window.findChildren(
            lambda node: getattr(node, "name", "") in expected_names
        ):
            if child is not None:
                return True
        return False

    @staticmethod
    def _wait_for(fn: Callable[[], object], timeout: float = 20.0, interval: float = 0.2):
        deadline = time.time() + timeout
        last_error = None
        while time.time() < deadline:
            try:
                value = fn()
                if value is not None:
                    return value
            except Exception as exc:
                last_error = exc
            time.sleep(interval)
        if last_error:
            raise RuntimeError(f"Timed out waiting; last error: {last_error}")
        raise RuntimeError("Timed out waiting for condition")
