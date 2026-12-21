import hashlib
import pathlib
import platform
import subprocess
import sys

sys.stdout.reconfigure(encoding='utf-8', errors='backslashreplace')
sys.stderr.reconfigure(encoding='utf-8', errors='backslashreplace')
import urllib.request

MODEL = pathlib.Path("benchmark-model.gguf")
URL = "https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/main/qwen2.5-1.5b-instruct-q4_k_m.gguf"
SHA = "6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e"

def verify():
    with MODEL.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != SHA:
            raise RuntimeError("Model SHA256 mismatch")

if sys.argv[1:] == ["download"]:
    urllib.request.urlretrieve(URL, MODEL)
    verify()
elif len(sys.argv) == 3 and sys.argv[1] == "run" and sys.argv[2] in ("cpu", "auto"):
    verify()
    name = "nexus_gguf_qualification" + (".exe" if platform.system() == "Windows" else "")
    candidates = [p for p in pathlib.Path("build").rglob(name) if p.is_file()]
    if len(candidates) != 1:
        raise RuntimeError(f"Expected one executable, found {candidates}")
    with open("benchmark-report.txt", "w", encoding="utf-8") as out:
        out.write(f"platform={platform.platform()} machine={platform.machine()} model_sha256={SHA}\n")
        out.flush()
        try:
            result = subprocess.run([str(candidates[0].resolve()), str(MODEL.resolve()), sys.argv[2], 'ci-short'], stdout=out, stderr=subprocess.STDOUT, timeout=2400)
        except subprocess.TimeoutExpired:
            out.write('\nBENCHMARK_TIMEOUT\n')
            out.flush()
            result = subprocess.CompletedProcess([], 124)
    report = pathlib.Path("benchmark-report.txt").read_text(encoding="utf-8", errors="replace")
    print(report)
    if (result.returncode or "GENERATION_PASS" not in report or "MID_CANCEL_PASS" not in report
            or "PRE_CANCEL_PASS" not in report or "FAILED_RELOAD_PASS" not in report
            or "MUSICAL_CONTEXT_GENERATION_PASS" not in report
            or "HARMONIC_CONTEXT_GENERATION_PASS" not in report
            or "MELODIC_CONTEXT_GENERATION_PASS" not in report
            or "RHYTHMIC_CONTEXT_GENERATION_PASS" not in report
            or "ARRANGEMENT_CONTEXT_GENERATION_PASS" not in report
            or "ORCHESTRATION_CONTEXT_GENERATION_PASS" not in report
            or "EXPRESSION_CONTEXT_GENERATION_PASS" not in report
            or "STYLE_CONTEXT_GENERATION_PASS" not in report
            or "REASONING_CONTEXT_GENERATION_PASS" not in report
            or "MUSICAL_FINAL_LOCK_GENERATION_PASS" not in report
            or "NEURAL_MIDI_GENERATION_PASS" not in report
            or "NEURAL_HARMONIC_GENERATION_PASS" not in report
            or "NEURAL_MELODIC_GENERATION_PASS" not in report
            or report.count("tokens_per_s=") != 12):
        sys.exit(1)
else:
    sys.exit(2)
