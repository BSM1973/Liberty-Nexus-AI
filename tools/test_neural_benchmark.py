import unittest
from neural_benchmark import CONTEXT_MARKERS, GENERATION_MARKERS, TIMEOUTS, report_passes


class BenchmarkGateTests(unittest.TestCase):
    def report(self, profile):
        tokens = "tokens_per_s=0.16\n" * 12 if profile != "ci-generation" else ""
        markers = {"BENCHMARK_STAGE_PASS"}
        if profile != "ci-generation":
            markers |= CONTEXT_MARKERS
        if profile != "ci-context":
            markers |= GENERATION_MARKERS
        return tokens + "; ".join(sorted(markers)) + "\noffloaded 29/29 layers to GPU\n"

    def test_profiles(self):
        for profile in ("ci-short", "ci-context", "ci-generation"):
            with self.subTest(profile=profile):
                report = self.report(profile)
                self.assertTrue(report_passes(report, 0, "auto", profile))
                self.assertFalse(report_passes(report, 124, "auto", profile))
                self.assertFalse(report_passes(report + "BENCHMARK_TIMEOUT", 0, "auto", profile))
                self.assertFalse(report_passes(report.replace("BENCHMARK_STAGE_PASS", ""), 0, "auto", profile))
                self.assertFalse(report_passes(report.replace("offloaded 29/29", "offloaded 0/29"), 0, "auto", profile))
                self.assertTrue(report_passes(report.replace("offloaded 29/29", "offloaded 0/29"), 0, "cpu", profile))
                required = (CONTEXT_MARKERS if profile != "ci-generation" else set()) | (GENERATION_MARKERS if profile != "ci-context" else set())
                for marker in required:
                    self.assertFalse(report_passes(report.replace(marker, ""), 0, "auto", profile))

    def test_spatial_generation_budget_and_gate(self):
        self.assertEqual(TIMEOUTS["ci-generation"], 7200)
        self.assertEqual(TIMEOUTS["ci-short"], 3600)
        self.assertEqual(TIMEOUTS["ci-context"], 2400)
        report = self.report("ci-generation")
        self.assertFalse(report_passes(report.replace("NEURAL_SPATIAL_EFFECTS_PASS", "NEURAL_SPATIAL_EFFECTS_START"), 0, "auto", "ci-generation"))
        self.assertFalse(report_passes(report.replace("NEURAL_AUDIO_FINAL_LOCK_PASS", "NEURAL_AUDIO_FINAL_LOCK_START"), 0, "auto", "ci-generation"))
        self.assertFalse(report_passes(report + "\nBENCHMARK_TIMEOUT\n", 124, "auto", "ci-generation"))

    def test_cpu_final_lock_remains_required(self):
        report = self.report("ci-short").replace("offloaded 29/29", "offloaded 0/29")
        self.assertTrue(report_passes(report, 0, "cpu", "ci-short"))
        for marker in ("NEURAL_AUDIO_QUALITY_PASS", "NEURAL_AUDIO_FINAL_LOCK_PASS", "NEURAL_AUDIO_UNDERSTANDING_PASS", "NEURAL_SPECTRAL_INTELLIGENCE_PASS", "NEURAL_TRANSIENT_DYNAMIC_PASS", "NEURAL_RHYTHMIC_AUDIO_INTELLIGENCE_PASS", "NEURAL_PITCH_TONAL_AUDIO_PASS", "NEURAL_TIMBRE_INSTRUMENT_AUDIO_PASS", "NEURAL_SOURCE_SEPARATION_AUDIO_PASS", "NEURAL_AUDIO_STRUCTURE_SEGMENTATION_PASS", "NEURAL_AUDIO_CONTEXT_INTERPRETATION_PASS", "NEURAL_AUDIO_UNDERSTANDING_FINAL_LOCK_PASS", "NEURAL_MULTIMODAL_INTELLIGENCE_PASS", "NEURAL_MULTIMODAL_CONTEXT_FUSION_PASS", "NEURAL_MULTIMODAL_REASONING_PASS", "NEURAL_MULTIMODAL_MEMORY_PASS", "NEURAL_MULTIMODAL_LEARNING_PASS", "NEURAL_MULTIMODAL_PERSONALIZATION_PASS", "NEURAL_MULTIMODAL_ADAPTIVE_PASS", "NEURAL_MULTIMODAL_DECISION_PASS"):
            self.assertFalse(report_passes(report.replace(marker, ""), 0, "cpu", "ci-short"))
        self.assertFalse(report_passes(report + "\nBENCHMARK_TIMEOUT\n", 124, "cpu", "ci-short"))

    def test_wrong_workload(self):
        self.assertFalse(report_passes(self.report("ci-context"), 0, "auto", "ci-short"))
        self.assertFalse(report_passes(self.report("ci-generation"), 0, "auto", "ci-context"))
        self.assertFalse(report_passes(self.report("ci-context").replace("tokens_per_s=", "", 1), 0, "auto", "ci-context"))
        self.assertFalse(report_passes(self.report("ci-generation") + "tokens_per_s=1", 0, "auto", "ci-generation"))


if __name__ == "__main__":
    unittest.main()
