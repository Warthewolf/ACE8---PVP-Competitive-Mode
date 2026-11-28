'use strict';
// A pilot leaving a match before its result (POST /api/matches/:id/leave, from their mod): the user, 2026-11-28:
// "make it so that the server closes a match if both players have left". That night a crashed lobby stayed live for
// 25 minutes and both games rejoined it on every start.
const test = require('node:test');
const assert = require('node:assert');
const { setup, log } = require('./helpers');

async function pair(env, names = ['Trigger', 'Mihaly']) {
  const a = await env.register(names[0]); const b = await env.register(names[1]);
  for (const p of [a, b]) {
    const s = await p.call('POST', '/api/integrity/report', env.cleanReport());
    await p.call('POST', '/api/queue/join', { integrityToken: s.integrityToken, region: 'eu' });
  }
  const sa = await a.call('GET', '/api/queue/status');
  const host = sa.match.role === 'host' ? a : b;
  const guest = host === a ? b : a;
  return { id: sa.match.id, host, guest };
}
const status = async (p, method, path, body) => {
  try { await p.call(method, path, body); return 200; } catch (e) { return e.status; }
};
const live = async (host, guest, id) => {
  await guest.call('POST', `/api/matches/${id}/link`, { steamId: '76561190000000202' });
  await host.call('POST', `/api/matches/${id}/link`, { steamId: '76561190000000101' });
};

test('leave: both pilots left a live match with no result: closed at once (void), both free to queue', async () => {
  const env = await setup();
  try {
    const { id, host, guest } = await pair(env);
    await live(host, guest, id);
    const g = await guest.call('POST', `/api/matches/${id}/leave`);
    assert.equal(g.state, 'live', 'one pilot left: the match stays for the other');
    const gs = await guest.call('GET', '/api/queue/status');
    assert.equal(gs.state, 'idle', 'the pilot who left is not handed the match again (no rejoin)');
    const hs = await host.call('GET', '/api/queue/status');
    assert.equal(hs.state, 'matched', 'the other still has it');
    assert.equal((await guest.call('POST', `/api/matches/${id}/leave`)).state, 'live', 'leaving twice changes nothing');
    const h = await host.call('POST', `/api/matches/${id}/leave`);
    assert.equal(h.state, 'void', 'both left: closed');
    assert.ok(h.flags.some((f) => f.code === 'both_left'));
    assert.equal((await host.call('GET', '/api/queue/status')).state, 'idle');
    // both can queue again (a new scan, as after any match)
    for (const p of [host, guest]) {
      const s = await p.call('POST', '/api/integrity/report', env.cleanReport());
      assert.equal(await status(p, 'POST', '/api/queue/join', { integrityToken: s.integrityToken, region: 'eu' }), 200);
    }
    const again = await host.call('GET', '/api/queue/status');
    assert.ok(again.state === 'queued' || (again.state === 'matched' && again.match.id !== id),
      'queued again (the matchmaker pairs these two again later), never the closed match: ' + JSON.stringify(again));
    assert.equal(await status(guest, 'POST', `/api/matches/${id}/report`, log()), 409, 'no result for a closed match');
  } finally { await env.close(); }
});

test('leave: a pending match (the link never up) both left: closed; a pilot outside the match cannot leave it', async () => {
  const env = await setup();
  try {
    const { id, host, guest } = await pair(env);
    const other = await env.register('Outsider');
    assert.equal(await status(other, 'POST', `/api/matches/${id}/leave`), 403);
    assert.equal(await status(host, 'POST', '/api/matches/m_nope/leave'), 404);
    await host.call('POST', `/api/matches/${id}/leave`);
    assert.equal((await guest.call('POST', `/api/matches/${id}/leave`)).state, 'void');
  } finally { await env.close(); }
});

test('leave: after a log is in, leaving changes nothing (the logs settle the match)', async () => {
  const env = await setup();
  try {
    const { id, host, guest } = await pair(env);
    await live(host, guest, id);
    await host.call('POST', `/api/matches/${id}/report`, log());
    const g = await guest.call('POST', `/api/matches/${id}/leave`);
    assert.equal(g.state, 'awaiting_reports');
    const h = await host.call('POST', `/api/matches/${id}/leave`);
    assert.equal(h.state, 'awaiting_reports', 'not closed: a result is coming in');
    assert.equal((await guest.call('GET', '/api/queue/status')).state, 'matched', 'a log in: the match is still each pilot\'s');
  } finally { await env.close(); }
});
