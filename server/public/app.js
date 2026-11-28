'use strict';
const $view = document.getElementById('view');
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const get = async (url) => { const r = await fetch(url); const d = await r.json(); if (!r.ok) throw new Error(d.error || r.status); return d; };
const pad = (n) => String(n).padStart(2, '0');
const ymd = (t) => { const d = new Date(t); return `${d.getFullYear()}.${pad(d.getMonth() + 1)}.${pad(d.getDate())}`; };
const md = (t) => { const d = new Date(t); return `${pad(d.getMonth() + 1)}.${pad(d.getDate())}`; };
const delta = (d) => (d == null ? '—' : `<span class="${d >= 0 ? 'pos' : 'neg'}">${d >= 0 ? '+' : ''}${Math.round(d)}</span>`);
const stateLabel = { awaiting_reports: 'awaiting', registration: 'open' };
const badge = (cls, text) => `<span class="badge ${esc(cls)}">${esc(text ?? stateLabel[cls] ?? cls)}</span>`;
// Admin-set roles (tester, veteran, ...). The default role, player, shows no badge.
const roleBadge = (role) => (role && role !== 'player' ? ` ${badge(`role role-${role}`, role)}` : '');
const who = (p) => `${esc(p.name)}${roleBadge(p.role)}`;
// A pilot who hides their rating shows the tier only: the API sends no number for them.
const ratingText = (p) => (p.rating == null ? esc(p.tier) : esc(p.rating));
const pnote = (p) => (p.note ? `<p class="pnote">${esc(p.note)}</p>` : '');
// The approved photo (the server's own /api/players/<id>/photo address, nothing else), or the callsign's letter.
const photoSrc = (p) => (typeof p.photo === 'string' && /^\/api\/players\/\d+\/photo\?v=\d+$/.test(p.photo) ? p.photo : null);
const avatar = (p, cls = '') => (photoSrc(p)
  ? `<img class="avatar ${cls}" src="${esc(photoSrc(p))}" alt="${esc(p.name)}" width="256" height="256" loading="lazy">`
  : `<span class="avatar letter ${cls}" aria-hidden="true">${esc((p.name || '?').charAt(0).toUpperCase())}</span>`);
const bioText = (p) => (p.bio ? `<p class="bio">${esc(p.bio)}</p>` : '');

// ---------- generated HUD artwork (no third-party game art) ----------
const SVG = {
  reticle: '<svg class="reticle" viewBox="0 0 100 100" fill="none" stroke="#9fe6ff" stroke-width=".6"><circle cx="50" cy="50" r="30"/><circle cx="50" cy="50" r="1.6"/><path d="M50 6v16M50 78v16M6 50h16M78 50h16M27 27l6 6M73 27l-6 6M27 73l6-6M73 73l-6-6"/></svg>',
  bracket: '<svg class="reticle" viewBox="0 0 100 100" fill="none" stroke="#9fe6ff" stroke-width=".7"><path d="M8 18h18v14H8M8 46h18V32M8 54h18v14H8M8 82h18V68M26 25h18v32H26M26 75h18V57M44 41h20v16H44M64 49h28"/><circle cx="92" cy="49" r="2.4"/></svg>',
  shield: '<svg class="reticle" viewBox="0 0 100 100" fill="none" stroke="#9fe6ff" stroke-width=".7"><path d="M50 10l30 11v24c0 21-13 36-30 45C33 81 20 66 20 45V21z"/><path d="M36 50l10 10 20-22"/></svg>',
  ladder: '<svg class="reticle" viewBox="0 0 100 100" fill="none" stroke="#9fe6ff" stroke-width=".7"><path d="M14 84h72M22 84V60h12v24M44 84V34h12v50M66 84V48h12v36"/><path d="M50 14l3 7 7 1-5 5 1 7-6-3-6 3 1-7-5-5 7-1z"/></svg>',
  file: '<svg class="reticle" viewBox="0 0 100 100" fill="none" stroke="#9fe6ff" stroke-width=".7"><path d="M28 12h30l16 16v60H28z"/><path d="M58 12v16h16M36 46h28M36 56h28M36 66h18"/></svg>',
  jet: '<svg class="reticle" viewBox="0 0 100 100" fill="none" stroke="#9fe6ff" stroke-width=".7"><path d="M50 8l5 22 30 22v6l-30-8-2 22 10 8v4l-13-3-13 3v-4l10-8-2-22-30 8v-6l30-22z"/></svg>',
  log: '<svg class="reticle" viewBox="0 0 100 100" fill="none" stroke="#9fe6ff" stroke-width=".7"><path d="M10 70l18-18 14 10 22-30 26 16"/><path d="M10 86h80M10 14v72"/></svg>',
};
const tile = ({ art = 'reticle', big = '', names = '', cls = '' } = {}) =>
  `<div class="tile ${cls}">${SVG[art] || ''}${big ? `<span class="big hud">${big}</span>` : ''}${names ? `<span class="names">${names}</span>` : ''}</div>`;

