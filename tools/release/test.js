'use strict';
// The release zip and its approval:  node --test tools/release/test.js   (needs build/native/main.dll)
// The zip is unpacked into a fake game the way a player installs it, and the approval is uploaded to a test server:
// that install's RVNG files are exactly the approved build.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const crypto = require('node:crypto');
const { execFileSync } = require('node:child_process');
const { make, MOD_PATH } = require('./make');

const ROOT = path.resolve(__dirname, '..', '..');
const DLL = path.join(ROOT, 'build', 'native', 'main.dll');
const sha = (f) => crypto.createHash('sha256').update(fs.readFileSync(f)).digest('hex');

test('release: the zip, its approval, and an install made from it', { skip: (!fs.existsSync(DLL) && 'build the DLL first') || (process.platform !== 'win32' && 'Windows only') }, async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'rvng-rel-'));
  try {
    const r = make({ out: path.join(tmp, 'out'), site: 'https://example.test' });
    const ap = JSON.parse(fs.readFileSync(r.approval, 'utf8'));
    assert.deepEqual(ap.roots, [MOD_PATH]);
    assert.ok(ap.mods.length >= 12 && ap.mods.every((m) => m.name === 'Project RVNG' && m.version === r.version && m.category === 'required'));
    assert.ok(ap.mods.some((m) => m.path === `${MOD_PATH}/dlls/main.dll`) && ap.mods.some((m) => m.path === `${MOD_PATH}/enabled.txt`));
    assert.ok(!ap.mods.some((m) => /selftest/i.test(m.path)), 'no self-test');

    // a player's install: the zip's ue4ss folder merged into Game\Binaries\Win64
    const win64 = path.join(tmp, 'game', 'Game', 'Binaries', 'Win64');
    fs.mkdirSync(win64, { recursive: true });
    execFileSync(path.join(process.env.SystemRoot || 'C:\\Windows', 'System32', 'tar.exe'), ['-x', '-f', r.zip, '-C', win64]);
    fs.renameSync(path.join(win64, 'README.txt'), path.join(tmp, 'README.txt'));
    for (const m of ap.mods) {
      const f = path.join(tmp, 'game', ...m.path.split('/'));
      assert.ok(fs.existsSync(f), `${m.path} installed`);
      assert.equal(sha(f), m.sha256, `${m.path} as approved`);
    }
    assert.match(fs.readFileSync(path.join(tmp, 'README.txt'), 'utf8'), /https:\/\/example\.test/);

    // the server takes the approval as it is
    process.env.ADMIN_TOKEN = 'test-admin';
    const { setup } = require('../../server/test/helpers');
    const env = await setup();
    try {
      const rows = await env.admin('POST', '/api/admin/mods', ap);
      assert.ok(rows.filter((x) => x.version === r.version).length === ap.mods.length);
    } finally { await env.close(); }

    // a test rvng_test.ini (the logger on, or the companion off) never ships
    const modDir = path.join(tmp, 'mod');
    fs.cpSync(path.join(ROOT, 'mod', 'ProjectRVNG'), modDir, { recursive: true });
    fs.appendFileSync(path.join(modDir, 'rvng_test.ini'), 'probe=1\n');
    assert.throws(() => make({ out: path.join(tmp, 'out2'), modDir }), /test one/);
  } finally { fs.rmSync(tmp, { recursive: true, force: true }); }
});
