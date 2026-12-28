// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// The battle in the title painting, drawn with WebGL: clouds drift, fog crosses the valley, searchlights turn, and every few
// seconds something happens (the tank fires, aircraft pass, lightning). title-depth.png tells what stands in front of what,
// see assetgen/title_depth.py. All places are pixels of the painting. title.js shows a quieter picture where this cannot run.

const SCENES = {
  wide: {
    size: [1536, 1024], anchor: [.7, .3], painting: 'art/title.jpg', depth: 'art/title-depth.png', scale: 1,
    muzzle: [646, 494], targets: [[395, 590], [520, 628], [440, 660], [300, 660], [545, 585]], column: [[395, 590], [535, 625], [590, 580], [655, 590], [470, 665], [320, 650], [700, 545], [250, 700]],
    enemies: [[345, 582, 1], [507, 622, .8], [550, 562, .6], [610, 588, .5]], ridge: [[250, 770], [390, 760], [470, 730], [180, 830]],
    horizon: [[420, 425], [560, 420], [700, 410], [840, 415], [960, 420], [300, 440]], works: [[500, 415], [640, 395], [800, 400], [1000, 400]],
    chimneys: [[894, 300, 1], [926, 312, 1.3], [815, 362, .7], [450, 410, .5], [1012, 372, .5]],
    lane: [104, 146], clouds: [[230, 60], [560, 50], [960, 120], [1130, 200]], beams: [[640, 385, -.5, .5], [1030, 395, .25, .45], [470, 415, -.2, .5]],
    fires: [[700, 400, 190], [560, 425, 150]], fog: [420, 780], flutter: [[1206, 284, 34, 2.6], [880, 900, 130, 2.2], [1100, 820, 60, 1.6], [1440, 470, 80, 1.6]],
  },
  tall: {
    size: [1024, 1536], anchor: [.32, .2], painting: 'art/title-tall.jpg', depth: 'art/title-tall-depth.png', scale: .8,
    muzzle: [181, 784], targets: [[150, 862], [120, 930], [90, 880]], column: [[150, 862], [245, 895], [285, 850], [335, 862], [120, 935], [200, 945], [260, 940]],
    enemies: [[132, 849, .8], [216, 884, .7], [262, 838, .5], [315, 850, .4]], ridge: [[70, 1010], [150, 1030], [190, 985], [30, 960]],
    horizon: [[60, 690], [200, 685], [320, 680], [450, 690], [560, 690]], works: [[130, 670], [250, 660], [420, 670], [540, 670]],
    chimneys: [[443, 600, .8], [469, 607, 1.1], [148, 666, .6], [22, 645, .5], [375, 638, .5]],
    lane: [370, 440], clouds: [[130, 420], [620, 430], [560, 60], [150, 130]], beams: [[130, 675, -.35, .4], [540, 675, .3, .35], [330, 660, .5, .35]],
    fires: [[300, 660, 140], [220, 690, 120]], fog: [690, 1060], flutter: [[722, 560, 34, 2.4], [640, 1030, 70, 1.8], [790, 985, 50, 1.8], [950, 760, 80, 1.6]],
  },
};
const LIGHTS = 4, QUADS = 700, FLOATS = 14; // Per corner: place, corner, colour, kind, seed, age, layer; see push().
const PUFF = 0, GLOW = 1, STREAK = 2, PLANE = 3, LEAF = 4;
const OVER = 0, VALLEY = 1, SKY = 2; // In front of all, behind the foreground, behind everything but the sky

const NOISE = `
float hash(vec2 p) { p = fract(p * vec2(123.34, 345.45)); p += dot(p, p + 34.345); return fract(p.x * p.y); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f *= f * (3. - 2. * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y); }
float billow(vec2 p) { return noise(p) * .55 + noise(p * 2.1 + 7.) * .3 + noise(p * 4.3 + 3.) * .15; }`;

