// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Small helpers to build the pages. Texts always go in as text, never as markup: names, titles and chat come from others.
import { t, locale } from './i18n.js';

export function h(tag, attributes = {}, ...children) {
  const [name, ...classes] = tag.split('.');
  const element = document.createElement(name || 'div');
  if (classes.length) element.className = classes.join(' ');
  for (const [key, value] of Object.entries(attributes)) {
    if (value === undefined || value === null) continue;
    if (key.startsWith('on')) element.addEventListener(key.slice(2), value);
    else if (key.startsWith('--')) element.style.setProperty(key, value);
    else if (['hidden', 'disabled', 'checked', 'value', 'required', 'htmlFor'].includes(key)) element[key] = value;
    else element.setAttribute(key, value);
  }
  element.append(...children.flat(3).filter(child => child !== null && child !== undefined && child !== false));
  return element;
}

const SVG = 'http://www.w3.org/2000/svg';
const ICONS = {
  games: 'M4 5h16v14H4zM4 10h16M9 10v9', stats: 'M5 20v-7M12 20V5M19 20v-10', account: 'M12 12a4 4 0 1 0 0-8 4 4 0 0 0 0 8zM4 21c1-4 4-6 8-6s7 2 8 6',
  home: 'M4 11l8-7 8 7v9h-5v-6H9v6H4z', back: 'M15 5l-7 7 7 7', next: 'M9 5l7 7-7 7', plus: 'M12 5v14M5 12h14', minus: 'M5 12h14', zoom: 'M10.5 17a6.5 6.5 0 1 0 0-13 6.5 6.5 0 0 0 0 13zM15.5 15.5L21 21M10.5 7.5v6M7.5 10.5h6', close: 'M6 6l12 12M18 6L6 18',
  charts: 'M8 4h8v5a4 4 0 0 1-8 0zM8 5H4v1a4 4 0 0 0 4 4M16 5h4v1a4 4 0 0 1-4 4M12 13v4M8 20h8M12 17c-2 0-3 1-3 3h6c0-2-1-3-3-3',
  options: 'M4 7h7M17 7h3M14 4a3 3 0 1 0 0 6 3 3 0 0 0 0-6zM4 17h3M13 17h7M10 14a3 3 0 1 0 0 6 3 3 0 0 0 0-6z',
  load: 'M4 5h11l5 5v9H4zM8 5v5h6V5M8 19v-5h8v5',
  download: 'M12 4v11M7 10l5 5 5-5M5 20h14', check: 'M5 13l5 5L19 7', send: 'M12 20V5M6 11l6-6 6 6', share: 'M12 15V3M8 7l4-4 4 4M6 11H5v10h14V11h-1', copy: 'M9 9h11v11H9zM5 15H4V4h11v1', wait: 'M12 7v5l3 3M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18z',
};

export function icon(name) {
  const svg = document.createElementNS(SVG, 'svg');
  svg.setAttribute('viewBox', '0 0 24 24');
  svg.setAttribute('class', 'icon');
  svg.setAttribute('aria-hidden', 'true');
  const path = document.createElementNS(SVG, 'path');
  path.setAttribute('d', ICONS[name]);
  svg.append(path);
  return svg;
}

export function googleMark() {
  const svg = document.createElementNS(SVG, 'svg');
  svg.setAttribute('viewBox', '0 0 48 48');
  svg.setAttribute('aria-hidden', 'true');
  for (const [color, d] of [
    ['#EA4335', 'M24 9.5c3.54 0 6.71 1.22 9.21 3.6l6.85-6.85C35.9 2.38 30.47 0 24 0 14.62 0 6.51 5.38 2.56 13.22l7.98 6.19C12.43 13.72 17.74 9.5 24 9.5z'],
    ['#4285F4', 'M46.98 24.55c0-1.57-.15-3.09-.38-4.55H24v9.02h12.94c-.58 2.96-2.26 5.48-4.78 7.18l7.73 6c4.51-4.18 7.09-10.36 7.09-17.65z'],
    ['#FBBC05', 'M10.53 28.59c-.48-1.45-.76-2.99-.76-4.59s.27-3.14.76-4.59l-7.98-6.19C.92 16.46 0 20.12 0 24c0 3.88.92 7.54 2.56 10.78l7.97-6.19z'],
    ['#34A853', 'M24 48c6.48 0 11.93-2.13 15.89-5.81l-7.73-6c-2.15 1.45-4.92 2.3-8.16 2.3-6.26 0-11.57-4.22-13.47-9.91l-7.98 6.19C6.51 42.62 14.62 48 24 48z'],
  ]) {
    const path = document.createElementNS(SVG, 'path');
    path.setAttribute('fill', color);
    path.setAttribute('d', d);
    svg.append(path);
  }
  return svg;
}

