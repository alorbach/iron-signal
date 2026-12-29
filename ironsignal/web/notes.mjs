// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Prints the text of a release on GitHub, from the list that the game shows as well:  node notes.mjs <version>
// Fails when the list does not have the version or its day.
import { pathToFileURL } from 'node:url';
import { KINDS, released } from '../lobby/js/changes.js';

const TITLES = {
  en: { balance: 'Balance and rules', added: 'New', fixed: 'Fixed' },
  de: { balance: 'Balance und Regeln', added: 'Neu', fixed: 'Behoben' },
};

export function notes(version) {
  const change = released().find(entry => entry.version === version);
  if (!change) return null;
  const part = language => KINDS.filter(kind => change[kind])
    .map(kind => `### ${TITLES[language][kind]}\n\n${change[kind].map(line => `- ${line[language]}`).join('\n')}\n`).join('\n');
  return `${part('en')}\n<details><summary>Deutsch</summary>\n\n${part('de')}\n</details>\n`;
}

if (import.meta.url === pathToFileURL(process.argv[1] || '').href) {
  const text = notes(Number(process.argv[2]));
  if (!text) {
    console.error(`ironsignal/lobby/js/changes.js has no version ${process.argv[2]} with a date`);
    process.exit(1);
  }
  process.stdout.write(text);
}
