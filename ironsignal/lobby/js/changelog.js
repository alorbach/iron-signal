// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Shows what changed from version to version. The list itself is js/changes.js.
import { t, german, locale } from './i18n.js';
import { h, sheet } from './ui.js';
import { platform } from './platform.js';
import { KINDS, released } from './changes.js';

const REPOSITORY = 'https://github.com/xcodez-games/iron-signal';
const day = date => new Date(date + 'T00:00:00Z').toLocaleDateString(locale, { dateStyle: 'long', timeZone: 'UTC' });

// The app shows no other pages, the browser of the device does.
const outside = (address, text) => h('a', { href: address, target: '_blank', rel: 'noopener noreferrer', onclick: event => {
  if (!platform.isApp) return;
  event.preventDefault();
  platform.openPage(address);
} }, text);

function show() {
  sheet(t.changelog, h('div.legal-text.changes', {},
    released().map(change => h('section', {},
      h('h2', {}, t.versionNumber(change.version), ' ', h('time.small.soft', { datetime: change.date }, day(change.date))),
      KINDS.filter(kind => change[kind]).map(kind => [h('h3.' + kind, {}, t.changeKinds[kind]),
        h('ul', {}, change[kind].map(line => h('li', {}, line[german ? 'de' : 'en'])))]))),
    h('p.small.soft', {}, t.changesOriginal, ' ', outside(`${REPOSITORY}/blob/main/RULE_CHANGES.md`, t.changesOriginalLink))), { dismiss: t.close });
}

export const changelogLink = () => h('a', { href: `${REPOSITORY}/releases`, onclick: event => { event.preventDefault(); show(); } }, t.changelog);
