// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Legal notice, privacy policy and licences, written by legal.py. They lie beside the page, in the app too, so that everybody can
// read them without an account and without a connection.
import { t, german } from './i18n.js';
import { h, sheet } from './ui.js';
import { platform } from './platform.js';

const address = name => `legal/${name}${german ? '' : '.en'}.html`;
let info = { pages: [] };

export const readLegal = () => fetch('legal/info.json').then(answer => (answer.ok ? answer.json() : info)).then(found => { info = found; }).catch(() => {});

async function show(name) {
  let text;
  try {
    const answer = await fetch(address(name));
    if (!answer.ok) throw new Error(answer.status);
    text = document.importNode(new DOMParser().parseFromString(await answer.text(), 'text/html').querySelector('article'), true);
  } catch {
    text = h('p', {}, t.legalFailed);
  }
  text.querySelector('h1')?.remove(); // The sheet has it as its title.
  text.className = 'legal-text';
  text.addEventListener('click', event => {
    const link = event.target.closest('a');
    const way = link?.getAttribute('href');
    if (way?.startsWith('#')) { // Further down in the same text. The address of the game stays as it is.
      event.preventDefault();
      text.querySelector(`#${CSS.escape(way.slice(1))}`)?.scrollIntoView();
    } else if (link && platform.isApp) { // The app shows no other pages, the browser of the device does.
      event.preventDefault();
      platform.openPage(link.href);
    }
  });
  sheet(t.legal[name], text, { dismiss: t.close });
}

// A link, so that it can also be opened on its own.
export const legalLink = name => info.pages.includes(name) && h('a', { href: address(name), onclick: event => { event.preventDefault(); show(name); } }, t.legal[name]);
export const legalLinks = (...more) => h('footer.legal', {}, more, Object.keys(t.legal).map(legalLink));
