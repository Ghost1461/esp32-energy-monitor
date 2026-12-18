"""Source-level checks; these do not emulate or validate the ESP32 hardware."""
import re
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SKETCH = ROOT / "firmware/energy_monitor/energy_monitor.ino"
SOURCE = SKETCH.read_text(encoding="utf-8")


class SourceChecks(unittest.TestCase):
    def test_private_credentials_not_in_sketch(self):
        self.assertIn('#include "secrets.h"', SOURCE)
        for name in ("WIFI_SSID", "WIFI_PASSWORD", "AP_PASSWORD"):
            self.assertNotRegex(SOURCE, rf'const\s+char\s*\*\s*{name}\s*=')
        self.assertIn("secrets.h", (ROOT / ".gitignore").read_text())
        self.assertFalse((SKETCH.parent / "secrets.h").exists())

    def test_dashboard_commands_have_endpoints(self):
        commands = re.findall(r"sendCommand\('([^']+)'\)", SOURCE)
        self.assertEqual(len(commands),5)
        for command in commands:
            self.assertIn(f'server.on("{command}", HTTP_POST', SOURCE)
        self.assertIn('server.on("/api/status", HTTP_GET', SOURCE)
        self.assertNotIn("sendCommand('/sensor/calibrate')", SOURCE)
        disabled = SOURCE.split('server.on("/sensor/calibrate", HTTP_POST',1)[1].split('server.on(',1)[0]
        self.assertIn("403",disabled)
        self.assertNotIn("calibrateACS712()",disabled)

    def test_dashboard_script_syntax(self):
        if not shutil.which("node"):
            self.skipTest("Node.js is not installed")
        script = re.search(r"<script>(.*?)</script>", SOURCE, re.S).group(1)
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "dashboard.js"
            file.write_text(script, encoding="utf-8")
            subprocess.run(["node","--check",str(file)],check=True)


if __name__ == "__main__":
    unittest.main()
