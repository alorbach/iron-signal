// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// The pages of the lobby and what leads from one to the next.
import { t, german, locale, errorText } from './i18n.js';
import { Api, Lobby, ServerError, cleanServer, engineArguments } from './protocol.js';
import { platform } from './platform.js';
import { h, icon, googleMark, button, field, choice, toggle, segments, say, sheet, ask, tell, monthBar, monthName } from './ui.js';
import { showMap } from './mapview.js';
import { titlePicture } from './title.js';
import { showSettings, settingsTab } from './settings.js';
import { LAST, createProgress } from './progress.js';
import { createSearch, chartTable, change } from './search.js';
import { findApp, installApp } from './update.js';
import { canRetry, dataText, startButton } from './waiting.js';
import { readLegal, legalLink, legalLinks } from './legal.js';
import { changelogLink } from './changelog.js';

const app = document.getElementById('app');
const HOUSE_COLORS = ['#e6bd45', '#5cb8e8', '#e04a3c', '#4fae4e', '#ee8a34', '#a9afb5', '#4a6fe0', '#a06a42'];
const store = platform.store;

const state = {
  server: store('server') || platform.defaultServer(),
  token: store('token'),
  api: null, config: null, lobby: null, me: null, online: 0,
  rooms: new Map(), match: null, tab: 'games', chat: [], unread: 0,
  wantedCode: null, // From an invite link.
  launched: store('launched'), // The match this device has already started the engine for.
};
let maps = [];
let missions = []; // Of the campaign: {id, de, en}
let page = null; // {name, element, update?}

const mapOf = id => maps.find(map => map.id === id) || { id, name: id, players: 8 };
const missionName = id => missions.find(mission => mission.id === id)?.[german ? 'de' : 'en'] || '';
const MODES = ['duel', 'teams', 'ffa'];
const isFor = (map, mode) => (map.modes || []).includes(mode);

// The maps in groups. groups: [key, text, map => whether it belongs, text of the map]; onpick also gets the chosen map.
function mapChoice(groups, id, onpick) {
  const grid = h('div.mapgrid', { role: 'group', 'aria-label': t.map });
  let group = groups.find(entry => entry[2](mapOf(id))) || groups[0];
  const mark = () => {
    for (const item of grid.children) {
      const chosen = item.dataset.map === id;
      item.classList.toggle('chosen', chosen);
      item.lastChild.setAttribute('aria-pressed', String(chosen));
    }
  };
  const pick = map => { id = map.id; mark(); onpick(map, group[0]); };
  const fill = () => {
    const list = maps.filter(group[2]);
    grid.replaceChildren(...list.map(map => h('div.maptile', { 'data-map': map.id },
      h('button.look', { type: 'button', 'aria-label': t.mapLook(map.name), onclick: () => showMap(list, map, group[3], pick) }, mapPicture(map.id), icon('zoom')),
      h('button.pick', { type: 'button', onclick: () => pick(map) }, h('b', {}, map.name), h('span.soft', {}, [group[3](map), t.lands[map.land]].filter(Boolean).join(', '))))));
    mark();
  };
  const bar = segments(t.map, groups.map(([key, text]) => [key, text]), group[0], key => {
    group = groups.find(entry => entry[0] === key);
    bar.select(key);
    fill();
  });
  fill();
  return h('div.mapchoice', {}, bar, grid);
}

const mapPicture = (id, alt = '') => h('img', { src: maps.some(map => map.id === id) ? `maps/${id}.jpg` : 'backdrop.svg', alt, loading: 'lazy' });
const failed = error => new Error(error instanceof ServerError ? errorText(error.code) : String(error.message || error));
const attempt = work => async (...values) => { try { return await work(...values); } catch (error) { throw failed(error); } };

function show(name, element, update) {
  page = { name, element, update };
  app.replaceChildren(element);
}

let noticeTimer = 0;
function notice(text, bad = true) {
  say(text);
  document.getElementById('notice')?.remove();
  const place = app.querySelector('.head');
  if (!place) return;
  place.after(h('div.banner' + (bad ? '.bad' : ''), { id: 'notice' }, text));
  clearTimeout(noticeTimer);
  noticeTimer = setTimeout(() => document.getElementById('notice')?.remove(), 6000);
}

const request = async (type, fields) => {
  try {
    return await state.lobby.send(type, fields);
  } catch (error) {
    notice(error.code === 'queue_wait' && error.details.until ? t.queueWait(Math.max(1, Math.ceil((error.details.until - Date.now() / 1000) / 60))) : errorText(error.code));
    return null;
  }
};

const search = createSearch({
  request, store,
  canSearch: () => state.lobby?.state === 'online' && platform.isReady() && (state.me?.locked_until || 0) * 1000 <= Date.now(),
  hint: dataText,
  changed: () => { if (page?.name === 'main') page.update(); },
});

/* Progress of the campaign */

const progress = createProgress(store, () => { if (['alone', 'main'].includes(page?.name)) page.update(); });

// Signed in, the account keeps it as well. Without a connection it waits on the device for the next occasion.
async function syncProgress() {
  progress.won(platform.takeWon());
  if (!state.token || !state.server) return;
  const token = state.token;
  try {
    await progress.sync(new Api(state.server, token));
  } catch (error) {
    if (error.code === 'unauthorized' && state.token === token && page.name !== 'playing') forget();
  }
}

/* First page */

// The browser offers the Android app, and the app itself a newer one (see README.md). It comes from where the files of
// this game lie, never from a server that the player has typed in.
let offer = null, appAsked = 0;
async function lookForApp() {
  if (/iPhone|iPad|iPod/.test(navigator.userAgent) || Date.now() - appAsked < 3600e3) return;
  appAsked = Date.now();
  const found = await findApp(platform.files(), platform.version());
  if (!found) {
    if (!navigator.onLine) appAsked = 0;
    return;
  }
  offer = found;
  if (page?.name === 'home') page.update();
}

function loadApp(event) {
  if (!platform.isApp) return; // The browser follows the link.
  event.preventDefault();
  const found = offer;
  const text = h('p.soft', {}, t.newAppText(found.megabytes));
  const bar = h('div.bar', { hidden: true }, h('i'));
  const phase = name => { bar.hidden = true; text.textContent = t.newAppPhases[name]; say(text.textContent); };
  const elsewhere = button(t.newAppBrowser, () => platform.openPage(found.url), '', { hidden: true });
  const run = async () => {
    elsewhere.hidden = true;
    try {
      await installApp(platform, found, part => {
        bar.hidden = false;
        bar.style.setProperty('--part', part);
        text.textContent = t.newAppLoading(Math.floor(part * 100));
      }, phase);
    } catch {
      elsewhere.hidden = false;
      text.textContent = t.newAppText(found.megabytes);
      bar.hidden = true;
      throw new Error(t.newAppFailed);
    }
  };
  sheet(t.newAppTitle, h('div.new-app', {}, text, bar, elsewhere), { small: true, action: { text: t.newAppGo, run }, onclose: () => platform.stopUpdate() });
}

