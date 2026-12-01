from ezpp_bench import ASK, PROFILERS, matrix, score, tokens
from harness_adapter import blue_response


correct = {"top_site": "scan_batch", "value": 162, "unit": "samples"}
missing = {"top_site": None, "value": None, "unit": None}
assert score(correct, correct, True) == 100
assert score(correct, correct, False) == 90
assert score(correct, dict(correct, value=True), True) == 70
assert score(missing, missing, True) == 30
assert score(missing, {}, False) == 0
assert tokens({"usage": {"input_tokens": 5, "output_tokens": 2}}) == 7
assert tokens({"usage": {"input_tokens": 5}}) is None


stream = [
    b': heartbeat\n',
    b'data: {"delta":"draft","done":false}\n',
    b'data: {"content":"answer","done":true,"usage":{"prompt_tokens":100,"completion_tokens":12}}\n',
]
assert blue_response(stream) == {"response": "answer", "usage": {"input_tokens": 100, "output_tokens": 12}}
assert blue_response([b'data: {"done":true,"stats":{"input_tokens":100,"output_tokens":12}}'])["usage"] is None


rows = [
    {"harness": harness, "profiler": profiler, "case": case, "trial": 1, "score": value, "seconds": 1,
     "usage": {"input_tokens": 100, "output_tokens": 20 + (case == "wait")}}
    for harness, value in (("codex", 60), ("claude", 90), ("blue", 90))
    for profiler in PROFILERS
    for case in ASK
]
table = matrix(rows + [dict(rows[0], harness="dsh")], 1)
assert "| 1 | Claude Code | **90.00** |" in table
assert "| 1 | ZimaOS-Blue | **90.00** |" in table
assert "| 3 | Codex CLI | **60.00** |" in table
assert "| — | DeepSeekHarness | — | 未完成 1/2 |" in table
assert "**90.0** / 1.00 s / 120.5" in table
