#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 Kristen McWilliam <kristen@kde.org>
# SPDX-License-Identifier: MIT

"""
An empty fullscreen window, run as a separate process by test_10_do_not_disturb_allowed_app.py.

While it is focused, "Do not disturb" is turned on automatically. This allows testing popups that are
shown over a fullscreen window, and what happens when clicking them takes the focus from it.
"""

import gi

gi.require_version("Gtk", "4.0")
from gi.repository import Gtk


def on_activate(app: Gtk.Application) -> None:
    window = Gtk.ApplicationWindow(application=app, title="Fullscreen Window")
    window.fullscreen()
    window.present()


if __name__ == '__main__':
    application = Gtk.Application(application_id="org.kde.testwindow")
    application.connect("activate", on_activate)
    application.run()