function showHome() {
  const bar = h('div.bar', {}, h('i'));
  const text = h('span');
  const single = button(t.single, () => listsRead.then(showSingle));
  const options = button([icon('options'), t.options], showSettings);
  const again = button(t.retry, () => platform.retry());
  const load = h('div.load', { role: 'status' }, text, bar, again);
  const appText = h('span');
  const legal = h('div');
  legalRead.then(() => legal.replaceWith(legalLinks(changelogLink())));
  const link = h('a.get-app', { onclick: loadApp }, icon('download'), appText);
  const update = () => {
    link.hidden = !offer;
    if (offer) {
      link.href = offer.url;
      link.classList.toggle('newer', platform.isApp);
      appText.textContent = platform.isApp ? t.newApp : t.getApp(offer.megabytes);
    }
    bar.style.setProperty('--part', platform.progress());
    bar.hidden = Boolean(platform.failure()) || platform.isReady();
    again.hidden = !canRetry();
    options.disabled = !platform.isReady(); // The engine keeps them.
    text.textContent = dataText();
  };
  update();
  show('home', h('main.screen.home', {}, titlePicture(), h('h1', {}, 'IRON SIGNAL'),
    h('div.section', {}, h('div.notes', {}, h('p.rating', {}, h('b', {}, t.rating[0]), ' ', t.rating[1])), h('nav', {}, button(t.online, () => { state.alone = false; enter(); }, 'main'), single, options), load), legal, link), update);
}

/* Playing alone */

function playSingle(...list) {
  page.name = 'single';
  platform.play(list);
}

function showSingle() {
  const wish = { side: 'nordwacht', level: 1, map: maps[0]?.id, rivals: 1, credits: 5000, ...store('wish') };
  if (!maps.some(map => map.id === wish.map)) wish.map = maps[0]?.id;
  const starts = [];
  const start = (text, run, look = 'main') => {
    const element = startButton(text, () => { store('wish', wish); run(); }, look);
    starts.push(element);
    return element;
  };
  const levelField = () => {
    const group = segments(t.level, Object.entries(t.levels), wish.level, value => { wish.level = Number(value); group.select(value); });
    return h('div.field', {}, h('span', {}, t.level), group);
  };
  const engineSide = () => (wish.side === 'monolith' ? 'REGIME' : 'NORDWACHT');

  let refresh = () => {};
  const touchHint = () => (matchMedia('(any-pointer: coarse)').matches ? h('p.small.soft.hint', {}, t.touchHint) : '');

  const campaign = () => {
    const sides = h('div.sides', { role: 'group', 'aria-label': t.side }, Object.entries(t.sides).map(([key, name]) =>
      h('button.side-' + key, { type: 'button', 'data-side': key, onclick: () => { wish.side = key; picked = 0; choose(); refresh(); } }, h('b.cond', {}, name), h('span', {}, t.sideTexts[key]))));
    const choose = () => { for (const item of sides.children) item.setAttribute('aria-pressed', String(item.dataset.side === wish.side)); };
    // The next mission is chosen until somebody picks another one.
    const letter = () => (wish.side === 'monolith' ? 'u' : 'g');
    let picked = 0;
    const number = () => picked || progress.next(letter());
    const grid = h('div.missions', { role: 'group', 'aria-label': t.mission });
    const kept = h('p.small.soft', { role: 'status' });
    const signIn = button(t.saveSignIn, () => { state.alone = true; enter(); });
    const chosen = h('p.small.soft.chosen');
    let shown = '';
    refresh = () => {
      kept.textContent = t.progressState[progress.state];
      signIn.hidden = Boolean(state.token);
      chosen.textContent = t.missionNumber(number(), missionName(letter() + String(number()).padStart(2, '0')));
      const list = progress.list();
      const now = JSON.stringify([letter(), number(), list]);
      if (now === shown) return;
      shown = now;
      const focus = grid.contains(document.activeElement) && document.activeElement.dataset.mission;
      const open = progress.next(letter());
      grid.replaceChildren(...Array.from({ length: LAST }, (_, index) => {
        const id = letter() + String(index + 1).padStart(2, '0');
        const won = list[id];
        return h('button', { type: 'button', 'data-mission': id, disabled: index >= open, 'aria-pressed': String(index + 1 === number()), onclick: () => { picked = index + 1; refresh(); } },
          h('span.num.cond', {}, String(index + 1)), h('b', {}, index < open ? missionName(id) : t.missionLocked),
          index < open && h('span.small.soft', {}, won ? [icon('check'), t.missionWon(t.levels[won[0]], won[1])] : t.missionOpen));
      }));
      if (focus) grid.querySelector(`[data-mission="${focus}"]`)?.focus();
    };
    choose();
    // The first time the training comes before the first mission. It can be skipped on its first page.
    const isNew = () => !store('trained') && number() === 1 && !Object.keys(progress.list()).length;
    const train = () => { store('trained', true); playSingle(`-SINGLE:training:${engineSide()}:${wish.level}`); };
    const play = () => (isNew() ? train() : playSingle(`-SINGLE:campaign:${engineSide()}:${wish.level}:${number()}`));
    return [h('div.head', {}, h('div', {}, h('h2', {}, t.campaign), chosen), start(t.begin, play)),
      h('div.scroll', {}, sides, h('div.field', {}, h('span', {}, t.mission), grid), h('div.teach', {}, h('p.small.soft', {}, isNew() ? t.trainingFirst : t.trainingHint), start(t.training, train, '')),
        h('div.kept', {}, kept, signIn), levelField(), touchHint())];
  };
  const skirmish = () => {
    const rivals = h('div');
    const sizes = [...new Set(maps.map(map => map.players))].sort((a, b) => a - b);
    const grid = mapChoice(sizes.map(size => [String(size), t.mapSize(size), map => map.players === size, map => t.mapPlayers(map.players)]), wish.map, map => { wish.map = map.id; choose(); });
    const choose = () => {
      const most = mapOf(wish.map).players - 1;
      wish.rivals = Math.max(1, Math.min(wish.rivals, most));
      rivals.replaceChildren(field(t.ai, choice(Array.from({ length: most }, (_, index) => [index + 1, index + 1]), wish.rivals, value => { wish.rivals = Number(value); })));
    };
    choose();
    const side = segments(t.side, Object.entries(t.sides), wish.side, value => { wish.side = value; side.select(value); });
    return [h('div.head', {}, h('div', {}, h('h2', {}, t.skirmish)), start(t.begin, () => playSingle(`-SINGLE:skirmish:${wish.map}.INI:${engineSide()}:${wish.rivals}:${wish.credits}:${wish.level}`))),
      h('div.scroll', {}, grid, h('div.duo', {}, h('div.field', {}, h('span', {}, t.side), side), levelField(), rivals, field(t.credits, choice([2500, 5000, 7500, 10000].map(value => [value, value.toLocaleString(locale)]), wish.credits, value => { wish.credits = Number(value); }))), touchHint())];
  };
  const load = () => [h('div.head', {}, h('div', {}, h('h2', {}, t.loadGame)), start(t.open, () => playSingle('-SINGLE:load'))),
    h('div.scroll', {}, h('p.soft', {}, t.loadHint), h('div.starts', {}, start(t.classic, () => playSingle(), '')), h('p.small.soft', {}, t.classicHint))];

  const pages = [['games', 'campaign', t.campaign, campaign], ['stats', 'skirmish', t.skirmish, skirmish], ['load', 'load', t.loadGame, load]];
  const body = h('div.page');
  const bar = h('nav.tabs', { role: 'tablist' }, pages.map(([picture, name, text]) =>
    h('button', { type: 'button', role: 'tab', 'data-tab': name, onclick: () => pick(name) }, icon(picture), text)),
  settingsTab(), h('button.home-tab', { type: 'button', 'aria-label': t.menu, onclick: showHome }, icon('home'), t.menuShort));
  const status = h('p.small.soft.data-state', { role: 'status' });
  const update = () => {
    status.textContent = dataText();
    status.hidden = !status.textContent;
    status.classList.toggle('error', Boolean(platform.failure()));
    for (const element of starts) element.paint();
    refresh();
  };
  const pick = name => {
    for (const item of bar.querySelectorAll('[role=tab]')) item.setAttribute('aria-selected', String(item.dataset.tab === name));
    starts.length = 0;
    refresh = () => {};
    body.replaceChildren(...pages.find(entry => entry[1] === name)[3](), status);
    update();
  };
  show('alone', h('main.screen.main', {}, bar, body), update);
  pick('campaign');
  syncProgress();
}

