// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// What the pages say while the browser still loads the game.
import { t } from './i18n.js';
import { platform } from './platform.js';
import { button } from './ui.js';

const percent = () => Math.floor(platform.progress() * 100);

export const canRetry = () => ['dataFailed', 'engineFailed'].includes(platform.failure());

// Why nothing can start yet, empty when it can.
export function dataText() {
  const failure = platform.failure();
  if (failure) return t[failure];
  if (platform.isReady()) return '';
  return platform.isStalled() ? t.dataStalled(percent()) : t.waitData(percent());
}

// A button that starts the game. Until that is possible it shows how far the download is, and after a failure it offers another try.
// Those beside the main one keep their name and only show the bar. Call paint(text, disabled) whenever the page changes.
export function startButton(text, run, look = 'main') {
  const element = button(text, () => (platform.isReady() ? run() : platform.retry()), look);
  const isMain = look === 'main';
  element.classList.add('start');
  element.paint = (now = text, disabled = false) => {
    const isLoading = !platform.isReady() && !platform.failure();
    const label = !isMain ? now : isLoading ? t.loadsButton(percent()) : canRetry() ? t.retry : now;
    if (element.textContent !== label) element.textContent = label;
    element.disabled = platform.isReady() ? disabled : !(isMain && canRetry());
    element.classList.toggle('loading', isLoading);
    element.style.setProperty('--part', platform.progress());
  };
  element.paint();
  return element;
}
