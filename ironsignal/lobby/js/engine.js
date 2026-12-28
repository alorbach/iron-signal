// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Loads the engine in the browser and starts it once. A classic script: vanillara.js expects the global "Module".
'use strict';

// The interface uses every pixel. The engine itself draws the land with fewer when a device cannot keep up. Browsers on the
// iPhone get little memory, two pixels per point have to do there.
const density = window.devicePixelRatio || 1;
Object.defineProperty(window, 'devicePixelRatio', { configurable: true, get: () => Math.min(density, /iPhone|iPad|iPod/.test(navigator.userAgent) || navigator.maxTouchPoints > 1 && /Macintosh/.test(navigator.userAgent) ? 2 : 3) });

// Options such as ?arg=-SKIRMISH:SCM01EA.INI:1 start a battle directly, for tests.
const directOptions = new URLSearchParams(location.search).getAll('arg');

// Phone, tablet or computer? What was used last on this page decides, until then what the browser says about the device.
// Computers with a touch screen can do both, and a phone may pretend to be a computer ("desktop site").
const coarse = matchMedia('(pointer: coarse)').matches || (navigator.maxTouchPoints > 0
  && (/Android|iPhone|iPad|iPod/.test(navigator.userAgent) || !matchMedia('(any-pointer: fine)').matches));
let lastPointer = '';
let lastPlace = '';
for (const kind of ['pointerdown', 'pointermove']) {
  addEventListener(kind, event => {
    // Phones report a mouse that nobody moved, for example when a page opens. A real one gets somewhere.
    const place = `${event.screenX} ${event.screenY}`;
    if (event.pointerType !== 'mouse' || !coarse || kind === 'pointerdown' || (lastPlace && lastPlace !== place)) lastPointer = event.pointerType;
    lastPlace = event.pointerType === 'mouse' ? place : '';
  }, { capture: true, passive: true });
}
addEventListener('touchstart', () => { lastPointer = 'touch'; }, { capture: true, passive: true });

const USER_FOLDER = '/user'; // UserPath in ironsignal/web/build.sh

window.IronSignalEngine = {
  progress: 0,
  ready: false,
  running: false,
  get forFingers() { return lastPointer === 'touch' || (lastPointer !== 'mouse' && coarse); },
  // Browsers follow a touch with mouse events of their own; those are not meant.
  get mouseIsReal() { return lastPointer === 'mouse' || (lastPointer !== 'touch' && !coarse); },
  readSettings,
  writeSettings,
  get canFillScreen() { return Boolean(document.fullscreenEnabled); },
  // Without the bars of the browser. Also gives the screen back. Browsers only allow it right after a click or a touch.
  async fillScreen(only = false) {
    if (!this.canFillScreen) return;
    if (document.fullscreenElement) {
      if (!only) await document.exitFullscreen();
      return;
    }
    await document.documentElement.requestFullscreen({ navigationUI: 'hide' });
    // Escape opens the menu of the game, holding it leaves the full screen. Phones stay in landscape.
    navigator.keyboard?.lock?.(['Escape']).catch(() => {});
    if (coarse) screen.orientation?.lock?.('landscape').catch(() => {});
  },
  start(list) {
    if (this.running || !this.ready) return;
    this.running = true;
    document.body.classList.add('playing');
    Module.canvas.focus();
    // On a phone the bars of the browser take a good part of the picture. If a match starts by itself, the next touch does it.
    if (this.forFingers && this.canFillScreen) {
      this.fillScreen(true).catch(() => {
        const again = () => this.fillScreen(true).then(() => removeEventListener('touchend', again), () => {});
        addEventListener('touchend', again, { passive: true });
      });
    }
    openUserFolder().then(() => {
      // The painting of the first page has to be there before the page. On a bad line the game starts without it.
      const [, kind, side, number = '1'] = /^-SINGLE:(campaign|training):(REGIME|NORDWACHT)(?::\d:(\d+))?/.exec(list[0] || '') || [];
      const first = kind === 'campaign' ? [(side === 'REGIME' ? 'u' : 'g') + number.padStart(2, '0')] : kind || list[0] === '-SINGLE:load' || !list.length ? ['home'] : [];
      Promise.race([Promise.all(first.map(loadPainting)), new Promise(done => setTimeout(done, 4000))]).then(() => {
        callMain(list);
        const isLoaded = list[0] === '-SINGLE:load' || !list.length; // Either side can come.
        loadPaintings(side ? (side === 'REGIME' ? 'u' : 'g') : '', Number(number)).then(() => isLoaded && loadPaintings('gu'));
      });
    });
  },
};

// Browsers only let sound start inside of a finished touch, click or key press. Emscripten tries it once, when a finger goes
// down, which is too early on phones. iOS also stops the sound after a call.
const contexts = [];
const NativeContext = window.AudioContext || window.webkitAudioContext;
if (NativeContext) {
  window.AudioContext = class extends NativeContext {
    constructor(...options) { super(...options); contexts.push(this); }
  };
  const wake = () => {
    if (document.hidden) return;
    for (const context of contexts) if (context.state !== 'running' && context.state !== 'closed') context.resume().catch(() => {});
  };
  for (const kind of ['touchend', 'pointerup', 'click', 'keydown']) addEventListener(kind, wake, { capture: true, passive: true });
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) wake();
    else for (const context of contexts) if (context.state === 'running') context.suspend().catch(() => {});
  });
}