const PICTURE_VERTEX = `attribute vec2 corner; uniform vec4 view; uniform vec2 screen; varying vec2 place;
void main() { gl_Position = vec4(corner, 0, 1); place = view.xy + vec2(corner.x * .5 + .5, .5 - corner.y * .5) * screen / view.z; }`;
const PICTURE_FRAGMENT = `precision highp float;
uniform sampler2D painting, depth; uniform vec2 size; uniform float time; uniform vec4 lights[${LIGHTS}]; uniform vec3 colours[${LIGHTS}];
uniform vec4 beams[3]; uniform vec4 flutter[4]; uniform vec3 fires[2]; uniform vec2 fog; uniform vec3 storm; varying vec2 place;
${NOISE}
void main() {
  vec2 p = place;
  vec3 where = texture2D(depth, p / size).rgb; // drift, foreground, solid
  for (int i = 0; i < 4; i++) { // Hair, leaves and canvas in the wind
    vec4 f = flutter[i]; vec2 d = (p - f.xy) / f.z;
    p += f.w * exp(-dot(d, d) * 1.6) * vec2(sin(time * 5.3 + p.y * .11 + p.x * .05), .7 * sin(time * 6.7 + p.x * .13));
  }
  // Clouds: two copies slide on and are blended before either is stretched too far.
  float turn = time / 10.; vec2 wind = vec2(105., -20.) * where.r;
  wind += (vec2(noise(p * .008 + time * .05), noise(p * .008 + 40. - time * .05)) - .5) * 46. * where.r;
  float a = fract(turn), b = fract(turn + .5);
  vec3 colour = mix(texture2D(painting, (p - wind * (a - .5)) / size).rgb, texture2D(painting, (p - wind * (b - .5)) / size).rgb, abs(2. * a - 1.));
  float light = dot(colour, vec3(.3, .6, .1)), far = where.b - where.g, sky = 1. - where.b;
  // What is painted as glowing glows: seams, visors and fires far away, lamps close by, and the burning sky.
  float red = smoothstep(.16, .5, colour.r - colour.g) * smoothstep(.3, .7, colour.r);
  float lamp = smoothstep(.45, .8, colour.r - colour.b) * smoothstep(.75, .95, colour.r);
  float beat = noise(p * .02 + vec2(0., time * 1.1)), flick = noise(vec2(time * 5.5, floor(p.x / 130.) * 7.));
  colour *= 1. + far * red * (beat * 1.7 - .45) + where.g * lamp * (flick * .75 - .25) + sky * red * (noise(p * .006 - time * .25) - .4) * .6;
  for (int i = 0; i < 2; i++) { vec2 d = (p - fires[i].xy) / fires[i].z; d.y *= 1.9;
    colour += far * exp(-dot(d, d) * 2.2) * vec3(.62, .17, .05) * (billow(vec2(p.x * .022, p.y * .03 + time * 1.3)) - .28); }
  // Searchlights show on the clouds.
  for (int i = 0; i < 3; i++) { vec2 d = p - beams[i].xy; float along = dot(d, beams[i].zw), across = abs(d.x * beams[i].w - d.y * beams[i].z);
    float cone = smoothstep(5. + along * .085, along * .03, across) * step(0., along) * exp(-along * .0032);
    colour += max(sky, far * .12) * cone * vec3(.5, .44, .34) * (.4 + light + .4 * noise(p * .02 - time * .4)); }
  // Fog
  float band = smoothstep(fog.x - 30., fog.x + 60., p.y) * smoothstep(fog.y + 90., fog.y - 120., p.y) * far;
  float mist = billow(vec2(p.x * .0062 - time * .085, p.y * .015)) * .6 + billow(vec2(p.x * .011 + time * .06, p.y * .024 + 9.)) * .5;
  colour = mix(colour, vec3(.36, .31, .315), band * smoothstep(.42, .88, mist) * .62);
  // Lightning and the light of shots
  vec2 s = (p - storm.xy) / 330.;
  colour += storm.z * (sky * exp(-dot(s, s)) * (.22 + light * .55) + .06 * light) * vec3(.62, .72, 1.);
  for (int i = 0; i < ${LIGHTS}; i++) { vec2 d = (p - lights[i].xy) / lights[i].z; colour += lights[i].w * exp(-dot(d, d)) * colours[i] * (.1 + light * 1.15); }
  gl_FragColor = vec4(colour, 1);
}`;