/* Server and signing in */

const plate = (...content) => h('main.screen.center', {}, h('div.plate.card', {}, content));

function changeServer(after) {
  const input = h('input', { type: 'url', inputmode: 'url', autocapitalize: 'none', autocomplete: 'off', spellcheck: 'false', value: state.server || '', placeholder: 'https://' });
  sheet(t.server, [h('p.soft', {}, t.serverHint), field(t.server, input)], { small: true, action: { text: t.save, run: async () => {
    const server = cleanServer(input.value);
    if (!server) throw new Error(t.serverBad);
    if (server !== state.server) forget();
    state.server = server;
    store('server', server);
    after();
  } } });
}

function forget() {
  search.set(null);
  state.lobby?.close();
  Object.assign(state, { lobby: null, token: null, me: null, match: null, config: null });
  store('token', null);
  progress.detach();
}

function showProblem(text, again) {
  show('problem', plate(h('h2', {}, t.online), h('p', { role: 'alert' }, text),
    h('p.small.soft', {}, `${t.server}: ${state.server || t.serverUnset}`),
    h('div.actions', {}, button(t.back, showHome, 'plain'), button(t.serverChange, () => changeServer(enter)), button(t.retry, again, 'main'))));
}

function showWait(text, cancel) {
  show('wait', plate(h('p', { role: 'status' }, text), h('div.actions', {}, button(t.cancel, cancel, 'plain'))));
}

// The way into the lobby. Decides what is still missing.
async function enter() {
  if (!state.server) return showProblem(t.serverUnset, enter);
  showWait(t.connecting, showHome);
  state.api = new Api(state.server, state.token);
  try {
    state.config = await state.api.config();
  } catch (error) {
    if (page.name === 'wait') showProblem(errorText(error.code), enter);
    return;
  }
  if (page.name !== 'wait') return;
  if (!state.token) return showSignIn();
  connect();
}

function showSignIn(problem = '') {
  const providers = state.config?.providers || {};
  const error = h('p.error', { role: 'alert' }, problem);
  // Asked once per device. Only the server's answer to a new account depends on it, nothing about the age is stored there.
  const age = toggle(t.ofAge, t.ofAgeHint, Boolean(store('ofAge')), checked => { store('ofAge', checked || null); error.textContent = ''; });
  const google = h('button.google', { type: 'button', onclick: async () => {
    if (!age.input.checked) { error.textContent = errorText('age_required'); return age.input.focus(); }
    google.disabled = true;
    error.textContent = '';
    try {
      const login = await state.api.beginLogin('google', platform.returnAddress());
      store('login', { login: login.login, secret: login.secret, server: state.server, alone: state.alone, until: Date.now() + login.expires_in * 1000 });
      if (platform.isApp) showWait(t.signInWait, () => showSignIn());
      platform.openLogin(login.url);
    } catch (reason) {
      error.textContent = errorText(reason.code);
      google.disabled = false;
    }
  } }, googleMark(), t.google);

  const test = [];
  if (providers.dev) {
    const input = h('input', { type: 'text', autocapitalize: 'none', autocomplete: 'off', 'aria-label': t.devLabel, placeholder: t.devLabel });
    test.push(input, button(t.dev, async () => {
      try {
        const login = await state.api.beginLogin('dev');
        signedIn(await state.api.finishLogin(login.login, login.secret, { id_token: 'dev:' + input.value.trim() }));
      } catch (reason) { error.textContent = errorText(reason.code); }
    }));
  }
  const nothing = !providers.google && !providers.dev;
  show('signin', plate(h('h2', {}, t.signInTitle), h('p.soft', {}, nothing ? t.signInOff : state.alone ? t.signInKeep : t.signInText), error,
    providers.google && [age.element, google], test, legalLink('privacy'),
    h('div.actions', {}, button(t.back, showHome, 'plain'), button(t.serverChange, () => changeServer(enter), 'plain'))));
}

