#!/usr/bin/env node
'use strict';
/**
 * Project RVNG companion.
 *
 *   rvng register   --server URL --name NAME              create an account, writes credentials.json (owner-only)
 *   rvng scan       --game DIR [--no-cache]                integrity scan, prints the server verdict
 *   rvng join-event --id N                                 sign up for an open knockout event
 *   rvng run        --game DIR [--region eu] [--mode ranked|casual] [--no-cache]
 *                                                          bridge daemon used by the in-game mod
 *   rvng report     --player ID --reason cheating|griefing|abuse|other [--match MATCH_ID] [--details TEXT]
 *                                                          report a pilot to the admins
 *   rvng settings   --hide-rating on|off                   show only your tier (not the number) on the website
 *   rvng baseline   --game DIR [--version V] [--aircraft runtime.json]          (admins) build a clean-install baseline:
 *                                                          the files, and the stats the mod read (version: Steam's build)
 *   rvng approve    --game DIR --path REL[,REL...] --name NAME [--version V] [--category required|cosmetic|retired]
 *                   [--exclude SUB[,SUB...]] [--out FILE]  (admins) pin the files and folders of one build of a
 *                                                          mod, leaving out folders that belong to another mod
 *
 * --no-cache hashes every file instead of reusing hashes from .rvng-cache.json. Use it for event matches.
 *
 * The in-game mod (UE4SS Lua) cannot speak signed HTTPS, so it exchanges small JSON files with this
 * daemon in <game>/ProjectRVNG/bridge/ :
 *   mod -> daemon : request.json  { action: "queue" | "cancel", region?, mode? }   mode: "ranked" | "casual"; without
 *                                 one, --mode is used, else the server's default (ranked, or casual while ranked is off)
 *                   runtime.json  { stats: {...} (rvng_stats.lua), loadedModules?: [...] }
 *                   lobby.json    { matchId, lobbyCode }        (host only, after creating the room)
 *                   link.json     { matchId, steamId }          (both: this PC's SteamID64 for the match's relay-only
 *                                                                Steam link; the server shows it only to the opponent)
 *                   result.json   match log (see server/src/matchlog.js)
 *   daemon -> mod : state.json    { state, message, match, mode?, error? }   (mode while queued)
 *                   state: idle | scanning | waiting | queued | matched | rejected | reported
 * lobby.json, link.json and result.json are deleted only once the server has accepted them; a rejection of the content
 * (400/403/404/409/413) renames them to *.failed, anything else is retried. Every result is copied to
 * bridge/archive/ before it is sent.
 */
const fs = require('node:fs');
const path = require('node:path');
const { api } = require('./lib/sign');
const { scan, hashFile, excluded, DEFAULT_EXCLUDES } = require('./lib/scan');

const VERSION = '0.2.0';

function args(argv) {
  const out = { _: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a.startsWith('--')) {
      const k = a.slice(2);
      // An empty value ("") is a value: `--version ""` is the version-less build, not the flag alone.
      const v = i + 1 < argv.length && !argv[i + 1].startsWith('--') ? argv[++i] : true;
      out[k] = v;
    } else out._.push(a);
  }
  return out;
}

