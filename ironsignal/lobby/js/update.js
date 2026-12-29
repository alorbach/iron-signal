// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// The Android app that lies beside the page, see web/app.py: the browser offers it, and an installed app
// notices when it is newer. Without a connection nothing happens.

const FILE = /^[\w.-]+\.apk$/;
const RELEASE = /^https:\/\/github\.com\/[\w.-]+\/[\w.-]+\/releases\/download\/[\w.-]+\/[\w.-]+\.apk$/;

// { code, size, megabytes, url } or null. "files" is the address of the folder with app/, "installed" the number of the running app or 0.
export async function findApp(files, installed, get = fetch) {
  if (!files) return null;
  try {
    const answer = await get(`${files}/app/version.json`, { cache: 'no-store', credentials: 'omit', signal: AbortSignal.timeout(8000) });
    if (!answer.ok) return null;
    const { code, size, file, url } = await answer.json();
    if (!Number.isInteger(code) || !(size > 0) || !(url === undefined ? FILE.test(file) : RELEASE.test(url)) || code <= installed) return null;
    return { code, size, megabytes: Math.round(size / 1e6), url: url || `${files}/app/${file}` };
  } catch {
    return null;
  }
}

let heard = null; // What the update under way wants to know.

// Lets the Android app replace itself by "found". part hears how much is there (0 to 1), phase hears 'permission' or 'installing'.
// Ends with true when the player has stopped it, and fails when it does not work. When it works, Android ends the app.
export function installApp(platform, found, part, phase) {
  return new Promise((done, fail) => {
    if (!heard) platform.on('update', state => heard(state));
    heard = state => {
      if (state === 'stopped') done(true);
      else if (state === 'failed') fail(new Error(state));
      else if (['permission', 'installing'].includes(state)) phase(state);
      else part(Number(state));
    };
    platform.update(found.url, found.size);
  });
}