async function finishLogin(query) {
  const login = store('login');
  store('login', null);
  if (!login || login.login !== query.get('login') || login.until < Date.now()) {
    return enter(); // Not started here, or too long ago.
  }
  state.server = login.server;
  state.alone = login.alone;
  state.api = new Api(state.server);
  showWait(t.connecting, showHome);
  try {
    state.config = await state.api.config();
    if (query.has('error') || !query.has('code')) return showSignIn(errorText('login_failed'));
    signedIn(await state.api.finishLogin(login.login, login.secret, { code: query.get('code'), of_age: Boolean(store('ofAge')) }));
  } catch (error) {
    showSignIn(errorText(error.code));
  }
}

function signedIn(session) {
  state.token = session.token;
  store('token', session.token);
  state.api.token = session.token;
  state.me = session.me;
  // Whoever only wants to keep the campaign goes on there. The name for playing online can wait.
  if (state.alone) {
    state.alone = false;
    return showSingle();
  }
  syncProgress();
  connect();
}

function signedOut(problem) {
  forget();
  state.api = new Api(state.server);
  if (page.name === 'playing') return;
  enter().then(() => { if (problem && page.name === 'signin') page.element.querySelector('.error').textContent = problem; });
}

const nameInput = value => h('input', { type: 'text', value, minlength: 3, maxlength: 11, autocapitalize: 'words', autocomplete: 'nickname', spellcheck: 'false', enterkeyhint: 'done' });

async function rename(input) {
  const name = input.value.trim();
  if (!/^[A-Za-z0-9_-]{3,11}$/.test(name)) throw new Error(errorText('name_invalid'));
  try {
    state.me = (await state.api.rename(name)).me;
  } catch (error) {
    if (error.code === 'rate_limited' && state.me?.name) throw new Error(errorText('rename_limited'));
    throw failed(error);
  }
}

function showName() {
  const input = nameInput('');
  const error = h('p.error', { role: 'alert' });
  const take = h('button.btn.main', { type: 'submit' }, t.nameTake);
  show('name', h('main.screen.center', {}, h('form.plate.card', { novalidate: '', onsubmit: async event => {
    event.preventDefault();
    take.disabled = true;
    try {
      await rename(input);
      state.lobby?.close();
      connect();
    } catch (reason) {
      error.textContent = reason.message;
      take.disabled = false;
    }
  } }, h('h2', {}, t.nameTitle), h('p.soft', {}, t.nameText), field(t.nameField, input), error,
  h('div.actions', {}, button(t.signOut, () => signOut(false), 'plain'), take))));
  input.focus();
}

/* Connection */

function connect() {
  const lobby = state.lobby = new Lobby(state.server, state.token);
  const on = (type, listener) => lobby.addEventListener(type, event => { if (state.lobby === lobby) listener(event.detail); });

  on('hello', hello => {
    state.me = hello.me;
    state.online = hello.online;
    const before = state.match;
    state.match = hello.match;
    search.set(hello.queue);
    if (!state.me.name) return showName();
    lobby.send('list').then(answer => {
      state.rooms = new Map(answer.rooms.map(room => [room.match, room]));
      page.update?.();
    }, () => {});
    if (page.name === 'playing') return;
    if (hello.go) return begin(hello.go);
    if (!hello.match && state.launched) fetchVerdict();
    if (state.match) return showRoom();
    if (page.name === 'main' && !before) return page.update();
    showMain();
    if (before) notice(errorText('not_in_match'));
    if (state.wantedCode) {
      const code = state.wantedCode;
      state.wantedCode = null;
      store('code', null);
      join({ code });
    }
  });
  on('state', () => page.update?.());
  on('closed', reason => {
    if (reason === 'unauthorized') return signedOut(errorText('unauthorized'));
    if (reason === 'name_required') return showName();
    if (page.name !== 'playing') showProblem(errorText(reason), enter);
  });
  on('rooms', change => {
    for (const room of change.set || []) state.rooms.set(room.match, room);
    for (const id of change.del || []) state.rooms.delete(id);
    if (page.name === 'main') page.update();
  });
  on('match', ({ match }) => {
    if (state.match) {
      const names = list => list.map(member => member.name);
      const before = names(state.match.members), now = names(match.members);
      now.filter(name => !before.includes(name)).forEach(name => chatLine({ text: t.joined(name) }));
      before.filter(name => !now.includes(name)).forEach(name => chatLine({ text: t.left(name) }));
    }
    state.match = match;
    if (page.name === 'room') page.update();
  });
  on('chat', ({ slot, text }) => {
    const member = state.match?.members.find(one => one.slot === slot);
    if (member) chatLine({ name: member.name, color: member.color, text });
  });
  on('gone', ({ reason }) => {
    state.match = null;
    if (page.name !== 'room') return;
    showMain();
    notice(errorText(reason));
  });
  on('queue', ({ queue, reason }) => {
    search.set(queue);
    if (reason) notice(reason === 'missed' ? t.queueMissed : t.queueDeclined, reason === 'missed');
  });
  on('go', ({ go }) => begin(go));
  on('over', ({ match, verdict }) => scored(match, verdict));
  lobby.open();
}

// The match was scored while this page was not connected.
async function fetchVerdict() {
  const { match, slot } = state.launched, { lobby } = state;
  let entry;
  for (let round = 0; !entry && round < 20; round++) {
    if (round) await new Promise(done => setTimeout(done, 3000));
    if (state.launched?.match !== match || state.lobby !== lobby) return; // Has left the lobby. The next visit asks again.
    entry = (await state.api.matches().catch(() => null))?.matches.find(one => one.match === match);
  }
  if (!entry || state.launched?.match !== match || state.lobby !== lobby) return;
  scored(match, { state: entry.result === 'void' ? 'void' : 'final', reason: entry.reason, players: [{ slot, result: entry.result, ...(entry.rating && { rating: entry.rating, rating_change: entry.rating_change || 0 }) }] });
}

function scored(match, verdict) {
  const isLaunched = state.launched?.match === match, isRoom = state.match?.match === match;
  if (!isLaunched && !isRoom) return; // Known already, or this player has begun another match since he left that one.
  const { slot = null, side } = isLaunched ? state.launched : {};
  if (isRoom) state.match = null;
  if (isLaunched) {
    state.launched = null;
    store('launched', null);
  }
  store('outcome', { verdict, slot, side, engine: store('outcome')?.engine });
  if (!platform.isApp && ['playing', 'ended'].includes(page.name)) return; // Shown after the page has loaded again.
  if (page.name !== 'main' && !state.match) showMain(); // Whoever is in a new room stays there.
  showOutcome();
}

/* Main page */

