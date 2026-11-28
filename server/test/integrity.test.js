'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { evaluate } = require('../src/integrity');
const { BASE_FILES, MOD_FILE, AIRCRAFT, H } = require('./helpers');

const baseline = { manifest: { files: BASE_FILES }, aircraft: AIRCRAFT };
const approved = [{ name: 'Project RVNG', ...MOD_FILE, category: 'required' },
  { name: 'HUD colors', path: 'ACE8/Content/Paks/~mods/hud_P.pak', size: 77, sha256: H('d'), category: 'cosmetic' }];
const rt = { aircraft: AIRCRAFT };
const codes = (r) => r.findings.map((f) => f.code);

test('clean install with required mod passes', () => {
  const r = evaluate({ gameVersion: '1.0.0', files: [...BASE_FILES, MOD_FILE], runtime: rt }, baseline, approved);
  assert.equal(r.verdict, 'clean');
  assert.deepEqual(r.mods.map((m) => m.name), ['Project RVNG']);
});

test('approved cosmetic mod is listed and allowed', () => {
  const r = evaluate({ files: [...BASE_FILES, MOD_FILE, { path: 'ACE8\\Content\\Paks\\~mods\\hud_P.pak', size: 77, sha256: H('d') }], runtime: rt }, baseline, approved);
  assert.equal(r.verdict, 'clean');
  assert.equal(r.mods.length, 2);
});

test('modified pak detected by size and by hash', () => {
  const bigger = evaluate({ files: [BASE_FILES[0], { ...BASE_FILES[1], size: 5001 }, MOD_FILE], runtime: rt }, baseline, approved);
  assert.equal(bigger.verdict, 'rejected');
  assert.ok(codes(bigger).includes('size_mismatch'));
  const sameSize = evaluate({ files: [BASE_FILES[0], { ...BASE_FILES[1], sha256: H('e') }, MOD_FILE], runtime: rt }, baseline, approved);
  assert.ok(codes(sameSize).includes('hash_mismatch'));
});

test('unapproved pak mod, proxy dll and script mods are flagged with names and sizes', () => {
  const r = evaluate({ files: [...BASE_FILES, MOD_FILE,
    { path: 'ACE8/Content/Paks/~mods/fastjets_P.pak', size: 9000, sha256: H('f') },
    { path: 'ACE8/Binaries/Win64/dxgi.dll', size: 300, sha256: H('1') },
    { path: 'ACE8/Binaries/Win64/ue4ss/Mods/GodMode/Scripts/main.lua', size: 10, sha256: H('2') }], runtime: rt }, baseline, approved);
  assert.equal(r.verdict, 'rejected');
  assert.deepEqual(codes(r).sort(), ['proxy_dll_injection', 'unapproved_pak_mod', 'unapproved_script_mod']);
  assert.ok(r.mods.some((m) => m.name === 'fastjets_p.pak' && m.size === 9000 && !m.approved));
});

test('tampered approved mod and missing required mod are rejected', () => {
  const r = evaluate({ files: [...BASE_FILES, { ...MOD_FILE, sha256: H('9') }], runtime: rt }, baseline, approved);
  assert.ok(codes(r).includes('approved_mod_tampered'));
  assert.ok(codes(r).includes('missing_required_mod'));
});

test('altered live aircraft stats are detected', () => {
  const r = evaluate({ files: [...BASE_FILES, MOD_FILE], runtime: { aircraft: { ...AIRCRAFT, f22a: { ...AIRCRAFT.f22a, maxSpeed: 2600 } } } }, baseline, approved);
  assert.equal(r.verdict, 'rejected');
  const f = r.findings.find((x) => x.code === 'aircraft_stat_modified');
  assert.deepEqual([f.aircraft, f.stat, f.expected, f.actual], ['f22a', 'maxSpeed', 2400, 2600]);
});

test('unknown game version and missing runtime stats are rejected', () => {
  assert.equal(evaluate({ files: [] }, null, approved).verdict, 'rejected');
  assert.ok(codes(evaluate({ files: [...BASE_FILES, MOD_FILE] }, baseline, approved)).includes('runtime_stats_missing'));
});

test('files outside the game the server never compares: ACZero, steam_appid.txt, the Mod Launcher\'s loadorder.txt', () => {
  // 2026-11-28: the first clean list was made on a PC with ACZero/ and launch tools' steam_appid.txt files; a clean
  // install without them failed as missing_file, and the launcher's loadorder.txt as an unapproved loader file.
  const extras = [
    { path: 'ACZero/version.dll', size: 183296, sha256: H('1') }, { path: 'ACZero/mods/psm.dll', size: 71680, sha256: H('2') },
    { path: 'steam_appid.txt', size: 9, sha256: H('3') }, { path: 'Game/Binaries/Win64/steam_appid.txt', size: 7, sha256: H('4') },
  ];
  const withExtras = { manifest: { files: [...BASE_FILES, ...extras] }, aircraft: AIRCRAFT };
  const without = evaluate({ files: [...BASE_FILES, MOD_FILE], runtime: rt }, withExtras, approved);
  assert.equal(without.verdict, 'clean', JSON.stringify(without.findings));
  // other copies of them (an older scanner still sends ACZero) are not extra files either, and leave the manifest hash alone
  const loadorder = { path: 'Game\\Binaries\\Win64\\ue4ss\\Mods\\IoStoreLoaderMod\\loadorder.txt', size: 12, sha256: H('5') };
  const other = evaluate({ files: [...BASE_FILES, MOD_FILE, ...extras.map((f) => ({ ...f, sha256: H('9') })), loadorder,
    { path: 'aczero/mods/new.dll', size: 1, sha256: H('6') }], runtime: rt }, withExtras, approved);
  assert.equal(other.verdict, 'clean', JSON.stringify(other.findings));
  assert.equal(other.manifestHash, without.manifestHash);
  // still checked: a proxy DLL next to the game, files in the Mod Loader's folder, a folder that only starts with ACZero
  const near = evaluate({ files: [...BASE_FILES, MOD_FILE, { path: 'Game/Binaries/Win64/version.dll', size: 1, sha256: H('7') },
    { path: 'Game/Binaries/Win64/ue4ss/Mods/IoStoreLoaderMod/cheat_P.utoc', size: 1, sha256: H('8') },
    { path: 'ACZeroX/a.dll', size: 1, sha256: H('a') }], runtime: rt }, withExtras, approved);
  assert.equal(near.verdict, 'rejected');
  assert.deepEqual(codes(near).sort(), ['proxy_dll_injection', 'unapproved_binary', 'unapproved_pak_mod']);
});
