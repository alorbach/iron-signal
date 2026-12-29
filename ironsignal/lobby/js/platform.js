// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// What differs between the browser and the Android app, which shows the same page in a WebView.
//
// In the browser the engine runs in this page (js/engine.js). In the app it is a screen of its own; the bridge
// "IronSignalApp" (LobbyActivity.java) starts it and reports back through window.ironSignalEvent(name, text).

import { SERVER } from './address.js';

const app = window.IronSignalApp;
const listeners = {};

function emit(name, value) {
  for (const listener of listeners[name] || []) listener(value);
}

window.ironSignalEvent = emit;

function store(name, value) {
  try {
    if (value === null) localStorage.removeItem(name);
    else if (value !== undefined) localStorage.setItem(name, JSON.stringify(value));
    else return JSON.parse(localStorage.getItem(name));
  } catch { /* Private mode or damaged: go on without. */ }
  return null;
}

const shared = {
  isApp: Boolean(app),
  store,
  // 'login' (query string), 'progress' (0 to 1), 'ready', 'failed' (text), 'ended' (reason), 'won' (line of the engine),
  // 'resumed', 'update' (0 to 1, or what Updater.java names)
  on(name, listener) { (listeners[name] ||= []).push(listener); },
};

const browser = {
  ...shared,
  version: () => 0, // The page is always the newest.
  // The online server. Without an address of its own (js/address.js) it is where the page comes from.
  defaultServer: () => SERVER || (location.protocol.startsWith('http') ? location.origin : ''),
  // Where music/, story/ and app/ lie.
  files: () => (location.protocol.startsWith('http') ? new URL('.', location.href).href.slice(0, -1) : ''),
  returnAddress: () => location.origin + location.pathname,
  openLogin(url) { location.assign(url); },
  // The provider leads back to this page with the result in the address.
  takeLogin() {
    const query = new URLSearchParams(location.search);
    if (!query.has('login')) return null;
    history.replaceState(null, '', location.pathname);
    return query;
  },
  takeWon: () => '', // Comes as an event.
  progress: () => window.IronSignalEngine.progress,
  isReady: () => window.IronSignalEngine.ready,
  isStalled: () => window.IronSignalEngine.stalled,
  failure: () => window.IronSignalEngine.failure, // The key of its text, or null.
  retry() { window.IronSignalEngine.retry(); },
  play(list) { window.IronSignalEngine.start(list); },
  started() {},
  readSettings: () => window.IronSignalEngine.readSettings(),
  writeSettings: text => window.IronSignalEngine.writeSettings(text),
  // The engine cannot start twice in one page.
  afterMatch() { location.reload(); },
  inviteLink: code => `${location.origin}${location.pathname}?code=${code}`,
  canShare: () => Boolean(navigator.share) && matchMedia('(pointer: coarse)').matches,
  share: text => navigator.share(text).catch(() => {}),
  async copy(text) { await navigator.clipboard.writeText(text); },
};

const android = {
  ...shared,
  version: () => app.version(), // versionCode of build.gradle
  openPage(url) { app.openPage(url); },
  update(url, size) { app.update(url, String(size)); },
  stopUpdate() { app.stopUpdate(); },
  defaultServer: () => app.defaultServer() || '',
  files: () => app.files(),
  returnAddress: () => 'ironsignal://auth',
  openLogin(url) { app.openLogin(url); },
  takeLogin: () => null, // Comes as an event.
  takeWon: () => app.takeWon(), // The engine is a program of its own there and leaves a file.
  progress: () => 1,
  isReady: () => true,
  isStalled: () => false,
  failure: () => null,
  retry() {},
  play(list) { app.play(JSON.stringify(list)); },
  started() { app.ready(); }, // From now on events may come.
  afterMatch() {},
  readSettings: async () => app.readSettings(),
  writeSettings: async text => app.writeSettings(text),
  inviteLink: () => null,
  canShare: () => true,
  async share({ text }) { app.share(text); },
  async copy(text) { app.copy(text); },
};

export const platform = app ? android : browser;