function showMain() {
  const body = h('div.page');
  const tabs = [['games', t.games, gamesPage], state.config.charts && ['charts', t.charts, chartsPage], ['stats', t.stats, statsPage], ['account', t.account, accountPage]].filter(Boolean);
  let inside = null;
  const pick = name => {
    state.tab = name;
    for (const item of bar.querySelectorAll('[role=tab]')) item.setAttribute('aria-selected', String(item.dataset.tab === name));
    inside = tabs.find(tab => tab[0] === name)[2]();
    body.replaceChildren(...inside.elements);
    inside.update();
  };
  const bar = h('nav.tabs', { role: 'tablist' }, tabs.map(([name, text]) =>
    h('button', { type: 'button', role: 'tab', 'data-tab': name, onclick: () => pick(name) }, icon(name), text)),
  settingsTab(), h('button.home-tab', { type: 'button', 'aria-label': t.menu, onclick: async () => { if (search.active) await request('unqueue'); search.set(null); state.lobby?.close(); state.lobby = null; showHome(); } }, icon('home'), t.menuShort));
  show('main', h('main.screen.main', {}, bar, body), () => {
    bar.querySelector('[data-tab=games]').classList.toggle('busy', search.active);
    inside.update();
  });
  pick(state.tab);
  page.update();
}

const connectionText = () => (state.lobby?.state === 'online' ? t.playersOnline(state.online) : t.reconnecting);
const when = seconds => new Date(seconds * 1000).toLocaleString(locale, { dateStyle: 'medium', timeStyle: 'short' });

function gamesPage() {
  const online = h('p.small.soft');
  const create = button(t.create, () => editMatch(null), state.config.queue ? '' : 'main');
  const code = button(t.joinCode, askCode);
  const locked = h('div.banner');
  const list = h('ul.rows');
  const empty = h('div.empty', {}, h('h3', {}, t.empty), h('p.soft', {}, t.emptyHint));
  const scroll = h('div.scroll', {}, state.config.queue && search.element, list, empty);
  const update = () => {
    const isOnline = state.lobby?.state === 'online';
    online.textContent = connectionText();
    const isFree = isOnline && !search.active;
    create.disabled = code.disabled = !isFree;
    search.update();
    const until = state.me?.locked_until || 0;
    locked.hidden = until * 1000 <= Date.now();
    locked.textContent = t.lockedUntil(when(until));
    const rooms = [...state.rooms.values()].sort((a, b) => (b.fits && b.taken < b.slots) - (a.fits && a.taken < a.slots));
    const focus = document.activeElement?.dataset?.match;
    list.replaceChildren(...rooms.map(room => {
      const full = room.taken >= room.slots;
      return h('li', {}, h('button.row', { type: 'button', 'data-match': room.match, disabled: !isFree || full || room.fits === false, onclick: () => join({ match: room.match }) },
        mapPicture(room.map),
        h('div', {}, h('b', {}, room.title), h('p.small.soft', {}, `${mapOf(room.map).name}, ${t.host}: ${room.host}`)),
        h('div.end', {}, room.ranked && h('span.tag', {}, t.ranked), h('span.num', {}, `${room.taken}/${room.slots}`),
          h('b', {}, room.fits === false ? t.otherVersion : full ? t.full : t.join))));
    }));
    if (focus) list.querySelector(`[data-match="${CSS.escape(focus)}"]`)?.focus();
    list.hidden = !rooms.length;
    empty.hidden = rooms.length > 0;
  };
  return { elements: [h('div.head', {}, h('div', {}, h('h2', {}, t.games), online), code, create), locked, scroll], update };
}

async function join(target) {
  const answer = await request('join', target);
  if (answer) enterRoom(answer.match);
}

function enterRoom(match) {
  state.match = match;
  state.chat = [];
  state.unread = 0;
  showRoom();
}

function askCode() {
  const input = h('input', { type: 'text', maxlength: 14, autocapitalize: 'characters', autocomplete: 'off', spellcheck: 'false', enterkeyhint: 'go', placeholder: 'K7QXD-2M9VT' });
  sheet(t.codeTitle, field(t.codeField, input), { small: true, action: { text: t.join, run: attempt(async () => {
    const letters = input.value.toUpperCase().replace(/[^A-Z0-9]/g, '');
    if (letters.length !== 10) throw new ServerError('not_found');
    enterRoom((await state.lobby.send('join', { code: letters.slice(0, 5) + '-' + letters.slice(5) })).match);
  }) } });
  input.focus();
}

// Creates a match, or changes the one we host.
function editMatch(match) {
  const options = { credits: 5000, units: 0, tech: 10, ai: 0, speed: 3, crates: false, ...match?.options };
  const now = { map: match?.map || maps[0]?.id, slots: match?.slots || 2, public: match?.public ?? true, ranked: match?.ranked ?? false };
  const title = h('input', { type: 'text', maxlength: state.config.title_max || 32, value: match?.title || t.titleDefault(state.me.name), autocomplete: 'off' });
  const number = (name, values, text = value => value) => choice(values.map(value => [value, text(value)]), options[name], value => { options[name] = Number(value); update(); });
  const range = (from, to) => Array.from({ length: to - from + 1 }, (_, index) => from + index);

  const slots = h('div.segments', { role: 'group', 'aria-label': t.slots });
  // A new map offers all its places; the host can take some away again, for example for computers.
  const grid = mapChoice(MODES.map(mode => [mode, t.modes[mode], map => isFor(map, mode), map => (mode === 'teams' ? t.mapTeams(map.players / 2) : t.mapPlayers(map.players))]),
    now.map, map => { if (map.id !== now.map) now.slots = map.players; now.map = map.id; update(); });
  const ai = h('div');
  const isPublic = toggle(t.visible, t.visibleHint, now.public, value => { now.public = value; });
  const isRanked = toggle(t.ranked, t.rankedHint, now.ranked, value => { now.ranked = value; update(); });
  const crates = toggle(t.crates, null, options.crates, value => { options.crates = value; });
  const credits = [...new Set([2500, 5000, 7500, 10000, options.credits])].sort((a, b) => a - b);
  const speeds = [...new Set([5, 3, 1, options.speed])];
  const rules = h('div.pair', {}, field(t.credits, number('credits', credits, value => value.toLocaleString(locale))), field(t.units, number('units', range(0, 12))),
    field(t.tech, number('tech', range(1, 10))), field(t.speed, number('speed', speeds, value => t.speeds[value] || value)), ai);

  // Nobody loses his place when the number of places changes.
  const least = Math.max(2, ...(match?.members || []).map(member => member.slot));
  const update = () => {
    const most = Math.min(mapOf(now.map).players, state.config.max_players || 8);
    now.slots = Math.max(Math.min(now.slots, most), least);
    options.ai = Math.max(0, Math.min(options.ai, most - now.slots));
    slots.replaceChildren(...range(2, most).map(count => h('button', { type: 'button', 'aria-pressed': String(count === now.slots), disabled: count < least,
      onclick: () => { now.slots = count; update(); } }, String(count))));
    ai.replaceChildren(field(t.ai, choice(range(0, Math.max(0, Math.min(6, most - now.slots))).map(count => [count, count]), options.ai, value => { options.ai = Number(value); })));
    rules.hidden = crates.element.hidden = now.ranked;
    fixed.hidden = !now.ranked;
  };
  const fixed = h('p.soft', {}, t.rulesFixed);
  update();
  sheet(match ? t.changeTitle : t.createTitle, [field(t.title, title),
    h('div.field', {}, h('span', {}, t.map), grid), h('div.field', {}, h('span', {}, t.slots), slots),
    h('div', {}, isPublic.element, isRanked.element), h('h3', {}, t.rules), fixed, rules, crates.element],
  { action: { text: match ? t.apply : t.make, run: attempt(async () => {
    const fields = { title: title.value.trim() || t.titleDefault(state.me.name), ...now };
    if (!now.ranked) {
      const { credits, units, tech, ai, speed, crates } = options;
      fields.options = { credits, units, tech, ai, speed, crates };
    }
    const answer = await state.lobby.send(match ? 'change' : 'create', fields);
    if (!match) enterRoom(answer.match);
  }) } });
}

