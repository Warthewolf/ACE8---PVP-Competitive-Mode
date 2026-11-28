'use strict';
// The runtime's companion (native/companion.h) end to end, outside the game: build/native/test/companion_test.exe runs
// the bridge against the real server on this PC, with a fake game folder; this test plays the in-game mod (it writes
// request.json, lobby.json, link.json, result.json and reads state.json) and a second pilot through the API.
//   sh native/tests/companion.sh   (builds the exe)   then   node --test native/tests/companion.test.js
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const crypto = require('node:crypto');
const { spawn } = require('node:child_process');
const { setup, log, mirror, config } = require('../../server/test/helpers');

const EXE = path.join(__dirname, '..', '..', 'build', 'native', 'test', 'companion_test.exe');
const sha = (b) => crypto.createHash('sha256').update(b).digest('hex');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const hex = (n) => n.toString(16).padStart(16, '0');
const STATS = {
  format: 'rvng_stats_1', leaves: 10, groups: {
    PlaneDataMap_: { count: 1, digest: hex(0x11), entries: { 1010: hex(0x1010) } },
    PartsDataMap_: { count: 1, digest: hex(0x22), entries: { 2001802: hex(0xaa) } },
  },
  planes: { 1010: { speedMax: 1890, speedStall: 140, maxHealth: 107, levels: 31, digest: hex(0x1010) } },
};
const GAME_FILES = {
  // (no Game/Binaries/Win64/steam_appid.txt: Steam's download has none; the runtime uses the game's own app id, 0.5.1)
  'Game/Binaries/Win64/AceCombat8.exe': 'exe',
  'Game/Content/Paks/pakchunk0-Windows.pak': Buffer.alloc(3 * 1024 * 1024 + 17, 7),     // (more than one 1 MB read)
  'Engine/Binaries/Win64/x.dll': 'dll',
};
const MOD_FILES = {
  'Game/Binaries/Win64/ue4ss/Mods/ProjectRVNG/Scripts/main.lua': '-- rvng', 'Game/Binaries/Win64/ue4ss/Mods/ProjectRVNG/enabled.txt': '',
};
const put = (root, rel, d) => { const f = path.join(root, ...rel.split('/')); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, d); };

