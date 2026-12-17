"""Fail closed on missing, incomplete or nonempty CodeQL SARIF results."""
import json
from pathlib import Path
import re
import sys


def check(directory):
    runs = 0
    alerts = 0
    for report in sorted(directory.rglob("*.sarif")):
        content = json.loads(report.read_bytes())
        for run in content["runs"]:
            if run["tool"]["driver"]["name"] != "CodeQL":
                raise SystemExit("Unexpected SARIF producer")
            if any(process.get("executionSuccessful") is False for process in run.get("invocations", [])):
                raise SystemExit("CodeQL did not complete successfully")
            runs += 1
            for result in run["results"]:
                alerts += 1
                rule = re.sub(r"[^a-zA-Z0-9._/-]", "_", result.get("ruleId", "unknown"))
                location = result["locations"][0]["physicalLocation"]
                file = re.sub(r"[^a-zA-Z0-9._/-]", "_", location["artifactLocation"]["uri"])
                line = int(location.get("region", {}).get("startLine", 1))
                print("Security review required for", rule[:120], "in", file[:190], "line", line)
    print(f"CodeQL reports checked: {runs}. Findings: {alerts}.")
    if not runs or alerts:
        raise SystemExit("A clean, complete analysis is required.")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
