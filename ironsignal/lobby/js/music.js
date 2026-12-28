// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Title music of the lobby. Browsers only allow sound after the first touch. The button remembers the choice.
const LEVEL = 0.35;
const words = (navigator.language || 'en').toLowerCase().startsWith('de') ? ['Musik ausschalten', 'Musik einschalten'] : ['Turn music off', 'Turn music on'];
let muted = false;
try { muted = localStorage.getItem('musicOff') === '1'; } catch { /* private mode */ }

const player = new Audio();
player.preload = 'none';
player.addEventListener('ended', () => { player.load(); update(); }); // The app cannot jump back within the file.
player.src = 'music/theme.mp3';

const button = document.createElement('button');
button.id = 'music';
button.type = 'button';
button.innerHTML = '<svg class="icon" viewBox="0 0 24 24" aria-hidden="true"><path d="M9 18V5l11-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="17" cy="16" r="3"/><path class="off" d="M3 3l18 18"/></svg>';
document.body.append(button);

const audible = () => !muted && !document.hidden && !document.body.classList.contains('playing');
let fading = 0;

function update() {
  button.setAttribute('aria-label', words[muted ? 1 : 0]);
  button.classList.toggle('muted', muted);
  cancelAnimationFrame(fading);
  if (audible()) {
    player.volume = LEVEL;
    player.play().catch(() => { /* not touched yet */ });
  } else if (!player.paused) {
    let last = performance.now();
    const fade = now => {
      player.volume = Math.max(0, player.volume - (now - last) / 1500);
      last = now;
      if (player.volume > 0 && !document.hidden) fading = requestAnimationFrame(fade);
      else player.pause();
    };
    if (document.hidden) player.pause(); // No frames are drawn in the background.
    else fading = requestAnimationFrame(fade);
  }
}

button.addEventListener('click', () => {
  muted = !muted;
  try { localStorage.setItem('musicOff', muted ? '1' : '0'); } catch { /* private mode */ }
  update();
});
for (const kind of ['pointerup', 'keydown']) {
  addEventListener(kind, event => { if (player.paused && !button.contains(event.target)) update(); });
}
document.addEventListener('visibilitychange', update);
addEventListener('pagehide', () => player.pause());
new MutationObserver(update).observe(document.body, { attributes: true, attributeFilter: ['class'] });
update();