/* Room */

function chatLine(line) {
  state.chat.push(line);
  if (state.chat.length > 200) state.chat.shift();
  if (page.name === 'room') page.chat(line);
}

function showRoom() {
  const me = () => state.match.members.find(member => member.player === state.me.player);
  const isHost = () => state.match.host === me()?.slot;
  const set = fields => request('set', fields);

  const title = h('h2');
  const tags = h('p.small.soft');
  const change = button(t.change, () => editMatch(state.match));
  const players = h('ul.players');
  const side = segments(t.side, Object.entries(t.sides), '', value => set({ side: value }));
  const color = h('button.btn', { type: 'button', 'aria-label': t.color, onclick: pickColor }, h('span.swatch'), t.color);
  const team = choice([0, 1, 2, 3, 4].map(number => [number, number ? t.teamN(number) : t.noTeam]), 0, value => set({ team: Number(value) }), { 'aria-label': t.team });
  const partners = h('p.small.soft', {}, t.teamHint);
  const mine = h('div.mine', {}, side, color, team, partners);

  const picture = h('div');
  const facts = h('div');
  const code = h('span.code');
  const invite = h('div.invite', {}, h('div', {}, h('p.small.soft', {}, t.invite), code), button(
    platform.canShare() ? [icon('share'), t.share] : [icon('copy'), t.copy], async () => {
      const link = platform.inviteLink(state.match.code);
      if (platform.canShare()) return platform.share({ text: t.shareText(state.match.code), ...(link && { url: link }) });
      await platform.copy(link || state.match.code);
      notice(t.copied, false);
    }));
  const mapPane = h('div.pane.mapinfo', {}, picture, facts, invite);

  const log = h('div.log', { role: 'log' });
  const message = h('input', { type: 'text', maxlength: state.config.chat_max || 120, 'aria-label': t.chatField, placeholder: t.chatField, autocomplete: 'off', enterkeyhint: 'send' });
  const chatPane = h('div.pane.chat', { hidden: true }, log, h('form', { onsubmit: async event => {
    event.preventDefault();
    const text = message.value.trim();
    if (!text) return;
    message.value = '';
    if (!await request('chat', { text })) message.value = text;
  } }, message, h('button.btn', { type: 'submit', 'aria-label': t.send }, icon('send'))));
  const unread = h('span.dot', { hidden: true });
  let isChat = false;
  const panes = segments(t.chat, [['map', t.mapTab], ['chat', t.chat]], 'map', key => {
    isChat = key === 'chat';
    panes.select(key);
    mapPane.hidden = isChat;
    chatPane.hidden = !isChat;
    if (isChat) state.unread = 0;
    unread.hidden = state.unread === 0;
    log.scrollTop = log.scrollHeight;
  });
  panes.lastChild.append(unread);

  const hint = h('p.small.soft', { role: 'status' });
  const go = startButton('', async () => {
    go.disabled = true;
    if (isHost()) await request('start');
    else await set({ ready: !me().ready });
    update();
  });
  const leave = button(t.leave, async () => {
    await request('leave');
    state.match = null;
    showMain();
  }, 'bad');

  function pickColor() {
    const taken = state.match.members.filter(member => member !== me()).map(member => member.color);
    const dialog = sheet(t.color, h('div.colorgrid', {}, HOUSE_COLORS.map((value, index) =>
      h('button', { type: 'button', 'aria-pressed': String(me().color === index), disabled: taken.includes(index), '--house': value,
        onclick: async () => { dialog.close(); await set({ color: index }); } }, h('span.swatch'), t.colors[index]))), { small: true, dismiss: t.close });
  }

  function row(member) {
    const own = member.player === state.me.player;
    const isHostRow = member.slot === state.match.host;
    const details = [t.sides[member.side], member.team ? t.teamN(member.team) : null, isHostRow ? t.host : null].filter(Boolean).join(', ');
    const ready = member.ready || isHostRow;
    return h('li.player', { '--house': HOUSE_COLORS[member.color] },
      h('div', {}, h('b', {}, member.name), own && h('span.soft', {}, ` (${t.you})`), h('p.small.soft', {}, details)),
      h('span.state' + (member.here && ready ? '.yes' : ''), {}, member.here ? [icon(ready ? 'check' : 'wait'), ready ? t.isReady : t.isWaiting] : t.isAway),
      isHost() && !own && h('button.icon-btn', { type: 'button', 'aria-label': `${t.kick}: ${member.name}`,
        onclick: () => ask(t.kickAsk(member.name), t.kickHint, t.kick, attempt(() => state.lobby.send('kick', { slot: member.slot }))) }, icon('close')));
  }

  function update() {
    const match = state.match;
    const self = match && me();
    if (!self) return;
    const isOnline = state.lobby.state === 'online';
    title.textContent = match.title;
    tags.textContent = isOnline ? `${match.ranked ? t.ranked : t.casual}, ${match.members.length}/${match.slots}` : t.reconnecting;
    change.hidden = !isHost();
    side.select(self.side);
    color.style.setProperty('--house', HOUSE_COLORS[self.color]);
    team.value = String(self.team);
    team.hidden = partners.hidden = match.slots + match.options.ai < 3;
    const free = Math.max(0, match.slots - match.members.length);
    const members = [...match.members].sort((a, b) => a.slot - b.slot);
    players.replaceChildren(...members.flatMap(member => (member === self ? [row(member), h('li', {}, mine)] : [row(member)])),
      ...Array.from({ length: free }, () => h('li.player.free', {}, h('div', {}, t.freeSlot))),
      ...Array.from({ length: match.options.ai || 0 }, () => h('li.player.free', {}, h('div', {}, t.computer))));

    const map = mapOf(match.map);
    if (picture.dataset.map !== match.map) {
      picture.dataset.map = match.map;
      picture.replaceChildren(maps.includes(map) ? h('button.look', { type: 'button', 'aria-label': t.mapLook(map.name), onclick: () => showMap([map], map, one => t.mapPlayers(one.players)) },
        mapPicture(match.map), icon('zoom')) : mapPicture(match.map, map.name));
    }
    const o = match.options;
    facts.replaceChildren(h('h3', {}, map.name), ...[[t.credits, o.credits.toLocaleString(locale)], [t.units, o.units], [t.tech, o.tech], [t.speed, t.speeds[o.speed] || o.speed], [t.crates, o.crates ? t.on : t.off]]
      .map(([name, value]) => h('p.small', {}, h('span.soft', {}, name + ': '), String(value))));
    code.textContent = match.code;

    const others = members.filter(member => member !== self);
    const allReady = others.length > 0 && others.every(member => member.ready && member.here);
    go.paint(isHost() ? t.start : self.ready ? t.notReady : t.ready, !isOnline || (isHost() && !allReady));
    go.classList.toggle('main', isHost() || !self.ready);
    hint.textContent = dataText() || (isHost() ? (!others.length ? t.waitPlayers : allReady ? '' : t.waitReady) : self.ready ? t.waitHost : t.waitYou);
    leave.disabled = !isOnline;
  }

  const addChat = line => {
    log.append(h('p', {}, line.name ? [h('b', { '--house': HOUSE_COLORS[line.color] }, line.name + ': '), line.text] : h('span.soft', {}, line.text)));
    log.scrollTop = log.scrollHeight;
  };
  show('room', h('main.screen.room', {}, h('div.head', {}, h('div', {}, title, tags), button(icon('options'), showSettings, '', { 'aria-label': t.options }), change),
    h('div.body', {}, players, h('div.aside', {}, panes, mapPane, chatPane)),
    h('div.foot', {}, leave, hint, go)), update);
  state.chat.forEach(addChat);
  page.chat = line => {
    addChat(line);
    if (line.name && !isChat) {
      state.unread++;
      unread.textContent = state.unread;
      unread.hidden = false;
    }
  };
  update();
}

