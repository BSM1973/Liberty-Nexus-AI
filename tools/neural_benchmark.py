import hashlib
import pathlib
import platform
import re
import subprocess
import sys
import urllib.request

MODEL = pathlib.Path("benchmark-model.gguf")
URL = "https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/main/qwen2.5-1.5b-instruct-q4_k_m.gguf"
SHA = "6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e"
# ci-short runs both the context workload and the full audio chain on CPU.
# v0.5.9 macOS CPU job 159372379701 passed MASTER1, then hit the 2400 s
# deadline during QUALITY1. Reserve 3600 s for this complete workload.
# Keep the separate context and Metal generation budgets and all pass gates.
TIMEOUTS = {"ci-short": 3600, "ci-context": 2400, "ci-generation": 7200}
CONTEXT_MARKERS = {
    "MID_CANCEL_PASS", "PRE_CANCEL_PASS", "FAILED_RELOAD_PASS",
    "MUSICAL_CONTEXT_GENERATION_PASS", "HARMONIC_CONTEXT_GENERATION_PASS",
    "MELODIC_CONTEXT_GENERATION_PASS", "RHYTHMIC_CONTEXT_GENERATION_PASS",
    "ARRANGEMENT_CONTEXT_GENERATION_PASS", "ORCHESTRATION_CONTEXT_GENERATION_PASS",
    "EXPRESSION_CONTEXT_GENERATION_PASS", "STYLE_CONTEXT_GENERATION_PASS",
    "REASONING_CONTEXT_GENERATION_PASS", "MUSICAL_FINAL_LOCK_GENERATION_PASS",
    "CONTEXT_STAGE_PASS",
}
GENERATION_MARKERS = {
    "NEURAL_MIDI_GENERATION_PASS", "NEURAL_HARMONIC_GENERATION_PASS",
    "NEURAL_MELODIC_GENERATION_PASS", "NEURAL_RHYTHMIC_GENERATION_PASS", "NEURAL_ARRANGEMENT_GENERATION_PASS", "NEURAL_ORCHESTRATION_GENERATION_PASS", "NEURAL_EXPRESSION_GENERATION_PASS", "NEURAL_STYLE_GENERATION_PASS", "NEURAL_REASONING_GENERATION_PASS", "NEURAL_GENERATION_FINAL_LOCK_PASS", "NEURAL_AUDIO_RENDER_PASS", "NEURAL_ADVANCED_SYNTHESIS_PASS", "NEURAL_TIMBRE_DESIGN_PASS", "NEURAL_INSTRUMENT_GENERATION_PASS", "NEURAL_MULTITRACK_STEMS_PASS", "NEURAL_MIX_MASTER_PASS", "NEURAL_SPATIAL_EFFECTS_PASS", "NEURAL_PROFESSIONAL_MASTER_PASS", "NEURAL_AUDIO_QUALITY_PASS", "NEURAL_AUDIO_FINAL_LOCK_PASS", "NEURAL_AUDIO_UNDERSTANDING_PASS", "NEURAL_SPECTRAL_INTELLIGENCE_PASS", "NEURAL_TRANSIENT_DYNAMIC_PASS", "NEURAL_RHYTHMIC_AUDIO_INTELLIGENCE_PASS", "NEURAL_PITCH_TONAL_AUDIO_PASS", "NEURAL_TIMBRE_INSTRUMENT_AUDIO_PASS", "NEURAL_SOURCE_SEPARATION_AUDIO_PASS", "NEURAL_AUDIO_STRUCTURE_SEGMENTATION_PASS", "NEURAL_AUDIO_CONTEXT_INTERPRETATION_PASS", "NEURAL_AUDIO_UNDERSTANDING_FINAL_LOCK_PASS", "NEURAL_MULTIMODAL_INTELLIGENCE_PASS", "NEURAL_MULTIMODAL_CONTEXT_FUSION_PASS", "NEURAL_MULTIMODAL_REASONING_PASS", "NEURAL_MULTIMODAL_MEMORY_PASS", "NEURAL_MULTIMODAL_LEARNING_PASS", "NEURAL_MULTIMODAL_PERSONALIZATION_PASS", "NEURAL_MULTIMODAL_ADAPTIVE_PASS", "NEURAL_MULTIMODAL_DECISION_PASS",
}


def report_passes(report, returncode, mode, profile):
    if returncode or "BENCHMARK_TIMEOUT" in report:
        return False
    markers = set(re.findall(r"\b[A-Z_]+_PASS\b", report))
    required = {"BENCHMARK_STAGE_PASS"}
    context = profile != "ci-generation"
    if context:
        required |= CONTEXT_MARKERS
    if profile != "ci-context":
        required |= GENERATION_MARKERS
    if not required <= markers or report.count("tokens_per_s=") != (12 if context else 0):
        return False
    # Hosted macOS auto must actually exercise GPU offload, not count a CPU fallback.
    if mode == "auto" and not re.search(r"offloaded [1-9]\d*/\d+ layers to GPU", report):
        return False
    return True


def verify():
    with MODEL.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != SHA:
            raise RuntimeError("Model SHA256 mismatch")


def main():
    sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
    sys.stderr.reconfigure(encoding="utf-8", errors="backslashreplace")
    if sys.argv[1:] == ["download"]:
        urllib.request.urlretrieve(URL, MODEL)
        verify()
        return 0
    if len(sys.argv) not in (3, 4) or sys.argv[1] != "run" or sys.argv[2] not in ("cpu", "auto"):
        return 2
    mode = sys.argv[2]
    profile = sys.argv[3] if len(sys.argv) == 4 else "ci-short"
    if profile not in TIMEOUTS:
        return 2
    verify()
    name = "nexus_gguf_qualification" + (".exe" if platform.system() == "Windows" else "")
    candidates = [p for p in pathlib.Path("build").rglob(name) if p.is_file()]
    if len(candidates) != 1:
        raise RuntimeError(f"Expected one executable, found {candidates}")
    with open("benchmark-report.txt", "w", encoding="utf-8") as out:
        out.write(f"platform={platform.platform()} machine={platform.machine()} model_sha256={SHA} profile={profile} timeout_s={TIMEOUTS[profile]}\n")
        out.flush()
        try:
            result = subprocess.run([str(candidates[0].resolve()), str(MODEL.resolve()), mode, profile],
                                    stdout=out, stderr=subprocess.STDOUT, timeout=TIMEOUTS[profile])
        except subprocess.TimeoutExpired:
            out.write("\nBENCHMARK_TIMEOUT\n")
            out.flush()
            result = subprocess.CompletedProcess([], 124)
    report = pathlib.Path("benchmark-report.txt").read_text(encoding="utf-8", errors="replace")
    print(report)
    return 0 if report_passes(report, result.returncode, mode, profile) else 1


if __name__ == "__main__":
    sys.exit(main())