const title = (text, note = '', tag = 'h1') => `<div class="ttl"><${tag}>${text}</${tag}>${note ? `<div class="note">${note}</div>` : ''}</div>`;
const sheet = (html) => `<main class="sheet fade">${html}</main>`;
const cat = (base, active, items) => `<div class="cat"><div class="lbl">Category</div><div class="tabs">${items
  .map(([key, label]) => `<a href="#/${base}${key ? '/' + key : ''}" class="${key === active ? 'on' : ''}">${label}</a>`).join('')}</div></div>`;

// ---------- reusable blocks ----------
function pilotRow(p, i) {
  return `<div class="row" role="button" tabindex="0" aria-expanded="false" data-drawer="d${i}">
      <div class="thumb">${photoSrc(p) ? avatar(p, 'sq') : tile({ art: '', big: esc((p.name || '?').charAt(0).toUpperCase()), cls: 'sq' })}</div>
      <div class="yr">${p.rank}</div>
      <div class="name"><a href="#/player/${p.id}">${esc(p.name)}</a> ${badge(p.tier, p.tier)}${roleBadge(p.role)}</div>
      <div class="stats"><span><b>${ratingText(p)}</b>${p.rating == null ? 'Tier' : 'Rating'}</span><span><b>${record(p)}</b>Record</span>
        <span class="opt"><b>${Math.round((100 * p.wins) / Math.max(1, p.wins + p.losses))}%</b>Win rate</span><span class="opt"><b>${p.kd}</b>K/D</span></div>
      <span class="plus" aria-hidden="true"></span>
    </div>
    <div class="drawer" id="d${i}">${pnote(p)}
      <div class="figures">${p.peakRating == null ? '' : fig('Peak rating', p.peakRating)}${fig('Kills', p.kills)}${fig('Deaths', p.deaths)}${fig('K/D', p.kd)}</div>
      <a class="btn-line" href="#/player/${p.id}">Pilot profile</a>
    </div>`;
}
const record = (p) => `${p.wins}–${p.losses}${p.draws ? `–${p.draws}` : ''}`;
const fig = (label, value) => `<div><span class="box">${esc(label)}</span><div class="when">${esc(value)}</div></div>`;
const leaderList = (rows) => (rows.length
  ? `<div class="toolbar"><button type="button" data-allopen>All open <svg width="18" height="12" viewBox="0 0 18 12" fill="none" stroke="currentColor"><path d="M1 1l8 5 8-5M1 6l8 5 8-5"/></svg></button></div><div class="list">${rows.map(pilotRow).join('')}</div>`
  : '<div class="empty">No ranked matches yet.</div>');

function matchCard(m) {
  const score = m.score ? `${m.score.host} – ${m.score.guest}` : 'VS';
  // Decide by id: two pilots' names can look alike, ids cannot.
  const hostWon = m.winner != null && m.winner === m.host.id;
  const guestWon = m.winner != null && m.winner === m.guest.id;
  const [winner, loser] = hostWon ? [m.host, m.guest] : [m.guest, m.host];
  const txt = m.state === 'verified'
    ? (hostWon || guestWon ? `${who(winner)} defeats ${who(loser)}` : `${who(m.host)} and ${who(m.guest)} draw`)
    : `${who(m.host)} vs ${who(m.guest)}`;
  return `<a class="card" href="#/match/${encodeURIComponent(m.id)}">
      ${tile({ big: score, names: `${esc(m.host.name)} · ${esc(m.guest.name)}`, cls: m.seriesId ? 'final' : '' })}
      <div class="meta"><span class="date">${ymd(m.createdAt)}</span>${m.seriesId ? badge('event', 'event') : `${m.mode === 'casual' ? badge('casual') : ''}${badge(m.state)}`}</div>
      <div class="txt">${txt}</div></a>`;
}
const matchGrid = (rows, cls = '') => (rows.length ? `<div class="grid ${cls}">${rows.map(matchCard).join('')}</div>` : '<div class="empty">No matches yet.</div>');

function eventRow(t, i) {
  return `<div class="row" role="button" tabindex="0" aria-expanded="false" data-drawer="e${i}">
      <div class="thumb">${tile({ art: '', big: String(t.size), cls: `sq ${t.state === 'complete' ? 'final' : ''}` })}</div>
      <div class="yr">${md(t.created_at)}</div>
      <div class="name"><a href="#/tournament/${t.id}">${esc(t.name)}</a></div>
      <div class="stats ev">${badge(t.state)}<span class="opt"><b>${t.entrants}/${t.size}</b>Pilots</span></div>
      <span class="plus" aria-hidden="true"></span>
    </div>
    <div class="drawer" id="e${i}">
      <p>${t.champion != null ? `Champion: <b>${esc(t.champion_name)}</b>` : t.state === 'registration' ? 'Registration is open: join on the event\'s page.' : 'Bracket in progress.'}</p>
      <a class="btn-line" href="#/tournament/${t.id}">View bracket</a>
    </div>`;
}
const eventList = (rows) => (rows.length ? `<div class="list">${rows.map(eventRow).join('')}</div>` : '<div class="empty">No events scheduled.</div>');

