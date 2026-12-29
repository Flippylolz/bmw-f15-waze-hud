// CI only. Check this one compiler release before extracting it. Zig publishes
// its key at https://ziglang.org/download/ and the digest in download/index.json.
// The trusted comment also binds the Ed25519 signature to the requested file.
'use strict';
const check = require('node:assert/strict').ok;
const { createHash, webcrypto } = require('node:crypto');
const { readFileSync } = require('node:fs');
const archives = {
  darwin: ['macos', 55800460, '375b6909fc1495d16fc2c7db9538f707456bfc3373b14ee83fdd3e22b3d43f7f'],
  linux: ['linux', 53733924, '02aa270f183da276e5b5920b1dac44a63f1a49e55050ebde3aecc9eb82f93239'],
};
check(process.arch === 'x64' && Object.hasOwn(archives, process.platform), 'Unsupported CI compiler platform');
const [platform, size, sha256] = archives[process.platform];
const filename = 'zig-x86_64-' + platform + '-0.15.2.tar.xz';
const key = Buffer.from('RWSGOq2NVecA2UPNdBUZykf1CCb147pkmdtYxgb3Ti+JO/wCYvhbAb/U', 'base64');

async function verify() {
  // Curl bounds both downloads. Verify the actual buffers and pipe the same
  // authenticated archive to tar. Never reopen a path after verifying it.
  const bytes = readFileSync(filename);
  const proof = readFileSync(filename + '.minisig');
  check(bytes.length === size, 'Wrong Zig archive size');
  check(proof.length <= 4096, 'Oversized Zig signature');
  check(createHash('sha256').update(bytes).digest('hex') === sha256, 'Unexpected Zig archive');
  const lines = proof.toString('ascii').trimEnd().split('\n');
  check(lines.length === 4 && lines[0].startsWith('untrusted comment: '), 'Invalid signature format');
  const sig = Buffer.from(lines[1], 'base64');
  const signedName = Buffer.from(lines[3], 'base64');
  check(sig.length === 74 && signedName.length === 64 && sig.subarray(0, 2).toString() === 'ED',
        'Expected a prehashed Ed25519 signature');
  check(sig.subarray(2, 10).equals(key.subarray(2, 10)), 'Unexpected signing key');
  const meta = /^trusted comment: (timestamp:\d+\tfile:([^\t]+)\thashed)$/.exec(lines[2]);
  check(meta && meta[2] === filename, 'Unexpected Zig filename');
  const publicKey = await webcrypto.subtle.importKey('raw', key.subarray(10), 'Ed25519', false, ['verify']);
  const signature = sig.subarray(10);
  const digest = createHash('blake2b512').update(bytes).digest();
  check(await webcrypto.subtle.verify('Ed25519', publicKey, signature, digest), 'Bad archive signature');
  const named = Buffer.concat([signature, Buffer.from(meta[1])]);
  check(await webcrypto.subtle.verify('Ed25519', publicKey, signedName, named), 'Bad filename signature');
  console.error('Verified Zig 0.15.2 size, SHA-256, archive signature and signed filename.');
  process.stdout.write(bytes);
}

verify().catch(() => {
  console.error('Zig archive verification failed. Refusing to extract.');
  process.exitCode = 1;
});
