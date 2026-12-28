// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Connection to the online server: accounts over HTTP, the lobby over a WebSocket. No user interface in here.

import { DATA } from './version.js';

export const PROTOCOL = 1;
export const NET = 2; // IRON_NET_PROTOCOL of redalert/netsafe.h, tests/lobby_test.mjs compares them.

export class ServerError extends Error {
  constructor(code, details = {}) {
    super(code);
    this.code = code;
    this.details = details;
  }
}

// Accepts what people type. Plain http only for tests on the own machine.
export function cleanServer(text) {
  let address = text.trim();
  if (address && !/^[a-z]+:\/\//i.test(address)) address = 'https://' + address;
  let url;
  try { url = new URL(address); } catch { return null; }
  const local = ['localhost', '127.0.0.1', '10.0.2.2'].includes(url.hostname);
  if (url.protocol !== 'https:' && !(url.protocol === 'http:' && local)) return null;
  return url.origin;
}

export class Api {
  constructor(server, token = null) {
    this.server = server;
    this.token = token;
  }

  async call(method, path, body) {
    const headers = {};
    if (body) headers['Content-Type'] = 'application/json';
    if (this.token) headers.Authorization = 'Bearer ' + this.token;
    const stop = new AbortController();
    const timer = setTimeout(() => stop.abort(), 15000);
    let response, data = null;
    try {
      response = await fetch(this.server + path, { method, headers, body: body && JSON.stringify(body), signal: stop.signal, credentials: 'omit', cache: 'no-store' });
      if (response.status !== 204) data = await response.json().catch(() => null);
    } catch {
      throw new ServerError('network');
    } finally {
      clearTimeout(timer);
    }
    if (!response.ok) throw new ServerError(data?.error || (response.status === 401 ? 'unauthorized' : 'internal'), data || {});
    if (response.status !== 204 && data === null) throw new ServerError('network'); // Something else answers at this address.
    return data;
  }

  config() { return this.call('GET', '/v1/config'); }
  beginLogin(provider, back) { return this.call('POST', '/v1/auth/begin', back ? { provider, return: back } : { provider }); }
  finishLogin(login, secret, proof) { return this.call('POST', '/v1/auth/finish', { login, secret, ...proof }); }
  logout(all) { return this.call('POST', '/v1/auth/logout', { all }); }
  me() { return this.call('GET', '/v1/me'); }
  progress(missions) { return this.call('POST', '/v1/me/progress', { missions }); }
  rename(name) { return this.call('PATCH', '/v1/me', { name }); }
  removeAccount() { return this.call('DELETE', '/v1/me'); }
  stats(month) { return this.call('GET', '/v1/me/stats?month=' + month); }
  chart(month) { return this.call('GET', '/v1/charts?mode=ranked&month=' + month); }
  months() { return this.call('GET', '/v1/me/months'); }
  matches() { return this.call('GET', '/v1/me/matches?limit=20'); }
}

// Events: 'state' (offline, connecting, online), 'hello', 'closed' (final, with the reason) and every message by its t.
export class Lobby extends EventTarget {
  constructor(server, token) {
    super();
    this.url = server.replace(/^http/, 'ws') + '/v1/lobby';
    this.token = token;
    this.waiting = new Map();
    this.next = 1;
    this.tries = 0;
    this.state = 'offline';
    this.wanted = false;
  }

  emit(type, detail) { this.dispatchEvent(new CustomEvent(type, { detail })); }

  setState(state) {
    if (state !== this.state) {
      this.state = state;
      this.emit('state', state);
    }
  }

  open() {
    this.wanted = true;
    clearTimeout(this.timer);
    if (this.socket) return;
    this.setState('connecting');
    let socket;
    try { socket = new WebSocket(this.url); } catch { return this.finish('network'); }
    this.socket = socket;
    this.failure = null;
    const slow = setTimeout(() => socket.close(), 15000);
    socket.onopen = () => {
      this.send('hello', { protocol: PROTOCOL, token: this.token, net: NET, ...(DATA && { data: DATA }) }).then(hello => {
        clearTimeout(slow);
        this.tries = 0;
        this.setState('online');
        this.emit('hello', hello);
      }, error => {
        this.failure = error.code;
        socket.close();
      });
    };
    socket.onmessage = event => {
      let message;
      try { message = JSON.parse(event.data); } catch { return; }
      const request = this.waiting.get(message.re);
      if (request) {
        this.waiting.delete(message.re);
        clearTimeout(request.timer);
        if (message.t === 'error') request.reject(new ServerError(message.error, message));
        else request.resolve(message);
      } else if (message.t === 'error') {
        this.failure = message.error;
      } else if (message.t) {
        if (message.t === 'gone' && message.reason === 'replaced') this.failure = 'replaced';
        this.emit(message.t, message);
      }
    };
    socket.onclose = () => {
      clearTimeout(slow);
      if (this.socket !== socket) return;
      this.socket = null;
      for (const request of this.waiting.values()) {
        clearTimeout(request.timer);
        request.reject(new ServerError('network'));
      }
      this.waiting.clear();
      if (['unauthorized', 'replaced', 'version', 'name_required'].includes(this.failure)) return this.finish(this.failure);
      this.setState('offline');
      if (this.wanted) {
        // Soon at first, later up to 20 s, never all clients at the same moment.
        const delay = Math.min(20000, 500 * 2 ** this.tries++) * (0.5 + Math.random() / 2);
        this.timer = setTimeout(() => this.open(), delay);
      }
    };
  }

  // Try at once, for example when the page becomes visible again.
  wake() {
    if (this.wanted && !this.socket) this.open();
  }

  finish(reason) {
    this.wanted = false;
    this.setState('offline');
    this.emit('closed', reason);
  }

  close() {
    this.wanted = false;
    clearTimeout(this.timer);
    this.socket?.close();
  }

  send(type, fields = {}) {
    return new Promise((resolve, reject) => {
      if (this.socket?.readyState !== WebSocket.OPEN) return reject(new ServerError('network'));
      const id = this.next++;
      const timer = setTimeout(() => {
        this.waiting.delete(id);
        reject(new ServerError('network'));
      }, 10000);
      this.waiting.set(id, { resolve, reject, timer });
      this.socket.send(JSON.stringify({ t: type, id, ...fields }));
    });
  }
}

// What the engine is started with, see redalert/netauto.h. Only the ticket goes there, never the session.
export function engineArguments(server, go) {
  const me = go.members.find(member => member.slot === go.slot);
  const options = go.options;
  const list = [
    '-RELAY:' + server.replace(/^http/, 'ws') + go.play,
    '-ROOM:' + go.ticket,
    '-NETNAME:' + me.name,
    '-NETSIDE:' + (me.side === 'monolith' ? 'REGIME' : 'NORDWACHT'),
    '-NETCOLOR:' + me.color,
    '-NETTIMEOUT:' + go.connect_within,
    '-NETLOBBY',
    ...(go.ranked ? ['-RANKED'] : []),
  ];
  if (go.slot === go.host) {
    const rules = { credits: options.credits, units: options.units, tech: options.tech, speed: options.speed, bases: options.bases,
      ore: options.ore, crates: options.crates, shroud: options.shroud_regrow };
    list.push(`-NETHOST:${go.map}.INI:${go.members.length}:${options.ai}`, '-NETSEED:' + go.seed,
      '-NETRULES:' + Object.entries(rules).filter(([, value]) => value !== undefined).map(([name, value]) => `${name}=${Number(value)}`).join(','));
  } else {
    list.push('-NETJOIN');
  }
  const allies = go.members.filter(member => member !== me && me.team > 0 && member.team === me.team).map(member => member.name);
  if (allies.length) list.push('-NETALLY:' + allies.join(','));
  // The engine puts partners side by side. Everybody has to send the same list.
  const teams = go.members.filter(member => member.team > 0).sort((a, b) => a.slot - b.slot).map(member => `${member.team}:${member.name}`);
  if (teams.length) list.push('-NETTEAMS:' + teams.join(','));
  return list;
}
