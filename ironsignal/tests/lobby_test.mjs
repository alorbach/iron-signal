// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Checks of the lobby that need no browser and no server:  node --test ironsignal/tests/lobby_test.mjs
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import { tables, t } from '../lobby/js/i18n.js';
import { createProgress, nextMission } from '../lobby/js/progress.js';
import { findApp } from '../lobby/js/update.js';
import { NET, cleanServer, engineArguments } from '../lobby/js/protocol.js';

const root = new URL('../../', import.meta.url);
const read = name => readFileSync(new URL(name, root), 'latin1');

test('both languages have the same texts', () => {
  const keys = (table, path = '') => Object.entries(table).flatMap(([key, value]) =>
    (typeof value === 'object' && !Array.isArray(value) ? keys(value, path + key + '.') : [path + key]));
  assert.deepEqual(keys(tables.de).sort(), keys(tables.en).sort());
});

test('all texts the page uses exist', () => {
  for (const file of ['main', 'ui', 'search', 'settings', 'progress']) {
    for (const [, key] of read(`ironsignal/lobby/js/${file}.js`).matchAll(/\bt\.([a-zA-Z]+)/g)) assert.ok(key in t, key);
  }
});

test('the network version is the one of the engine', () => {
  assert.equal(NET, Number(/IRON_NET_PROTOCOL = (\d+)/.exec(read('redalert/netsafe.h'))[1]));
});

test('server addresses', () => {
  assert.equal(cleanServer(' spiel.example.org/lobby '), 'https://spiel.example.org');
  assert.equal(cleanServer('http://localhost:8765'), 'http://localhost:8765');
  for (const bad of ['', 'http://spiel.example.org', 'javascript:alert(1)', 'ftp://a.b']) assert.equal(cleanServer(bad), null);
});

const go = slot => ({ match: 'm_1', ticket: 'TICKET', play: '/v1/play', slot, host: 2, seed: 7, map: 'SCM02EA', connect_within: 90,
  options: { credits: 2500, tech: 7, units: 3, ai: 1, speed: 1, bases: true, ore: true, crates: false, shroud_regrow: false },
  members: [{ slot: 1, name: 'Anna', side: 'nordwacht', color: 4, team: 1 }, { slot: 2, name: 'Bo', side: 'monolith', color: 0, team: 2 },
    { slot: 3, name: 'Cem', side: 'nordwacht', color: 1, team: 1 }] });

test('ranked matches have fixed rules in the engine', () => {
  assert.ok(!engineArguments('https://a.b', go(1)).includes('-RANKED'));
  assert.ok(engineArguments('https://a.b', { ...go(1), ranked: true }).includes('-RANKED'));
});

test('the host sets the rules', () => {
  const list = engineArguments('https://a.b', go(2));
  assert.ok(list.includes('-NETHOST:SCM02EA.INI:3:1') && list.includes('-NETSEED:7') && list.includes('-NETSIDE:REGIME'));
  assert.ok(list.includes('-NETRULES:credits=2500,units=3,tech=7,speed=1,bases=1,ore=1,crates=0,shroud=0'));
  assert.ok(!list.some(item => item.startsWith('-NETALLY')) && !list.includes('-NETJOIN'));
});

test('a guest joins, with his team', () => {
  assert.deepEqual(engineArguments('https://a.b', go(1)), ['-RELAY:wss://a.b/v1/play', '-ROOM:TICKET', '-NETNAME:Anna', '-NETSIDE:NORDWACHT',
    '-NETCOLOR:4', '-NETTIMEOUT:90', '-NETLOBBY', '-NETJOIN', '-NETALLY:Cem', '-NETTEAMS:1:Anna,2:Bo,1:Cem']);
});

test('the engine knows all options', () => {
  const source = read('redalert/netauto.cpp') + read('redalert/init.cpp');
  for (const item of [...engineArguments('https://a.b', go(1)), ...engineArguments('https://a.b', go(2))]) assert.ok(source.includes(`"${item.split(':')[0]}`), item);
});

test('the settings change nothing else in the file of the engine', async () => {
  globalThis.window = globalThis;
  const { parse, change } = await import('../lobby/js/settings.js');
  const file = '[Video]\r\nWindowed=yes\r\n\r\n[Options]\r\nGameSpeed=3\r\nVolume=0.7\r\n\r\n[SDLHotkeys]\r\nVolume=9\r\n';
  const next = change(file, { Volume: '0.125', Detail: 1 });
  assert.equal(next, '[Video]\nWindowed=yes\n\n[Options]\nGameSpeed=3\nVolume=0.125\nDetail=1\n\n[SDLHotkeys]\nVolume=9\n');
  assert.deepEqual(parse(next), { gamespeed: '3', volume: '0.125', detail: '1' });
  assert.equal(change('[Intro]\nPlayIntro=no\n', { Detail: 0 }), '[Intro]\nPlayIntro=no\n\n[Options]\nDetail=0\n');
});

