"""Interrupt a synthetic clear, then restart a real browser twice to test recovery.

Each run uses one disposable profile and one local copy of the bundled page.
Only fixed synthetic test instructions are appended to that copy.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MAC = Path("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
COMMON = """
function verdict(success) {
  const part = document.createElement('p');
  part.id = 'test-result';
  part.textContent = success ? 'passed' : 'failed';
  document.body.append(part);
}
const localReport = () => window.localStorage.getItem('f15.cockpit.recovery.v1');
"""
STOP = """
byId('nav-faults').click();
byId('read').click();
byId('repair').click();
byId('arm').click();
const reviewing = byId('ask').open;
const late = byId('confirm').onclick;
byId('input').value = 'PRIVATE_SAMPLE_INPUT';
window.dispatchEvent(new ErrorEvent('error', {
  error:new Error('PRIVATE_SAMPLE_ERROR'), message:'PRIVATE_SAMPLE_MESSAGE',
  filename:window.location.href, lineno:758
}));
const json = localReport(), recordForTest = JSON.parse(json);
late();
window.dispatchEvent(new ErrorEvent('error',{error:new TypeError('PRIVATE_SAMPLE_2')}));
verdict(reviewing && !byId('ask').open && byId('deck').hidden && !byId('incident').hidden &&
  byId('input').value === '' && recordForTest.screen === 'diagnostics' &&
  recordForTest.source === 'window' && recordForTest.line === 758 &&
  recordForTest.operation === 'review' && !json.includes('PRIVATE_SAMPLE') &&
  !json.includes('P0171') && !json.includes('file:') &&
  localReport() === json && byId('report-json').value === json);
"""
REOPEN = """
const visible = !byId('incident').hidden && !byId('deck').hidden &&
  !byId('ask').open && byId('report-json').value === localReport();
const exported = decodeURIComponent(byId('save-json').href.split(',')[1]) === localReport();
byId('delete-json').click();
verdict(visible && exported && localReport() === null && byId('incident').hidden);
"""
VERIFY = """
verdict(localReport() === null && byId('recovery').hidden &&
  !byId('ask').open && !byId('deck').hidden);
"""


def run():
    chrome = str(MAC) if MAC.is_file() else shutil.which("google-chrome") or shutil.which("chromium")
    if not chrome:
        raise SystemExit("Install Chrome or Chromium for the local recovery test.")
    html = (ROOT / "docs/cockpit.html").read_text(encoding="utf-8")
    if html.count("</script>") != 1:
        raise SystemExit("Expected one embedded cockpit script.")
    with tempfile.TemporaryDirectory(prefix="f15-browser-") as tmp:
        folder = Path(tmp).resolve()
        target = folder / "cockpit.html"
        env = {k: os.environ[k] for k in ("PATH", "HOME", "LANG", "TMPDIR") if k in os.environ}
        for step, code in (("interrupt", STOP), ("restore and delete", REOPEN), ("restart", VERIFY)):
            target.write_text(html.replace("</script>", COMMON + code + "</script>"), encoding="utf-8")
            print("Chrome recovery step " + step, flush=True)
            result = subprocess.run(
                [chrome, "--headless", "--disable-gpu", "--disable-background-networking", "--disable-component-update",
                 "--disable-sync", "--no-first-run", "--no-default-browser-check",
                 "--user-data-dir=" + str(folder / "profile"), "--virtual-time-budget=1200",
                 "--dump-dom", target.as_uri()],
                env=env, cwd=folder, capture_output=True, text=True, timeout=40)
            # Never include the page contents, storage or browser paths in CI logs.
            if result.returncode or not re.search(r'<p id="test-result">passed</p>', result.stdout):
                raise SystemExit("Browser recovery failed during " + step)
    print("Chrome recovery passed. Confirmation stopped, saved report restored and deleted across restarts.")


if __name__ == "__main__":
    run()