// ---------- pages ----------
const routes = {
  async ''() {
    const [s, lb, ms, ts] = await Promise.all([get('/api/stats'), get('/api/leaderboard?limit=10'), get('/api/matches?state=verified&limit=8'), get('/api/tournaments')]);
    return `<section class="hero">
        <h1>PROJECT RVNG</h1>
        <p class="sub">ACE COMBAT 8 · Competitive 1v1</p>
        <span class="season hud">SEASON 01</span>
        <div class="readout hud"><span>PILOTS<b>${s.players}</b></span><span>MATCHES<b>${s.matches}</b></span><span>IN QUEUE<b>${s.inQueue}</b></span><span>LIVE<b>${s.live}</b></span></div>
        <div class="feature">
          <a href="#/leaderboard">${tile({ art: 'ladder' })}<div class="cap">Ranked 1v1 Ladder<small>Every verified duel moves your rating</small></div></a>
          <a href="#/tournaments">${tile({ art: 'bracket', cls: 'final' })}<div class="cap">Knockout Events<small>Two pilots left standing fight for the title</small></div></a>
          <a href="#/integrity">${tile({ art: 'shield' })}<div class="cap">Fair Play<small>File, mod and flight-stat checks before every sortie</small></div></a>
        </div>
      </section>
      ${sheet(`
        <section>${title('Leaderboard', 'Top pilots of the current season.', 'h2')}${leaderList(lb)}<a class="more" href="#/leaderboard">View more</a></section>
        <section>${title('Latest Matches', '', 'h2')}${matchGrid(ms.slice(0, 8), 'four')}<a class="more" href="#/matches">View more</a></section>
        <section>${title('Events', '', 'h2')}${eventList(ts.slice(0, 5))}<a class="more" href="#/tournaments">View more</a></section>`)}`;
  },

  async leaderboard() {
    const [rows, s] = await Promise.all([get('/api/leaderboard?limit=200'), get('/api/stats')]);
    const paused = s.queues && s.queues.ranked === false
      ? '<div class="chron"><p>The ranked queue is paused on this server. Casual matches are played on their own hidden rating and never count here.</p></div>' : '';
    return sheet(`${title('Leaderboard', 'Ranked 1v1. Only matches where both pilots\' logs agree and pass the integrity checks are counted.')}${paused}${leaderList(rows)}`);
  },

  async player(id) {
    const p = await get(`/api/players/${encodeURIComponent(id)}`);
    const integ = p.integrity
      ? `<div class="chron"><div class="when">${ymd(p.integrity.at)}</div><p>Last scan ${badge(p.integrity.verdict)}</p>
         ${p.integrity.mods.length ? `<p>${p.integrity.mods.map((m) => `<span class="box">${esc(m.name)}${m.approved ? '' : ' · unapproved'}</span>`).join(' ')}${p.integrity.modsTotal > p.integrity.mods.length ? ` <span class="box">+${esc(p.integrity.modsTotal - p.integrity.mods.length)} more</span>` : ''}</p>` : '<p>No mods besides the competitive client.</p>'}</div>`
      : '<div class="chron"><p>No integrity scan submitted yet.</p></div>';
    return sheet(`<div class="profile-head">${avatar(p, 'big')}<div>${title(esc(p.name), `${badge(p.tier, p.tier)}${roleBadge(p.role)} ${p.status !== 'active' ? badge(p.status) : ''}`)}${bioText(p)}</div></div>${pnote(p)}
      <div class="figures">${p.rating == null ? fig('Tier', p.tier) : `${fig('Rating', p.rating)}${fig('Peak', p.peakRating)}`}${fig('Wins', p.wins)}${fig('Losses', p.losses)}${p.draws ? fig('Draws', p.draws) : ''}${fig('K/D', p.kd)}</div>
      <div class="bar">Integrity <span class="i">i</span></div>${integ}
      <section>${title('Recent Matches', '', 'h2')}${matchGrid(p.matches.slice(0, 12))}</section>
      ${reportForm(p)}`);
  },

  async matches(state = '') {
    const rows = await get(`/api/matches?limit=60${state ? `&state=${encodeURIComponent(state)}` : ''}`);
    return sheet(`${title('Matches', 'Every duel is logged by both pilots and cross-checked before it counts.')}
      ${cat('matches', state, [['', 'All'], ['verified', 'Verified'], ['live', 'Live'], ['awaiting_reports', 'Awaiting'], ['disputed', 'Disputed']])}
      ${matchGrid(rows, 'four')}`);
  },

  async match(id) {
    const m = await get(`/api/matches/${encodeURIComponent(id)}/public`);
    // Only a verified result shows a winner and rating changes (a voided one has been undone).
    const ok = m.state === 'verified';
    const won = (p) => ok && m.winner === p.id;
    // (the score is the game's own: a native deathmatch's points. Kills only once the result is applied, from the logs)
    const row = (p, role, score, kills, d) => `<tr><td><a href="#/player/${p.id}"><b>${esc(p.name)}</b></a>${roleBadge(p.role)}${won(p) ? ' ' + badge('verified', 'win') : ''}</td>
      <td class="opt">${role}</td><td class="r">${score ?? '—'}</td><td class="r">${kills ?? '—'}</td><td class="r">${delta(d)}</td></tr>`;
    const r = m.rules || {};
    return sheet(`${title('Match', `${ymd(m.createdAt)} ${badge(m.state)}`)}
      <div class="champion">${tile({ big: m.score ? `${m.score.host} – ${m.score.guest}` : 'VS', names: `${esc(m.host.name)} · ${esc(m.guest.name)}`, cls: m.seriesId ? 'final' : '' })}
        <div class="who"><span class="box">${m.seriesId ? 'Knockout event' : m.mode === 'casual' ? 'Casual' : 'Ranked'}</span><b>${esc(m.host.name)}</b><span class="when">vs</span><b>${esc(m.guest.name)}</b></div></div>
      <div class="bar">Result <span class="i">i</span></div>
      <table class="tbl"><thead><tr><th>Pilot</th><th class="opt">Role</th><th class="r">Score</th><th class="r">Kills</th><th class="r">Rating</th></tr></thead><tbody>
        ${row(m.host, 'Host', m.score?.host, m.kills?.host, ok ? m.ratingDelta?.host : null)}${row(m.guest, 'Guest', m.score?.guest, m.kills?.guest, ok ? m.ratingDelta?.guest : null)}</tbody></table>
      <div class="bar gap">Rules <span class="i">i</span></div>
      <div class="chron"><p>${r.killTarget ? `First to <b>${r.killTarget}</b> kills` : 'No kill target'} · ${r.timeLimitSec ? `${Math.round(r.timeLimitSec / 60)} min limit` : 'No time limit'} ·
        Special weapons ${r.specialWeapons === false ? 'off' : 'on'}${r.aircraftBans?.length ? ` · Banned: ${r.aircraftBans.map(esc).join(', ')}` : ''}</p></div>
      ${m.flags.length ? `<div class="bar">Review flags <span class="i">!</span></div><div class="chron">${m.flags.map((f) => `<p><span class="box">${esc(f.code.replace(/_/g, ' '))}</span></p>`).join('')}</div>` : ''}`);
  },

  async tournaments(state = '') {
    const all = await get('/api/tournaments');
    const rows = state ? all.filter((t) => t.state === state) : all;
    return sheet(`${title('Events', 'Single-elimination brackets seeded by rating. The last two pilots meet in the championship final.')}
      ${cat('tournaments', state, [['', 'All'], ['registration', 'Open'], ['running', 'Running'], ['complete', 'Complete']])}${eventList(rows)}`);
  },

  async tournament(id) {
    const t = await get(`/api/tournaments/${encodeURIComponent(id)}`);
    const roundName = (r) => (r === t.rounds ? 'Championship Final' : r === t.rounds - 1 ? 'Semi-finals' : r === t.rounds - 2 ? 'Quarter-finals' : `Round ${r}`);
    let body;
    if (t.state === 'registration') {
      const c = myCreds();
      const inIt = c && t.entrants.some((e) => e.id === c.playerId);
      const join = !c ? '<p class="hint">Sign in under <a href="#/me">My profile</a> to join.</p>'
        : inIt ? '<p class="ok-note">You are in this event.</p>'
          : t.entrants.length < t.size ? `<p><button type="button" class="btn-line" id="joinevent" data-event="${esc(t.id)}">Join this event</button></p><div id="joinout" role="status"></div>` : '';
      body = `${join}<div class="bar">Registered pilots · ${t.entrants.length}/${t.size} <span class="i">i</span></div>
        <div class="chron">${t.entrants.length ? t.entrants.map((e) => `<p><a href="#/player/${e.id}"><b>${esc(e.name)}</b></a>${roleBadge(e.role)} <span class="box">${e.rating == null ? esc(e.tier) : Math.round(e.rating)}</span></p>`).join('') : '<p>No pilots yet.</p>'}</div>`;
    } else {
      const byRound = {};
      for (const s of t.series) (byRound[s.round] ||= []).push(s);
      body = `<div class="bracket">${Object.keys(byRound).map((r) => `<div class="round"><div class="bar">${roundName(Number(r))}</div><div class="slots">
        ${byRound[r].map((s) => {
          // Round-1 slots are fixed at the start, and a decided series is never filled: an empty slot there is a bye.
          const bye = (Number(r) === 1 || s.winner != null) && !(s.player_a && s.player_b);
          const p = (pid, name, w) => `<div class="p ${s.winner != null && s.winner === pid ? 'w' : ''}"><span>${pid ? `<a href="#/player/${pid}">${esc(name)}</a>` : `<span class="tbd">${bye ? 'BYE' : 'TBD'}</span>`}</span><span class="s">${pid && !bye ? w : ''}</span></div>`;
          return `<div class="series ${Number(r) === t.rounds ? 'final' : ''}">${p(s.player_a, s.a_name, s.wins_a)}${p(s.player_b, s.b_name, s.wins_b)}<div class="meta">${bye ? 'Bye' : `Best of ${s.best_of}`}</div></div>`;
        }).join('')}</div></div>`).join('')}</div>`;
    }
    return sheet(`<div class="kv">${SVG.bracket}<div class="kv-name">${esc(t.name)}</div><div class="kv-sub hud">${t.size}-PILOT KNOCKOUT · FINAL BEST OF ${t.final_best_of}</div></div>
      <nav class="subnav"><a href="#/tournaments">All events</a><a href="#/leaderboard">Leaderboard</a><a href="#/integrity">Rules &amp; fair play</a></nav>
      ${title('Bracket', `${badge(t.state)}<br>Rounds best of ${t.best_of} · final best of ${t.final_best_of}`, 'h2')}
      ${t.champion != null ? `<div class="champion">${tile({ art: 'bracket', big: 'CHAMPION', cls: 'final' })}<div class="who"><span class="box">Champion</span><b>${esc(t.champion_name)}</b></div></div>` : ''}
      ${body}`);
  },

  async integrity() {
    const checks = [
      ['file', 'File manifest', 'Every game file is checked by <b>size and SHA-256 hash</b> against a clean install of the same game version. Changed, missing or extra files are reported.'],
      ['shield', 'Mod detection', 'Extra <code>.pak</code>/<code>.ucas</code>/<code>.utoc</code> files, <code>~mods</code> and <code>LogicMods</code> folders, script mods and proxy DLLs are listed by name and size. Only approved mods, pinned by hash, are allowed.'],
      ['jet', 'Live aircraft stats', 'The mod reads each aircraft\'s flight parameters (top speed, turn rate, HP) from the running game. A change over 0.5% blocks the account from queueing.'],
      ['log', 'Cross-checked logs', 'Both pilots submit a match log. Scores, aircraft and duration must agree, and each pilot\'s top speed is checked using the <i>opponent\'s</i> log.'],
    ];
    return sheet(`${title('Fair Play', 'Before every queue session the RVNG mod checks the game files and the game\'s combat tables and sends an integrity report. Only a clean result can queue.')}
      <div class="frames">${checks.map(([art, cap, txt]) => `<div class="framed"><div class="fr">${tile({ art, cls: 'sq' })}</div><div class="cap">${cap}</div><p>${txt}</p></div>`).join('')}</div>
      <section><div class="bar">When a check fails <span class="i">i</span></div>
      <div class="chron"><p>The match is marked ${badge('disputed')} and reviewed by an admin. It does not change anyone's rating, and an event series waits for the ruling. Tampered aircraft data or injected code in a pilot's own scan or log puts that account under review.</p></div></section>`);
  },

  async me() {
    if (!myCreds()) {
      return sheet(`${title('My profile', 'Sign in with the credentials.json you downloaded when you signed up.')}
        <form class="form" id="mesignin"><label>credentials.json<input type="file" id="credfile" accept=".json,application/json" required></label>
        <p class="hint">It stays in this browser tab: it is never uploaded, and closing the tab signs you out. No account yet? <a href="#/register">Sign up</a>.</p>
        <div id="meout"></div></form>`);
    }
    let me;
    try { me = await signed('GET', '/api/me'); } catch (e) {
      if (e.status === 401) { signOutMe(); return routes.me(); }
      throw e;
    }
    const review = me.photoReview?.state === 'pending' ? '<p class="pending-note">Your new photo is waiting for an admin to approve it.</p>'
      : me.photoReview?.state === 'rejected' ? '<p class="error">Your last photo was not approved. You can upload a different one.</p>' : '';
    return sheet(`${title('My profile', `Signed in as <b>${esc(me.name)}</b> · <a href="#/player/${me.id}">see your public page</a>`)}
      <div class="profile-head">${avatar(me, 'big')}<div class="form">
        <label>Photo<input type="file" id="photofile" accept="image/jpeg,image/png,image/webp"></label>
        <p class="hint">Cropped to a square and shrunk in your browser. An admin approves every new photo before it shows.</p>
        ${review}${me.photo || me.photoReview?.state === 'pending' ? '<p><button type="button" id="photodel" class="btn-line">Remove photo</button></p>' : ''}
      </div></div>
      <form class="form" id="bioform"><label>Bio <small id="biocount"></small><textarea name="bio" id="bio" rows="5" maxlength="300">${esc(me.bio)}</textarea></label>
        <p class="hint">Up to 300 characters. It shows on your public page right away.</p>
        <button>Save bio</button></form>
      <form class="form" id="settingsform"><label class="check"><input type="checkbox" id="hiderating" ${me.ratingHidden ? 'checked' : ''}>
        Show only my tier on the website, not my rating</label></form>
      <div id="meout" role="status"></div>
      <p><button type="button" id="meout-signout" class="btn-line">Sign out</button></p>`);
  },

  async install() {
    const steps = [
      ['Get UE4SS', 'RVNG runs on UE4SS 3.0.1 for ACE COMBAT 8 (dwmapi.dll next to <code>AceCombat8.exe</code> and a <code>ue4ss</code> folder). Keep its settings as they come: ranked play checks the loader\'s files too.'],
      ['Copy RVNG in', 'Download Project RVNG from its Nexus Mods page, close the game, and copy the zip\'s <code>ue4ss</code> folder into <code>...\\steamapps\\common\\ACE COMBAT 8\\Game\\Binaries\\Win64\\</code>, letting Windows merge the folders.'],
      ['Make your account', '<a href="#/register">Sign up</a>, click <b>Download credentials.json</b>, and save the file in <code>...\\ACE COMBAT 8\\ProjectRVNG\\bridge\\</code> (RVNG makes that folder the first time the game starts with it; you can also make it yourself).'],
      ['Play', 'Start the game from Steam as usual, then MULTIPLAYER &gt; RANKED 1V1 or CASUAL 1V1. The first file check takes a few minutes, after that seconds. There\'s nothing else to run.'],
    ];
    return sheet(`${title('Get RVNG', 'A normal UE4SS mod: copy it in, sign up, play.')}
      <div class="chron">${steps.map(([h, t], i) => `<p><span class="box">${i + 1}</span> <b>${h}</b><br>${t}</p>`).join('')}</div>
      <div class="bar gap">If something says no <span class="i">i</span></div>
      <div class="chron"><p><b>SCAN FAILED</b> names the file that isn't from a clean install: another mod, a trainer, or a tool's leftover. Remove it, or verify the game files in Steam, and press again.</p>
        <p><b>NO ACCOUNT</b>: step 3 isn't done yet, or the file isn't in the bridge folder.</p>
        <p>RVNG's log is in <code>...\\Win64\\ue4ss\\Mods\\ProjectRVNG\\logs\\</code>. Send the newest file with a report.</p></div>`);
  },

  async register() {
    return sheet(`${title('Sign up', 'Create a pilot account, then save its credentials.json in your game folder\'s ProjectRVNG\\bridge folder.')}
      <form class="form" id="reg"><label>Callsign<input name="name" required minlength="3" maxlength="24" pattern="[A-Za-z0-9_\\-][A-Za-z0-9_\\- ]*[A-Za-z0-9_\\-]" autocomplete="nickname"
        title="3-24 characters: letters, digits, space, _ or -, not starting or ending with a space"></label>
      <button>Register</button><div id="regout"></div></form>`);
  },
};

