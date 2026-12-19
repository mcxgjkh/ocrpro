"""Static checks for scripts/run_windows_benchmark.ps1 (plan task 5).

The script itself only runs on Windows with a real GPU/runtime; these checks guard the
contract that the Windows manual benchmark relies on (required parameters, JSON fields,
strict no-fallback switch, DirectML version recording). They are not a substitute for
running the script on a Windows machine.
"""

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "run_windows_benchmark.ps1"


class WindowsGpuScriptStaticTest(unittest.TestCase):
    def setUp(self):
        self.text = SCRIPT.read_text(encoding="utf-8")

    def test_required_parameters_exist(self):
        for token in ("$Cli", "$Det", "$Rec", "$Images", "$Providers", "$BatchSizes"):
            self.assertIn(token, self.text)
        for token in ("[switch]$Strict", "[int]$PageThreads"):
            self.assertIn(token, self.text)

    def test_strict_mode_passes_no_cpu_fallback(self):
        self.assertIn("--no-cpu-fallback", self.text)
        self.assertIn("if ($Strict) { $argList += '--no-cpu-fallback' }", self.text)

    def test_records_required_measurements(self):
        for field in (
            "peak_working_set_mb",
            "peak_private_mb",
            "cpu_time_s",
            "peak_gpu_memory_used_mb",
            "peak_gpu_utilization_pct",
            "fallback_reason",
            "provider_actual",
            "recognition_backend",
            "sha256",
            "seconds_per_page",
            "stderr_tail",
            "exit_code",
        ):
            self.assertIn(field, self.text)

    def test_records_runtime_and_directml_versions(self):
        self.assertIn("onnxruntime.dll", self.text)
        self.assertIn("DirectML.dll", self.text)
        self.assertIn("nvidia-smi", self.text)
        self.assertIn("nvidia_smi", self.text)


if __name__ == "__main__":
    unittest.main()
