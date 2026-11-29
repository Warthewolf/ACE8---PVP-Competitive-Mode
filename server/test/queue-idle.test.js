'use strict';
// A queued pilot stays queued while their game keeps asking its status (the mod asks every second); a game gone quiet
// is taken out. 2026-11-29: a flat 10-minute limit dropped pilots who were still waiting, their games kept showing
// SEARCHING, and the site showed nobody in the queue.
const test = require('node:test');
const assert = require('node:assert');
const { setup, config } = require('./helpers');
const svc = require('../src/service');

async function queued(env, name) {
  const p = await env.register(name);
  const s = await p.call('POST', '/api/integrity/report', env.cleanReport());
  await p.call('POST', '/api/queue/join', { integrityToken: s.integrityToken, region: 'eu' });
  return { p, id: env.db.prepare('SELECT id FROM players WHERE name = ?').get(name).id };
}
const row = (env, id) => env.db.prepare('SELECT * FROM queue WHERE player_id = ?').get(id);

test('queue: a pilot whose game keeps asking stays queued past 10 minutes; their status keeps them there', async () => {
  const env = await setup();
  try {
    const { p, id } = await queued(env, 'Waiting');
    assert.ok(row(env, id).seen_at > 0, 'joining sets the check-in time');
    // 11 minutes in the queue, the game still asking (its last check-in just now)
    env.db.prepare('UPDATE queue SET joined_at = ?, seen_at = ? WHERE player_id = ?').run(Date.now() - 11 * 60000, Date.now() - 1000, id);
    svc.runMatchmaker(env.db);
    assert.ok(row(env, id), 'still queued after 11 minutes while the game checks in');
    // a status poll is the check-in
    env.db.prepare('UPDATE queue SET seen_at = ? WHERE player_id = ?').run(Date.now() - 60000, id);
    const s = await p.call('GET', '/api/queue/status');
    assert.equal(s.state, 'queued');
    assert.ok(Date.now() - row(env, id).seen_at < 5000, 'the status poll refreshed the check-in');
    assert.ok(s.waitingSec >= 11 * 60, 'the wait still counts from joining');
  } finally { await env.close(); }
});

test('queue: a game gone quiet for longer than queueIdleMs is taken out; the site counts only who is really queued', async () => {
  const env = await setup();
  try {
    assert.equal(config.matchmaking.queueIdleMs, 90 * 1000);
    const { p, id } = await queued(env, 'Gone');
    assert.equal(svc.stats(env.db).inQueue, 1);
    env.db.prepare('UPDATE queue SET joined_at = ?, seen_at = ? WHERE player_id = ?').run(Date.now() - 120000, Date.now() - 100000, id);
    svc.runMatchmaker(env.db);
    assert.equal(row(env, id), undefined, 'taken out after 100 s without a check-in');
    assert.equal(svc.stats(env.db).inQueue, 0);
    assert.equal((await p.call('GET', '/api/queue/status')).state, 'idle', 'its game (when it asks again) is told: idle');
  } finally { await env.close(); }
});
