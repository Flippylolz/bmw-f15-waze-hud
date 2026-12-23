// Run the actual preview entry point with a synthetic browser that never
// answers the first command. A clean child exit is still a failed test.
const assert = require('node:assert/strict');
const child = require('node:child_process');
const { EventEmitter } = require('node:events');
const { PassThrough } = require('node:stream');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

const scenario = process.argv[2];
if (scenario) {
  child.spawn = () => {
    const processDouble = new EventEmitter();
    const input = new PassThrough();
    const output = new PassThrough();
    processDouble.stdio = [null, null, null, input, output];
    let closed = false;
    processDouble.kill = () => {
      if (!closed) processDouble.emit('close', null);
    };
    input.once('data', () => process.nextTick(() => {
      if (scenario === 'write') input.emit('error', new Error('test pipe'));
      else if (scenario === 'read') output.emit('error', new Error('test pipe'));
      else if (scenario === 'end') output.end();
      else {
        if (scenario === 'launch') processDouble.emit('error', new Error('test launch'));
        closed = true;
        processDouble.emit('close', scenario === 'early' ? 0 : 1);
      }
    }));
    return processDouble;
  };
  require('./browser_preview.cjs');
} else {
  const { test } = require('node:test');
  for (const mode of ['early', 'failed', 'launch', 'read', 'write', 'end']) {
    test('preview rejects a browser lost during setup · ' + mode, () => {
      const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'f15-exit-test-'));
      try {
        const result = child.spawnSync(process.execPath, [__filename, mode], {
          encoding:'utf8', timeout:5000, env:{ ...process.env, TMPDIR:tmp, TMP:tmp, TEMP:tmp }
        });
        assert.ifError(result.error);
        assert.equal(result.status, 1, result.stdout + result.stderr);
        assert.match(result.stdout, /start temporary profile/);
        assert.doesNotMatch(result.stdout, /Chrome preview passed/);
        assert.equal(result.stderr.trim(), 'Chrome disconnected before preview verification finished');
        assert.deepEqual(fs.readdirSync(tmp), [], 'Temporary browser profile remained');
      } finally {
        fs.rmSync(tmp, {recursive:true, force:true});
      }
    });
  }
}
