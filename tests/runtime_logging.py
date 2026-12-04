#!/usr/bin/env python3

"""Exercise runtime logging using the existing command-line entry points."""

import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class RuntimeLoggingTest(unittest.TestCase):
    def setUp(self):
        runtime = tempfile.TemporaryDirectory()
        self.addCleanup(runtime.cleanup)
        self.directory = Path(runtime.name)
        self.default_config = self.directory / "config" / "roadmap-workbench" / "config.yaml"
        self.log_file = self.directory / "data" / "roadmap-workbench" / "roadmap-workbench.log"
        self.environment = os.environ.copy()
        self.environment.update(
            QT_QPA_PLATFORM="offscreen",
            XDG_CONFIG_HOME=str(self.directory / "config"),
            XDG_DATA_HOME=str(self.directory / "data"),
            XDG_RUNTIME_DIR=str(self.directory / "runtime"),
        )
        self.environment.pop("QT_LOGGING_CONF", None)
        self.environment.pop("QT_LOGGING_RULES", None)
        (self.directory / "runtime").mkdir(mode=0o700)

    def launch(self, *arguments):
        return subprocess.run(
            [EXECUTABLE, *arguments],
            capture_output=True,
            encoding="utf-8",
            env=self.environment,
            timeout=15,
        )

    def test_default_startup_logs_to_stderr_and_file(self):
        check = self.launch("--check")

        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertEqual(
            check.stdout.splitlines(),
            [
                "release 3/4 late 0/3",
                "platform 1/2 late 1/2",
                "project 4/6 late 1/5",
                "focus M-RELEASE",
                "platform-follow 1 截止逾期,漏跟进",
                "release-canvas 5",
            ],
        )
        self.assertIn("INFO [roadmap.app] operation=app.start result=success", check.stderr)
        self.assertIn("INFO [roadmap.app] operation=app.exit result=success", check.stderr)
        self.assertRegex(check.stderr, r"^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\.\d{3}(?:[+-]\d{2}:\d{2}|Z) ")
        self.assertEqual(self.log_file.read_text(encoding="utf-8"), check.stderr)

    def test_explicit_config_overrides_discovery_and_resolves_relative_path(self):
        self.default_config.parent.mkdir(parents=True)
        self.default_config.write_text("logging: {file: discovered.log}\n", encoding="utf-8")
        check = self.launch("--check")
        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertTrue(self.default_config.with_name("discovered.log").is_file())

        config_path = self.directory / "custom.yaml"
        config_path.write_text("logging: {file: custom.log}\n", encoding="utf-8")
        check = self.launch("--check", "--config", str(config_path))
        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertEqual(config_path.with_suffix(".log").read_text(encoding="utf-8"), check.stderr)
        self.assertFalse(self.log_file.exists())

    def test_invalid_config_stops_before_check_with_a_visible_error(self):
        self.environment["QT_LOGGING_RULES"] = "roadmap.*=false"
        config_path = self.directory / "bad.yaml"
        examples = {
            "logging: [": "invalid_yaml",
            "null": "root",
            "{}\n---\n{}": "multiple_documents",
            "logging: {level: debug, level: info}": "duplicate_key",
            "logging: {extra: hidden} ": "unknown_key",
            "logging: {level: fatal}": "logging.level",
            "logging: {file: false}": "logging.file",
            "logging: {max_size_mib: '5'}": "logging.max_size_mib",
            "logging: {max_size_mib: 0}": "logging.max_size_mib",
            "logging: {backups: 21}": "logging.backups",
        }
        for yaml, detail in examples.items():
            with self.subTest(yaml=yaml):
                config_path.write_text(yaml, encoding="utf-8")
                check = self.launch("--check", "--config", str(config_path))
                self.assertNotEqual(check.returncode, 0)
                self.assertEqual(check.stdout, "")
                self.assertIn("ERROR [roadmap.app] operation=config.load result=failed", check.stderr)
                self.assertIn(str(config_path), check.stderr)
                self.assertIn(detail, check.stderr)
                self.assertNotIn("hidden", check.stderr)

    def test_missing_explicit_path_does_not_use_defaults(self):
        for args in [("--config",), ("--config", str(self.directory / "missing.yaml"))]:
            with self.subTest(args=args):
                check = self.launch("--check", *args)
                self.assertNotEqual(check.returncode, 0)
                self.assertEqual(check.stdout, "")
                self.assertIn("ERROR [roadmap.app] operation=config.load result=failed", check.stderr)

    def test_unreadable_discovered_config_is_reported(self):
        self.default_config.mkdir(parents=True)
        check = self.launch("--check")
        self.assertNotEqual(check.returncode, 0)
        self.assertIn("ERROR [roadmap.app] operation=config.load result=failed", check.stderr)
        self.assertIn(str(self.default_config), check.stderr)

    def test_stderr_only_and_level_are_applied(self):
        self.environment["QT_LOGGING_RULES"] = "roadmap.*=false"
        config_path = self.directory / "console.yaml"
        config_path.write_text("logging: {file: null, level: debug}\n", encoding="utf-8")
        check = self.launch("--check", "--config", str(config_path))
        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertIn("DEBUG [roadmap.app] operation=config.load result=success", check.stderr)
        self.assertIn("INFO [roadmap.app] operation=app.check result=success", check.stderr)
        self.assertFalse(self.log_file.exists())

        config_path.write_text("logging: {file: null, level: error}\n", encoding="utf-8")
        check = self.launch("--check", "--config", str(config_path))
        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertNotIn("[roadmap.app]", check.stderr)

    def test_append_and_rotate_shared_file_in_backup_order(self):
        config_path = self.directory / "rotation.yaml"
        config_path.write_text("logging: {max_size_mib: 1, backups: 2}\n", encoding="utf-8")
        self.log_file.parent.mkdir(parents=True)
        full = b"x" * (1024 * 1024 - 1) + b"\n"
        self.log_file.write_bytes(full)
        self.log_file.with_suffix(".log.1").write_bytes(b"previous\n")
        self.log_file.with_suffix(".log.2").write_bytes(b"expired\n")
        self.log_file.with_suffix(".log.10").write_bytes(b"earlier retention\n")

        def launch_check(_):
            return self.launch("--check", "--config", str(config_path))

        with ThreadPoolExecutor(max_workers=8) as pool:
            results = list(pool.map(launch_check, range(16)))

        for check in results:
            self.assertEqual(check.returncode, 0, check.stderr)
            self.assertNotIn("ERROR [roadmap.log]", check.stderr)
        records = self.log_file.read_text(encoding="utf-8").splitlines()
        self.assertCountEqual(records, [line for check in results for line in check.stderr.splitlines()])
        self.assertEqual(self.log_file.with_suffix(".log.1").read_bytes(), full)
        self.assertEqual(self.log_file.with_suffix(".log.2").read_bytes(), b"previous\n")
        self.assertFalse(self.log_file.with_suffix(".log.10").exists())

    def test_file_sink_failure_is_visible_even_with_error_level(self):
        config_path = self.directory / "fallback.yaml"
        config_path.write_text("logging: {file: blocked/frame.log, level: error}\n", encoding="utf-8")
        (self.directory / "blocked").write_text("keep me", encoding="utf-8")
        check = self.launch("--check", "--config", str(config_path))
        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertIn("ERROR [roadmap.log] operation=log.file result=failed stage=open", check.stderr)
        self.assertNotIn("[roadmap.app]", check.stderr)
        self.assertIn("release 3/4", check.stdout)

    def test_rotation_failure_keeps_active_log_and_uses_stderr(self):
        config_path = self.directory / "rotation.yaml"
        config_path.write_text("logging: {max_size_mib: 1, backups: 1}\n", encoding="utf-8")
        self.log_file.parent.mkdir(parents=True)
        full = b"x" * (1024 * 1024 - 1) + b"\n"
        self.log_file.write_bytes(full)
        self.log_file.with_suffix(".log.1").mkdir()

        check = self.launch("--check", "--config", str(config_path))

        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertEqual(check.stderr.count("ERROR [roadmap.log] operation=log.file result=failed stage=rotate"), 1)
        self.assertIn("INFO [roadmap.app] operation=app.exit result=success", check.stderr)
        self.assertEqual(self.log_file.read_bytes(), full)

    def test_grab_logs_success_and_failure_without_leaking_target(self):
        config_path = self.directory / "grab.yaml"
        config_path.write_text("logging: {file: null}\n", encoding="utf-8")
        screenshot = self.directory / "snapshot.png"
        check = self.launch("--grab", str(screenshot), "--config", str(config_path))
        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertEqual(check.stdout, f"grab ok {screenshot}\n")
        self.assertTrue(screenshot.read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))
        self.assertIn("INFO [roadmap.app] operation=app.grab result=success", check.stderr)

        config_path.write_text("logging: {file: null, level: warn}\n", encoding="utf-8")
        unavailable = self.directory / "private-project-name" / "snapshot.png"
        check = self.launch("--grab", str(unavailable), "--config", str(config_path))
        self.assertEqual(check.returncode, 0, check.stderr)
        self.assertEqual(check.stdout, f"grab fail {unavailable}\n")
        self.assertIn("ERROR [roadmap.app] operation=app.grab result=failed", check.stderr)
        self.assertNotIn("INFO [roadmap.app]", check.stderr)
        self.assertNotIn("private-project-name", check.stderr)


if __name__ == "__main__":
    EXECUTABLE = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
