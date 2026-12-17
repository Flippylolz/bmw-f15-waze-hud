"""Negative tests for the CI report reader. No public artifacts are uploaded."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import runpy
import tempfile


def run():
    check = runpy.run_path(str(Path(__file__).with_name("check_scan.py")))["check"]
    good = {"tool": {"driver": {"name": "CodeQL"}}, "results": [],
            "invocations": [{"executionSuccessful": True}]}
    bad = {"ruleId": "test/finding", "locations": [{"physicalLocation": {
        "artifactLocation": {"uri": "example.c"}, "region": {"startLine": 1}}}]}
    with tempfile.TemporaryDirectory() as tmp, redirect_stdout(io.StringIO()):
        root = Path(tmp)
        item = root / "synthetic.sarif"
        for report in (None, {}, {"runs": []}, {"runs": [dict(good, results=[bad])]},
                       {"runs": [dict(good, tool={"driver": {"name": "Unknown"}})]},
                       {"runs": [dict(good, invocations=[{"executionSuccessful": False}])]}):
            if report is not None:
                item.write_text(json.dumps(report))
            try:
                check(root)
            except (KeyError, SystemExit):
                continue
            raise AssertionError("A missing, invalid or nonempty report passed")
        item.write_text(json.dumps({"runs": [good]}))
        check(root)
    print("Scan gate accepted a clean report and blocked six incomplete or failing cases.")


if __name__ == "__main__":
    run()