export const button = (text, onclick, kind = '', attributes = {}) => h('button.btn' + (kind && '.' + kind), { type: 'button', onclick, ...attributes }, text);

export const field = (label, input) => h('label.field', {}, h('span', {}, label), input);

export function choice(options, value, onchange, attributes = {}) {
  const list = h('select', { ...attributes, onchange: event => onchange?.(event.target.value) },
    options.map(([key, text]) => h('option', { value: String(key) }, text)));
  list.value = String(value);
  return list;
}

export function toggle(label, hint, checked, onchange) {
  const input = h('input', { type: 'checkbox', role: 'switch', checked, onchange: () => onchange?.(input.checked) });
  return { input, element: h('label.switch', {}, h('span', {}, label, hint && h('p.small.soft', {}, hint)), input) };
}

export function segments(label, options, value, onchange) {
  const group = h('div.segments', { role: 'group', 'aria-label': label }, options.map(([key, text]) =>
    h('button', { type: 'button', 'data-key': key, onclick: () => onchange(key) }, text)));
  group.select = chosen => {
    for (const item of group.children) item.setAttribute('aria-pressed', String(item.dataset.key === String(chosen)));
  };
  group.select(value);
  return group;
}

// Goes from month to month (UTC, like the server). onchange gets YYYY-MM and whether the month is over.
export function monthBar(onchange) {
  const now = () => new Date().toISOString().slice(0, 7);
  let month = now();
  const name = h('b');
  const move = step => {
    const [year, number] = month.split('-').map(Number);
    month = new Date(Date.UTC(year, number - 1 + step, 1)).toISOString().slice(0, 7);
    show();
  };
  const next = button(icon('next'), () => move(1), '', { 'aria-label': t.monthNext });
  const show = () => {
    name.textContent = monthName(month);
    next.disabled = month >= now();
    onchange(month, month < now());
  };
  return { element: h('div.monthbar', {}, button(icon('back'), () => move(-1), '', { 'aria-label': t.monthBack }), name, next), show };
}

export const monthName = month => new Date(month + '-15T00:00:00Z').toLocaleDateString(locale, { month: 'long', year: 'numeric', timeZone: 'UTC' });

export function say(text) {
  document.getElementById('live').textContent = text;
}

// A sheet with a title. action: {text, run} for the button on the right; run may be async and throw an Error with a text.
export function sheet(title, content, { action, small = false, dismiss = t.cancel, onclose } = {}) {
  const problem = h('p.error', { role: 'alert' });
  const run = action && h('button.btn.main', { type: 'submit' }, action.text);
  const form = h('form.sheet-body', { id: 'sheet-form', novalidate: '', onsubmit: async event => {
    event.preventDefault();
    if (!action || run.disabled) return;
    run.disabled = true;
    problem.textContent = '';
    try {
      await action.run();
      dialog.close();
    } catch (error) {
      problem.textContent = error.message;
      problem.scrollIntoView({ block: 'nearest' });
    } finally {
      run.disabled = false;
    }
  } }, problem, content);
  if (run) run.setAttribute('form', 'sheet-form');
  const dialog = h('dialog.plate' + (small ? '.small-sheet' : ''), { 'aria-label': title,
    onclose: () => { dialog.remove(); onclose?.(); },
    onclick: event => { if (event.target === dialog) dialog.close(); } },
  h('div.sheet-head', {}, button(dismiss, () => dialog.close(), 'plain'), h('h3', {}, title), run || h('span')), form);
  document.body.append(dialog);
  dialog.showModal();
  return dialog;
}

export function ask(title, hint, action, run) {
  const bad = button(action, async () => {
    bad.disabled = true;
    try { await run(); dialog.close(); } catch (error) { problem.textContent = error.message; bad.disabled = false; }
  }, 'bad');
  const problem = h('p.error', { role: 'alert' });
  const dialog = h('dialog.plate.small-sheet', { 'aria-label': title, onclose: () => dialog.remove() },
    h('div.sheet-body', {}, h('h3', {}, title), h('p.soft', {}, hint), problem, h('div.actions', {}, button(t.cancel, () => dialog.close(), '', { autofocus: '' }), bad)));
  document.body.append(dialog);
  dialog.showModal();
  return dialog;
}

// A short message in large letters, such as the result of a match.
export function tell(title, kind, lines, picture) {
  const dialog = h('dialog.plate.small-sheet.result', { 'aria-label': title, onclose: () => dialog.remove() },
    picture && h('img.art', { src: `art/${picture}.jpg`, alt: '' }),
    h('div.sheet-body.outcome', {}, h('h2.' + kind, {}, title), lines.map(line => h('p.soft', {}, line)), button(t.done, () => dialog.close(), 'main', { autofocus: '' })));
  document.body.append(dialog);
  dialog.showModal();
}
