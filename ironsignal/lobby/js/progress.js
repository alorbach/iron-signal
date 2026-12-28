// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Which missions of the campaign are won, on this device and in the account of the player. No user interface in here.
//
// A list looks like {g01: [1, 12]}: side and number, highest difficulty, shortest time in minutes. Lists are only ever
// merged, so devices may report in any order and as often as they like. The device keeps one list for each account that was
// signed in here, and "" for what was won before anybody signed in; the first account takes that over.

export const LAST = 14;

export function merge(one, other) {
  const all = { ...one };
  for (const [mission, [level, minutes]] of Object.entries(other)) {
    const known = all[mission];
    all[mission] = known ? [Math.max(known[0], level), Math.min(known[1], minutes)] : [level, minutes];
  }
  return all;
}

// The mission of a side ("g" or "u") that comes after the last one won. A loaded game may win a later mission first.
export function nextMission(list, side) {
  const won = Object.keys(list).filter(key => key[0] === side).map(key => Number(key.slice(1)));
  return Math.min(LAST, Math.max(0, ...won) + 1);
}

// "store" keeps a value under a name, see platform.js. "changed" is called whenever there is something new to show.
export function createProgress(store, changed = () => {}) {
  let memory = { owner: '', lists: {} }; // Where the browser keeps nothing.
  let state = 'local'; // Or 'waiting' for the server, 'saved' there, 'failed' to reach it.
  let running = null, again = false, turn = 0;
  // Another tab may have written in the meantime, so every change starts from what is stored.
  const read = () => store('progress') || memory;
  const write = book => { memory = book; store('progress', book); };
  const list = () => read().lists[read().owner] || {};
  const add = (owner, more) => {
    const book = read();
    write({ ...book, lists: { ...book.lists, [owner]: merge(book.lists[owner] || {}, more) } });
  };

  function attach(owner) {
    const book = read();
    if (book.owner === owner) return;
    const { '': guest = {}, ...lists } = book.lists;
    write({ owner, lists: { ...lists, [owner]: merge(lists[owner] || {}, guest) } });
  }

  async function exchange(api) {
    const { me } = await api.me();
    attach(me.player);
    const answer = await api.progress(list());
    add(answer.player, answer.missions);
  }

  return {
    get state() { return state; },
    list,
    next: side => nextMission(list(), side),

    // Lines of the engine: mission, difficulty, minutes; see Record_Victory in redalert/campaign.cpp.
    won(text) {
      for (const [, mission, level, minutes] of text.matchAll(/^([gu]\d\d) ([0-2]) (\d{1,5})$/gm)) {
        add(read().owner, { [mission]: [Number(level), Number(minutes)] });
      }
      changed();
    },

    // Brings device and account to the same state. One request at a time; whatever comes meanwhile goes with one more.
    async sync(api) {
      if (running) { again = true; return running; }
      state = 'waiting';
      const mine = ++turn;
      changed();
      running = (async () => {
        do {
          again = false;
          await exchange(api);
        } while (again);
      })();
      try {
        await running;
        if (mine === turn) state = 'saved';
      } catch (error) {
        if (mine === turn) state = 'failed';
        throw error;
      } finally {
        running = null;
        changed();
      }
    },

    // The account is signed out or gone. Its list stays on the device; without the account it belongs to the device again.
    detach(isRemoved = false) {
      state = 'local';
      turn++; // An answer that is still on its way says nothing about this any more.
      const { owner, lists } = read();
      if (isRemoved && owner) {
        const { [owner]: own = {}, ...others } = lists;
        write({ owner: '', lists: { ...others, '': own } });
      }
      changed();
    },
  };
}
