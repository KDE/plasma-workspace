#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 Kristen McWilliam <kristen@kde.org>
# SPDX-License-Identifier: MIT

import os
import subprocess
import sys
import unittest

_applets_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir)
_appiumtests_dir = os.path.join(_applets_dir, os.pardir)
sys.path.insert(0, _appiumtests_dir)
sys.path.insert(0, _applets_dir)

from appium.webdriver.common.appiumby import AppiumBy
from gi.repository import GLib
from selenium.common.exceptions import NoSuchElementException, WebDriverException
from selenium.webdriver.common.action_chains import ActionChains
from selenium.webdriver.support import expected_conditions as EC
from selenium.webdriver.support.ui import WebDriverWait

from notificationstest.base import NotificationsTestBase
from utils.notification_helpers import send_notification

ALLOWED_APP = "org.kde.plasmashell"


class TestDoNotDisturbAllowedApp(NotificationsTestBase):

    @classmethod
    def setUpClass(cls) -> None:
        # Mode "x" so this never overwrites an existing config when not run in a clean home
        with open(os.path.join(GLib.get_user_config_dir(), "plasmanotifyrc"), "x", encoding="utf-8") as config:
            config.write(f"""[Notifications]
CriticalInDndMode=false

[Applications][{ALLOWED_APP}]
ShowPopupsInDndMode=true
""")

        super().setUpClass()

    def test_0_popups_survive_leaving_do_not_disturb(self) -> None:
        """
        Popups from an app allowed in "Do not disturb" must not be recreated when it is turned off.
        Otherwise, they can't be closed when clicking them is what turns it off, see https://bugs.kde.org/show_bug.cgi?id=531040
        """
        wait = WebDriverWait(self.driver, 5, ignored_exceptions=(NoSuchElementException, WebDriverException))
        wait.until(EC.presence_of_element_located((AppiumBy.NAME, "Do not disturb"))).click()
        wait.until(EC.presence_of_element_located((AppiumBy.XPATH, "//*[@name='Do not disturb' and contains(@states, 'checked')]")))

        popups = {}
        for summary, urgency in (("Allowed critical", 2), ("Allowed normal", 1)):
            send_notification({
                "app_name": "Appium Test",
                "summary": summary,
                "hints": {
                    "desktop-entry": GLib.Variant("s", ALLOWED_APP),
                    "urgency": GLib.Variant("y", urgency),
                },
                "timeout": 60 * 1000,
            })
            popups[summary] = wait.until(EC.presence_of_element_located((AppiumBy.XPATH, f"//notification[@name='{summary}']")))

        self.driver.find_element(AppiumBy.NAME, "Do not disturb").click()
        wait.until(EC.presence_of_element_located((AppiumBy.XPATH, "//*[@name='Do not disturb' and not(contains(@states, 'checked'))]")))

        for summary, popup in popups.items():
            with self.subTest(summary=summary):
                # Elements are equal only if they are the same accessible object, a recreated popup is a different one
                self.assertEqual(popup, wait.until(EC.presence_of_element_located((AppiumBy.XPATH, f"//notification[@name='{summary}']"))))

    def test_1_close_popup_over_fullscreen_window(self) -> None:
        """
        Clicking a popup shown over a fullscreen window takes focus from that window, which turns off "Do not disturb".
        The popup must still receive the click.
        """
        wait = WebDriverWait(self.driver, 5, ignored_exceptions=(NoSuchElementException, WebDriverException))

        window = subprocess.Popen([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "fullscreen_window.py")], stdout=sys.stderr, stderr=sys.stderr)
        self.addCleanup(window.wait, 10)
        self.addCleanup(window.terminate)
        wait.until(EC.presence_of_element_located((AppiumBy.XPATH, "//*[@name='Do not disturb' and contains(@states, 'checked')]")))

        summary = "Over fullscreen"
        send_notification({
            "app_name": "Appium Test",
            "summary": summary,
            "hints": {
                "desktop-entry": GLib.Variant("s", ALLOWED_APP),
                "urgency": GLib.Variant("y", 2),
            },
            "timeout": 60 * 1000,
        })
        popup_xpath = f"//notification[@name='{summary}']"
        close_button = wait.until(EC.presence_of_element_located((AppiumBy.XPATH, f"{popup_xpath}//button[@name='Close']")))

        # Must be real pointer input, element.click() only invokes the accessible action and doesn't move the focus.
        # Hold the button like a person would, so that the focus changes between press and release.
        ActionChains(self.driver).move_to_element(close_button).pause(1).click_and_hold().pause(0.5).release().perform()
        wait.until_not(EC.presence_of_element_located((AppiumBy.XPATH, popup_xpath)))


if __name__ == '__main__':
    unittest.main()
