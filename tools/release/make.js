#!/usr/bin/env node
'use strict';
/**
 * The release: RVNG as a plain UE4SS mod, nothing else to run (the runtime does the companion's work: native/companion.h).
 *
 *   node tools/release/make.js [--site https://playrvngpvp.org] [--out DIR]
 *
 * build/release/ProjectRVNG-<version>.zip      README.txt + ue4ss/Mods/ProjectRVNG/ (copied into ...\Game\Binaries\Win64\,
 *                                             as Survival Mode's zips are)
 * build/release/mods-Project_RVNG-<version>.json   its approval (POST /api/admin/mods, or the admin page's Build & mods):
 *                                             every file of the zip, required, under the paths a player's install has
 *
 * The files: mod/ProjectRVNG (Scripts/*.lua, enabled.txt, rvng_test.ini) and build/native/main.dll (sh native/build.sh).
 * The version is the runtime's (RT_VERSION in native/rvng_rt.c). Test-only files (the kit's self-test) never go in.
 */
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const { execFileSync } = require('node:child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const MOD_PATH = 'Game/Binaries/Win64/ue4ss/Mods/ProjectRVNG';     // where the folder lands in a player's install
const NAME = 'Project RVNG';                                       // (the approvals' build name since 0.4.4)

function args(argv) {
  const a = {};
  for (let i = 0; i < argv.length; i++) {
    if (argv[i].startsWith('--')) { const k = argv[i].slice(2); a[k] = argv[i + 1] && !argv[i + 1].startsWith('--') ? argv[++i] : true; }
  }
  return a;
}
const sha256 = (b) => crypto.createHash('sha256').update(b).digest('hex');

// What ships: mod-relative path -> source file
function files({ modDir = path.join(ROOT, 'mod', 'ProjectRVNG'), dll = path.join(ROOT, 'build', 'native', 'main.dll') } = {}) {
  const out = {};
  const scripts = path.join(modDir, 'Scripts');
  for (const f of fs.readdirSync(scripts).filter((x) => x.endsWith('.lua')).sort()) {
    if (/selftest/i.test(f)) continue;                             // (the kit's overlay: never in a release)
    out[`Scripts/${f}`] = path.join(scripts, f);
  }
  for (const f of ['enabled.txt', 'rvng_test.ini']) {
    if (!fs.existsSync(path.join(modDir, f))) throw new Error(`${f} is missing from ${modDir}`);
    out[f] = path.join(modDir, f);
  }
  if (!fs.existsSync(dll)) throw new Error(`no ${dll}: build it first (sh native/build.sh)`);
  out['dlls/main.dll'] = dll;
  return out;
}

function version(src = path.join(ROOT, 'native', 'rvng_rt.c')) {
  const m = /#define RT_VERSION_A\s+"([0-9A-Za-z.\-]+)"/.exec(fs.readFileSync(src, 'utf8'));
  if (!m) throw new Error('RT_VERSION_A not found in native/rvng_rt.c');
  return m[1];
}

function make(a = {}) {
  const site = (a.site && a.site !== true ? a.site : 'https://playrvngpvp.org').replace(/\/$/, '');
  const ver = a.version || version();
  const list = files(a);
  // the shipped rvng_test.ini must be the normal one: the test logger off (a probe=1 build logs everything)
  const ini = fs.readFileSync(list['rvng_test.ini'], 'utf8');
  if (/^\s*probe\s*=\s*1/m.test(ini) || /^\s*companion\s*=\s*0/m.test(ini)) throw new Error('rvng_test.ini is a test one (probe=1 or companion=0)');

  const outDir = path.resolve(a.out && a.out !== true ? a.out : path.join(ROOT, 'build', 'release'));
  const stage = path.join(outDir, `ProjectRVNG-${ver}`);
  fs.rmSync(stage, { recursive: true, force: true });
  const modOut = path.join(stage, 'ue4ss', 'Mods', 'ProjectRVNG');
  const mods = [];
  for (const [rel, src] of Object.entries(list)) {
    const dst = path.join(modOut, ...rel.split('/'));
    fs.mkdirSync(path.dirname(dst), { recursive: true });
    fs.copyFileSync(src, dst);
    const b = fs.readFileSync(dst);
    mods.push({ name: NAME, version: ver, path: `${MOD_PATH}/${rel}`, size: b.length, sha256: sha256(b), category: 'required' });
  }
  const readme = fs.readFileSync(path.join(__dirname, 'README.txt'), 'utf8')
    .replaceAll('{{VERSION}}', ver).replaceAll('{{SITE}}', site).replace(/\r?\n/g, '\r\n');
  fs.writeFileSync(path.join(stage, 'README.txt'), readme);

  const zip = path.join(outDir, `ProjectRVNG-${ver}.zip`);
  fs.rmSync(zip, { force: true });
  const tar = path.join(process.env.SystemRoot || 'C:\\Windows', 'System32', 'tar.exe');
  execFileSync(tar, ['-a', '-c', '-f', zip, '-C', stage, 'README.txt', 'ue4ss'], { stdio: 'inherit' });
  const approval = path.join(outDir, `mods-Project_RVNG-${ver}.json`);
  fs.writeFileSync(approval, JSON.stringify({ roots: [MOD_PATH], mods }, null, 2) + '\n');
  return { zip, approval, stage, version: ver, mods };
}

if (require.main === module) {
  try {
    const r = make(args(process.argv.slice(2)));
    console.log(`${r.zip}\n${r.approval}\n  RVNG ${r.version}: ${r.mods.length} files. Upload the approval on the admin page (Build & mods) before players update.`);
  } catch (e) { console.error(`release: ${e.message}`); process.exit(1); }
}
module.exports = { make, files, version, MOD_PATH };