// ---------- interactions ----------
function toggle(row, open) {
  const d = document.getElementById(row.dataset.drawer);
  const next = open ?? row.getAttribute('aria-expanded') !== 'true';
  row.setAttribute('aria-expanded', String(next));
  d.classList.toggle('open', next);
}
document.addEventListener('click', (e) => {
  if (e.target.closest('a')) return;
  const all = e.target.closest('[data-allopen]');
  if (all) {
    const rows = [...all.parentElement.nextElementSibling.querySelectorAll('.row[data-drawer]')];
    const open = rows.some((r) => r.getAttribute('aria-expanded') !== 'true');
    rows.forEach((r) => toggle(r, open));
    return;
  }
  const row = e.target.closest('.row[data-drawer]');
  if (row) toggle(row);
});
document.addEventListener('keydown', (e) => {
  // Only when the row itself has focus: Enter on a link inside the row must follow the link.
  const row = e.target.closest?.('.row[data-drawer]');
  if (row && e.target === row && (e.key === 'Enter' || e.key === ' ')) { e.preventDefault(); toggle(row); }
});

document.addEventListener('submit', async (e) => {
  const form = e.target;
  if (form.id !== 'reg') return;
  e.preventDefault();
  // The credentials are shown once: a second submit (double click, Enter) must not replace them.
  if (form.dataset.busy || form.dataset.done) return;
  const out = document.getElementById('regout');
  const body = Object.fromEntries(new FormData(form)); // read before the controls are disabled
  const controls = [...form.querySelectorAll('input, button')];
  form.dataset.busy = '1';
  controls.forEach((x) => { x.disabled = true; });
  try {
    const r = await fetch('/api/players/register', { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) });
    const d = await r.json();
    if (!r.ok) throw new Error(d.error);
    form.dataset.done = '1';
    const creds = { server: location.origin, apiKey: d.apiKey, apiSecret: d.apiSecret, playerId: d.id, name: d.name };
    const text = JSON.stringify(creds, null, 2) + '\n';
    out.innerHTML = `<p><b>Welcome, ${esc(d.name)}.</b> Download <code>credentials.json</code> and save it in your game folder's <code>ProjectRVNG\\bridge</code> folder (<code>...\\steamapps\\common\\ACE COMBAT 8\\ProjectRVNG\\bridge\\</code>): RVNG signs in with it when the game starts. It is shown only once, so keep a copy. The same file signs you in under <a href="#/me">My profile</a>.</p>
      ${d.status === 'pending' ? '<p class="pending-note">This server is invite-only: your account is waiting for an admin to let you in. You can queue once you are approved.</p>' : ''}
      <p><button type="button" id="regsave">Download credentials.json</button></p>
      <pre class="secret">${esc(text)}</pre>`;
    out.querySelector('#regsave').addEventListener('click', () => {
      const url = URL.createObjectURL(new Blob([text], { type: 'application/json' }));
      const a = document.createElement('a');
      a.href = url; a.download = 'credentials.json';
      document.body.append(a); a.click(); a.remove();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    });
  } catch (err) {
    out.innerHTML = `<p class="error">${esc(err.message)}</p>`;
    controls.forEach((x) => { x.disabled = false; });
  } finally { delete form.dataset.busy; }
});