// credentials.json: --credentials, else the folder the command runs from, else next to this script (the website
// says to save it in one of those two).
const credPath = (a) => a.credentials || path.join(process.cwd(), 'credentials.json');
function findCreds(a) {
  if (a.credentials) return a.credentials;
  const here = [path.join(process.cwd(), 'credentials.json'), path.join(__dirname, 'credentials.json')];
  const p = here.find((f) => fs.existsSync(f));
  if (!p) throw new Error(`credentials.json not found in ${[...new Set(here.map(path.dirname))].join(' or ')}: sign up on the website `
    + 'or run rvng register, then save it there or pass --credentials <file>');
  return p;
}
function loadCreds(a) {
  const p = findCreds(a);
  if (process.platform !== 'win32') {
    try {
      if ((fs.statSync(p).mode & 0o077) !== 0) console.warn(`warning: ${p} is readable by other users; run: chmod 600 "${p}"`);
    } catch { /* reported by the read below */ }
  }
  return JSON.parse(fs.readFileSync(p, 'utf8'));
}
const bridgeDir = (game) => path.join(game, 'ProjectRVNG', 'bridge');
const readJson = (f) => { try { return JSON.parse(fs.readFileSync(f, 'utf8')); } catch { return null; } };
function writeJson(f, data, mode) {
  fs.mkdirSync(path.dirname(f), { recursive: true });
  const tmp = f + '.tmp';
  fs.writeFileSync(tmp, JSON.stringify(data, null, 2), mode ? { mode } : undefined);
  if (mode) fs.chmodSync(tmp, mode); // the mode option only applies when the file is created
  fs.renameSync(tmp, f);
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// The game's version: Steam's build id of the install (steamapps/appmanifest_<appid>.acf next to common/), so both
// PCs on the same Steam update agree with no version typed anywhere. null when the install isn't a Steam library one.
// ACE COMBAT 8's Steam app id. steam_appid.txt next to the exe is not part of Steam's download (launch tools write
// it): a clean install without one sent no game version at all (2026-11-28), so the game's own id is tried after it.
const STEAM_APP_ID = '2288340';
function steamBuild(game) {
  const ids = [];
  try {
    const t = fs.readFileSync(path.join(game, 'Game', 'Binaries', 'Win64', 'steam_appid.txt'), 'utf8').trim();
    if (/^\d{1,10}$/.test(t)) ids.push(t);
  } catch { /* none: the game's own id */ }
  if (!ids.includes(STEAM_APP_ID)) ids.push(STEAM_APP_ID);
  for (const appid of ids) {
    try {
      const acf = fs.readFileSync(path.join(game, '..', '..', `appmanifest_${appid}.acf`), 'utf8');
      const m = acf.match(/"buildid"\s+"(\d{1,12})"/);
      if (m) return `steam-${m[1]}`;
    } catch { /* not this id */ }
  }
  return null;
}

function buildReport(game, opts = {}) {
  const stats = {};
  const files = scan(game, { useCache: !opts.noCache, stats });
  const runtime = readJson(path.join(bridgeDir(game), 'runtime.json')) || {};
  return {
    scannerVersion: VERSION,
    gameVersion: opts.gameVersion || steamBuild(game) || runtime.gameVersion,
    files,
    scanStats: stats,
    // stats: the game's combat tables as fingerprints (rvng_stats.lua); aircraft: the older per-plane numbers
    runtime: { stats: runtime.stats, aircraft: runtime.aircraft, loadedModules: runtime.loadedModules },
  };
}

async function cmdRegister(a) {
  if (!a.server || !a.name) throw new Error('--server and --name required');
  const res = await api(a.server, null, 'POST', '/api/players/register', { name: a.name });
  writeJson(credPath(a), { server: a.server, apiKey: res.apiKey, apiSecret: res.apiSecret, playerId: res.id, name: res.name }, 0o600);
  console.log(`Registered ${res.name} (#${res.id}). Credentials saved to ${credPath(a)} - keep this file private.`);
  if (res.status === 'pending') console.log('This server is invite-only: an admin has to let you in before you can scan or queue.');
}

// `call` stands in for the signed request in tests.
const signedCall = (a) => { const creds = loadCreds(a); return (m, p, b) => api(creds.server, creds, m, p, b); };

async function cmdReport(a, call) {
  const playerId = Number(a.player);
  if (a.player === undefined || a.player === true || !Number.isSafeInteger(playerId) || playerId < 1) throw new Error('--player <player id> required (the number in their profile link)');
  if (!a.reason || a.reason === true) throw new Error('--reason required: cheating, griefing, abuse or other');
  for (const k of ['match', 'details']) if (a[k] === true) throw new Error(`--${k} needs a value`);
  const body = { playerId, reason: String(a.reason).toLowerCase() };
  if (a.match !== undefined) body.matchId = String(a.match);
  if (a.details !== undefined) body.details = String(a.details);
  const r = await (call || signedCall(a))('POST', '/api/reports', body);
  console.log(`Report #${r.id} filed (${r.reason}). An admin will review it; reports never change a rating by themselves.`);
  return r;
}

async function cmdSettings(a, call) {
  const v = a['hide-rating'];
  const on = ['on', 'true', '1', 'yes'].includes(String(v).toLowerCase()); const off = ['off', 'false', '0', 'no'].includes(String(v).toLowerCase());
  if (v === undefined || v === true || (!on && !off)) throw new Error('--hide-rating on|off required');
  const me = await (call || signedCall(a))('POST', '/api/me/settings', { hideRating: on });
  console.log(on ? `Your rating is hidden: the website shows your tier (${me.tier}) only.` : `Your rating (${me.rating}) is shown again.`);
  return me;
}

async function cmdScan(a) {
  const creds = loadCreds(a);
  const report = buildReport(a.game, { noCache: a['no-cache'], gameVersion: a.version });
  const res = await api(creds.server, creds, 'POST', '/api/integrity/report', report);
  console.log(`Verdict: ${res.verdict.toUpperCase()}  (${report.files.length} files scanned, ${report.scanStats.hashed} hashed)`);
  for (const m of res.mods) console.log(`  mod ${m.approved ? 'APPROVED  ' : 'UNAPPROVED'} ${m.path} (${m.size} bytes)`);
  for (const f of res.findings) console.log(`  [${f.severity}] ${f.code} ${f.path || f.aircraft || f.module || ''}${f.stat ? '.' + f.stat : ''}`);
  return res;
}

async function cmdJoinEvent(a) {
  if (!a.id) throw new Error('--id <event number> required');
  const creds = loadCreds(a);
  const t = await api(creds.server, creds, 'POST', `/api/tournaments/${encodeURIComponent(a.id)}/register`);
  console.log(`Registered for ${t.name} (${t.entrants.length}/${t.size} pilots). The bracket is seeded when the event starts.`);
}

// The stats a clean install's mod wrote (runtime.json's stats), for the baseline. --aircraft FILE: a runtime.json
// (or an older per-aircraft stats file) taken elsewhere.
function baselineStats(a) {
  const src = a.aircraft || path.join(bridgeDir(a.game), 'runtime.json');
  // (the mod can't make folders: the bridge is made here, so the next game start can write runtime.json into it)
  if (!a.aircraft) fs.mkdirSync(bridgeDir(a.game), { recursive: true });
  const j = readJson(src);
  if (!j) throw new Error(`no stats at ${src}: start the game with the RVNG mod and wait at the main menu until its log says `
    + '"stats pass 1" (about a minute), then run this again; or pass --aircraft <runtime.json>');
  if (j.stats) {
    if (j.stats.format !== 'rvng_stats_1' || !j.stats.groups || !j.stats.groups.PlaneDataMap_ || !j.stats.groups.PartsDataMap_
      || !j.stats.groups.PlaneDataMap_.count || !j.stats.groups.PartsDataMap_.count) {
      throw new Error(`${src}: the mod's stats are incomplete (no planes or no parts read): not a usable baseline`);
    }
    const missing = Object.entries(j.stats.groups).filter(([, g]) => g.missing).map(([n]) => n);
    if (missing.length) console.warn(`note: tables not loaded at the main menu (checked in matches, from the match capture): ${missing.join(', ')}`);
    // the match capture: the tables that load with a match, from a clean match's in-match pass (runtime_match.json)
    const msrc = a.match || path.join(path.dirname(src), 'runtime_match.json');
    const mj = readJson(msrc);
    if (mj && mj.stats && mj.stats.format === 'rvng_stats_1' && mj.stats.groups) {
      const read = Object.entries(mj.stats.groups).filter(([, g]) => !g.missing).map(([n]) => n);
      console.log(`match capture from ${msrc}: ${read.length ? read.join(', ') : 'no tables loaded'}`);
      return { src, stats: { ...j.stats, match: mj.stats } };
    }
    if (a.match) throw new Error(`no match capture at ${msrc}`);
    console.warn('note: no match capture (runtime_match.json, written during a match): the tables that load with a match '
      + 'go unchecked until a baseline has one. Play one match on the clean install and run this again.');
    return { src, stats: j.stats };
  }
  return { src, stats: j.aircraft && typeof j.aircraft === 'object' && !Array.isArray(j.aircraft) ? j.aircraft : j };
}

function cmdBaseline(a) {
  const version = a.version || steamBuild(a.game);
  if (!version) throw new Error('--version required (the install has no Steam build id to use)');
  // --exclude a,b: files that aren't the clean game's (a loader's proxy DLL approved with its mod, a tool's leftover)
  const skip = new Set(String(a.exclude && a.exclude !== true ? a.exclude : '').split(',').map((p) => p.trim().replace(/\\/g, '/').toLowerCase()).filter(Boolean));
  const all = scan(a.game, { useCache: false });
  const unmatched = [...skip].filter((p) => !all.some((f) => f.path.toLowerCase() === p));
  if (unmatched.length) console.warn(`note: --exclude matched no file: ${unmatched.join(', ')}`);
  const files = all
    // Mods are registered separately as approved mods, never baked into the baseline.
    .filter((f) => !/(^|\/)(~mods|logicmods|ue4ss|projectrvng)\//i.test(f.path))
    .filter((f) => !skip.has(f.path.toLowerCase()));
  const links = files.filter((f) => f.size < 0);
  if (links.length) throw new Error(`the install contains links, which cannot be part of a baseline: ${links.map((f) => f.path).join(', ')}`);
  const { src, stats } = baselineStats(a);
  const out = a.out || `baseline-${version}.json`;
  writeJson(out, { gameVersion: version, manifest: { files }, aircraft: stats });
  if (stats.format === 'rvng_stats_1') {
    const rows = Object.values(stats.groups).reduce((n, g) => n + (g.count || 0), 0);
    console.log(`Wrote ${out} (game version ${version}): ${files.length} files; stats from ${src}: `
      + `${stats.groups.PlaneDataMap_.count} planes, ${stats.groups.PartsDataMap_.count} parts, ${rows} rows in `
      + `${Object.keys(stats.groups).length} tables. Upload with PUT /api/admin/baselines (or the admin page).`);
  } else {
    console.log(`Wrote ${out} (game version ${version}): ${files.length} files, ${Object.keys(stats).length} aircraft. Upload with PUT /api/admin/baselines.`);
  }
}

// Admin helper: pins one file, or every file of a folder (a mod, or the UE4SS loader and its settings), as approved.
// Several --path values (comma-separated) make one build: the loader is its folder plus the proxy DLL next to
// the game exe. The upload names those roots, and the server retires files of the build under them that the
// upload no longer lists.
function cmdApprove(a) {
  const rel = a.path || a.dir;
  if (!rel || rel === true || !a.name || a.name === true) throw new Error('--path <file or folder under the game root> and --name required');
  for (const k of ['version', 'category', 'out']) {
    if (a[k] === true) throw new Error(`--${k} needs a value${k === 'version' ? ' (use --version "" for a version-less build)' : ''}`);
  }
  // As the server stores it: forward slashes, no leading "./" or "/", no doubled or trailing slashes.
  const canon = (x) => String(x).replace(/\\/g, '/').replace(/\/{2,}/g, '/').replace(/^(\.?\/)+/, '').replace(/\/+$/, '');
  const subs = [...new Set(String(rel).split(',').map((x) => canon(x.trim())).filter(Boolean))];
  if (!subs.length || subs.some((x) => x === '.' || x.split('/').includes('..'))) throw new Error('--path must name files or folders under the game root');
  const category = a.category || 'cosmetic';
  if (!['required', 'cosmetic', 'retired'].includes(category)) throw new Error('--category must be required, cosmetic or retired');
  const version = a.version === undefined ? '' : String(a.version);
  // Folders inside these that belong to another mod (Project RVNG inside the loader's Mods folder), given
  // relative to a --path or to the game root. Each mod's files are approved separately.
  if (a.exclude === true) throw new Error('--exclude needs a folder, for example --exclude Mods/ProjectRVNG');
  const excludes = [].concat(a.exclude ?? []).flatMap((x) => String(x).split(',')).map((x) => canon(x.trim())).filter(Boolean)
    .map((x) => [x, ...subs.map((sub) => `${sub}/${x}`)].map((y) => y.toLowerCase()));
  const listed = [];
  for (const sub of subs) {
    const full = path.join(a.game, sub);
    const st = fs.lstatSync(full);
    if (st.isSymbolicLink()) throw new Error(`links cannot be approved: ${sub}`);
    const all = st.isFile()
      ? [{ path: '', size: st.size, sha256: hashFile(full) }]
      : scan(full, { useCache: false, excludes: [] });
    const links = all.filter((f) => f.size < 0);
    if (links.length) throw new Error(`links cannot be approved: ${links.map((f) => `${sub}/${f.path}`).join(', ')}`);
    listed.push(...all.map((f) => ({ ...f, path: f.path ? `${sub}/${f.path}` : sub })));
  }
  const inside = (f, x) => f.path.toLowerCase() === x || f.path.toLowerCase().startsWith(x + '/');
  const hit = (f, forms) => forms.some((x) => inside(f, x));
  // An exclude that matches nothing is a typo: the other mod's files would be pinned into this one.
  const unused = excludes.filter((forms) => !listed.some((f) => hit(f, forms)));
  if (unused.length) throw new Error(`--exclude matched no files: ${unused.map((forms) => forms[0]).join(', ')}`);
  const files = listed.filter((f) => !excludes.some((forms) => hit(f, forms)));
  // Files the players' scanner never reports (logs, crash dumps) cannot be pinned: a pinned file that is never
  // reported would reject everyone, and UE4SS rewrites its log on every launch anyway.
  const skipped = files.filter((f) => excluded(f.path, DEFAULT_EXCLUDES));
  const mods = files.filter((f) => !excluded(f.path, DEFAULT_EXCLUDES))
    .map((f) => ({ name: a.name, version, path: f.path, size: f.size, sha256: f.sha256, category }));
  if (skipped.length) console.warn(`skipped ${skipped.length} file(s) the scanner never reports: ${skipped.map((f) => f.path).join(', ')}`);
  if (!mods.length) throw new Error(`nothing to approve under ${subs.join(', ')}`);
  const out = a.out || `mods-${String(a.name).replace(/[^A-Za-z0-9_-]/g, '_')}${version ? '-' + version.replace(/[^A-Za-z0-9_.-]/g, '_') : ''}.json`;
  // Two approvals of one build under different paths would write the same default file, and uploading only the
  // last one would leave the first part out. Upload each before the next, or approve all paths at once. A file
  // whose paths all lie under this approval's paths (the same approval again, or one written by an earlier
  // release, which has no roots) is replaced: nothing it held is lost.
  if (!a.out && fs.existsSync(out)) {
    const prev = (() => { try { return JSON.parse(fs.readFileSync(out, 'utf8')); } catch { return null; } })();
    const held = Array.isArray(prev?.roots) ? prev.roots : Array.isArray(prev?.mods) ? prev.mods.map((m) => m?.path) : [prev?.path];
    if (!held.length || held.some((x) => typeof x !== 'string' || !x)) {
      throw new Error(`${out} exists but is not an approval this tool can read: delete it, or pass --out`);
    }
    const outside = held.filter((x) => !subs.some((r) => {
      const [h, rr] = [canon(x).toLowerCase(), r.toLowerCase()];
      return h === rr || h.startsWith(rr + '/');
    }));
    if (outside.length) {
      const what = Array.isArray(prev.roots) ? prev.roots.join(', ') : `${outside.length} file(s) outside ${subs.join(', ')}`;
      throw new Error(`${out} already holds an approval of ${what}: upload it and delete it first, `
        + 'approve all paths of the build in one --path list, or pass --out');
    }
  }
  writeJson(out, { roots: subs, mods });
  console.log(`Wrote ${out}: ${mods.length} files (${category}${version ? ', version ' + version : ''}). Upload with POST /api/admin/mods.`);
  return { out, mods, roots: subs, skipped: skipped.map((f) => f.path) };
}

/**
 * The bridge between the in-game mod and the server. tick() runs once a second.
 * @param call  (method, path, body) => Promise; defaults to signed requests with `creds`.
 */
function createBridge({ creds, game, region, mode, noCache = false, call = (m, p, b) => api(creds.server, creds, m, p, b) }) {
  const dir = bridgeDir(game);
  fs.mkdirSync(dir, { recursive: true });
  const file = (n) => path.join(dir, n);
  let current = { state: 'idle' }; // where the server says this pilot stands
  let last = { state: 'idle' }; // what state.json shows (can be transient, e.g. 'scanning')
  let retryQueue = null; // a queue request the server asked us to repeat later: { req, at }
  const setState = (state, extra = {}) => { last = { ...extra, state, at: Date.now() }; writeJson(file('state.json'), last); };

  const show = (q, message) => {
    current = q;
    if (q.state === 'matched') setState('matched', { match: q.match, message: message || `Match ${q.match.id} (${q.match.state})` });
    else if (q.state === 'queued') setState('queued', { ...(q.mode ? { mode: q.mode } : {}), message: message || `Searching... ${q.waitingSec}s` });
    else setState(q.state, { message: message || 'Ready' });
  };
  // Ask the server where this pilot stands: after a restart, a cancel, or a refused join. If that fails, later
  // ticks ask again until it succeeds, so an open match is never hidden behind a stale 'idle'. The retries back
  // off (2 s, doubling, at most a minute): a long outage, a banned account or stale credentials must not mean a
  // request and an error line every second.
  let unsynced = null; // { at, delay } while the last attempt failed
  const resync = async (message) => {
    try { show(await call('GET', '/api/queue/status'), message); unsynced = null; } catch (e) {
      const delay = unsynced ? Math.min(unsynced.delay * 2, 60_000) : 2000;
      unsynced = { at: Date.now() + delay, delay };
      throw e;
    }
  };
  // After a failed tick: keep what the mod shows, with the error. A transient state ('scanning', or 'waiting'
  // with no repeat still pending) goes back to where the server has this pilot.
  const fail = (e) => {
    const transient = last.state === 'scanning' || (last.state === 'waiting' && !retryQueue);
    if (transient) show(current); // with that state's own message, not the stale "Scanning again in ..."
    setState(last.state, { ...last, error: e.message });
  };

  // Rejections of the content itself. Everything else (network errors, 401 from a skewed clock, 408, 429,
  // 5xx) keeps the file for the next tick.
  const PERMANENT = new Set([400, 403, 404, 409, 410, 413, 422]);
  const permanent = (e) => PERMANENT.has(e.status);
  const finish = (f, ok) => { try { if (ok) fs.rmSync(f, { force: true }); else fs.renameSync(f, f + '.failed'); } catch { /* gone */ } };
  async function submit(name, send, alreadyDone) {
    const f = file(name);
    const data = readJson(f);
    if (!data) return null;
    try {
      const res = await send(data);
      finish(f, true);
      return { data, res };
    } catch (e) {
      if (alreadyDone(e)) { finish(f, true); return { data, res: null }; }
      if (permanent(e)) finish(f, false);
      throw e;
    }
  }

  async function queueUp(req) {
    setState('scanning', { message: 'Verifying game files...' });
    try {
      const scanRes = await call('POST', '/api/integrity/report', buildReport(game, { noCache }));
      if (scanRes.verdict !== 'clean') {
        current = { state: 'rejected' };
        setState('rejected', { message: 'Integrity check failed', findings: scanRes.findings.slice(0, 20) });
        return;
      }
      try {
        const reg = String(req.region || region || 'global').toLowerCase();
        // ranked or casual, from the mod's request, else --mode. Without either the server picks its default, as
        // for mods from before modes existed.
        const m = req.mode || mode;
        const q = await call('POST', '/api/queue/join', { integrityToken: scanRes.integrityToken, region: reg, ...(m ? { mode: String(m).toLowerCase() } : {}) });
        show(q, q.state === 'queued' ? 'Searching for opponent' : 'Opponent found');
      } catch (e) {
        if (e.status === 409) await resync('You already have an open match');
        else throw e;
      }
    } catch (e) {
      if (e.status === 429) { // scans are spaced out: keep the request and repeat it when the server allows
        const wait = Math.min(Number((/(\d+)s/.exec(e.message) || [])[1]) || 5, 60);
        retryQueue = { req, at: Date.now() + wait * 1000 };
        setState('waiting', { message: `Scanning again in ${wait}s`, error: e.message });
        return;
      }
      // Never leave the transient 'scanning' state behind: back to where the server has this pilot.
      setState(current.state, { ...(current.match ? { match: current.match } : {}), message: 'Could not join the queue', error: e.message });
      throw e;
    }
  }

  // The finished match's log. A late log of an earlier match while another match is on screen leaves that match
  // on screen (the mod acts only on 'matched'), so its room is still created or joined.
  async function sendResult() {
    const result = readJson(file('result.json'));
    if (!result) return;
    const safeId = String(result.matchId || 'unknown').replace(/[^A-Za-z0-9_-]/g, '');
    writeJson(path.join(dir, 'archive', `${safeId}.json`), result); // keep a copy before sending
    const r = await submit('result.json', (d) => call('POST', `/api/matches/${encodeURIComponent(d.matchId)}/report`, d),
      (e) => e.status === 409 && /already submitted/.test(e.message));
    if (!r) return;
    const sent = r.res ? `Result submitted (${r.res.state})` : 'Result already submitted';
    if (['queued', 'matched'].includes(current.state) && current.match?.id !== String(r.data.matchId)) {
      const now = current.state === 'matched' ? `Match ${current.match.id} (${current.match.state})` : 'Searching for opponent';
      setState(current.state, { ...(current.match ? { match: current.match } : {}), message: `${sent} for ${String(r.data.matchId)}; ${now}` });
    } else {
      current = { state: 'reported' };
      setState('reported', { match: r.res, message: sent });
    }
  }

  async function tick() {
    if (unsynced && Date.now() >= unsynced.at) await resync('Reconnected');
    // A pending log goes before a new queue request: it can settle a match the server holds open, which decides
    // where the pilot is queued (a game a late log settles reopens the event series for its next game), and a
    // rejected scan in this tick must stay on screen. A log that cannot be sent now does not hold up the queue.
    let resultError = null;
    await sendResult().catch((e) => { resultError = e; });
    try { await afterResult(); } catch (e) {
      // Both are shown: a log the server refused for good was just set aside as result.json.failed and is not sent again.
      if (resultError) throw Object.assign(new Error(`${resultError.message}; ${e.message}`), { status: e.status });
      throw e;
    }
    if (resultError) throw resultError;
  }

  async function afterResult() {
    const reqF = file('request.json');
    let req = readJson(reqF);
    if (req) { fs.rmSync(reqF, { force: true }); retryQueue = null; } // one-shot UI actions; a new one replaces a pending retry
    else if (retryQueue && Date.now() >= retryQueue.at) { req = retryQueue.req; retryQueue = null; }
    if (req && req.action === 'cancel') {
      await call('POST', '/api/queue/leave').catch(() => {});
      await resync('Left queue');
      if (current.state === 'matched') setState('matched', { match: current.match, message: 'An opponent was already found: the match stays open' });
    }
    if (req && req.action === 'queue') await queueUp(req);

    if (['queued', 'matched'].includes(current.state)) {
      const q = await call('GET', '/api/queue/status');
      if (q.state === 'idle') show(q, current.state === 'queued' ? 'Queue timed out' : 'Match closed');
      else show(q);
    }

    // A 409 on the lobby means the room was already posted (the earlier response was lost).
    await submit('lobby.json', (l) => call('POST', `/api/matches/${encodeURIComponent(l.matchId)}/lobby`, { lobbyCode: l.lobbyCode }),
      (e) => e.status === 409);
    // The two PCs' link: this PC's SteamID for the match. A 409 means the match is over or the id is already set.
    await submit('link.json', (l) => call('POST', `/api/matches/${encodeURIComponent(l.matchId)}/link`, { steamId: String(l.steamId) }),
      (e) => e.status === 409);
  }

  return { dir, tick, resync, fail, setState, current: () => current, last: () => last };
}

async function cmdRun(a) {
  const creds = loadCreds(a);
  if (a.mode === true) throw new Error('--mode needs a value: ranked or casual');
  const bridge = createBridge({ creds, game: a.game, region: a.region, mode: a.mode, noCache: !!a['no-cache'] });
  // The runtime (main.dll, native/companion.h) does this same work itself; while this heartbeat is fresh (under 5 s)
  // it stays passive, so the two never answer the same file.
  const heartbeat = () => { try { fs.writeFileSync(path.join(bridge.dir, 'companion.alive'), String(Date.now())); } catch { /* */ } };
  heartbeat();
  setInterval(heartbeat, 1000).unref();
  await bridge.resync('Companion connected').catch((e) => bridge.setState('idle', { message: 'Companion connected (server unreachable)', error: e.message }));
  console.log(`Bridge running in ${bridge.dir}`);
  for (;;) {
    try { await bridge.tick(); } catch (e) {
      console.error('bridge:', e.message);
      try { bridge.fail(e); } catch { /* disk error */ }
    }
    await sleep(1000);
  }
}

async function main() {
  const a = args(process.argv.slice(2));
  const cmd = a._[0];
  const needGame = ['scan', 'baseline', 'run', 'approve'];
  if (needGame.includes(cmd) && !a.game) throw new Error('--game <install dir> required');
  if (cmd === 'register') return cmdRegister(a);
  if (cmd === 'scan') return cmdScan(a);
  if (cmd === 'join-event') return cmdJoinEvent(a);
  if (cmd === 'report') return cmdReport(a);
  if (cmd === 'settings') return cmdSettings(a);
  if (cmd === 'baseline') return cmdBaseline(a);
  if (cmd === 'approve') return cmdApprove(a);
  if (cmd === 'run') return cmdRun(a);
  console.log(fs.readFileSync(__filename, 'utf8').split('*/')[0].replace(/^[\s\S]*?\/\*\*/, '').replace(/^ \* ?/gm, ''));
}

if (require.main === module) main().catch((e) => { console.error(e.message); process.exit(1); });
module.exports = { buildReport, steamBuild, cmdBaseline, createBridge, writeJson, cmdApprove, cmdReport, cmdSettings, DEFAULT_EXCLUDES };