const SPRITE_VERTEX = `attribute vec2 spot, corner; attribute vec4 tint, more; attribute vec2 rest; uniform vec4 view; uniform vec2 screen;
varying vec2 at, place; varying vec4 colour, what; varying float thin;
void main() { at = corner; place = spot; colour = tint; what = more; thin = rest.x; vec2 v = (spot - view.xy) * view.z / screen; gl_Position = vec4(v.x * 2. - 1., 1. - v.y * 2., 0, 1); }`;
const SPRITE_FRAGMENT = `precision highp float; uniform sampler2D depth; uniform vec2 size; varying vec2 at, place; varying vec4 colour, what; varying float thin;
${NOISE}
float slab(vec2 p, vec2 a, vec2 b, float r) { vec2 d = b - a; return length(p - a - d * clamp(dot(p - a, d) / dot(d, d), 0., 1.)) - r; }
void main() {
  float r = length(at), body = 0., shade = 1.;
  if (what.x < .5) { float n = billow(at * 2.6 + what.y * 31. + vec2(0., what.z * .7)); body = (1. - smoothstep(.2, 1., r + (n - .5) * 1.5)) * (1. - smoothstep(.0, .5, what.z * 1.1 - n - .12)); shade = .3 + n * 1.45; }
  else if (what.x < 1.5) body = exp(-r * r * 5.) * (1. - smoothstep(.6, 1., r));
  else if (what.x < 2.5) body = (1. - abs(at.y)) * smoothstep(-1., .8, at.x) * (1. - smoothstep(.85, 1., at.x));
  else if (what.x < 3.5) { vec2 q = vec2(at.x, abs(at.y)); // An aircraft from below, nose to the right
    float d = min(slab(q, vec2(-.8, 0.), vec2(.75, 0.), .085), min(slab(q, vec2(.2, 0.), vec2(.02, .9), .1 - q.y * .05), slab(q, vec2(-.72, 0.), vec2(-.8, .33), .055)));
    d = min(d, slab(q, vec2(.05, .36), vec2(.4, .36), .055)); body = 1. - smoothstep(-.03, .03, d); shade = 1. + 2.2 * smoothstep(-.09, 0., d); }
  else body = 1. - smoothstep(-.12, .12, abs(at.y) - .5 * (1. - at.x * at.x));
  vec3 where = texture2D(depth, place / size).rgb;
  body *= colour.a * (what.w < .5 ? 1. : what.w < 1.5 ? 1. - where.g : 1. - where.b);
  gl_FragColor = vec4(colour.rgb * body * shade, body * thin);
}`;

const between = (low, high) => low + Math.random() * (high - low);
const pick = list => list[Math.floor(Math.random() * list.length)];
const loadImage = address => new Promise((done, failed) => {
  const image = new Image();
  image.onload = () => done(image);
  image.onerror = () => failed(new Error(address));
  image.src = address;
});

function program(gl, vertex, fragment) {
  const made = gl.createProgram();
  for (const [type, text] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, text);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader) || 'shader');
    gl.attachShader(made, shader);
  }
  gl.linkProgram(made);
  if (!gl.getProgramParameter(made, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(made) || 'program');
  return { made, at: name => gl.getUniformLocation(made, name), input: name => gl.getAttribLocation(made, name) };
}

export class TitleScene {
  // Rejects when the device has no WebGL or a picture does not come.
  static async open(canvas, shape) {
    const scene = SCENES[shape];
    const [painting, depth] = await Promise.all([loadImage(scene.painting), loadImage(scene.depth)]);
    return new TitleScene(canvas, scene, painting, depth);
  }