test('companion in the runtime: scan, queue, match, link, result, cancel, rejected, waiting, passive', {
  skip: (process.platform !== 'win32' && 'Windows only') || (!fs.existsSync(EXE) && 'build it: sh native/tests/companion.sh'), timeout: 180000,
}, async () => {
  const env = await setup();
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'rvng-cp-'));
  let proc = null; let out = '';
  const savedInterval = config.integrity.minIntervalMs;
  try {
    const root = path.join(tmp, 'steamapps', 'common', 'ACE COMBAT 8');
    for (const [r, d] of Object.entries({ ...GAME_FILES, ...MOD_FILES })) put(root, r, d);
    put(tmp, 'steamapps/appmanifest_2288340.acf', '"AppState"\n{\n\t"appid"\t\t"2288340"\n\t"buildid"\t\t"777"\n}\n');
    // never part of the scan: the anti-cheat folder and launcher (never read), user data, logs
    put(root, 'EasyAntiCheat/Settings.json', '{}'); put(root, 'start_protected_game.exe', 'x');
    put(root, 'ACZero/version.dll', 'x'); put(root, 'ACZero/mods/psm.dll', 'x');      // (another game's mods, 0.5.1)
    put(root, 'Game/Saved/Config/Game.ini', '[x]'); put(root, 'Game/Binaries/Win64/ue4ss/UE4SS.log', 'log');
    const mod = path.join(root, 'Game', 'Binaries', 'Win64', 'ue4ss', 'Mods', 'ProjectRVNG');
    const bridge = path.join(root, 'ProjectRVNG', 'bridge');
    const B = (n) => path.join(bridge, n);
    const files = (o) => Object.entries(o).map(([p, d]) => ({ path: p, size: Buffer.byteLength(d), sha256: sha(d) }));

    await env.admin('PUT', '/api/admin/baselines', { gameVersion: 'steam-777', manifest: { files: files(GAME_FILES) }, aircraft: STATS });
    await env.admin('POST', '/api/admin/mods', { mods: files(MOD_FILES).map((f) => ({ name: 'RVNG test', version: '0.5.0', ...f, category: 'required' })) });
    const other = await env.register('OtherPilot');
    // (the shared test setup pins a "Project RVNG" build this fake install doesn't have)
    const pinned = (await env.admin('GET', '/api/admin/mods')).filter((r) => r.name === 'Project RVNG').map((r) => r.id);
    await env.admin('POST', '/api/admin/mods/retire', { ids: pinned });

    // the mod's side: runtime.json in the bridge; no account yet (server.txt: the test build's sign-up server)
    fs.mkdirSync(bridge, { recursive: true });
    fs.writeFileSync(B('runtime.json'), JSON.stringify({ gameVersion: 'ignored', stats: STATS, at: 1 }));
    fs.writeFileSync(B('server.txt'), env.url + '\n');

    proc = spawn(EXE, ['run', mod, '170'], { stdio: ['ignore', 'pipe', 'pipe'] });
    proc.stdout.on('data', (d) => { out += d; }); proc.stderr.on('data', (d) => { out += d; });
    const state = () => { try { return JSON.parse(fs.readFileSync(B('state.json'), 'utf8')); } catch { return null; } };
    const until = async (what, fn, ms = 20000) => {
      const end = Date.now() + ms;
      for (;;) { const s = state(); if (s && fn(s)) return s; if (Date.now() > end) throw new Error(`${what}: state ${JSON.stringify(s)}\n--- log ---\n${out}`); await sleep(100); }
    };
    const request = (r) => fs.writeFileSync(B('request.json'), JSON.stringify(r));

    // 0. signed out: a queue press is told there's no account; a sign-up from the game saves credentials.json
    request({ action: 'queue' });
    let s = await until('signed out', (x) => x.state === 'signedout');
    assert.match(s.message, /No RVNG account on this PC yet/);
    request({ action: 'register', name: 'OtherPilot' });
    s = await until('name taken', (x) => x.state === 'signedout' && x.message === 'Sign-up failed.');
    assert.ok(s.error, 'the server\'s reason');
    request({ action: 'register', name: 'NativePilot' });
    s = await until('signed up', (x) => /^Signed up as NativePilot/.test(x.message || ''));
    const cred = JSON.parse(fs.readFileSync(B('credentials.json'), 'utf8'));
    assert.deepEqual(Object.keys(cred).sort(), ['apiKey', 'apiSecret', 'name', 'playerId', 'server']);
    assert.equal(cred.server, env.url);
    assert.equal(cred.name, 'NativePilot');

    s = await until('connected', (x) => x.message === 'Companion connected');
    assert.equal(s.state, 'idle');
    assert.match(out, /signed in as NativePilot/);

    // 1. queue: the scan, the report (clean), the join
    request({ action: 'queue', mode: 'ranked' });
    s = await until('queued', (x) => x.state === 'queued');
    assert.match(s.message, /^(Searching for opponent|Searching\.\.\. \d+s)$/);
    assert.ok(!fs.existsSync(B('request.json')), 'the request is taken');
    const cache = fs.readFileSync(B('scan_cache.txt'), 'utf8');
    assert.match(cache, /Game\/Content\/Paks\/pakchunk0-Windows\.pak/);
    assert.equal(cache.split('\n').find((l) => /pakchunk0/.test(l)).split('\t')[1], sha(GAME_FILES['Game/Content/Paks/pakchunk0-Windows.pak']), 'the hash is right');
    assert.doesNotMatch(cache, /EasyAntiCheat|start_protected_game|ACZero|Saved|\.log|bridge/i, 'never read, user data, logs and the bridge stay out');
    assert.match(out, /scan 5 files in \d+ ms \(5 hashed, 0 from the cache/);
    const scans = await env.admin('GET', '/api/admin/integrity?limit=5');
    assert.equal(scans[0].verdict, 'clean');
    assert.equal(scans[0].game_version, 'steam-777', 'the version from Steam\'s manifest');

    // 2. the other pilot queues: matched; the link and the lobby go up through the bridge
    const scan2 = await other.call('POST', '/api/integrity/report', { gameVersion: 'steam-777', files: files({ ...GAME_FILES, ...MOD_FILES }), runtime: { stats: STATS } });
    assert.equal(scan2.verdict, 'clean');
    await other.call('POST', '/api/queue/join', { integrityToken: scan2.integrityToken, region: 'global', mode: 'ranked' });
    s = await until('matched', (x) => x.state === 'matched');
    const m = s.match;
    assert.ok(m && m.id, 'the match object for the mod');
    fs.writeFileSync(B('link.json'), JSON.stringify({ matchId: m.id, steamId: '76561198000000001' }));
    if (m.role === 'host') fs.writeFileSync(B('lobby.json'), JSON.stringify({ matchId: m.id, lobbyCode: 'ROOM1234' }));
    else await other.call('POST', `/api/matches/${m.id}/lobby`, { lobbyCode: 'ROOM1234' });
    await until('link sent', () => !fs.existsSync(B('link.json')) && !fs.existsSync(B('lobby.json')));
    const seen = await other.call('GET', `/api/matches/${m.id}`);
    assert.equal(JSON.stringify(seen).includes('76561198000000001'), true, 'the opponent sees this PC\'s SteamID');
    s = await until('lobby in the state', (x) => x.state === 'matched' && x.match.lobbyCode === 'ROOM1234');

    // 3. the result: archived, sent, the match reported
    const mine = m.role === 'host' ? log() : mirror();
    const theirs = m.role === 'host' ? mirror() : log();
    fs.writeFileSync(B('result.json'), JSON.stringify({ ...mine, gameVersion: 'steam-777', matchId: m.id }));
    s = await until('reported', (x) => x.state === 'reported');
    assert.match(s.message, /^Result submitted \(/);
    assert.ok(fs.existsSync(B(path.join('archive', `${m.id.replace(/[^A-Za-z0-9_-]/g, '')}.json`))), 'archived before sending');
    await other.call('POST', `/api/matches/${m.id}/report`, { ...theirs, gameVersion: 'steam-777' });
    // a result the server already has: taken as done, not set aside
    fs.writeFileSync(B('result.json'), JSON.stringify({ ...mine, gameVersion: 'steam-777', matchId: m.id }));
    s = await until('already submitted', (x) => x.message === 'Result already submitted');
    assert.ok(!fs.existsSync(B('result.json')) && !fs.existsSync(B('result.json.failed')));

    // 4. queue and cancel; the second scan comes from the cache
    request({ action: 'queue' });
    await until('queued again', (x) => x.state === 'queued');
    assert.match(out, /scan 5 files in \d+ ms \(0 hashed, 5 from the cache/);
    request({ action: 'cancel' });
    s = await until('left', (x) => x.message === 'Left queue');
    assert.equal(s.state, 'idle');

    // 5. a changed game file: rejected, with the findings for the menu
    put(root, 'Game/Binaries/Win64/AceCombat8.exe', 'patched');
    request({ action: 'queue' });
    s = await until('rejected', (x) => x.state === 'rejected');
    assert.equal(s.message, 'Integrity check failed');
    assert.ok(Array.isArray(s.findings) && s.findings.some((f) => /acecombat8\.exe/i.test(f.path || '')), 'the changed file is named');
    put(root, 'Game/Binaries/Win64/AceCombat8.exe', GAME_FILES['Game/Binaries/Win64/AceCombat8.exe']);

    // 6. scans spaced out by the server (429): waiting, then repeated by itself
    config.integrity.minIntervalMs = 4000;
    request({ action: 'queue' });
    s = await until('waiting', (x) => x.state === 'waiting');
    assert.match(s.message, /^Scanning again in \d+s$/);
    s = await until('queued after the wait', (x) => x.state === 'queued', 15000);
    config.integrity.minIntervalMs = savedInterval;
    request({ action: 'cancel' });
    await until('left again', (x) => x.message === 'Left queue');

    // 7. the Node companion running: the runtime stays passive until its heartbeat stops
    const alive = setInterval(() => fs.writeFileSync(B('companion.alive'), String(Date.now())), 500);
    fs.writeFileSync(B('companion.alive'), String(Date.now()));
    await sleep(800);
    request({ action: 'queue' });
    await sleep(2500);
    assert.ok(fs.existsSync(B('request.json')), 'not taken while the Node companion runs');
    assert.match(out, /the Node companion is running; the runtime's stays passive/);
    clearInterval(alive);
    s = await until('taken over', (x) => x.state === 'queued', 15000);
    assert.match(out, /the Node companion stopped; the runtime's takes over/);
    request({ action: 'cancel' });
    await until('left once more', (x) => x.message === 'Left queue');

    // 8. a half-written request is left for the next tick; a refused lobby is set aside
    fs.writeFileSync(B('request.json'), '{"action":"qu');
    await sleep(1200);
    assert.ok(fs.existsSync(B('request.json')), 'half-written: left alone');
    fs.rmSync(B('request.json'));
    fs.writeFileSync(B('lobby.json'), JSON.stringify({ matchId: 'nope', lobbyCode: 'X' }));
    await until('lobby set aside', () => fs.existsSync(B('lobby.json.failed')));

    // 9. the warm-up scan (30 s after boot in the game): it fills the cache with no request, and sends nothing
    const scansBefore = (await env.admin('GET', '/api/admin/integrity?limit=50')).length;
    const pak = 'Game/Content/Paks/pakchunk0-Windows.pak';
    put(root, pak, Buffer.alloc(2 * 1024 * 1024, 9));
    const count = () => (out.match(/companion: scan /g) || []).length;
    let n = count();
    fs.writeFileSync(B('warm'), '');
    const end9 = Date.now() + 10000;
    while (count() === n && Date.now() < end9) await sleep(100);
    assert.match(out.split('companion: scan ').pop(), /^5 files in \d+ ms \(1 hashed, 4 from the cache/, 'the warm-up scan hashed only the changed file');
    assert.equal((await env.admin('GET', '/api/admin/integrity?limit=50')).length, scansBefore, 'and sent nothing');

    // 10. while a match is on, file hashing waits (no disk or CPU load in a match)
    put(root, pak, Buffer.alloc(2 * 1024 * 1024, 5));
    fs.writeFileSync(B('busy'), '');
    n = count();
    request({ action: 'queue' });
    await until('scanning', (x) => x.state === 'scanning');
    await sleep(2500);
    assert.equal(count(), n, 'no scan finished while busy');
    assert.equal(state().state, 'scanning');
    fs.rmSync(B('busy'));
    s = await until('scan done after the match', (x) => x.state !== 'scanning');
    assert.equal(s.state, 'rejected', '(the changed pak)');
    put(root, pak, GAME_FILES[pak]);

    // 11. the warm-up never starts while a match is on; a press then is shown at once and waits for the match to end
    request({ action: 'cancel' });                       // (back to idle, as after boot: the warm-up runs only then)
    await until('idle for the warm-up', (x) => x.state === 'idle');
    put(root, pak, Buffer.alloc(2 * 1024 * 1024, 3));
    fs.writeFileSync(B('busy'), '');
    await sleep(400);                                      // (the harness's watcher has seen it)
    n = count();
    fs.writeFileSync(B('warm'), '');
    await sleep(1000);
    assert.equal(count(), n, 'the warm-up waits while a match is on');
    request({ action: 'queue' });
    s = await until('shown at once', (x) => x.state === 'scanning' && x.message === 'Verifying game files...', 5000);
    await sleep(1000);
    assert.equal(count(), n, 'no scan finishes while the match is on');
    fs.rmSync(B('busy'));
    s = await until('answered after the match', (x) => x.state === 'rejected');
    for (let i = 0; i < 20 && count() < n + 1; i++) await sleep(100);
    assert.equal(count(), n + 1, 'one scan: the queue\'s (the warm-up didn\'t run in the match)');
    put(root, pak, GAME_FILES[pak]);

    // 12. (0.5.4) leaving a match before its result: the mod's request; the server closes it once both pilots left
    //     (the user, 2026-11-28: "make it so that the server closes a match if both players have left")
    config.integrity.minIntervalMs = 0;
    const savedRematch = config.matchmaking.rematch.windowMs;
    config.matchmaking.rematch.windowMs = 0;                // (these two already met in step 2)
    try {
      const matchAgain = async (what) => {
        request({ action: 'queue', mode: 'ranked' });
        await until(`queued (${what})`, (x) => x.state === 'queued');
        const sc = await other.call('POST', '/api/integrity/report', { gameVersion: 'steam-777', files: files({ ...GAME_FILES, ...MOD_FILES }), runtime: { stats: STATS } });
        await other.call('POST', '/api/queue/join', { integrityToken: sc.integrityToken, region: 'global', mode: 'ranked' });
        return (await until(`matched (${what})`, (x) => x.state === 'matched')).match;
      };
      const lm = await matchAgain('the leave');
      request({ action: 'leave', matchId: lm.id });
      s = await until('left the match', (x) => x.message === 'Left the match');
      assert.equal(s.state, 'idle', 'not handed the match again');
      assert.match(out, new RegExp(`companion: left match ${lm.id}`));
      assert.equal((await other.call('GET', `/api/matches/${lm.id}`)).state, 'pending', 'one pilot left: open for the other');
      assert.equal((await other.call('POST', `/api/matches/${lm.id}/leave`)).state, 'void', 'both left: closed');

      // 13. (0.5.4) a match left open by an earlier game session (a crash): the next game's companion leaves it as it
      //     connects, instead of rejoining it
      const sm = await matchAgain('the earlier session');
      fs.writeFileSync(B('stop'), '');
      await new Promise((r) => proc.on('exit', r));
      fs.rmSync(B('stop'), { force: true });
      const before = out;
      out = '';
      proc = spawn(EXE, ['run', mod, '60'], { stdio: ['ignore', 'pipe', 'pipe'] });
      proc.stdout.on('data', (d) => { out += d; }); proc.stderr.on('data', (d) => { out += d; });
      s = await until('the next game connected', (x) => x.message === 'Companion connected');
      assert.equal(s.state, 'idle', 'the old match is not rejoined');
      assert.match(out, new RegExp(`match ${sm.id} is still open from an earlier game session: leaving it`));
      assert.match(out, new RegExp(`companion: left match ${sm.id}`));
      assert.equal((await other.call('POST', `/api/matches/${sm.id}/leave`)).state, 'void', 'the other pilot leaves too: closed');
      assert.doesNotMatch(before, /FAIL/);
    } finally { config.matchmaking.rematch.windowMs = savedRematch; }

    fs.writeFileSync(B('stop'), '');
    await new Promise((r) => proc.on('exit', r));
    proc = null;
    assert.doesNotMatch(out, /FAIL/);
  } finally {
    config.integrity.minIntervalMs = savedInterval;
    if (proc) proc.kill();
    await env.close();
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