/* The match itself */

function begin(go) {
  if (page.name === 'playing') return;
  search.set(null);
  if (state.launched?.match === go.match) return showRunning();
  document.querySelectorAll('dialog').forEach(dialog => dialog.close());
  const hint = h('p.soft', { role: 'status' });
  const again = button(t.retry, () => platform.retry());
  const update = () => { hint.textContent = dataText() || t.launchingHint; again.hidden = !canRetry(); };
  show('launch', plate(h('h2', {}, t.launching), hint, again), update);
  update();
  const start = () => {
    if (page.name !== 'launch') return;
    page.name = 'playing';
    state.launched = { match: go.match, slot: go.slot, side: go.members?.find(member => member.slot === go.slot)?.side };
    store('launched', state.launched);
    store('outcome', null);
    platform.play(engineArguments(state.server, go));
  };
  if (platform.isReady()) setTimeout(start, 50); // Lets the page be drawn before the engine keeps the browser busy.
  else platform.on('ready', start);
}

function showRunning() {
  show('running', plate(h('h2', {}, t.running), h('p.soft', {}, t.runningHint),
    h('div.actions', {}, button(t.back, () => { state.lobby?.close(); state.lobby = null; showHome(); }, 'plain'))));
}

function ended(reason) {
  if (page.name === 'single') {
    if (platform.isApp) return showSingle();
    store('again', true); // The browser loads this page anew, and only then does it start with the choice of battles.
    return platform.afterMatch();
  }
  // In the app the page may have been started anew behind the game, or the server has already scored the match.
  if (platform.isApp ? !state.launched : page.name !== 'playing') return;
  store('outcome', { ...store('outcome'), engine: reason });
  page.name = 'ended';
  if (platform.isApp) return showAfterMatch();
  store('resume', true);
  platform.afterMatch();
}

function showAfterMatch() {
  store('resume', null);
  enter();
  if (store('outcome')) showOutcome();
}

function showOutcome() {
  const outcome = store('outcome');
  if (!outcome) return;
  document.querySelector('dialog.result')?.close();
  const verdict = outcome.verdict;
  const mine = verdict?.players?.find(player => player.slot === outcome.slot);
  let title = t.engineEnds[outcome.engine] || t.resultWait, kind = '';
  const lines = [];
  if (verdict) {
    title = verdict.state === 'disputed' ? t.disputed : t.results[verdict.state === 'void' ? 'void' : mine?.result] || t.results.void;
    if (verdict.state === 'final') kind = mine?.result || '';
    lines.push(t.reasons[verdict.reason]);
    if (mine?.rating) lines.push(t.strengthNow(mine.rating.toLocaleString(locale), change(mine.rating_change)));
    if (mine?.abort) lines.push(t.abortNote);
    if (mine?.lock_seconds) lines.push(t.lockedUntil(when(Date.now() / 1000 + mine.lock_seconds)));
    store('outcome', null);
  } else {
    lines.push(t.resultWait);
  }
  const picture = { won: 'win', lost: 'lose' }[kind];
  tell(title, 'result-' + (kind || 'none'), lines.filter(Boolean), picture && `${picture}-${outcome.side === 'monolith' ? 'schwarzwerk' : 'eisenwacht'}`);
}

/* Statistics */