  constructor(canvas, scene, painting, depth) {
    const gl = canvas.getContext('webgl', { alpha: false, antialias: false, depth: false, powerPreference: 'low-power' });
    if (!gl) throw new Error('no WebGL');
    Object.assign(this, { canvas, gl, scene, time: 0, parts: [], glows: [], planes: [], later: [], kick: 0, storm: [0, 0, 0], sharpness: 1 });
    this.picture = program(gl, PICTURE_VERTEX, PICTURE_FRAGMENT);
    this.sprites = program(gl, SPRITE_VERTEX, SPRITE_FRAGMENT);
    [painting, depth].forEach((image, unit) => {
      gl.activeTexture(gl.TEXTURE0 + unit);
      gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
      gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL, gl.NONE);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, gl.RGB, gl.UNSIGNED_BYTE, image);
      for (const side of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, side, gl.CLAMP_TO_EDGE);
      for (const filter of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, filter, gl.LINEAR);
    });
    this.whole = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, this.whole);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    this.corners = new Float32Array(QUADS * 6 * FLOATS);
    this.batch = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, this.batch);
    gl.bufferData(gl.ARRAY_BUFFER, this.corners.byteLength, gl.DYNAMIC_DRAW);
    // The first seconds already show what this is about.
    this.next = { shot: 2.2, answer: 4.5, horizon: 1, barrage: 5.8, flak: 3.2, planes: 4, storm: 9, chimney: 0, ember: 0, leaf: 1 };
    for (let i = 0; i < 90; i++) this.step(1 / 15, true); // Smoke is already in the air.
  }

  close() { this.gl.getExtension('WEBGL_lose_context')?.loseContext(); }

  /* What happens */

  add(kind, x, y, values) {
    const s = this.scene.scale;
    if (this.parts.length < QUADS - 40) this.parts.push({ kind, x, y, vx: 0, vy: 0, size: 10, long: 1, grow: 0, life: 1, age: 0, colour: [1, 1, 1], alpha: 1, solid: 1, turn: 0, spin: 0, fall: 0, drag: 0, layer: VALLEY, seed: Math.random(), fadeIn: .08, ...values, ...(values.size && { size: values.size * s }) });
  }
  glow(x, y, reach, strength, life, colour) { this.glows.push({ x, y, reach: reach * this.scene.scale, strength, life, colour, age: 0 }); if (this.glows.length > LIGHTS) this.glows.shift(); }
  in(seconds, what) { this.later.push({ at: this.time + seconds, what }); }

  blast(x, y, big, layer = VALLEY) {
    this.glow(x, y, 210 * big, 1.5, .7, [1, .5, .18]);
    this.add(GLOW, x, y - 8 * big, { size: 120 * big, life: .42, colour: [1, .66, .3], solid: 0, layer, fadeIn: .01 });
    this.add(GLOW, x, y - 4 * big, { size: 46 * big, life: .2, colour: [1, .97, .85], solid: 0, layer, fadeIn: .01 });
    for (let i = 0; i < 13; i++) this.add(PUFF, x + between(-15, 15) * big, y - between(0, 18) * big, { size: between(15, 32) * big, grow: 34 * big, vx: between(-34, 34) * big, vy: between(-105, -18) * big, life: between(.55, 1.25), colour: [1, between(.3, .52), .07], hot: true, solid: .62, alpha: .85, drag: 1.7, layer, fadeIn: .02 });
    for (let i = 0; i < 14; i++) this.in(between(.22, 1), () => this.add(PUFF, x + between(-18, 18) * big, y - between(8, 46) * big, { size: between(13, 38) * big, grow: 17 * big, vx: between(-4, 30) * big, vy: between(-72, -16) * big, life: between(2.6, 6), colour: pick([[.2, .15, .13], [.13, .1, .095], [.27, .21, .19]]), alpha: between(.4, .75), drag: .3, spin: between(-.3, .3), layer, fadeIn: .25 }));
    for (let i = 0; i < 16; i++) { const way = between(-2.9, -.25), speed = between(60, 210) * big; this.add(STREAK, x, y, { size: between(1.1, 2) * big, long: 6, vx: Math.cos(way) * speed, vy: Math.sin(way) * speed, fall: 190 * big, life: between(.5, 1.2), colour: [1, .66, .28], solid: 0, along: true, layer, fadeIn: .01 }); }
  }

  shot() {
    const [x, y] = this.scene.muzzle, s = this.scene.scale, [tx, ty] = pick(this.scene.targets);
    this.kick = 1;
    this.glow(x - 30 * s, y, 330, 1.7, .38, [1, .68, .32]);
    this.add(GLOW, x - 24 * s, y, { size: 170, life: .26, colour: [1, .62, .28], solid: 0, layer: OVER, fadeIn: .01 });
    this.add(GLOW, x - 52 * s, y + 3 * s, { size: 44, long: 2.4, life: .17, colour: [1, .95, .8], solid: 0, layer: OVER, fadeIn: .01 });
    for (let i = 0; i < 22; i++) { const out = i / 22; this.add(PUFF, x - (6 + out * 105) * s, y + between(-7, 7) * (1 + out) * s, { size: 11 + out * 17, grow: 60 * s, vx: between(-260, -60) * s, vy: between(-26, 20) * s, drag: 3.4, life: between(.22, .52), colour: [1, between(.38, .62), .13], hot: true, solid: .5, alpha: .85, layer: OVER, fadeIn: .01 }); }
    for (let i = 0; i < 20; i++) this.in(between(.14, .5), () => this.add(PUFF, x - between(0, 95) * s, y + between(-14, 8) * s, { size: between(18, 36), grow: 24 * s, vx: between(-90, 0) * s, vy: between(-34, -4) * s, drag: 1.4, life: between(1.6, 3.8), colour: [.42, .36, .33], alpha: .42, layer: OVER, fadeIn: .2 }));
    for (let i = 0; i < 14; i++) this.add(STREAK, x - 12 * s, y, { size: 1.5, long: 8, vx: between(-520, -180) * s, vy: between(-110, 110) * s, life: between(.2, .5), colour: [1, .8, .45], solid: 0, along: true, layer: OVER, fadeIn: .01 });
    const flight = .42;
    this.add(STREAK, x, y, { size: 3, long: 22, vx: (tx - x) / flight, vy: (ty - y) / flight, life: flight, colour: [1, .85, .55], solid: 0, along: true, fadeIn: .01, lasting: true });
    this.in(flight, () => this.blast(tx, ty, between(.8, 1.1) * s));
  }

  answer() { // The machines fire back, always short of the ridge.
    const [x, y, big] = pick(this.scene.enemies), [tx, ty] = pick(this.scene.ridge), s = this.scene.scale;
    for (let i = 0; i < 3; i++) this.in(i * .17, () => {
      this.glow(x, y, 90 * big, 1.1, .2, [1, .16, .08]);
      this.add(GLOW, x, y, { size: 46 * big, life: .2, colour: [1, .22, .12], solid: 0, fadeIn: .01 });
      const flight = .5, ax = tx + between(-26, 26), ay = ty + between(-10, 10);
      this.add(STREAK, x, y, { size: 2.4 * big, long: 15, vx: (ax - x) / flight, vy: (ay - y) / flight, life: flight, colour: [1, .24, .14], solid: 0, along: true, fadeIn: .01, lasting: true });
      this.in(flight, () => this.blast(ax, ay, .42 * s));
    });
  }

  barrage() { // The guns behind the ridge
    const s = this.scene.scale;
    let wait = 0;
    for (let i = 0; i < 4; i++) {
      const [tx, ty] = pick(this.scene.column), x = tx + between(-22, 22) * s, y = ty + between(-4, 14) * s, flight = .36;
      this.in(wait += between(.22, .5), () => {
        this.add(STREAK, x + 190 * s, y - 330 * s, { size: 1.8, long: 20, vx: -190 * s / flight, vy: 330 * s / flight, life: flight, colour: [1, .8, .5], solid: 0, along: true, fadeIn: .1, lasting: true });
        this.in(flight, () => this.blast(x, y, between(.5, .85) * s));
      });
    }
  }

  far() { // Guns behind the horizon
    const [x, y] = pick(this.scene.horizon), big = between(.35, .6) * this.scene.scale;
    if (Math.random() < .55) return this.blast(x + between(-20, 20), y + between(4, 30), big);
    for (let i = 0; i < 3; i++) this.in(i * between(.12, .3), () => this.glow(x + i * 24, y, 130, .9, .3, [1, .45, .2]));
  }

  flak(tx, ty) {
    const [x, y] = pick(this.scene.works), s = this.scene.scale, way = tx ? Math.atan2(ty - y, tx - x) : between(-2.3, -.85);
    for (let i = 0; i < 13; i++) this.in(i * .085, () => { const w = way + between(-.03, .03) + i * .008, speed = 330 * s; this.add(STREAK, x, y, { size: 1.5, long: 7, vx: Math.cos(w) * speed, vy: Math.sin(w) * speed, fall: 40 * s, life: 1.25, colour: i % 3 ? [1, .6, .25] : [1, .3, .16], solid: 0, along: true, layer: SKY, fadeIn: .02 }); });
  }

  squadron() {
    const { lane, scale: s, size } = this.scene, way = Math.random() < .5 ? 1 : -1, y = between(...lane), count = Math.random() < .5 ? 3 : 5, big = between(27, 34) * s, speed = between(78, 100) * s;
    for (let i = 0; i < count; i++) { const row = Math.ceil(i / 2), side = i % 2 ? 1 : -1; this.planes.push({ x: (way > 0 ? -40 : size[0] + 40) - way * row * 74 * s, y: y + side * row * 24 * s, vx: way * speed, vy: -3 * s, size: big, doomed: i === count - 1 && Math.random() < .6 ? between(.35, .6) : 2, trail: 0 }); }
    for (let i = 0; i < 4; i++) this.in(2 + i * 2.1, () => { const goal = this.planes[0]; if (goal && goal.x > 0 && goal.x < size[0]) this.flak(goal.x + goal.vx, goal.y); });
  }

  lightning() {
    const [x, y] = pick(this.scene.clouds), s = this.scene.scale;
    this.storm = [x, y, 0];
    this.strike = 0;
    let px = x, py = y - 40 * s;
    for (let i = 0; i < 9; i++) { // One soft flash and its echo, never a flicker.
      const nx = px + between(-26, 26) * s, ny = py + between(12, 26) * s, long = Math.hypot(nx - px, ny - py);
      this.add(GLOW, (px + nx) / 2, (py + ny) / 2, { size: 2.6, long: long / 3.4 / s, turn: Math.atan2(ny - py, nx - px), life: .34, colour: [.8, .87, 1], solid: 0, layer: SKY, fadeIn: .02 });
      [px, py] = [nx, ny];
    }
  }

  /* Time */

  step(seconds, quiet = false) {
    const { scene } = this, s = scene.scale, now = this.time += seconds;
    const due = (name, low, high) => { if (now < this.next[name] || quiet) return false; this.next[name] = now + between(low, high); return true; };
    if (quiet) for (const name in this.next) if (!['chimney', 'ember', 'leaf'].includes(name)) this.next[name] += seconds;
    if (due('shot', 6.5, 9.5)) this.shot();
    if (due('answer', 4, 7)) this.answer();
    if (due('barrage', 8, 12)) this.barrage();
    if (due('horizon', 1.6, 3.8)) this.far();
    if (due('flak', 5, 9)) this.flak();
    if (due('planes', 17, 24)) this.squadron();
    if (due('storm', 11, 17)) this.lightning();
    if (now > this.next.chimney) {
      this.next.chimney = now + .16;
      const [x, y, big] = pick(scene.chimneys);
      this.add(PUFF, x, y, { size: 8 * big, grow: 8 * big * s, vx: between(9, 17) * s, vy: between(-25, -17) * s, life: between(5, 7), colour: [.1, .085, .085], alpha: .75, drag: .06, layer: SKY, fadeIn: .5 });
    }
    if (now > this.next.ember) {
      this.next.ember = now + .13;
      const near = Math.random();
      this.add(GLOW, between(0, scene.size[0]), between(.55, 1.05) * scene.size[1], { size: 3 + near * near * 8, vx: between(6, 38), vy: between(-85, -30), life: between(3, 6.5), colour: [1, .5, .17], alpha: between(.5, 1), solid: 0, layer: OVER, sway: between(10, 30), fadeIn: .6 });
    }
    if (now > this.next.leaf) {
      this.next.leaf = now + between(.7, 1.6);
      this.add(LEAF, -20, between(.35, .95) * scene.size[1], { size: between(4, 8), vx: between(130, 250), vy: between(-25, 22), life: 13, colour: pick([[.62, .25, .07], [.72, .36, .1], [.4, .17, .07]]), turn: between(0, 6), spin: between(-5, 5), sway: 70, layer: OVER, tumble: true });
    }
    for (let i = this.later.length - 1; i >= 0; i--) if (this.later[i].at <= now) this.later.splice(i, 1)[0].what();
    for (const plane of this.planes) {
      plane.x += plane.vx * seconds;
      plane.y += plane.vy * seconds;
      const way = plane.vx > 0 ? plane.x / scene.size[0] : 1 - plane.x / scene.size[0];
      if (way > plane.doomed && !plane.hit) { plane.hit = true; this.blast(plane.x, plane.y, .32 * s, SKY); }
      if (plane.hit) {
        plane.vy += 13 * s * seconds;
        if ((plane.trail -= seconds) < 0) {
          plane.trail = .07;
          this.add(PUFF, plane.x, plane.y, { size: 5, grow: 5 * s, life: 2.6, colour: [.1, .085, .08], alpha: .8, layer: SKY });
          this.add(PUFF, plane.x, plane.y, { size: 5, life: .4, colour: [1, .5, .15], solid: .2, layer: SKY });
        }
      } else if (way > .1 && way < .9 && Math.random() < seconds * .22) {
        const x = plane.x + between(-60, 90), y = plane.y + between(-30, 30);
        this.add(GLOW, x, y, { size: 26, life: .2, colour: [1, .7, .4], solid: 0, layer: SKY, fadeIn: .01 });
        for (let i = 0; i < 3; i++) this.add(PUFF, x + between(-4, 4), y + between(-4, 4), { size: 8, grow: 5, life: between(1.5, 2.8), colour: [.09, .08, .08], alpha: .85, layer: SKY, fadeIn: .03 });
      }
    }
    this.planes = this.planes.filter(plane => plane.x > -320 && plane.x < scene.size[0] + 320 && plane.y < scene.horizon[0][1] + 60);
    for (const part of this.parts) {
      part.age += seconds;
      const slow = Math.exp(-part.drag * seconds);
      part.vx *= slow;
      part.vy = part.vy * slow + part.fall * seconds;
      part.x += part.vx * seconds;
      part.y += (part.vy + (part.sway ? Math.sin(now * 1.9 + part.seed * 40) * part.sway : 0)) * seconds;
      part.size += part.grow * seconds;
      part.turn += part.spin * seconds;
    }
    this.parts = this.parts.filter(part => part.age < part.life).sort((a, b) => b.solid - a.solid); // Fire shines through smoke.
    for (const glow of this.glows) glow.age += seconds;
    this.glows = this.glows.filter(glow => glow.age < glow.life);
    this.kick = Math.max(0, this.kick - seconds * 2.4);
    if (this.strike !== undefined) {
      this.strike += seconds;
      const t = this.strike;
      this.storm[2] = Math.min(1, t * 14) * Math.exp(-t * 5.5) + .75 * Math.max(0, Math.min(1, (t - .42) * 9)) * Math.exp(-Math.max(0, t - .42) * 3.6);
      if (t > 2.4) { this.strike = undefined; this.storm[2] = 0; }
    }
  }

  /* Drawing */

  // The painting covers the page as "cover" does and comes a little closer and back. A shot shakes it.
  look(width, height) {
    const { size, anchor } = this.scene, t = this.time;
    const base = Math.max(width / size[0], height / size[1]), zoom = base * (1.022 + .018 * Math.sin(t * .13 - 1.5));
    const shake = this.kick * this.kick * 5;
    const over = [size[0] - width / zoom, size[1] - height / zoom], loose = [size[0] * .009, size[1] * .009];
    const x = over[0] * anchor[0] + loose[0] * Math.sin(t * .21) + shake * Math.sin(t * 61), y = over[1] * anchor[1] + loose[1] * Math.sin(t * .17 + 1) + shake * .7 * Math.sin(t * 73);
    return [Math.min(over[0], Math.max(0, x)), Math.min(over[1], Math.max(0, y)), zoom, 0];
  }

  draw() {
    const { gl, canvas, scene, picture, sprites } = this;
    const ratio = Math.min(window.devicePixelRatio || 1, 2) * this.sharpness * Math.min(1, 1920 / (Math.max(canvas.clientWidth, canvas.clientHeight) * Math.min(window.devicePixelRatio || 1, 2)));
    const width = Math.max(1, Math.round(canvas.clientWidth * ratio)), height = Math.max(1, Math.round(canvas.clientHeight * ratio));
    if (canvas.width !== width || canvas.height !== height) Object.assign(canvas, { width, height });
    const view = this.look(width, height);
    gl.viewport(0, 0, width, height);
    gl.disable(gl.BLEND);
    gl.useProgram(picture.made);
    gl.uniform1i(picture.at('painting'), 0);
    gl.uniform1i(picture.at('depth'), 1);
    gl.uniform4fv(picture.at('view'), view);
    gl.uniform2f(picture.at('screen'), width, height);
    gl.uniform2fv(picture.at('size'), scene.size);
    gl.uniform1f(picture.at('time'), this.time);
    gl.uniform2fv(picture.at('fog'), scene.fog);
    gl.uniform3fv(picture.at('storm'), this.storm);
    gl.uniform3fv(picture.at('fires'), scene.fires.flat());
    gl.uniform4fv(picture.at('flutter'), scene.flutter.flat());
    gl.uniform4fv(picture.at('beams'), scene.beams.flatMap(([x, y, lean, swing], index) => { const way = lean + swing * Math.sin(this.time * (.33 + index * .07) + index * 2.1); return [x, y, Math.sin(way), -Math.cos(way)]; }));
    const lit = Array.from({ length: LIGHTS }, (_, index) => this.glows[index]);
    gl.uniform4fv(picture.at('lights'), lit.flatMap(glow => (glow ? [glow.x, glow.y, glow.reach, glow.strength * (1 - glow.age / glow.life) ** 2] : [0, 0, 1, 0])));
    gl.uniform3fv(picture.at('colours'), lit.flatMap(glow => glow?.colour || [0, 0, 0]));
    gl.bindBuffer(gl.ARRAY_BUFFER, this.whole);
    const corner = picture.input('corner');
    gl.enableVertexAttribArray(corner);
    gl.vertexAttribPointer(corner, 2, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLES, 0, 3);

    let count = 0;
    const push = (x, y, size, long, turn, colour, alpha, kind, seed, age, layer, solid, flat = 1) => {
      if (count >= QUADS) return;
      const c = Math.cos(turn), s = Math.sin(turn);
      let at = count++ * 6 * FLOATS;
      for (const [u, v] of [[-1, -1], [1, -1], [1, 1], [-1, -1], [1, 1], [-1, 1]]) {
        const a = u * size * long, b = v * size * flat;
        this.corners.set([x + a * c - b * s, y + a * s + b * c, u, v, colour[0], colour[1], colour[2], alpha, kind, seed, age, layer, solid, 0], at);
        at += FLOATS;
      }
    };
    for (const plane of this.planes) push(plane.x, plane.y, plane.size, 1, Math.atan2(plane.vy * .6, plane.vx), [.075, .066, .07], .95, PLANE, 0, 0, SKY, 1, .62);
    for (const part of this.parts) {
      const age = part.age / part.life, turn = part.along ? Math.atan2(part.vy, part.vx) : part.turn;
      const fade = Math.min(1, part.age / part.fadeIn) * (part.lasting ? 1 : 1 - age * age);
      push(part.x, part.y, part.size, part.long, turn, part.hot ? [1 - age * .35, part.colour[1] * (1.25 - age), part.colour[2] * (1.5 - age * 1.5)] : part.colour, part.alpha * fade, part.kind, part.seed, age, part.layer, part.solid, part.tumble ? .25 + .75 * Math.abs(Math.sin(part.age * 4 + part.seed * 9)) : 1);
    }
    if (!count) return;
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.useProgram(sprites.made);
    gl.uniform1i(sprites.at('depth'), 1);
    gl.uniform2fv(sprites.at('size'), scene.size);
    gl.uniform4fv(sprites.at('view'), view);
    gl.uniform2f(sprites.at('screen'), width, height);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.batch);
    gl.bufferSubData(gl.ARRAY_BUFFER, 0, this.corners.subarray(0, count * 6 * FLOATS));
    let from = 0;
    for (const [name, length] of [['spot', 2], ['corner', 2], ['tint', 4], ['more', 4], ['rest', 2]]) {
      const input = sprites.input(name);
      gl.enableVertexAttribArray(input);
      gl.vertexAttribPointer(input, length, gl.FLOAT, false, FLOATS * 4, from);
      from += length * 4;
    }
    gl.drawArrays(gl.TRIANGLES, 0, count * 6);
  }
}
