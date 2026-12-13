#!/usr/bin/env python3
"""Exercise the workbench executable on an interactive Linux X11 desktop."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

try:
    import pyatspi
except ImportError as error:
    raise SystemExit("The desktop test requires python3-pyatspi.") from error


def wait_for(description, probe, timeout=6):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = probe()
        if result:
            return result
        time.sleep(0.05)
    raise AssertionError(description)


def descendants(root):
    yield root
    for child in root:
        if child is not None:
            yield from descendants(child)


def find(root, role, name=None):
    return next((item for item in descendants(root)
                 if item.getRoleName() == role and (name is None or item.name == name)
                 and item.getState().contains(pyatspi.STATE_SHOWING)), None)


def control(root, role, name=None):
    return wait_for(f"Missing visible {role} {name or ''}", lambda: find(root, role, name))


def extents(control):
    return control.queryComponent().getExtents(pyatspi.DESKTOP_COORDS)


def center(control):
    rect = extents(control)
    if rect.width <= 0 or rect.height <= 0:
        raise AssertionError(f"{control.name} has no screen area: {rect}")
    return rect.x + rect.width // 2, rect.y + rect.height // 2


def click(control, event="b1c"):
    pyatspi.Registry.generateMouseEvent(*center(control), event)


def type_into(dialog, text):
    entry = control(dialog, "text")
    click(entry)
    wait_for("Text input did not receive keyboard focus",
             lambda: entry.getState().contains(pyatspi.STATE_FOCUSED))
    pyatspi.Registry.generateKeyboardEvent(0, text, pyatspi.KEY_STRING)
    wait_for(f"Text input did not receive {text!r}", lambda: entry.queryText().getText(0, -1) == text)


def file_action(app, name):
    click(control(app, "menu item", "文件"))
    click(control(app, "menu item", name))


def open_canvas(app, path):
    file_action(app, "打开画布…")

    def open_dialog():
        # The GTK platform theme exports its native chooser on a separate accessibility root.
        for root in pyatspi.Registry.getDesktop(0):
            if root.get_process_id() == app.get_process_id():
                native = find(root, "file chooser", "打开画布")
                if native is not None:
                    return native
        dialog = find(app, "dialog", "打开画布")
        return dialog if dialog is not None and find(dialog, "text") is not None else None

    dialog = wait_for("The file chooser did not open", open_dialog)
    if dialog.getRoleName() == "file chooser":
        click(control(dialog, "table cell", path.name), "b1d")
    else:
        type_into(dialog, str(path))
        pyatspi.Registry.generateKeyboardEvent(0xFF0D, "", pyatspi.KEY_SYM)  # X11 Return


def create_plan(app, name):
    dialog = control(app, "dialog", "新建计划")
    type_into(dialog, name)
    click(control(dialog, "push button", "创建"))


def select_plan(app, name):
    button = visible_plan(app, name)
    click(button)
    active_plan(app, name)


def visible_plan(app, name):
    sidebar = control(app, "frame", "项目计划")
    name_in_sidebar = f"{name}，0 个节点"

    def unclipped():
        button = find(sidebar, "check box", name_in_sidebar)
        if button is None:
            return None
        x, y = center(button)
        ancestor = button.parent
        while ancestor is not None:
            rect = extents(ancestor)
            if not (rect.x <= x < rect.x + rect.width and rect.y <= y < rect.y + rect.height):
                return None
            if ancestor == sidebar:
                return button
            ancestor = ancestor.parent
        return None

    return wait_for(f"{name} is clipped or missing from the visible sidebar", unclipped, timeout=1)


def active_plan(app, name):
    button = visible_plan(app, name)
    wait_for(f"{name} did not become the active plan", lambda: button.getState().contains(pyatspi.STATE_CHECKED))
    control(app, "frame", f"Desktop UI — {name} — 项目路线图工作台")


def screenshot(app, directory, name):
    if directory is None:
        return
    from PIL import ImageGrab

    window = next(item for item in app if item.getRoleName() == "frame")
    rect = extents(window)
    ImageGrab.grab(bbox=(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height)).save(directory / name)


@contextmanager
def launch(executable, directory):
    environment = os.environ.copy()
    environment.update(QT_QPA_PLATFORM="xcb", QT_LINUX_ACCESSIBILITY_ALWAYS_ON="1",
                       XDG_CONFIG_HOME=str(directory), XDG_DATA_HOME=str(directory))
    process = subprocess.Popen([str(executable)], cwd=directory, env=environment)
    try:
        desktop = pyatspi.Registry.getDesktop(0)
        app = wait_for("The workbench did not open an accessible X11 window", lambda: next(
            (item for item in desktop if item.get_process_id() == process.pid and item.childCount), None))
        window = next(item for item in app if item.getRoleName() == "frame")
        wait_for("The workbench window did not receive desktop focus",
                 lambda: window.getState().contains(pyatspi.STATE_ACTIVE))
        yield app, process
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


def exit_app(app, process):
    file_action(app, "退出")
    if process.wait(timeout=6) != 0:
        raise AssertionError("The workbench did not exit successfully")


def exercise(executable, screenshots):
    first, second = "desktop alpha", "desktop beta"
    with tempfile.TemporaryDirectory(prefix="roadmap-desktop-") as temporary:
        directory = Path(temporary)
        canvas_path = directory / "desktop.json"
        canvas_path.write_text(json.dumps({
            "format": "roadmap-canvas", "version": 2,
            "project": {"title": "Desktop UI", "plans": [], "nodes": [], "dependencies": [],
                        "efforts": [], "positions": {}},
            "view": {"activeScope": "", "lastCanvas": {}, "selections": {}, "cameras": {}, "listFolds": {}},
        }), encoding="utf-8")

        with launch(executable, directory) as (app, process):
            open_canvas(app, canvas_path)
            click(control(app, "push button", "新建计划"))
            create_plan(app, first)
            active_plan(app, first)
            screenshot(app, screenshots, "01-first-plan.png")
            print("PASS: First plan is visible and active immediately after creation", flush=True)

            file_action(app, "新建计划…")
            create_plan(app, second)
            active_plan(app, second)
            select_plan(app, first)
            file_action(app, "保存画布")
            control(app, "status bar", "已保存画布 desktop.json")
            exit_app(app, process)

        with launch(executable, directory) as (app, process):
            open_canvas(app, canvas_path)
            active_plan(app, first)
            select_plan(app, second)
            screenshot(app, screenshots, "02-reopened-second-plan.png")
            select_plan(app, first)
            screenshot(app, screenshots, "03-reopened-first-plan.png")
            print("PASS: A new workbench process reopened the file and mouse clicks switched both plans", flush=True)
            exit_app(app, process)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--screenshots", type=Path)
    arguments = parser.parse_args()
    if not os.environ.get("DISPLAY") or os.environ.get("XDG_SESSION_TYPE") == "wayland":
        parser.error("Run this test in a visible Linux X11 desktop session.")
    if arguments.screenshots is not None:
        arguments.screenshots.mkdir(parents=True, exist_ok=True)
    exercise(arguments.executable.resolve(), arguments.screenshots)
