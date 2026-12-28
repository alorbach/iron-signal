// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// The Android app that lies beside the page, see web/app.py: the browser offers it, and an installed app
// notices when it is newer. Without a connection nothing happens.

const FILE = /^[\w.-]+\.apk$/;
const RELEASE = /^https:\/\/github\.com\/[\w.-]+\/[\w.-]+\/releases\/download\/[\w.-]+\/[\w.-]+\.apk$/;

// { code, megabytes, url } or null. "files" is the address of the folder with app/, "installed" the number of the running app or 0.
export async function findApp(files, installed, get = fetch) {
  if (!files) return null;
  try {
    const answer = await get(`${files}/app/version.json`, { cache: 'no-store', credentials: 'omit', signal: AbortSignal.timeout(8000) });
    if (!answer.ok) return null;
    const { code, size, file, url } = await answer.json();
    if (!Number.isInteger(code) || !(size > 0) || !(url === undefined ? FILE.test(file) : RELEASE.test(url)) || code <= installed) return null;
    return { code, megabytes: Math.round(size / 1e6), url: url || `${files}/app/${file}` };
  } catch {
    return null;
  }
}
