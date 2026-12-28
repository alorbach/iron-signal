// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// A map from close up: fingers, mouse wheel, buttons and keys zoom, dragging moves the picture.
import { t } from './i18n.js';
import { h, icon, button, say } from './ui.js';

const CLOSEST = 6;

// The picture of a map in a frame that can be zoomed.
function zoomFrame() {
  const image = h('img', { alt: '', draggable: 'false' });
  const frame = h('div.zoom', {}, image);
  const fingers = new Map();
  let scale = 1, x = 0, y = 0; // The middle of the picture, seen from the middle of the frame.
  let moved = false, tapped = null;

  const lay = () => {
    const { clientWidth: width, clientHeight: height } = frame;
    const side = Math.min(width, height) * scale;
    const limit = (value, space) => Math.max(-Math.max(0, (side - space) / 2), Math.min(Math.max(0, (side - space) / 2), value));
    x = limit(x, width);
    y = limit(y, height);
    image.style.width = image.style.height = `${side}px`; // Sharper than a scaled layer.
    image.style.transform = `translate(calc(${x}px - 50%), calc(${y}px - 50%))`;
    frame.classList.toggle('near', scale > 1);
  };
  // The point (px, py) of the picture stays where it is.
  const zoom = (factor, px = 0, py = 0) => {
    const next = Math.max(1, Math.min(CLOSEST, scale * factor));
    x = px - (px - x) * next / scale;
    y = py - (py - y) * next / scale;
    scale = next;
    lay();
  };
  const place = event => {
    const box = frame.getBoundingClientRect();
    return { x: event.clientX - box.left - box.width / 2, y: event.clientY - box.top - box.height / 2 };
  };
  const spread = () => {
    const [a, b] = [...fingers.values()];
    return { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, wide: Math.max(1, Math.hypot(a.x - b.x, a.y - b.y)) };
  };

  frame.addEventListener('pointerdown', event => {
    if (event.button > 0 || fingers.size === 2) return;
    if (!fingers.size) moved = false;
    frame.setPointerCapture(event.pointerId);
    fingers.set(event.pointerId, place(event));
    if (fingers.size === 2) moved = true;
  });
  frame.addEventListener('pointermove', event => {
    const before = fingers.get(event.pointerId);
    if (!before) return;
    const now = place(event);
    if (fingers.size === 2) {
      const old = spread();
      fingers.set(event.pointerId, now);
      const current = spread();
      x += current.x - old.x;
      y += current.y - old.y;
      zoom(current.wide / old.wide, current.x, current.y);
      return;
    }
    if (!moved && Math.hypot(now.x - before.x, now.y - before.y) < 6) return; // A tap is never quite still.
    moved = true;
    x += now.x - before.x;
    y += now.y - before.y;
    fingers.set(event.pointerId, now);
    lay();
  });
  const lift = event => {
    if (!fingers.delete(event.pointerId) || event.type !== 'pointerup' || moved) return;
    const at = place(event), time = event.timeStamp;
    if (tapped && time - tapped.time < 350 && Math.hypot(at.x - tapped.x, at.y - tapped.y) < 40) {
      zoom(scale > 1 ? 1 / CLOSEST : 3, at.x, at.y);
      tapped = null;
    } else {
      tapped = { ...at, time };
    }
  };
  frame.addEventListener('pointerup', lift);
  frame.addEventListener('pointercancel', lift);
  frame.addEventListener('wheel', event => {
    event.preventDefault();
    const at = place(event);
    zoom(Math.exp(-Math.max(-60, Math.min(60, event.deltaY * (event.deltaMode ? 30 : 1))) / 200), at.x, at.y);
  }, { passive: false });

  const watch = new ResizeObserver(lay);
  watch.observe(frame);
  return {
    element: frame, zoom,
    show(id, name) {
      scale = 1;
      x = y = 0;
      image.alt = name;
      image.style.backgroundImage = `url("maps/${id}.jpg")`; // Until the large one is there.
      image.src = `maps/${id}-large.jpg`;
      lay();
    },
    stop: () => watch.disconnect(),
  };
}

// list: the maps to go through, first: the one to start with, text: map => line below the name.
// onpick makes the button to choose the shown map; without it the map is only looked at.
export function showMap(list, first, text, onpick) {
  const frame = zoomFrame();
  const name = h('h3'), line = h('p.soft'), extras = h('div.mapextras');
  let at = Math.max(0, list.indexOf(first));
  const show = () => {
    const map = list[at];
    name.textContent = map.name;
    line.textContent = [text(map), t.lands[map.land], t.mapFields(map.size)].filter(Boolean).join(', ');
    extras.replaceChildren(...(map.extras || []).filter(what => t.mapExtras[what]).map(what =>
      h('p.small', {}, h('b', {}, t.mapExtras[what][0]), h('span.soft', {}, t.mapExtras[what][1]))));
    frame.show(map.id, map.name);
  };
  const go = step => {
    if (list.length < 2) return;
    at = (at + step + list.length) % list.length;
    show();
    say(list[at].name);
  };
  const dialog = h('dialog.plate.mapview', { 'aria-label': t.map,
    onclose: () => { frame.stop(); dialog.remove(); },
    onclick: event => { if (event.target === dialog) dialog.close(); },
    onkeydown: event => {
      const act = { ArrowLeft: () => go(-1), ArrowRight: () => go(1), '+': () => frame.zoom(1.5), '-': () => frame.zoom(1 / 1.5) }[event.key];
      if (act) { event.preventDefault(); act(); }
    } },
  frame.element,
  h('div.mapside', {},
    h('div.maptitle', {}, h('div', {}, name, line), button(icon('close'), () => dialog.close(), 'plain', { 'aria-label': t.close })),
    extras,
    h('p.small.soft.maphint', {}, t.mapHint),
    h('div.maptools', {},
      list.length > 1 && button(icon('back'), () => go(-1), '', { 'aria-label': t.mapBack }),
      button(icon('minus'), () => frame.zoom(1 / 1.7), '', { 'aria-label': t.zoomOut }),
      button(icon('plus'), () => frame.zoom(1.7), '', { 'aria-label': t.zoomIn }),
      list.length > 1 && button(icon('next'), () => go(1), '', { 'aria-label': t.mapNext })),
    onpick && button(t.mapPick, () => { dialog.close(); onpick(list[at]); }, 'main')));
  document.body.append(dialog);
  dialog.showModal();
  show();
}
