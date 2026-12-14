import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("analyzer", Path(__file__).resolve().parents[1] / "tools/analyze_refresh_log.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

def fixture():
    lines = []
    for profile in module.PROFILES:
        for i in range(1, 18):
            fields = dict.fromkeys(module.NUMBERS, 0)
            fields.update(total_us=800000 if profile == "baseline" else 600000, w=400, h=300, bytes=30000)
            lines.append(f"RockBase profile={profile} frame={i}/17 type={'FULL' if i == 1 else 'PARTIAL'} " + " ".join(f"{k}={v}" for k, v in fields.items()) + " error=ESP_OK")
    return "\n".join(lines)

class LogTests(unittest.TestCase):
    def test_complete(self):
        report = module.analyze(fixture())
        self.assertEqual(report["stream"]["gain_percent"], 25)
        self.assertEqual(report["baseline"]["partial_frames"], 16)

    def test_window_is_optional_but_never_accept_incomplete_window(self):
        two = "\n".join(line for line in fixture().splitlines() if "profile=window" not in line)
        self.assertEqual(set(module.analyze(two)), {"baseline", "stream"})
        with self.assertRaises(ValueError):
            module.analyze(two, require_window=True)
        with self.assertRaises(ValueError):
            module.analyze(two + "\n" + fixture().splitlines()[-1])

    def test_rejects_missing_duplicate_failed_full_and_malformed(self):
        text = fixture()
        for invalid in ("\n".join(text.splitlines()[1:]), text + "\n" + text.splitlines()[-1], text.replace("error=ESP_OK", "error=ESP_FAIL", 1), text.replace("frame=17/17 type=PARTIAL", "frame=17/17 type=FULL"), text.replace("total_us=800000", "total_us=oops", 1)):
            with self.subTest(invalid=invalid[:60]), self.assertRaises(ValueError):
                module.analyze(invalid)

if __name__ == "__main__":
    unittest.main()
