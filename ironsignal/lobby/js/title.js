// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// The title picture: a painting whose lamps flicker, with drifting smoke and sparks. Nothing runs once it has left the page,
// and it stands still for people who asked their device for less motion.
import { h } from './ui.js';
import { platform } from './platform.js';
import { TitleScene } from './titlescene.js';

// Lights of the paintings: across, down (parts of the picture), size (part of its width), colour. See assetgen/art.py.
const LIGHTS = {
  wide: [[.901, .098, .1, 'warm'], [.529, .598, .06, 'warm'], [.823, .836, .07, 'warm'], [.982, .414, .09, 'warm'], [.458, .25, .16, 'red'], [.47, .383, .24, 'red'], [.17, .33, .16, 'warm'], [.27, .2, .14, 'warm'], [.35, .33, .16, 'warm'], [.171, .277, .07, 'warm']],
  tall: [[.86, .255, .2, 'warm'], [.345, .578, .11, 'warm'], [.92, .5, .2, 'warm'], [.305, .345, .2, 'red'], [.3, .42, .32, 'red'],
    [.36, .11, .18, 'warm'], [.55, .1, .16, 'warm'], [.36, .19, .2, 'warm'], [.62, .19, .2, 'warm'], [.377, .142, .1, 'warm']],
};
const SPARKS = 42;

function sparks() {
  const canvas = h('canvas.sparks', { 'aria-hidden': 'true' });
  const pen = canvas.getContext('2d');
  const still = matchMedia('(prefers-reduced-motion: reduce)');
  const born = (spark, anywhere) => Object.assign(spark, {
    x: Math.random() * 1.1 - .05, y: anywhere ? Math.random() : 1.02, size: .6 + Math.random() ** 3 * 2.2,
    speed: .025 + Math.random() * .06, drift: Math.random() * .03 - .008, phase: Math.random() * 7, life: .35 + Math.random() * .65,
  });
  const list = Array.from({ length: SPARKS }, () => born({}, true));
  let last = 0;
  const draw = now => {
    if (!canvas.isConnected) return;
    requestAnimationFrame(draw);
    if (still.matches || now - last < 30 || canvas.parentNode.classList.contains('live')) return; // 30 pictures a second are plenty.
    const step = Math.min(.1, (now - last) / 1000);
    last = now;
    const { clientWidth: width, clientHeight: height } = canvas;
    if (canvas.width !== width || canvas.height !== height) Object.assign(canvas, { width, height });
    pen.clearRect(0, 0, width, height);
    pen.globalCompositeOperation = 'lighter';
    for (const spark of list) {
      spark.y -= spark.speed * step;
      spark.x += (spark.drift + Math.sin(now / 900 + spark.phase) * .012) * step;
      const left = 1 - (1 - spark.y) / spark.life; // They burn out on their way up.
      if (left <= 0) { born(spark); continue; }
      const glow = left * (.65 + .35 * Math.sin(now / 130 + spark.phase * 9));
      const x = spark.x * width, y = spark.y * height;
      pen.fillStyle = `rgba(255, 120, 30, ${glow * .22})`;
      pen.beginPath(); pen.arc(x, y, spark.size * 3, 0, 7); pen.fill();
      pen.fillStyle = `rgba(255, 205, 130, ${glow})`;
      pen.beginPath(); pen.arc(x, y, spark.size * .7, 0, 7); pen.fill();
    }
  };
  requestAnimationFrame(draw);
  return canvas;
}

// The battle on top of it. It stays away without WebGL, for less motion, and where the device cannot keep up.
async function battle(picture) {
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) return;
  const upright = matchMedia('(orientation: portrait)');
  const canvas = h('canvas.battle', { 'aria-hidden': 'true' });
  let scene, last = 0, since = 0, frames = 0;
  const end = () => {
    if (scene) scene.close();
    scene = null;
    canvas.remove();
    picture.classList.remove('live');
  };
  const turned = upright.matches;
  try {
    scene = await TitleScene.open(canvas, turned ? 'tall' : 'wide');
  } catch (error) {
    return console.log('Title: ' + error.message);
  }
  if (!picture.isConnected) return end();
  picture.append(canvas);
  canvas.addEventListener('webglcontextlost', end);
  const draw = now => {
    if (!scene) return;
    if (!canvas.isConnected) return end(); // The game needs the graphics memory.
    if (upright.matches !== turned) { end(); battle(picture); return; }
    requestAnimationFrame(draw);
    if (now - last > 3000) since = frames = 0; // Back from the background
    const passed = now - last;
    if (passed < 15) return; // 60 pictures a second are plenty.
    last = now;
    scene.step(Math.min(.05, passed / 1000));
    scene.draw();
    picture.classList.add('live');
    since ||= now;
    frames++;
    if (now - since < 3000) return;
    // Every three seconds: is it fast enough? While the game data load, only hopeless cases count, the rest is the loading.
    const speed = frames * 1000 / (now - since);
    since = now;
    frames = 0;
    if (speed > (platform.isReady() ? 38 : 9)) return;
    if (scene.sharpness < .5) return speed < 18 ? end() : undefined;
    scene.sharpness = speed < 18 ? .45 : scene.sharpness * .75;
  };
  requestAnimationFrame(draw);
}

export function titlePicture() {
  const picture = h('div.title-picture', { 'aria-hidden': 'true' },
    h('div.painting', {}, Object.entries(LIGHTS).flatMap(([shape, lights]) => lights.map(([x, y, size, colour], index) =>
      h(`i.light.${shape}.${colour}`, { '--x': x, '--y': y, '--size': size, '--late': `${-index * 1.7}s` }))),
    h('i.smoke'), h('i.smoke.far')),
    sparks());
  requestAnimationFrame(() => battle(picture)); // On the page by then
  return picture;
}