// ---------- the pilot's own profile: requests signed in the browser with credentials.json ----------
// The same signature as the mod's (native/companion.h) and the Node companion's (client/lib/sign.js). The secret never leaves this tab's sessionStorage.
const CREDS_KEY = 'rvng.creds';
function myCreds() {
  try { const c = JSON.parse(sessionStorage.getItem(CREDS_KEY)); return c && c.apiKey && c.apiSecret ? c : null; } catch { return null; }
}
function signOutMe() { try { sessionStorage.removeItem(CREDS_KEY); } catch { /* */ } }
const hex = (buf) => [...new Uint8Array(buf)].map((b) => b.toString(16).padStart(2, '0')).join('');
const b64url = (bytes) => btoa(String.fromCharCode(...bytes)).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
async function signed(method, path, payload) {
  const c = myCreds();
  if (!c) throw Object.assign(new Error('signed out'), { status: 401 });
  const enc = new TextEncoder();
  const body = payload === undefined ? '' : JSON.stringify(payload);
  const ts = String(Date.now());
  const nonce = b64url(crypto.getRandomValues(new Uint8Array(16)));
  const key = await crypto.subtle.importKey('raw', enc.encode(c.apiSecret), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
  const canonical = [method, path, ts, nonce, hex(await crypto.subtle.digest('SHA-256', enc.encode(body)))].join('\n');
  const sig = hex(await crypto.subtle.sign('HMAC', key, enc.encode(canonical)));
  const r = await fetch(path, { method, body: body || undefined,
    headers: { 'x-player-key': c.apiKey, 'x-timestamp': ts, 'x-nonce': nonce, 'x-signature': sig, ...(body ? { 'content-type': 'application/json' } : {}) } });
  const d = await r.json().catch(() => ({}));
  if (!r.ok) throw Object.assign(new Error(d.error || `HTTP ${r.status}`), { status: r.status });
  return d;
}
// Report a pilot to the admins (POST /api/reports, signed): on a pilot's page once you're signed in under My profile
function reportForm(p) {
  const c = myCreds();
  if (!c || c.playerId === p.id) return '';
  const mine = (p.matches || []).filter((m) => m.host && m.guest && (m.host.id === c.playerId || m.guest.id === c.playerId)).slice(0, 10);
  return `<details class="report"><summary>Report ${esc(p.name)} to the admins</summary>
    <form class="form" id="reportform" data-player="${p.id}">
      <label>Reason<select name="reason"><option value="cheating">Cheating</option><option value="griefing">Griefing</option>
        <option value="abuse">Abuse</option><option value="other">Other</option></select></label>
      ${mine.length ? `<label>Match (optional)<select name="match"><option value="">None</option>${mine.map((m) => `<option value="${esc(m.id)}">${ymd(m.createdAt)} · ${esc(m.host.name)} vs ${esc(m.guest.name)}</option>`).join('')}</select></label>` : ''}
      <label>What happened <small>(up to 500 characters)</small><textarea name="details" rows="4" maxlength="500"></textarea></label>
      <p class="hint">Reports go to the admins only. A report never changes anyone's rating by itself.</p>
      <button>Send report</button><div id="reportout" role="status"></div></form></details>`;
}

const meSay = (text, bad) => { const o = document.getElementById('meout'); if (o) o.innerHTML = `<p class="${bad ? 'error' : 'ok-note'}">${esc(text)}</p>`; };

// A photo: center-cropped to a square, 320 px, as JPEG (smaller until it fits the server's 200 KB).
async function squareJpeg(file) {
  const img = await createImageBitmap(file);
  const side = Math.min(img.width, img.height);
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 320;
  canvas.getContext('2d').drawImage(img, (img.width - side) / 2, (img.height - side) / 2, side, side, 0, 0, 320, 320);
  for (const q of [0.88, 0.75, 0.6, 0.45]) {
    const blob = await new Promise((r) => canvas.toBlob(r, 'image/jpeg', q));
    if (blob && blob.size <= 190 * 1024) {
      return new Promise((res, rej) => { const fr = new FileReader(); fr.onload = () => res(fr.result); fr.onerror = rej; fr.readAsDataURL(blob); });
    }
  }
  throw new Error('That image is too big even after shrinking it.');
}

document.addEventListener('change', async (e) => {
  if (e.target.id === 'credfile') {
    const f = e.target.files[0];
    if (!f) return;
    try {
      const c = JSON.parse(await f.text());
      if (!c || typeof c.apiKey !== 'string' || typeof c.apiSecret !== 'string') throw new Error('x');
      sessionStorage.setItem(CREDS_KEY, JSON.stringify({ apiKey: c.apiKey, apiSecret: c.apiSecret, name: c.name, playerId: c.playerId }));
      render();
    } catch { meSay("That isn't a credentials.json from this site.", true); }
  } else if (e.target.id === 'photofile') {
    const f = e.target.files[0];
    if (!f) return;
    try {
      meSay('Uploading...');
      await signed('PUT', '/api/me/photo', { image: await squareJpeg(f) });
      await render();
      meSay('Photo sent. It shows once an admin approves it.');
    } catch (err) { meSay(err.message, true); }
  }
});
document.addEventListener('change', async (e) => {
  if (e.target.id !== 'hiderating') return;
  try {
    const me = await signed('POST', '/api/me/settings', { hideRating: e.target.checked });
    meSay(me.ratingHidden ? `Your rating is hidden: the website shows your tier (${me.tier}) only.` : 'Your rating is shown again.');
  } catch (err) { e.target.checked = !e.target.checked; meSay(err.message, true); }
});
document.addEventListener('submit', async (e) => {
  if (e.target.id !== 'reportform') return;
  e.preventDefault();
  const f = e.target; const out = document.getElementById('reportout');
  const d = new FormData(f);
  const body = { playerId: Number(f.dataset.player), reason: d.get('reason'), details: String(d.get('details') || '') };
  if (d.get('match')) body.matchId = String(d.get('match'));
  try {
    const r = await signed('POST', '/api/reports', body);
    f.querySelector('button').disabled = true;
    out.innerHTML = `<p class="ok-note">Report #${esc(r.id)} sent. An admin will look at it.</p>`;
  } catch (err) { out.innerHTML = `<p class="error">${esc(err.message)}</p>`; }
});
document.addEventListener('click', async (e) => {
  if (e.target.id !== 'joinevent') return;
  const out = document.getElementById('joinout');
  e.target.disabled = true;
  try {
    await signed('POST', `/api/tournaments/${encodeURIComponent(e.target.dataset.event)}/register`);
    await render();
  } catch (err) { e.target.disabled = false; out.innerHTML = `<p class="error">${esc(err.message)}</p>`; }
});
document.addEventListener('input', (e) => {
  if (e.target.id === 'bio') document.getElementById('biocount').textContent = `${[...e.target.value].length}/300`;
});
document.addEventListener('submit', async (e) => {
  if (e.target.id === 'mesignin') { e.preventDefault(); return; }
  if (e.target.id !== 'bioform') return;
  e.preventDefault();
  try {
    const me = await signed('POST', '/api/me/profile', { bio: e.target.elements.bio.value });
    e.target.elements.bio.value = me.bio;
    meSay('Bio saved.');
  } catch (err) { meSay(err.message, true); }
});
document.addEventListener('click', async (e) => {
  if (e.target.id === 'meout-signout') { signOutMe(); render(); return; }
  if (e.target.id === 'photodel' && confirm('Remove your photo?')) {
    try { await signed('DELETE', '/api/me/photo'); await render(); meSay('Photo removed.'); } catch (err) { meSay(err.message, true); }
  }
});

const totop = document.querySelector('.totop');
totop.addEventListener('click', () => scrollTo({ top: 0, behavior: 'smooth' }));
addEventListener('scroll', () => totop.classList.toggle('show', scrollY > 400), { passive: true });

let renderSeq = 0;
async function render() {
  const my = ++renderSeq;
  const [, page = '', arg] = location.hash.replace(/^#/, '').split('/');
  const section = { player: 'leaderboard', match: 'matches', tournament: 'tournaments' }[page] ?? page;
  document.querySelectorAll('.gnav nav a').forEach((a) => a.classList.toggle('active', a.dataset.nav === section));
  // Own routes only: a hash such as #/constructor/... must not reach Object.prototype.
  const fn = Object.hasOwn(routes, page) ? routes[page] : routes[''];
  let html;
  try { html = await fn(arg ? decodeURIComponent(arg) : arg); } catch (e) { html = sheet(`${title('Error')}<p class="error">${esc(e.message)}</p>`); }
  if (my !== renderSeq) return; // the user navigated on while this page was loading
  $view.innerHTML = html;
  scrollTo({ top: 0, behavior: 'instant' });
}
addEventListener('hashchange', render);
render();
