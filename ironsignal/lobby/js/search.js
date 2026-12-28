// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// The search for an opponent: the plate on the page of the games and the sheet when somebody has been found.
import { t, locale } from './i18n.js';
import { h, button, segments, say } from './ui.js';
import { startButton } from './waiting.js';

const clock = seconds => `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, '0')}`;

// request(type, fields) asks the lobby and returns null when that failed. canSearch() and hint() say what is missing.
export function createSearch({ request, canSearch, hint, store, changed }) {
  let queue = null, received = 0; // What the server said last, and when.
  let dialog = null, tones = null;
  let side = store('queueSide') || 'any';
  const passed = () => Math.floor((performance.now() - received) / 1000);

  // Two short tones, because many look at something else while they wait. Sound may only be prepared in a click.
  function prepareTones() {
    try { tones ||= new AudioContext(); tones.resume().catch(() => {}); } catch { /* No sound then. */ }
  }
  function ring() {
    navigator.vibrate?.([200, 100, 200]);
    if (tones?.state !== 'running') return;
    [660, 880].forEach((frequency, index) => {
      const start = tones.currentTime + index * 0.18;
      const tone = tones.createOscillator(), volume = tones.createGain();
      tone.frequency.value = frequency;
      volume.gain.setValueAtTime(0.2, start);
      volume.gain.exponentialRampToValueAtTime(0.001, start + 0.35);
      tone.connect(volume).connect(tones.destination);
      tone.start(start);
      tone.stop(start + 0.35);
    });
  }

  /* The plate */

  const title = h('h3');
  const text = h('p.soft');
  const sides = segments(t.side, [['any', t.anySide], ...Object.entries(t.sides)], side, value => {
    side = value;
    store('queueSide', value);
    sides.select(value);
  });
  const go = startButton(t.search, async () => {
    go.disabled = true;
    prepareTones();
    const answer = await request('queue', { side });
    if (answer) set(answer.queue);
    update();
  });
  const stop = button(t.cancel, async () => {
    stop.disabled = true;
    if (await request('unqueue')) set(null);
    update();
  });
  const element = h('section.search', {}, h('div', {}, title, text), sides, go, stop);

  function update() {
    element.classList.toggle('active', Boolean(queue));
    sides.hidden = go.hidden = Boolean(queue);
    stop.hidden = !queue;
    stop.disabled = !canSearch();
    go.paint(t.search, !canSearch());
    if (!queue) {
      title.textContent = t.searchTitle;
      text.textContent = hint() || t.searchText;
      return;
    }
    title.textContent = t.searching(clock(queue.waited + passed()));
    text.textContent = [queue.players > 1 ? t.searchPlayers(queue.players) : t.searchAlone, queue.estimate && queue.players > 1 && t.searchEstimate(queue.estimate)]
      .filter(Boolean).join(' ');
  }

  /* Somebody has been found */

  const pageTitle = document.title;
  function showFound() {
    const count = h('b.count.num', { 'aria-hidden': 'true' });
    const status = h('p.soft', { role: 'status' }, t.foundText);
    const yes = button(t.accept, async () => {
      yes.disabled = no.disabled = true;
      if (await request('accept')) {
        yes.hidden = no.hidden = true;
        status.textContent = t.foundWait;
      } else yes.disabled = no.disabled = false;
    }, 'main', { autofocus: '' });
    const no = button(t.decline, async () => { if (await request('unqueue')) set(null); }, 'plain');
    dialog = h('dialog.plate.small-sheet.found', { 'aria-label': t.found, oncancel: event => event.preventDefault() },
      h('div.sheet-body.outcome', {}, h('h2', {}, t.found), count, status, h('div.actions', {}, no, yes)));
    dialog.tick = () => {
      const left = Math.max(0, queue.found.within - passed());
      count.textContent = left;
      document.title = document.hidden && left % 2 ? t.found : pageTitle;
    };
    dialog.accepted = () => { yes.hidden = no.hidden = true; status.textContent = t.foundWait; };
    document.body.append(dialog);
    dialog.showModal();
    say(t.found);
    ring();
  }

  function hideFound() {
    dialog?.remove();
    dialog = null;
    document.title = pageTitle;
  }

  function set(next) {
    const was = Boolean(queue);
    queue = next || null;
    received = performance.now();
    if (!queue?.found) hideFound();
    else {
      if (!dialog) showFound();
      if (queue.found.accepted) dialog.accepted();
      dialog.tick();
    }
    update();
    if (was !== Boolean(queue)) changed();
  }

  setInterval(() => {
    if (!queue) return;
    dialog?.tick();
    update();
  }, 1000);

  return { element, update, set, get active() { return Boolean(queue); } };
}

/* Charts */

const points = value => value.toLocaleString(locale);

// load(month) returns the chart of the server.
export function chartTable(chart) {
  const me = chart.me;
  const own = me.rank ? h('p.place', {}, h('b', {}, t.yourPlace(me.rank)), ` ${t.ofPlayers(chart.players)}, ${points(me.rating)} ${t.points}`)
    : h('p.place', {}, chart.isOver ? t.noPlace : t.placeNeeds(me.needed));
  if (!chart.entries.length) return [own, h('div.empty', {}, h('h3', {}, t.chartEmpty), h('p.soft', {}, t.chartRule(chart.min)))];
  return [own, h('table.chart', {}, h('thead', {}, h('tr', {}, h('th', { scope: 'col' }, t.rank), h('th', { scope: 'col' }, t.nameField),
    h('th.num', { scope: 'col' }, t.wins), h('th.num', { scope: 'col' }, t.losses), h('th.num', { scope: 'col' }, t.points))),
  h('tbody', {}, chart.entries.map(entry => h('tr' + (entry.rank === me.rank ? '.own' : ''), {}, h('td.num.rank', {}, String(entry.rank)),
    h('th', { scope: 'row' }, entry.name, entry.rank === me.rank && h('span.soft', {}, ` (${t.you})`)),
    h('td.num', {}, String(entry.won)), h('td.num', {}, String(entry.lost)), h('td.num', {}, h('b', {}, points(entry.rating))))))),
  h('p.small.soft.rule', {}, t.chartRule(chart.min))];
}

export const change = value => (value > 0 ? '+' : value < 0 ? '−' : '±') + Math.abs(value);