function statsPage() {
  const body = h('div.scroll');
  const tiles = (data, rating) => {
    const minutes = Math.round((data?.seconds || 0) / 60);
    return h('div.tiles', {}, rating && h('div', {}, h('b.num.signal', {}, rating.value.toLocaleString(locale)), h('span.small.soft', {}, t.strength)),
      [[t.played, data?.played], [t.won, data?.won], [t.lost, data?.lost], [t.drawn, data?.draw], [t.aborted, data?.aborted]]
        .map(([text, value]) => h('div', {}, h('b.num', {}, String(value || 0)), h('span.small.soft', {}, text))),
      h('div', {}, h('b.num', {}, t.hours(Math.floor(minutes / 60), minutes % 60)), h('span.small.soft', {}, t.time)));
  };
  const monthRow = entry => h('li.between', {}, h('div', {}, h('b', {}, monthName(entry.month)), h('p.small.soft', {}, t.monthLine(entry.played, entry.won))),
    entry.rating > 0 && h('span.num', {}, `${entry.rating.toLocaleString(locale)} ${t.points}`));
  const matchRow = match => h('li.row', {}, mapPicture(match.map), h('div', {}, h('b.result-' + match.result, {}, t.results[match.result] || match.result),
    h('p.small.soft', {}, [mapOf(match.map).name, ...match.players.map(player => player.name || '…')].join(', '))),
  h('div.end', {}, match.rating > 0 && h('b.num', {}, change(match.rating_change || 0)), match.ranked && h('span.tag', {}, t.ranked), h('span.small.soft', {}, when(match.ended))));
  const show = loader(body, async month => {
    const [stats, recent, past] = await Promise.all([state.api.stats(month), state.api.matches(), state.config.charts ? state.api.months() : { months: [] }]);
    const isNow = month === new Date().toISOString().slice(0, 7);
    return [
      h('section.section', {}, h('h3', {}, t.ranked), tiles(stats.modes.ranked, isNow && stats.rating), isNow && stats.rating?.provisional && h('p.small.soft', {}, t.estimate)),
      h('section.section', {}, h('h3', {}, t.casual), tiles(stats.modes.casual)),
      past.months.length > 0 && h('section.section', {}, h('h3', {}, t.byMonth), h('ul.months', {}, past.months.map(monthRow))),
      h('section.section', {}, h('h3', {}, t.recent), recent.matches.length ? h('ul.rows', {}, recent.matches.map(matchRow)) : h('p.soft', {}, t.noMatches))];
  });
  const months = monthBar(show);
  months.show();
  return { elements: [h('div.head', {}, h('div', {}, h('h2', {}, t.stats)), months.element), body], update() {} };
}

function chartsPage() {
  const body = h('div.scroll');
  const months = monthBar(loader(body, async (month, isOver) => chartTable({ ...await state.api.chart(month), isOver })));
  months.show();
  return { elements: [h('div.head', {}, h('div', {}, h('h2', {}, t.charts)), months.element), body], update() {} };
}

// Fills a page with what the server says. Only the last request counts.
function loader(body, work) {
  let turn = 0;
  const load = async (...wish) => {
    const mine = ++turn;
    try {
      const content = await work(...wish);
      if (mine === turn) body.replaceChildren(...content.filter(Boolean));
    } catch (error) {
      if (mine !== turn) return;
      if (error.code === 'unauthorized') return signedOut(errorText('unauthorized'));
      body.replaceChildren(h('div.empty', {}, h('p', { role: 'alert' }, errorText(error.code)), button(t.retry, () => load(...wish))));
    }
  };
  return load;
}

/* Account */

async function signOut(all) {
  try { await state.api.logout(all); } catch { /* The session ends here in any case. */ }
  signedOut();
}

function accountPage() {
  const name = h('b.cond');
  const changeName = () => {
    const input = nameInput(state.me.name);
    sheet(t.rename, [field(t.nameField, input), h('p.soft', {}, t.renameHint)], { small: true, action: { text: t.save, run: async () => {
      await rename(input);
      page.update();
    } } });
  };
  const sides = h('p');
  const kept = h('p.small.soft', { role: 'status' });
  const body = h('div.scroll', {},
    h('section.section', {}, h('p.small.soft', {}, t.nameTitle), h('div.between', {}, h('h3', {}, name), button(t.rename, changeName))),
    h('section.section', {}, h('h3', {}, t.campaign), sides, kept),
    h('section.section', {}, h('h3', {}, t.privacy), h('p.soft', {}, t.privacyText)),
    h('section.section', {}, h('h3', {}, t.server), h('p.soft', {}, state.server)),
    h('div.starts', {}, button(t.signOut, () => signOut(false)), button(t.signOutAll, () => signOut(true)),
      button(t.remove, () => ask(t.removeAsk, t.removeHint, t.remove, attempt(async () => { await state.api.removeAccount(); progress.detach(true); signedOut(); })), 'bad')));
  return { elements: [h('div.head', {}, h('div', {}, h('h2', {}, t.account))), body], update: () => {
    name.textContent = state.me?.name || '';
    const count = letter => Object.keys(progress.list()).filter(id => id[0] === letter && missions.some(mission => mission.id === id)).length;
    sides.textContent = [t.missionsWon(t.sides.nordwacht, count('g'), LAST), t.missionsWon(t.sides.monolith, count('u'), LAST)].join(', ');
    kept.textContent = t.progressState[progress.state];
  } };
}

/* Start */

document.documentElement.lang = german ? 'de' : 'en';
document.getElementById('turn').textContent = t.turn;
for (const name of ['progress', 'ready']) platform.on(name, () => page?.update?.());
platform.on('failed', () => (['playing', 'single'].includes(page?.name) ? (page.name = 'failed', showHome()) : page?.update?.()));
platform.on('ended', ended);
platform.on('won', line => { progress.won(line); syncProgress(); });
platform.on('resumed', () => { syncProgress(); lookForApp(); });
platform.on('login', text => finishLogin(new URLSearchParams(text)));
document.addEventListener('visibilitychange', () => { if (!document.hidden) state.lobby?.wake(); });
window.addEventListener('online', () => { state.lobby?.wake(); syncProgress(); lookForApp(); });
window.addEventListener('beforeunload', event => { if (page?.name === 'playing' && !platform.isApp && state.launched) event.preventDefault(); });

const query = new URLSearchParams(location.search);
state.wantedCode = query.get('code') && !query.has('login') ? query.get('code').toUpperCase() : store('code');
const login = platform.takeLogin();
const again = store('again');
const isBack = again || login || store('resume'); // From a battle or from the sign-in. All others see the title picture at once.
store('code', null);
store('again', null);
const legalRead = readLegal();
const listsRead = Promise.all(['maps', 'missions'].map(name => fetch(`maps/${name}.json`).then(answer => answer.json()).catch(() => [])));
if (!query.has('arg') && !isBack) showHome();
lookForApp();
[maps, missions] = await listsRead;
if (state.wantedCode && !login) history.replaceState(null, '', location.pathname);
if (!query.has('arg')) {
  if (isBack) showHome();
  if (state.wantedCode) store('code', state.wantedCode); // Survives the way to the provider and back.
  if (login) finishLogin(login);
  else if (store('resume')) showAfterMatch();
  else if (!platform.isApp && again) showSingle();
  else if (state.wantedCode) enter();
}
platform.started();
if (page?.name !== 'alone') syncProgress();