// Saved games and settings live in the browser's database.
let userFolder = null;
function openUserFolder() {
  return userFolder ||= new Promise(done => {
    FS.mkdirTree(USER_FOLDER);
    FS.mount(IDBFS, { autoPersist: true }, USER_FOLDER);
    FS.syncfs(true, error => {
      if (error) console.log('No saved games: ' + error);
      done();
    });
  });
}

// The lobby changes the settings of the engine before it starts, see settings.js.
const settingsFile = () => USER_FOLDER + '/redalert.ini';
async function readSettings() {
  if (!window.IronSignalEngine.ready) throw new Error('not loaded yet');
  await openUserFolder();
  return FS.readFile(FS.analyzePath(settingsFile()).exists ? settingsFile() : '/redalert.ini', { encoding: 'utf8' });
}
async function writeSettings(text) {
  await openUserFolder();
  FS.writeFile(settingsFile(), text);
  await new Promise((done, failed) => FS.syncfs(false, error => (error ? failed(error) : done())));
}

const paintings = new Set();
async function loadPainting(name) {
  if (paintings.has(name)) return;
  paintings.add(name);
  try {
    const answer = await fetch(`paintings/${name}.jpg`);
    if (answer.ok) Module.FS.writeFile(`/art-${name}.jpg`, new Uint8Array(await answer.arrayBuffer()));
  } catch (error) { console.warn('Painting:', name, error); }
}

// Those of the results and of the campaign, "g" and "u" for the two sides, beginning with the mission that is played.
async function loadPaintings(letters, from = 1) {
  const missions = [...letters].flatMap(letter => Array.from({ length: 14 }, (_, index) => letter + String(index + 1).padStart(2, '0')));
  const results = ['win-g', 'win-u', 'lose-g', 'lose-u', 'sonr', 'atom', 'warp', 'pbmb', 'pinf', 'cam', 'infx', 'gpss'];
  const last = letters ? ['choice', 'end-g', 'end-u', 'end2-u'] : [];
  for (const name of [...missions.slice(from - 1, from + 2), ...results, ...missions, ...last]) await loadPainting(name);
}

// Music and the texts of the campaign come when the game asks for them, see redalert/later.cpp: every piece when it is played
// for the first time. Only the last ones stay in the memory, the browser keeps the others in its cache.
const COMING = 0, HERE = 1, NONE = 2;
const later = new Map();
const kept = [];

function fetchLater(path) {
  const known = later.get(path);
  if (known && !(known.state === NONE && Date.now() > known.until)) return known.state;
  const entry = { state: COMING, until: 0 };
  later.set(path, entry);
  (async () => {
    try {
      const answer = await fetch(path, { signal: AbortSignal.timeout?.(60000) });
      if (!answer.ok) throw new Error(answer.status);
      const file = '/' + path.split('/').pop();
      FS.writeFile(file, new Uint8Array(await answer.arrayBuffer()));
      entry.state = HERE;
      kept.push({ path, file });
      while (kept.length > 8) { // What plays right now stays readable, even without its name.
        const old = kept.shift();
        later.delete(old.path);
        FS.unlink(old.file);
      }
    } catch (error) {
      console.warn('Later:', path, error);
      Object.assign(entry, { state: NONE, until: Date.now() + 60000 });
    }
  })();
  return COMING;
}

// The voices are a third of the whole game, so nobody waits for them. Speak_AI takes them up as soon as they are here.
async function loadVoices() {
  try {
    const answer = await fetch('music/voices.mix');
    if (!answer.ok) throw new Error(answer.status);
    Module.FS.writeFile('/voices.mix', new Uint8Array(await answer.arrayBuffer()));
    Module.ironSignalVoices = 1;
  } catch (error) { console.warn('Voices:', error); }
}

function report(name, value) {
  if (window.ironSignalEvent) window.ironSignalEvent(name, value);
}

function engineFailed(kind) {
  window.IronSignalEngine.failure = kind;
  window.IronSignalEngine.ready = false;
  document.body.classList.remove('playing');
  report('failed', kind);
}

var Module = {
  canvas: document.getElementById('canvas'),
  arguments: directOptions,
  noInitialRun: true,
  fetchLater,
  setStatus(text) {
    const m = /\((\d+(?:\.\d+)?)\/(\d+)\)/.exec(text);
    if (m) report('progress', window.IronSignalEngine.progress = m[1] / m[2]);
  },
  onRuntimeInitialized() {
    window.IronSignalEngine.progress = 1;
    window.IronSignalEngine.ready = true;
    report('ready');
    loadVoices();
    if (directOptions.length) window.IronSignalEngine.start(directOptions);
  },
  onAbort() { engineFailed('engineFailed'); },
  // See Record_Victory in redalert/campaign.cpp.
  onMissionWon(line) { report('won', line); },
  // A match of the lobby is over, see Net_Auto_Finish.
  onMatchEnd(reason) { FS.syncfs(false, () => report('ended', reason)); },
};

if (!window.IronSignalApp) {
  if (!document.createElement('canvas').getContext('webgl2')) {
    engineFailed('noWebgl');
  } else {
    const script = document.createElement('script');
    script.src = 'vanillara.js';
    script.onerror = () => engineFailed('dataFailed');
    document.body.append(script);
  }
  document.addEventListener('gesturestart', event => event.preventDefault());
  document.addEventListener('contextmenu', event => { if (event.target === Module.canvas) event.preventDefault(); });
}