// A device with its own memory and a server that merges as the real one does.
const device = () => { const kept = {}; return (name, value) => (value === undefined ? kept[name] ?? null : void (kept[name] = structuredClone(value))); };
const account = (player, missions = {}) => ({ missions, isDown: false,
  async me() { if (this.isDown) throw new Error('network'); return { me: { player } }; },
  async progress(list) {
    for (const [id, [level, minutes]] of Object.entries(list)) {
      const known = missions[id] || [level, minutes];
      missions[id] = [Math.max(known[0], level), Math.min(known[1], minutes)];
    }
    return { player, missions: structuredClone(missions) };
  } });

test('the campaign goes on after the last mission that was won', () => {
  assert.equal(nextMission({}, 'g'), 1);
  assert.equal(nextMission({ g01: [1, 5], g04: [1, 5], u09: [0, 1] }, 'g'), 5);
  assert.equal(nextMission({ u14: [1, 5] }, 'u'), 14);
});

test('two devices share the progress of an account', async () => {
  const anna = account('p_anna');
  const phone = createProgress(device()), computer = createProgress(device());
  phone.won('g01 1 12\n');
  phone.won('g02 0 20\ng01 0 9\nnonsense\ng03 7 1\n');
  assert.deepEqual(phone.list(), { g01: [1, 9], g02: [0, 20] });
  await phone.sync(anna);
  assert.equal(phone.state, 'saved');
  await computer.sync(anna);
  assert.equal(computer.next('g'), 3);
  computer.won('g02 2 25');
  await computer.sync(anna);
  await phone.sync(anna);
  assert.deepEqual(phone.list(), { g01: [1, 9], g02: [2, 20] });
});

test('what is won without a connection is sent later', async () => {
  const anna = account('p_anna'), store = device();
  const phone = createProgress(store);
  await phone.sync(anna);
  anna.isDown = true;
  phone.won('u01 1 8');
  await assert.rejects(phone.sync(anna));
  assert.equal(phone.state, 'failed');
  anna.isDown = false;
  await createProgress(store).sync(anna); // The page was loaded again.
  assert.deepEqual(anna.missions, { u01: [1, 8] });
});

test('what is won while a request runs goes along', async () => {
  const anna = account('p_anna');
  const phone = createProgress(device());
  const first = phone.sync(anna);
  phone.won('g01 1 8');
  await Promise.all([first, phone.sync(anna)]);
  assert.deepEqual(anna.missions, { g01: [1, 8] });
});

test('accounts on one device do not mix', async () => {
  const anna = account('p_anna'), bo = account('p_bo', { u01: [0, 4] });
  const shared = createProgress(device());
  shared.won('g01 1 8');
  await shared.sync(anna);
  shared.detach();
  assert.equal(shared.next('g'), 2); // Still there after signing out.
  await shared.sync(bo);
  assert.deepEqual(shared.list(), { u01: [0, 4] });
  assert.deepEqual(bo.missions, { u01: [0, 4] });
  shared.detach(true); // The account was deleted, the device keeps the list.
  assert.deepEqual(shared.list(), { u01: [0, 4] });
  await shared.sync(anna);
  assert.deepEqual(shared.list(), { g01: [1, 8], u01: [0, 4] });
});

test('an installed app notices a newer one, and nothing else', async () => {
  const server = 'https://a.b', file = { code: 41, size: 95872978, file: 'iron-signal.apk' };
  const find = (installed, body, ok = true) => findApp(server, installed, async url => {
    assert.equal(url, 'https://a.b/app/version.json');
    return { ok, json: async () => (typeof body === 'string' ? JSON.parse(body) : body) };
  });
  assert.deepEqual(await find(40, file), { code: 41, megabytes: 96, url: 'https://a.b/app/iron-signal.apk' });
  assert.equal((await find(0, file)).code, 41); // The browser
  for (const installed of [41, 42]) assert.equal(await find(installed, file), null);
  for (const bad of [{ ...file, file: '../x.apk' }, { ...file, file: '//evil.example/x.apk' }, { ...file, code: '99' }, { ...file, size: 0 }, null, '<html>']) assert.equal(await find(1, bad), null);
  assert.equal(await find(1, file, false), null);
  const release = 'https://github.com/a/iron-signal/releases/download/v1/iron-signal.apk';
  assert.deepEqual(await find(40, { code: 41, size: 96e6, url: release }), { code: 41, megabytes: 96, url: release });
  for (const url of ['https://evil.example/x.apk', release + '?x', 'javascript:alert(1)', 'https://github.com/a/b/raw/main/x.apk', '', null, 1]) assert.equal(await find(1, { ...file, url }), null);
  assert.equal(await findApp(server, 1, async () => { throw new TypeError('offline'); }), null);
  assert.equal(await findApp('', 1, () => assert.fail('no server')), null);
});
