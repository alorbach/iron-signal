// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// The settings of the game, to be changed before a battle. They stand in redalert.ini of the engine (redalert/options.cpp),
// where the pause menu changes the same ones.
import { t } from './i18n.js';
import { platform } from './platform.js';
import { h, icon, segments, sheet } from './ui.js';

const SECTION = 'Options';
const MOST = 7; // MAX_SPEED_SETTING and MAX_SCROLL_SETTING. The file holds a delay: the lower, the faster.
const LOUDEST = 8;

// The section as an object. The engine does not mind capitals and small letters, so neither do the names here.
export function parse(text) {
  const values = {};
  let isInside = false;
  for (const line of text.split(/\r?\n/)) {
    const head = /^\s*\[(.*?)\]/.exec(line);
    if (head) isInside = head[1].toLowerCase() === SECTION.toLowerCase();
    const entry = isInside && /^\s*([^;=\s][^=]*?)\s*=\s*(.*?)\s*$/.exec(line);
    if (entry) values[entry[1].toLowerCase()] = entry[2];
  }
  return values;
}

// The text with other values in the section. Everything else stays as it is.
export function change(text, values) {
  const left = new Map(Object.entries(values).map(([name, value]) => [name.toLowerCase(), `${name}=${value}`]));
  const out = [];
  let isInside = false, end = -1;
  for (const line of text.split(/\r?\n/)) {
    const head = /^\s*\[(.*?)\]/.exec(line);
    if (head) isInside = head[1].toLowerCase() === SECTION.toLowerCase();
    const name = isInside && /^\s*([^;=\s][^=]*?)\s*=/.exec(line)?.[1].toLowerCase();
    if (name && left.has(name)) {
      out.push(left.get(name));
      left.delete(name);
    } else {
      out.push(line);
    }
    if (isInside && line.trim()) end = out.length;
  }
  if (left.size && end < 0) {
    while (out.length && !out.at(-1).trim()) out.pop();
    out.push('', `[${SECTION}]`);
    end = out.length;
  }
  out.splice(end, 0, ...left.values());
  return out.join('\n').replace(/\n*$/, '\n');
}

const whole = (text, other) => (Number.isFinite(parseInt(text, 10)) ? parseInt(text, 10) : other);
// "0.45", ".45" or "45%"
const loudness = (text, other) => {
  const value = parseFloat(text) / (/%$/.test(text || '') ? 100 : 1);
  return Math.round((Number.isFinite(value) ? Math.min(1, Math.max(0, value)) : other) * LOUDEST);
};

function slider(name, value, least, most, onchange) {
  const input = h('input', { type: 'range', min: least, max: most, step: 1, oninput: () => { paint(); onchange(Number(input.value)); } });
  const paint = () => input.style.setProperty('--part', (input.value - least) / (most - least));
  input.value = value; // After the limits.
  paint();
  return h('label.field', {}, h('span', {}, name), input);
}

let isOpening = false;
export async function showSettings() {
  if (isOpening) return;
  isOpening = true;
  let text;
  try {
    text = await platform.readSettings();
  } catch (error) {
    console.warn('Settings:', error);
    return;
  } finally {
    isOpening = false;
  }
  const now = parse(text);
  const changed = {};
  const fingers = matchMedia('(pointer: coarse)').matches;
  let detail = whole(now.detail, -1);
  if (detail < 0) detail = fingers ? 1 : 2; // As Scene3D_Used_Detail decides.
  const details = segments(t.detail, Object.entries(t.details), detail, value => { details.select(value); changed.Detail = value; });
  sheet(t.options, [
    h('div.field', {}, h('span', {}, t.detail), details, h('p.small.soft', {}, t.detailHint)),
    slider(t.music, loudness(now.scorevolume, .45), 0, LOUDEST, value => { changed.ScoreVolume = changed.MultiplayerMusicVolume = (value / LOUDEST).toFixed(3); }),
    slider(t.sounds, loudness(now.volume, .7), 0, LOUDEST, value => { changed.Volume = (value / LOUDEST).toFixed(3); }),
    slider(t.gameSpeed, MOST - whole(now.gamespeed, 3), 1, MOST, value => { changed.GameSpeed = MOST - value; }),
    slider(t.scrollSpeed, MOST - whole(now.scrollrate, 3), 1, MOST, value => { changed.ScrollRate = MOST - value; }),
  ], { small: true, dismiss: t.done, onclose: () => {
    if (Object.keys(changed).length) Promise.resolve(platform.writeSettings(change(text, changed))).catch(error => console.warn('Settings:', error));
  } });
}

export const settingsTab = () => h('button', { type: 'button', 'data-settings': '', onclick: showSettings }, icon('options'), t.options);
