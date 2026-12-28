// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#ifndef IRONSIGNAL_SHADERS_H
#define IRONSIGNAL_SHADERS_H

static const char SHADER_HEAD[] = "#version 300 es\n"
                                  "precision highp float;\n"
                                  "precision highp int;\n"
                                  "precision highp sampler2DShadow;\n"
                                  "precision highp sampler2DArray;\n";

// Light, shadow, shroud and tone mapping shared by everything in the world.
static const char SHADER_LIGHT[] = R"(
uniform sampler2D uNoise;
uniform highp sampler2DShadow uShadow;
uniform sampler2D uSight;
uniform mat4 uSunMatrix;
uniform vec3 uEye;
uniform vec4 uMap;      // playable area: x0 y0 x1 y1
uniform vec4 uLamp[8];  // position, radius
uniform vec4 uLampColor[8];
uniform int uLampCount;
uniform float uSnow;
uniform float uRain; // 0..1
uniform float uWet;  // of the ground, 0..1
uniform float uMark; // 1 if the transparency of the picture tells where machines and houses are, for light on their edges
uniform float uTime;
uniform int uLook;    // Kind of land, see LandLook in render3d.h
uniform float uNight; // 1 at night
uniform float uNear; // 1 if the view is close to the ground, 0 from far away: finer detail is only worked out where it shows

const vec3 SUN = vec3(-0.500, 0.300, 0.812);

float sunlight(vec3 p, vec3 n)
{
    vec4 s = uSunMatrix * vec4(p + n * 0.55, 1.0);
    vec3 q = s.xyz * 0.5 + 0.5;
    if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0 || q.z > 1.0) return 1.0;
    q.z -= 0.0008;
    vec2 px = 1.25 / vec2(textureSize(uShadow, 0));
    if (uNear > 0.0) {
        // Close by, edges of shadows are soft: narrow at the foot of a thing, wider where it throws them far.
        vec2 unit = 0.5 * vec2(length(vec3(uSunMatrix[0][0], uSunMatrix[1][0], uSunMatrix[2][0])), length(vec3(uSunMatrix[0][1], uSunMatrix[1][1], uSunMatrix[2][1])));
        vec2 wide = max(px, unit * 0.42 * uNear);
        float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;
        float light = 0.0;
        for (int i = 0; i < 10; i++) {
            float r = sqrt((float(i) + 0.5) / 10.0), a = turn + float(i) * 2.3999;
            light += texture(uShadow, q + vec3(vec2(cos(a), sin(a)) * r * wide * 1.6, 0.0));
        }
        return light / 10.0;
    }
    float sum = texture(uShadow, q) * 2.0;
    sum += texture(uShadow, q + vec3(px.x, px.y * 0.4, 0.0));
    sum += texture(uShadow, q + vec3(-px.x, -px.y * 0.4, 0.0));
    sum += texture(uShadow, q + vec3(-px.x * 0.4, px.y, 0.0));
    sum += texture(uShadow, q + vec3(px.x * 0.4, -px.y, 0.0));
    return sum / 6.0;
}

float sight(vec2 p)
{
    vec2 warp = texture(uNoise, p / 190.0).rg - 0.5;
    vec2 uv = (p + warp * 16.0) / (24.0 * 128.0);
    float s = texture(uSight, uv).r;
    s = smoothstep(0.25, 0.85, s);
    vec2 edge = smoothstep(vec2(-14.0), vec2(5.0), p - uMap.xy) * smoothstep(vec2(-14.0), vec2(5.0), uMap.zw - p);
    return s * edge.x * edge.y;
}

// Sky as the surfaces see it: hazy horizon, darker zenith, broken clouds, meadow below.
vec3 heaven(vec3 d, float rough)
{
    float up = d.z;
    vec3 sky = mix(vec3(0.62, 0.66, 0.68), vec3(0.16, 0.25, 0.42), smoothstep(0.0, 0.75, up));
    vec2 q = d.xy / (0.35 + max(up, 0.0));
    float cloud = textureLod(uNoise, q * 0.16 + uTime * 0.0006, 1.0 + rough * 6.0).g;
    sky = mix(sky, vec3(0.88, 0.87, 0.84), smoothstep(0.46, 0.66, cloud) * 0.75);
    vec3 ground = vec3(0.105, 0.105, 0.070);
    sky *= mix(vec3(1.0), vec3(0.13, 0.17, 0.26), uNight);
    ground *= 1.0 - 0.75 * uNight;
    return mix(ground, sky, smoothstep(-0.12 - rough * 0.4, 0.10 + rough * 0.4, up));
}

// Slow shadows of clouds over the land.
float overcast(vec2 p)
{
    float c = texture(uNoise, p / 1900.0 + vec2(uTime * 0.0016, uTime * 0.0009)).b * 0.7 + texture(uNoise, p / 700.0 + vec2(uTime * 0.0021, 0.0)).g * 0.3;
    return (1.0 - 0.42 * smoothstep(0.52, 0.70, c)) * (1.0 - uRain * (0.26 - 0.12 * uSnow));
}

// Physically based: GGX highlights, Fresnel, light and mirror image of the sky.
vec3 shade(vec3 albedo, vec3 p, vec3 n, float ao, float rough, float metal, vec3 glow)
{
    vec3 v = normalize(uEye - p);
    float cover = overcast(p.xy);
    float lit = sunlight(p, n) * cover;
    float nl = max(dot(n, SUN), 0.0), nv = max(dot(n, v), 0.05);
    vec3 h = normalize(SUN + v);
    float nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);
    // Where the normal changes from pixel to pixel the shine is spread out instead of sparkling.
    vec3 nx = dFdx(n), ny = dFdy(n);
    float a = max(rough * rough, 0.02), a2 = min(a * a + min(0.6 * (dot(nx, nx) + dot(ny, ny)), 0.22), 1.0);
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    vec3 spec = fresnel * min(a2 / (3.1416 * d * d), 40.0) / (4.0 * (nl * (1.0 - k) + k) * (nv * (1.0 - k) + k));
    vec3 sunColor = mix(vec3(3.15, 2.72, 2.10), vec3(0.62, 0.80, 1.22), uNight); // Or the moon
    vec3 diffuse = albedo * (1.0 - metal);
    vec3 color = (diffuse * 0.62 + spec) * sunColor * nl * lit;

    // Light from the whole sky, bounced light from the ground, tinted where corners are dark.
    vec3 around = mix(vec3(0.150, 0.135, 0.095), vec3(0.255, 0.315, 0.425), n.z * 0.5 + 0.5) * (0.80 + 0.20 * cover);
    around *= mix(vec3(1.0), vec3(0.50, 0.58, 0.78), uNight);
    vec3 corner = pow(vec3(clamp(ao, 0.02, 1.0)), 1.6 - 0.5 * clamp(albedo, 0.0, 1.0));
    color += diffuse * around * corner;
    vec3 grazing = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - nv, 5.0);
    color += grazing * heaven(reflect(-v, n), rough) * (0.35 + 0.65 * lit) * clamp(ao * ao * 1.2, 0.0, 1.0) * (1.0 - 0.55 * rough);
    for (int i = 0; i < uLampCount; i++) {
        vec3 to = uLamp[i].xyz - p;
        float r = length(to) / uLamp[i].w;
        if (r < 1.0) {
            float fall = (1.0 - r) * (1.0 - r);
            color += diffuse * uLampColor[i].rgb * fall * (0.35 + 0.65 * max(dot(n, normalize(to)), 0.0));
        }
    }
    return color + glow;
}

vec4 finish(vec3 color, vec3 p, float alpha)
{
    // Unexplored land lies below slow dark clouds.
    float seen = sight(p.xy);
    if (seen < 0.999) {
        float cloud = texture(uNoise, p.xy / 620.0 + vec2(uTime * 0.0030, uTime * 0.0017)).g * 0.6
                      + texture(uNoise, p.xy / 233.0 - vec2(uTime * 0.0041, uTime * -0.0023)).r * 0.4;
        vec3 veil = mix(vec3(0.0022, 0.0030, 0.0042), vec3(0.0145, 0.0185, 0.0240), smoothstep(0.32, 0.72, cloud));
        veil *= smoothstep(-60.0, 40.0, min(min(p.x - uMap.x, uMap.z - p.x), min(p.y - uMap.y, uMap.w - p.y)));
        color = mix(veil + vec3(0.010, 0.012, 0.014) * seen, color, seen);
    }
    color *= 1.02;
    // Film curve with a soft shoulder, slightly faded colours, cool shadows and warm lights.
    color = color * (2.51 * color + 0.03) / (color * (2.43 * color + 0.59) + 0.14);
    color = pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));
    float grey = dot(color, vec3(0.30, 0.59, 0.11));
    color = mix(vec3(grey), color, 0.99);
    color = mix(color, color * color * (3.0 - 2.0 * color), 0.35);
    color *= mix(vec3(0.95, 0.99, 1.06), vec3(1.03, 1.0, 0.955), smoothstep(0.10, 0.60, grey));
    // A trace of film grain, as in ray traced pictures of the nineties.
    float grain = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    color += grain * mix(0.012, 0.003, uNear);
    return vec4(color * alpha, alpha);
}
)";

static const char OBJECT_VERTEX[] = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aLook;    // openness 0..255, tone * 100
layout(location = 2) in vec3 aNormal;
layout(location = 3) in float aRamp;
layout(location = 4) in vec4 iPlace;   // position, scale
layout(location = 5) in vec4 iTurn;    // cos, sin, rise, alpha
layout(location = 6) in vec4 iState;   // team, damage, burn, glow
uniform mat4 uView;
out vec3 vWorld;
out vec3 vModel;
out vec3 vNormal;
out vec2 vLook;
flat out int vRamp;
flat out vec4 vState;
flat out float vAlpha;
flat out vec2 vTurn;
void main()
{
    vTurn = iTurn.xy;
    vec3 m = aPosition / 64.0;
    vModel = m;
    m.z *= iTurn.z;
    m *= iPlace.w;
    vec3 n = normalize(aNormal);
    vWorld = vec3(m.x * iTurn.x + m.y * iTurn.y, -m.x * iTurn.y + m.y * iTurn.x, m.z) + iPlace.xyz;
    vNormal = vec3(n.x * iTurn.x + n.y * iTurn.y, -n.x * iTurn.y + n.y * iTurn.x, n.z);
    vLook = vec2((aLook.x < 0.0 ? aLook.x + 256.0 : aLook.x) / 255.0, aLook.y / 100.0);
    vRamp = int(aRamp + 0.5);
    vState = iState;
    vAlpha = iTurn.w;
    gl_Position = uView * vec4(vWorld, 1.0);
}
)";

static const char OBJECT_FRAGMENT[] = R"(
uniform vec3 uTeams[16];
uniform sampler2DArray uSurface;
flat in vec2 vTurn;
in vec3 vWorld;
in vec3 vModel;
in vec3 vNormal;
in vec2 vLook;
flat in int vRamp;
flat in vec4 vState;
flat in float vAlpha;
out vec4 oColor;

vec4 around(vec3 p, vec3 n, float scale)
{
    vec3 a = abs(n);
    vec2 uv = a.z > max(a.x, a.y) ? p.xy : a.x > a.y ? p.yz : p.xz;
    return texture(uNoise, uv * scale);
}

float chance(vec2 p)
{
    return fract(sin(dot(p, vec2(41.31, 289.97))) * 43758.5453);
}

// A groove of the given half width around d = 0. Far away it fades to its average.
float groove(float d, float width)
{
    float px = fwidth(d) + 0.0001;
    return (1.0 - smoothstep(width - px * 0.5, width + px, abs(d))) * min(1.0, width * 2.5 / px);
}

// Seams between plates of the given size, rivets beside them, and a number for every plate.
vec3 plates(vec2 uv, vec2 size, float width)
{
    vec2 c = uv / size;
    float row = floor(c.y);
    c.x += fract(row * 0.5);
    vec2 cell = floor(c);
    vec2 q = (abs(fract(c) - 0.5) - 0.5) * size;
    float seam = max(groove(q.x, width), groove(q.y, width));
    vec2 r = vec2(mod(uv.x + fract(row * 0.5) * size.x, 1.5) - 0.75, q.y + width * 4.5);
    float px = fwidth(uv.x) + fwidth(uv.y);
    float rivet = (1.0 - smoothstep(width * 0.9, width * 1.6 + px, length(r))) * smoothstep(width * 4.0, width, px);
    return vec3(seam, rivet, chance(cell));
}

void main()
{
    if (vAlpha < 0.99) {
        // Screen door transparency keeps sorting out of the way.
        float cell = fract(dot(floor(gl_FragCoord.xy), vec2(0.7548777, 0.5698403)));
        if (cell > vAlpha) discard;
    }
    vec3 n = normalize(vNormal);
    vec3 dx = dFdx(vWorld), dy = dFdy(vWorld);
    vec3 flatN = normalize(cross(dx, dy));
    if (dot(flatN, uEye - vWorld) < 0.0) flatN = -flatN;

    float ao = vLook.x;
    float hurt = vState.y / 255.0;
    if (vRamp == 9 || vRamp == 38) {
        // Foliage: leaves are cut out of the cards, light shines through. Normals point out of the crown.
        vec3 ax = abs(flatN);
        vec2 at = ax.z > max(ax.x, ax.y) ? vModel.xy : ax.x > ax.y ? vModel.yz : vModel.xz;
        vec4 leaf = texture(uSurface, vec3(at / 11.0, 11.0));
        bool needles = vRamp == 38; // Boughs of a conifer: slim twigs instead of cut out leaves.
        if (needles) {
            leaf = texture(uSurface, vec3(at / 5.0, 7.0));
            leaf.z = 0.30 + 0.55 * leaf.z;
            if (uNear > 0.0) leaf.z *= mix(1.0, 0.45 + 1.1 * texture(uSurface, vec3(vec2(at.y, -at.x) / 1.9, 7.0)).z, uNear);
        } else if (uNear > 0.0) {
            // Close by, single leaves can be told apart.
            vec4 twig = texture(uSurface, vec3(vec2(at.y, -at.x) / 19.0 + 0.4, 11.0), -0.8);
            leaf = vec4(mix(leaf.xy, twig.xy, uNear), mix(leaf.z, twig.z * twig.z * 1.7, uNear), mix(leaf.a, twig.a - 0.06, uNear));
        }
        if (!needles && vState.z < 1.0 && leaf.a < 0.42) discard;
        vec4 patches = texture(uNoise, vWorld.xy / 170.0);
        vec4 small = texture(uNoise, at / 6.0);
        // Every tree has a green of its own.
        vec3 tint = mix(vec3(0.036, 0.062, 0.016), vec3(0.082, 0.098, 0.024), smoothstep(0.3, 0.7, patches.g));
        if (needles) tint = tint * vec3(0.62, 0.84, 0.95) + vec3(0.0, 0.004, 0.004);
        if (uLook == 5) {
            // Autumn: every tree turns in its own colour.
            float when = chance(floor((vWorld.xy - vModel.xy) / 12.0) + 3.0);
            vec3 turned = when < 0.30 ? vec3(0.230, 0.110, 0.020) : when < 0.55 ? vec3(0.260, 0.175, 0.026) : when < 0.80 ? vec3(0.185, 0.050, 0.018) : tint * 1.1;
            tint = needles ? tint * vec3(1.25, 1.05, 0.85) : turned * (0.75 + 0.5 * patches.r);
        } else if (uLook == 3) {
            tint = needles ? vec3(0.090, 0.125, 0.034) : tint * vec3(1.5, 1.2, 0.8);
        } else if (uLook == 2) {
            tint = tint * vec3(1.05, 0.86, 0.72);
        }
        vec3 base = mix(tint, vec3(0.44, 0.48, 0.54), uSnow * smoothstep(0.1, 0.8, n.z));
        base *= 1.0 + 1.6 * vLook.y;
        base *= 1.25 * (0.10 + 1.60 * leaf.z) * (0.75 + 0.5 * small.g);
        // The crown is dark inside and at its lower side.
        base *= 0.30 + 0.70 * smoothstep(0.10, 0.80, ao);
        vec2 slope = (leaf.xy * 255.0 - 128.0) / 100.0;
        n = normalize(n + vec3(-slope.x, -slope.y, 0.0) * 0.9 + vec3(0.0, 0.0, 0.10));
        vec3 glow = vec3(vState.w / 255.0);
        if (vState.z > 0.0) base *= 1.0 - 0.9 * vState.z / 255.0;
        vec3 color = shade(base, vWorld, n, ao, 0.75, 0.0, glow) * 1.05;
        color += base * vec3(0.95, 1.0, 0.30) * 0.50 * ao * sunlight(vWorld, n) * overcast(vWorld.xy);
        oColor = finish(color, vWorld, 1.0);
        oColor.a = 1.0 - uMark;
        return;
    }
    if (dot(n, flatN) < 0.0) n = -n;

    vec3 facing = abs(n);
    vec2 pane = vec2(0.5);
    vec2 storey = vec2(0.0);
    float opening = 0.0;
    if (vRamp >= 39 && vRamp <= 46 && facing.z < 0.5) {
        // Walls of a city: a window every 4 units, a floor every 6. See cities.py.
        vec2 at = vec2(facing.x > facing.y ? vModel.y : vModel.x, vModel.z);
        storey = floor(at / vec2(4.0, 6.0));
        pane = fract(at / vec2(4.0, 6.0));
        vec2 px = fwidth(at) / vec2(4.0, 6.0);
        vec2 edge = smoothstep(vec2(0.22, 0.24) - px, vec2(0.22, 0.24) + px, pane) * smoothstep(vec2(0.78, 0.80) + px, vec2(0.78, 0.80) - px, pane);
        opening = edge.x * edge.y * step(6.0, vModel.z);
        if (vRamp >= 43 && opening > 0.5) discard; // Burnt out
    }
    bool top = facing.z > max(facing.x, facing.y);
    vec2 uv = top ? vModel.xy : facing.x > facing.y ? vModel.yz : vModel.xz;
    vec4 coarse = around(vModel, n, 1.0 / 46.0);
    vec4 fine = around(vModel, n, 1.0 / 9.0);

    vec3 base = vec3(0.45);
    float rough = 0.7, metal = 0.0, wear = 0.0, relief = 0.0, dirty = 1.0;
    vec3 glow = vec3(0.0);
float layer = -1.0, paint = 0.0;
    if (vRamp == 0) { layer = 0.0; paint = 0.8; 
        // Bare painted steel.
        vec3 s = plates(uv, vec2(11.0, 8.0), 0.028);
        base = vec3(0.170, 0.176, 0.180) * (0.92 + 0.16 * s.z);
        
        
        rough = 0.50; metal = 0.55; wear = 0.5;
    } else if (vRamp == 1) { layer = 0.0; paint = 1.0; 
        // Olive armour and sheet metal.
        vec3 s = plates(uv, vec2(12.0, 9.0), 0.030);
        base = mix(vec3(0.088, 0.094, 0.052), vec3(0.106, 0.106, 0.064), s.z);
        
        
        rough = 0.62; metal = 0.1; wear = 0.8;
    } else if (vRamp == 2) { layer = 0.0; paint = 0.9; 
        // Team paint: weathered, chipped down to the primer.
        vec3 s = plates(uv, vec2(10.0, 7.5), 0.028);
        base = uTeams[int(vState.x + 0.5)];
        // Sun and weather bleach paint in patches.
        base = mix(base, vec3(dot(base, vec3(0.33))), 0.06 + 0.16 * coarse.g) * (0.56 + 0.10 * s.z + 0.16 * coarse.a);
        
        
        rough = 0.55; metal = 0.0; wear = 1.0;
    } else if (vRamp == 3) { base = vec3(0.17, 0.105, 0.060); rough = 0.9; }
    else if (vRamp == 4) {
        // Glass; frames every few units.
        base = vec3(0.020, 0.045, 0.070) * (0.7 + 0.8 * coarse.g); rough = 0.10; metal = 0.5; dirty = 0.3;
        // Panes are never quite parallel, so every one mirrors another piece of the sky.
        vec2 pane = floor(uv / 4.5);
        n = normalize(n + (vec3(chance(pane), chance(pane + 7.0), 0.5) - 0.5) * 0.09);
        rough = 0.06; metal = 0.0;
        glow = heaven(reflect(normalize(vWorld - uEye), n), 0.1) * 0.24 * (0.3 + 0.7 * ao);
    }
    else if (vRamp == 5) { base = vec3(0.85, 0.32, 0.06); glow = base * (0.7 + 0.25 * sin(uTime * 5.0 + vWorld.x)); dirty = 0.0; }
    else if (vRamp == 6) { layer = 2.0; paint = 0.6; 
        // Sand coloured concrete with the marks of its boards.
        vec3 s = plates(uv, vec2(11.0, 3.0), 0.04);
        base = vec3(0.36, 0.295, 0.190) * (0.88 + 0.20 * s.z);
          rough = 0.85; wear = 0.15;
    }
    else if (vRamp == 7) { base = vec3(0.06, 0.55, 0.22); rough = 0.12; glow = base * 0.35; dirty = 0.0; }
    else if (vRamp == 8) { base = vec3(0.45, 0.10, 0.55); rough = 0.12; glow = base * 0.35; dirty = 0.0; }
    else if (vRamp == 10) {
        // Brick.
        vec3 s = plates(uv, vec2(1.9, 0.85), 0.06);
        base = mix(vec3(0.215, 0.085, 0.052), vec3(0.135, 0.062, 0.045), s.z) * (0.85 + 0.35 * fine.r);
        base = mix(base, vec3(0.24, 0.215, 0.18), s.x * 0.75);
        relief = -0.05 * s.x; rough = 0.92;
    } else if (vRamp == 11) {
        // Corrugated sheet; ribs run down the slope.
        float ribs = top ? vModel.x : uv.x;
        float px = fwidth(ribs);
        float fade = smoothstep(1.0, 0.3, px);
        relief = 0.11 * sin(ribs * 5.2) * fade;
        float sheet = floor(ribs / 6.04);
        float joint = groove(mod(ribs, 6.04) - 3.02, 0.05);
        base = vec3(0.190, 0.200, 0.200) * (0.82 + 0.30 * chance(vec2(sheet, 3.0))) * (1.0 - 0.4 * joint);
        base *= 1.0 + 0.16 * sin(ribs * 5.2 + 0.8) * fade;
        float rust = smoothstep(0.52, 0.80, coarse.g * 0.6 + fine.b * 0.45);
        base = mix(base, vec3(0.150, 0.066, 0.028), rust * 0.75);
        rough = mix(0.42, 0.9, rust); metal = 0.45 * (1.0 - rust);
    } else if (vRamp == 12) { layer = 2.0; paint = 0.75; 
        // Cast concrete: large slabs, water marks.
        vec3 s = plates(uv, vec2(12.0, 8.0), 0.07);
        base = vec3(0.250, 0.243, 0.225) * (0.86 + 0.18 * s.z) * 1.0;
        if (!top) base *= 0.80 + 0.30 * texture(uNoise, vec2(uv.x / 11.0, uv.y / 90.0)).g;
         rough = 0.9;
    } else if (vRamp == 13) {
        // Roofing felt with gravel.
        float lane = groove(mod(uv.y, 5.0) - 2.5, 0.06);
        base = vec3(0.092, 0.092, 0.090) * (0.65 + 0.8 * fine.a) * (1.0 - 0.35 * lane);
        relief = 0.05 * lane; rough = 0.95;
    } else if (vRamp == 14) { base = vec3(0.034, 0.032, 0.030) * (0.7 + 0.6 * fine.g); rough = 0.85; }
    else if (vRamp == 15) {
        // Gun metal.
        base = vec3(0.085, 0.090, 0.095); rough = 0.36; metal = 0.65; wear = 0.45;
    } else if (vRamp == 16) {
        // Lit windows.
        base = vec3(0.10, 0.08, 0.05); rough = 0.15; dirty = 0.0;
        glow = vec3(0.62, 0.40, 0.16) * (0.55 + 0.45 * chance(floor(vModel.xy / 3.0))) * (hurt > 0.0 ? 0.15 : 0.75) * (1.0 + 1.6 * uNight);
    } else if (vRamp == 17) {
        // Warning stripes.
        float band = fract((uv.x + uv.y) / 2.6);
        float px = fwidth((uv.x + uv.y) / 2.6);
        float dark = smoothstep(0.5 - px, 0.5 + px, band) * (1.0 - smoothstep(1.0 - px, 1.0, band));
        base = mix(vec3(0.60, 0.40, 0.035), vec3(0.030), dark); rough = 0.6; wear = 1.0;
    } else if (vRamp == 18) {
        // Ventilation slats.
        float at = fract(uv.y / 1.1);
        float fade = smoothstep(0.8, 0.25, fwidth(uv.y / 1.1));
        base = vec3(0.075, 0.078, 0.080) * mix(0.75, 0.35 + 1.3 * at, fade);
        relief = 0.22 * at * fade; rough = 0.5; metal = 0.4;
    } else if (vRamp == 19) { layer = 4.0; paint = 0.7; 
        // Rust red primer, pipes and tanks.
        base = mix(vec3(0.175, 0.062, 0.030), vec3(0.105, 0.052, 0.030), coarse.g); rough = 0.75; wear = 0.4;
    } else if (vRamp == 20) {
        // Whitewashed plaster.
        base = vec3(0.42, 0.40, 0.35) * (0.86 + 0.2 * coarse.g); rough = 0.93;
        float gone = smoothstep(0.62, 0.68, coarse.b * 0.65 + fine.r * 0.4);
        base = mix(base, vec3(0.19, 0.085, 0.055), gone * 0.8); relief = -0.08 * gone;
    } else if (vRamp == 21) {
        // Soil and ore in a loading space.
        base = vec3(0.30, 0.19, 0.055) * (0.45 + 1.1 * fine.g); rough = 0.7; metal = 0.25; relief = 0.35 * fine.g;
    }

    else if (vRamp == 22) {
        // Blades of grass take the light of the meadow around them.
        vec4 patches = texture(uNoise, vWorld.xy / 210.0);
        base = mix(vec3(0.066, 0.096, 0.027), vec3(0.118, 0.138, 0.044), smoothstep(0.35, 0.65, patches.r));
        base = mix(base, vec3(0.200, 0.170, 0.080), smoothstep(0.50, 0.75, patches.b) * 0.7);
        if (uLook == 5) base = mix(vec3(0.150, 0.110, 0.034), vec3(0.200, 0.100, 0.026), patches.r);
        if (uLook == 3) base = mix(vec3(0.240, 0.190, 0.090), vec3(0.170, 0.150, 0.066), patches.r);
        if (uLook == 4) base = vec3(0.060, 0.050, 0.044);
        if (uLook == 1 || uLook == 2) base *= vec3(1.0, 0.86, 0.75);
        base = mix(base, vec3(0.42, 0.46, 0.52), uSnow * 0.8) * (0.30 + 0.48 * vModel.z);
        n = normalize(n + vec3(0.0, 0.0, 2.5)); ao = 1.0; dirty = 0.0; rough = 0.8;
    } else if (vRamp == 23) { base = mix(vec3(0.135, 0.125, 0.110), vec3(0.46, 0.48, 0.52), uSnow * 0.6 * n.z) * (0.7 + 0.6 * fine.g) * (uLook == 4 ? vec3(0.42, 0.38, 0.38) : uLook == 3 ? vec3(1.5, 1.05, 0.70) : vec3(1.0)); rough = 0.95; dirty = 0.4; }

    else if (vRamp == 24) { layer = 1.0; paint = 1.0; 
        // Black armour steel, wet with oil.
        vec3 s = plates(uv, vec2(9.0, 6.5), 0.035);
        base = vec3(0.034, 0.035, 0.040) * (0.8 + 0.4 * s.z) * 1.0;
        
        rough = mix(0.52, 0.22, smoothstep(0.42, 0.62, coarse.b)); metal = 0.45; wear = 0.35; dirty = 0.55;
    } else if (vRamp == 25) { layer = 2.0; paint = 1.0; 
        // Black concrete in tall slabs, streaked by rust and soot.
        vec3 s = top ? plates(uv, vec2(17.0, 17.0), 0.12) : plates(uv, vec2(12.0, 30.0), 0.12);
        base = vec3(0.052, 0.054, 0.061) * (0.86 + 0.28 * s.z) * (1.0 - 0.7 * s.x);
        relief = -0.16 * s.x;
        if (!top) {
            float run = texture(uNoise, vec2(uv.x / 9.0, uv.y / 110.0)).b;
            base = mix(base, vec3(0.036, 0.030, 0.030), smoothstep(0.55, 0.75, run) * 0.55);
        }
        rough = 0.50; dirty = 0.35;
    } else if (vRamp == 26) { layer = 3.0; paint = 1.0; 
        // Black lacquered plates; the shine changes colour with the angle.
        float slope = 1.0 - max(dot(n, normalize(uEye - vWorld)), 0.0);
        base = mix(vec3(0.052, 0.054, 0.062), mix(vec3(0.120, 0.034, 0.045), vec3(0.036, 0.060, 0.090), coarse.g), slope * 0.9);
        rough = 0.30; metal = 0.35; wear = 0.25; dirty = 0.45;
    } else if (vRamp == 27) {
        // The red light of the machine, breathing slowly.
        base = vec3(0.30, 0.01, 0.01); dirty = 0.0;
        glow = vec3(1.9, 0.035, 0.022) * (0.70 + 0.30 * sin(uTime * 1.3 + vWorld.x * 0.02)) * (hurt > 0.0 ? 0.4 : 1.0);
    } else if (vRamp == 28) { layer = 4.0; paint = 1.0; 
        // Brass, polished where hands reach it.
        base = mix(vec3(0.62, 0.40, 0.13), vec3(0.28, 0.18, 0.075), smoothstep(0.40, 0.70, coarse.g));
        rough = 0.30; metal = 0.85; wear = 0.1; dirty = 0.45;
    } else if (vRamp == 29) { layer = 4.0; paint = 1.0; 
        // Copper with verdigris below the joints.
        float green = smoothstep(0.50, 0.72, coarse.b * 0.65 + fine.g * 0.35);
        base = mix(vec3(0.56, 0.215, 0.100), vec3(0.115, 0.255, 0.200), green * 0.75);
        rough = mix(0.34, 0.85, green); metal = 0.8 * (1.0 - green); dirty = 0.5;
    } else if (vRamp == 30) { layer = 5.0; paint = 1.0; 
        // Tent canvas: sewn lanes and folds.
        float seam = groove(mod(uv.x, 6.0) - 3.0, 0.07);
        float weave = sin(uv.x * 9.0) * sin(uv.y * 9.0) * smoothstep(0.5, 0.15, fwidth(uv.x));
        base = vec3(0.235, 0.205, 0.130) * (0.82 + 0.35 * coarse.g) * (1.0 - 0.35 * seam) * (1.0 + 0.10 * weave);
        relief = 0.25 * texture(uNoise, uv / vec2(8.0, 27.0)).g - 0.06 * seam; rough = 0.95;
    } else if (vRamp == 31) { layer = 0.0; paint = 1.0; 
        // Patchwork of riveted sheets from whatever was at hand.
        vec3 s = plates(uv, vec2(6.5, 5.0), 0.06);
        vec3 olive = vec3(0.100, 0.106, 0.056), sandy = vec3(0.225, 0.185, 0.115), bare = vec3(0.180, 0.180, 0.175);
        base = s.z < 0.52 ? olive : s.z < 0.80 ? sandy : s.z < 0.92 ? bare : vec3(0.165, 0.070, 0.040);
        base *= (0.85 + 0.30 * chance(vec2(s.z * 91.0, 2.0))) * (1.0 - 0.55 * s.x);
        relief = -0.10 * s.x + 0.12 * s.y + 0.06 * s.z; rough = 0.60; metal = 0.15; wear = 0.8;
    } else if (vRamp == 32) { layer = 6.0; paint = 1.0; 
        // Planks.
        vec3 s = plates(uv, vec2(14.0, 1.7), 0.06);
        float grain = texture(uNoise, vec2(uv.x / 21.0, uv.y / 1.6)).g;
        base = mix(vec3(0.180, 0.115, 0.062), vec3(0.120, 0.095, 0.072), s.z) * (0.65 + 0.7 * grain) * 1.0;
        relief = -0.07 * s.x + 0.04 * grain; rough = 0.9;
    } else if (vRamp == 34) {
        // Ore: dark rock shot through with raw gold.
        float vein = smoothstep(0.40, 0.58, coarse.b * 0.35 + fine.r * 0.65);
        base = mix(vec3(0.130, 0.085, 0.045), vec3(0.72, 0.45, 0.10), vein);
        rough = mix(0.8, 0.26, vein); metal = vein * 0.75; dirty = 0.25; relief = 0.12 * vein;
    } else if (vRamp == 35) { base = vec3(0.05, 0.25, 0.60); rough = 0.12; glow = base * 0.35; dirty = 0.0; }
    else if (vRamp == 36) { base = vec3(0.60, 0.12, 0.06); rough = 0.12; glow = base * 0.35; dirty = 0.0; }
    else if (vRamp == 37) { base = mix(vec3(0.62, 0.045, 0.030), vec3(0.42, 0.46, 0.52), uSnow); rough = 0.8; dirty = 0.0; ao = 1.0; }
    else if (vRamp >= 39 && vRamp <= 46) {
        int kind = (vRamp - 39) % 4;
        bool burnt = vRamp >= 43;
        layer = kind == 0 ? -1.0 : 2.0; paint = 0.55; rough = 0.92;
        if (kind == 0) {
            vec3 s = plates(uv, vec2(1.9, 0.85), 0.06);
            base = mix(vec3(0.230, 0.092, 0.056), vec3(0.145, 0.066, 0.048), s.z) * (0.85 + 0.35 * fine.r);
            base = mix(base, vec3(0.24, 0.215, 0.18), s.x * 0.7);
        } else {
            base = kind == 1 ? vec3(0.330, 0.265, 0.175) : kind == 2 ? vec3(0.215, 0.213, 0.205) : vec3(0.40, 0.375, 0.32);
            base *= 0.86 + 0.24 * coarse.g;
        }
        if (!top) {
            // Ledges between the floors, sills and lintels around the windows, soot below them.
            float px = fwidth(uv.y) / 6.0;
            float ledge = smoothstep(0.07 + px, 0.07 - px, pane.y);
            vec2 frame = abs(pane - vec2(0.5, 0.52)) - vec2(0.34, 0.33);
            float lintel = smoothstep(0.02, -0.02, max(frame.x, frame.y)) * (1.0 - opening);
            base = mix(base, vec3(0.33, 0.31, 0.27) * (0.8 + 0.3 * fine.g), max(ledge, lintel * 0.8));
            relief += 0.16 * ledge + 0.12 * lintel;
            base *= 1.0 - 0.30 * smoothstep(0.24, 0.05, pane.y) * smoothstep(0.35, 0.65, coarse.b);
        }
        if (burnt) {
            // Soot above the holes, plaster that came off, brick below it.
            float soot = smoothstep(0.62, 1.0, pane.y) * smoothstep(0.42, 0.10, abs(pane.x - 0.5)) * chance(storey + 3.0);
            float off = smoothstep(0.50, 0.58, coarse.b * 0.6 + fine.r * 0.45);
            base = mix(base, vec3(0.170, 0.080, 0.055) * (0.7 + 0.6 * fine.g), kind == 0 ? 0.0 : off * 0.85);
            base *= (0.62 + 0.5 * coarse.r) * (1.0 - 0.80 * soot);
            relief -= 0.10 * off;
        } else if (opening > 0.0) {
            // Panes: they mirror the sky by day, some are lit at night.
            vec2 house = floor((vWorld.xy - vModel.xy) / 24.0);
            float who = chance(storey + house * 0.37);
            vec2 cross_ = abs(pane - vec2(0.5, 0.60));
            float bars = max(smoothstep(0.035, 0.015, cross_.x), smoothstep(0.022, 0.008, cross_.y)) * smoothstep(1.2, 0.4, fwidth(uv.x) * 4.0);
            vec3 glass = vec3(0.018, 0.030, 0.042) * (0.5 + who);
            glass = mix(glass, vec3(0.24, 0.20, 0.14), smoothstep(0.75, 0.78, who) * step(pane.y, 0.30 + 1.6 * fract(who * 17.0)) * 0.6); // Curtains
            base = mix(base, mix(glass, vec3(0.30, 0.27, 0.22), bars), opening);
            rough = mix(rough, 0.08, opening * (1.0 - bars)); paint *= 1.0 - opening;
            vec3 tilted = normalize(n + (vec3(chance(storey), chance(storey + 7.0), 0.5) - 0.5) * 0.10);
            glow += heaven(reflect(normalize(vWorld - uEye), tilted), 0.1) * 0.20 * opening * (1.0 - bars);
            float lamp = step(1.0 - mix(0.05, 0.42, uNight), fract(who * 7.31 + 0.13));
            glow += mix(vec3(1.05, 0.62, 0.24), vec3(0.75, 0.80, 0.70), step(0.8, fract(who * 31.0))) * lamp * mix(0.25, 1.05, uNight) * opening * (1.0 - 0.8 * bars) * (0.6 + 0.4 * pane.y);
        }
    } else if (vRamp == 47) {
        // Bark, darker in its furrows.
        float ring = texture(uNoise, vec2(uv.x / 3.0, uv.y / (uLook == 3 ? 1.2 : 14.0))).g;
        base = mix(vec3(0.062, 0.050, 0.042), vec3(0.150, 0.112, 0.078), uLook == 3 ? 0.45 + 0.55 * ring : ring * 0.6);
        relief = 0.10 * ring; rough = 0.95; dirty = 0.3;
    } else if (vRamp == 48) {
        // Cactus: ribs with pale thorns.
        float rib = 0.5 + 0.5 * sin(atan(n.y, n.x) * 12.0);
        base = mix(vec3(0.030, 0.062, 0.026), vec3(0.085, 0.130, 0.050), rib) * (0.8 + 0.4 * fine.g);
        base = mix(base, vec3(0.45, 0.42, 0.30), smoothstep(0.80, 0.95, rib) * step(0.72, texture(uNoise, uv / 2.0).r) * 0.7);
        rough = 0.7; dirty = 0.1;
    }
    else if (vRamp == 33) { base = vec3(0.60, 0.52, 0.34); rough = 0.2; dirty = 0.2; glow = vec3(0.30, 0.20, 0.08); }

    vec4 art = vec4(0.5, 0.5, 0.5, 0.0);
    if (layer >= 0.0) {
        // Painted detail: bumps, dirt, and a mask for bare metal, cracks or glowing tracks.
        vec2 at = top ? uv : vec2(uv.x + (facing.x > facing.y ? 11.0 : 0.0), -uv.y);
        art = texture(uSurface, vec3(at / 32.0, layer));
        vec2 slope = (art.xy * 255.0 - 128.0) / 100.0 * paint * 1.5;
        vec3 u = top || facing.y >= facing.x ? vec3(vTurn.x, -vTurn.y, 0.0) : vec3(vTurn.y, vTurn.x, 0.0);
        vec3 w = top ? vec3(vTurn.y, vTurn.x, 0.0) : vec3(0.0, 0.0, -1.0);
        n = normalize(n - u * slope.x - w * slope.y);
        base *= mix(1.0, pow(art.z * 2.0, 1.35), paint);
        rough = clamp(rough + (0.5 - art.z) * 0.55 * paint, 0.08, 1.0);
        if (uNear > 0.0) {
            // The same material once more, much finer: dents, brush strokes and pores.
            vec4 pore = texture(uSurface, vec3(vec2(at.y, -at.x) / 7.3 + 0.21, layer));
            vec2 dent = (pore.xy * 255.0 - 128.0) / 100.0 * paint * 0.55 * uNear;
            n = normalize(n - u * dent.y + w * dent.x);
            base *= mix(1.0, 0.62 + 0.76 * pore.z, paint * 0.55 * uNear);
            rough = clamp(rough + (0.5 - pore.z) * 0.30 * uNear, 0.08, 1.0);
        }
        if (layer < 0.5) {
            // Worn edges and scratches show the steel, rust creeps around them.
            float bare = art.w * paint * (vRamp == 0 ? 0.5 : 1.0);
            base = mix(base, vec3(0.115, 0.052, 0.026), smoothstep(0.05, 0.45, bare) * 0.55);
            base = mix(base, vec3(0.255, 0.250, 0.240), smoothstep(0.45, 0.85, bare) * 0.85);
            metal = mix(metal, 0.7, smoothstep(0.45, 0.85, bare)); rough = mix(rough, 0.38, smoothstep(0.45, 0.85, bare));
        } else if (layer > 2.5 && layer < 3.5) {
            glow += vec3(1.5, 0.045, 0.03) * art.w * (0.6 + 0.4 * sin(uTime * 1.3 + vWorld.x * 0.02)) * (hurt > 0.0 ? 0.3 : 1.0);
        } else if (layer < 1.5) {
            // The machine thinks: light runs along the tracks.
            float pulse = 0.35 + 0.65 * smoothstep(0.55, 1.0, sin(uTime * 1.6 - (at.x + at.y) * 0.32));
            glow += vec3(1.7, 0.05, 0.03) * art.w * pulse * (hurt > 0.0 ? 0.3 : 1.0);
        } else if (layer > 3.5 && layer < 4.5 && vRamp != 19) {
            float green = art.w * (vRamp == 29 ? 0.8 : 0.35);
            base = mix(base, vec3(0.110, 0.240, 0.190), green); metal *= 1.0 - green; rough = mix(rough, 0.85, green);
        }
        wear *= 0.35;
    }

    if (vRamp == 7 || vRamp == 8 || vRamp == 35 || vRamp == 36) {
        // Crystals gather the light in their tips.
        float tip = smoothstep(0.0, 5.0, vModel.z);
        base *= 0.35 + 0.65 * tip; glow *= 0.2 + 1.5 * tip * tip;
    }
    base *= 1.0 + 1.5 * vLook.y;
    base *= 0.80 + 0.40 * coarse.r;
    base *= 0.90 + 0.20 * fine.g;
    rough = clamp(rough + (coarse.b - 0.5) * 0.35, 0.08, 1.0);
    // Scratches and grain that only show from close by.
    vec4 grit = around(vModel, n, 1.0 / 3.1);
    float scratch = texture(uNoise, vec2(uv.x / 2.3, uv.y / 31.0)).r;
    base *= mix((0.86 + 0.28 * grit.a) * (0.94 + 0.12 * scratch), 1.0, uNear * 0.5);
    rough = clamp(rough + (grit.g - 0.5) * 0.22 + (scratch - 0.5) * 0.15, 0.08, 1.0);
    relief += 0.035 * grit.a * min(1.0, rough * 1.4);
    if (dirty > 0.0) {
        // Grime settles unevenly over everything.
        float grime = smoothstep(0.42, 0.80, coarse.r * 0.45 + fine.b * 0.30 + coarse.a * 0.25);
        base = mix(base, vec3(0.062, 0.054, 0.042), grime * 0.42 * dirty);
        // Rain streaks on walls, oil on flat parts, dust near the ground, soot in corners.
        if (!top) {
            float streak = texture(uNoise, vec2(uv.x / 7.0, uv.y / 70.0)).a;
            base *= 1.0 - 0.38 * dirty * smoothstep(0.50, 0.78, streak);
        } else {
            base *= 1.0 - 0.30 * dirty * smoothstep(0.56, 0.76, coarse.a * 0.7 + fine.a * 0.3);
        }
        float dust = smoothstep(7.0, 0.0, vModel.z) * (0.25 + 0.6 * coarse.g);
        base = mix(base, vec3(0.128, 0.105, 0.072), dust * 0.70 * dirty * (1.0 - metal * 0.3));
        base = mix(vec3(0.030, 0.027, 0.022), base, 0.30 + 0.70 * smoothstep(0.15, 0.75, ao));
        // Chips: open edges are worn down to primer and steel.
        float open = smoothstep(0.80, 0.98, ao) * 0.16;
        float chip = smoothstep(0.83, 0.88, fine.r * 0.62 + coarse.b * 0.38 + open) * wear;
        base = mix(base, vec3(0.165, 0.150, 0.135), chip * 0.75);
        metal = mix(metal, 0.6, chip * 0.6);
        relief -= 0.02 * chip;
    }

    // The relief tilts the normal (after Mikkelsen: bumps without texture coordinates).
    float hx = dFdx(relief), hy = dFdy(relief);
    vec3 r1 = cross(dy, n), r2 = cross(n, dx);
    float det = dot(dx, r1);
    vec3 tilt = sign(det) * (hx * r1 + hy * r2);
    n = normalize(abs(det) * n - clamp(tilt, -abs(det) * 1.2, abs(det) * 1.2));
    n = normalize(n + (vec3(fine.r, fine.g, fine.b) - 0.5) * 0.12);

    if (hurt > 0.0) {
        float hole = smoothstep(0.62, 0.40, coarse.g * 0.7 + fine.r * 0.3 + (1.0 - hurt) * 0.25);
        base = mix(base, vec3(0.018, 0.016, 0.014), hole * 0.9);
        rough = mix(rough, 1.0, hole);
        glow += vec3(1.6, 0.42, 0.06) * smoothstep(0.80, 0.95, hole * fine.b * 1.6) * (0.6 + 0.4 * sin(uTime * 3.0 + vWorld.y));
    }
    if (vState.z > 0.0) {
        float burn = vState.z / 255.0;
        base *= 1.0 - 0.9 * burn;
        glow += vec3(2.2, 0.75, 0.10) * smoothstep(0.55, 0.85, fine.b + 0.25 * sin(uTime * 9.0 + vModel.z)) * pow(1.0 - abs(2.0 * burn - 0.9), 2.0);
    }
    glow += vec3(vState.w / 255.0);
    bool wild = vRamp == 21 || vRamp == 22 || vRamp == 23 || vRamp == 34 || vRamp == 37;
    oColor = finish(shade(base, vWorld, n, ao, rough, metal, glow), vWorld, 1.0);
    if (wild) oColor.a = 1.0 - uMark;
}
)";

static const char SHADOW_VERTEX[] = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 4) in vec4 iPlace;
layout(location = 5) in vec4 iTurn;
uniform mat4 uView;
void main()
{
    vec3 m = aPosition / 64.0;
    m.z *= iTurn.z;
    m *= iPlace.w;
    gl_Position = uView * vec4(vec3(m.x * iTurn.x + m.y * iTurn.y, -m.x * iTurn.y + m.y * iTurn.x, m.z) + iPlace.xyz, 1.0);
}
)";

static const char SHADOW_FRAGMENT[] = "void main() {}\n";

static const char GROUND_VERTEX[] = R"(
layout(location = 0) in vec3 aPosition;  // cells / 5 and height * 16
layout(location = 1) in vec4 aKind;      // water, rock, road, rough
layout(location = 2) in vec2 aTilt;      // normal, x and y
uniform sampler2D uSight;
uniform mat4 uView;
uniform vec2 uChunk;
out vec3 vWorld;
out vec4 vKind;
out vec2 vTilt;
void main()
{
    vWorld = vec3(aPosition.xy * 4.8 + uChunk, aPosition.z / 16.0);
    // Land that nobody has seen is flat, or shadows in its corners would give it away.
    vec2 at = vWorld.xy / (24.0 * 128.0);
    float seen = 0.0;
    for (int i = 0; i < 9; i++) {
        seen = max(seen, textureLod(uSight, at + vec2(float(i % 3) - 1.0, float(i / 3) - 1.0) * 0.6 / 128.0, 0.0).r);
    }
    vWorld.z *= smoothstep(0.0, 0.2, seen);
    vKind = aKind;
    vTilt = aTilt;
    gl_Position = uView * vec4(vWorld, 1.0);
}
)";

static const char GROUND_FRAGMENT[] = R"(
uniform int uTheater;
uniform sampler2DArray uSurface; // See assetgen/ground_textures.py for the layers from 7 on.
in vec3 vWorld;
in vec4 vKind;
in vec2 vTilt;
out vec4 oColor;

// Slopes, brightness and height of a painted ground. Two copies that lie differently hide that it repeats.
vec4 cover(vec2 p, float layer, float other)
{
    vec4 a = texture(uSurface, vec3(p / 64.0, layer));
    vec4 b = texture(uSurface, vec3(vec2(-p.y, p.x) / 71.0 + 0.37, layer));
    a.xy = (a.xy * 255.0 - 128.0) / 100.0;
    b.xy = (b.xy * 255.0 - 128.0) / 100.0;
    b.xy = vec2(b.y, -b.x);
    return mix(a, b, smoothstep(0.42, 0.58, other + (a.a - b.a) * 0.12));
}

void main()
{
    vec3 p = vWorld;
    vec3 n = normalize(cross(dFdx(p), dFdy(p)));
    if (n.z < 0.0) n = -n;
    if (uTheater != 2) n = normalize(vec3(vTilt, sqrt(max(0.0, 1.0 - dot(vTilt, vTilt)))));
    vec4 huge = texture(uNoise, p.xy / 900.0);
    vec4 big = texture(uNoise, p.xy / 210.0);
    vec4 mid = 0.5 * texture(uNoise, p.xy / 57.0) + 0.5 * texture(uNoise, vec2(p.x * 0.6 + p.y * 0.8, p.y * 0.6 - p.x * 0.8) / 83.0);
    mid = (mid - 0.5) * 1.35 + 0.5;
    vec4 fine = texture(uNoise, p.xy / 11.0);

    vec4 turf = cover(p.xy, 7.0, big.a), dust = cover(p.xy, 8.0, big.b), grain = cover(p.xy, 10.0, big.g);
    // Rock on slopes is seen from the south, the east and above, whichever fits.
    vec3 side = pow(abs(n), vec3(4.0)) + 1e-4;
    side /= side.x + side.y + side.z;
    vec4 east = texture(uSurface, vec3(vec2(p.y, -p.z * 1.3) / 58.0, 9.0));
    vec4 south = texture(uSurface, vec3(vec2(p.x, -p.z * 1.3) / 58.0 + 0.31, 9.0));
    vec4 above = texture(uSurface, vec3(p.xy / 58.0, 9.0));
    vec4 slab = east * side.x + south * side.y + above * side.z;
    east.xy = (east.xy * 255.0 - 128.0) / 100.0;
    south.xy = (south.xy * 255.0 - 128.0) / 100.0;
    above.xy = (above.xy * 255.0 - 128.0) / 100.0;
    vec3 rugged = vec3(0.0, east.x, -east.y) * side.x + vec3(south.x, 0.0, -south.y) * side.y + vec3(above.xy, 0.0) * side.z;

    // Meadow: greens and straw in patches, darker between the tufts.
    vec3 grass = mix(vec3(0.050, 0.074, 0.021), vec3(0.086, 0.106, 0.034), smoothstep(0.35, 0.65, big.r));
    grass = mix(grass, vec3(0.036, 0.055, 0.022), smoothstep(0.50, 0.70, big.g) * 0.85);
    grass = mix(grass, vec3(0.124, 0.120, 0.052), smoothstep(0.50, 0.78, huge.b * 0.45 + mid.b * 0.55) * 0.62);
    grass = mix(grass, grass * vec3(1.35, 1.18, 0.80), smoothstep(1.0, 1.6, turf.z * 2.0) * 0.6);
    grass *= 1.12 * pow(turf.z * 2.0, 1.05) * (0.86 + 0.28 * mid.r);
    vec3 soil = mix(vec3(0.138, 0.100, 0.054), vec3(0.084, 0.062, 0.037), mid.g);
    // Stones in the soil are grey.
    soil = mix(soil, vec3(dot(soil, vec3(0.34))) * vec3(1.12, 1.05, 0.92), smoothstep(1.05, 1.5, dust.z * 2.0) * 0.8) * pow(dust.z * 2.0, 1.15);
    vec3 stone = mix(vec3(0.205, 0.172, 0.134), vec3(0.118, 0.104, 0.090), smoothstep(0.35, 0.65, mid.b)) * pow(slab.z * 2.0, 1.2) * 1.15;
    vec3 beach = mix(vec3(0.345, 0.272, 0.165), vec3(0.290, 0.222, 0.132), mid.b) * grain.z * 2.0;
    float rough = 0.95;
    vec2 slope = turf.xy * 0.75;
    float height = turf.a, ao = 0.60 + 0.40 * turf.a;
    if (uLook == 5) {
        // Autumn: yellow grass under fallen leaves.
        grass = mix(grass * vec3(1.45, 1.06, 0.80), vec3(0.128, 0.098, 0.050) * turf.z * 2.0, 0.35);
        float fallen = smoothstep(0.50, 0.70, fine.b * 0.55 + mid.r * 0.45);
        vec3 leaf = fine.r > 0.55 ? vec3(0.210, 0.090, 0.020) : fine.g > 0.5 ? vec3(0.250, 0.160, 0.030) : vec3(0.120, 0.050, 0.020);
        grass = mix(grass, leaf * (0.6 + 0.8 * turf.z), fallen * 0.55);
    }
    if (uTheater == 1) {
        grass = mix(vec3(0.33, 0.395, 0.490), vec3(0.53, 0.56, 0.60), smoothstep(0.3, 0.7, big.r * 0.6 + mid.a * 0.4)) * (0.30 + 1.40 * grain.z) * (0.92 + 0.16 * fine.a);
        slope = grain.xy * 0.9;
        height = grain.a;
        ao = 0.80 + 0.20 * grain.a;
        beach = mix(grass, stone, 0.35);
        rough = 0.62;
    } else if (uLook == 1 || uLook == 2) {
        // Streets and squares: slabs with moss in the joints, whole quarters of cobbles.
        bool cobbled = big.b > 0.52; // Whole quarters, with worn edges
        vec2 size = cobbled ? vec2(2.7, 2.2) : vec2(8.0, 8.0);
        vec2 q = p.xy / size;
        q.x += 0.5 * mod(floor(q.y), 2.0);
        vec2 rim = (0.5 - abs(fract(q) - 0.5)) * size;
        float px = fwidth(p.x) + fwidth(p.y);
        float joint = smoothstep(0.10 + px * 0.6, 0.10 - px * 0.2, min(rim.x, rim.y)) * min(1.0, 0.55 / max(px, 0.55));
        float each = fract(sin(dot(floor(q), vec2(41.31, 289.97))) * 43758.5453);
        vec3 flag = mix(vec3(0.150, 0.146, 0.138), vec3(0.205, 0.196, 0.178), each) * (cobbled ? vec3(0.95, 0.93, 0.92) : vec3(1.0));
        flag *= (0.62 + 0.70 * dust.z) * (0.88 + 0.24 * mid.r);
        vec3 moss = mix(vec3(0.050, 0.058, 0.030), vec3(0.070, 0.062, 0.050), mid.g);
        grass = mix(flag, moss, joint * (cobbled ? 0.55 : 0.75));
        // Cracked and worn away here and there; in the ruins under dust and splinters.
        float worn = smoothstep(uLook == 2 ? 0.44 : 0.66, uLook == 2 ? 0.66 : 0.80, mid.a * 0.6 + big.r * 0.4);
        grass = mix(grass, vec3(dot(soil, vec3(0.4))) * (uLook == 2 ? vec3(1.22, 1.08, 0.90) : vec3(1.0, 0.90, 0.74)), worn * 0.85);
        if (uLook == 2) grass = mix(grass, vec3(0.036, 0.033, 0.031), smoothstep(0.60, 0.80, big.g) * 0.7);
        slope = dust.xy * mix(0.28, 0.8, worn);
        height = 0.5;
        ao = 0.80 + 0.20 * dust.a;
        rough = 0.85;
    } else if (uLook == 3) {
        // Desert: ripples that the wind drew, darker gravel between the dunes.
        float wind = p.x * 0.35 + p.y * 0.94 + (big.g - 0.5) * 60.0 + (mid.g - 0.5) * 14.0;
        float ripple = sin(wind * 1.05) * 0.5 + 0.5;
        float fade = smoothstep(2.4, 0.7, fwidth(wind));
        grass = mix(vec3(0.400, 0.268, 0.142), vec3(0.480, 0.345, 0.200), big.r) * (0.55 + 0.90 * grain.z) * (1.0 - 0.13 * ripple * fade);
        grass = mix(grass, vec3(0.270, 0.170, 0.096) * (0.45 + 1.1 * dust.z), smoothstep(0.54, 0.72, huge.b * 0.4 + mid.b * 0.6) * 0.65);
        soil = mix(vec3(0.270, 0.160, 0.088), vec3(0.330, 0.215, 0.120), mid.g) * pow(dust.z * 2.0, 1.1);
        stone = mix(vec3(0.360, 0.185, 0.092), vec3(0.240, 0.125, 0.070), smoothstep(0.35, 0.65, mid.b)) * pow(slab.z * 2.0, 1.1) * (0.88 + 0.24 * smoothstep(-0.3, 0.3, sin(p.z * 1.3 + mid.r * 3.0)));
        beach = mix(vec3(0.42, 0.32, 0.18), vec3(0.200, 0.190, 0.080), smoothstep(0.15, 0.40, vKind.x)) * grain.z * 2.0;
        slope = grain.xy * 0.8 + vec2(0.35, 0.94) * cos(wind * 1.05) * 0.14 * fade;
        height = grain.a;
        ao = 0.85 + 0.15 * grain.a;
    } else if (uLook == 4) {
        // Volcano: black ash and slag.
        grass = mix(vec3(0.034, 0.030, 0.030), vec3(0.060, 0.050, 0.046), big.r) * (0.40 + 1.2 * dust.z);
        grass = mix(grass, vec3(0.098, 0.060, 0.044) * (0.5 + dust.z), smoothstep(0.50, 0.75, mid.b * 0.6 + huge.g * 0.4) * 0.6);
        grass = mix(grass, vec3(0.130, 0.126, 0.120) * (0.5 + grain.z), smoothstep(0.60, 0.80, big.g) * 0.28);
        soil = mix(vec3(0.080, 0.052, 0.040), vec3(0.048, 0.038, 0.034), mid.g) * pow(dust.z * 2.0, 1.1);
        stone = mix(vec3(0.062, 0.054, 0.052), vec3(0.036, 0.032, 0.034), mid.b) * pow(slab.z * 2.0, 1.3) * 1.2;
        beach = vec3(0.040, 0.030, 0.028) * (0.5 + dust.z);
        slope = dust.xy * 1.0;
        height = dust.a;
        ao = 0.60 + 0.40 * dust.a;
    } else if (uTheater == 2) {
        vec2 tile = abs(fract(p.xy / 24.0) - 0.5);
        float seam = smoothstep(0.485, 0.497, max(tile.x, tile.y));
        // Riveted plates of steel, worn bright where people walk, with rust and oil.
        float plate = fract(sin(dot(floor(p.xy / 24.0), vec2(41.31, 289.97))) * 43758.5453);
        vec4 steel = texture(uSurface, vec3((plate > 0.5 ? p.yx : p.xy) / 32.0 + plate, 0.0));
        vec2 corner = abs(tile - vec2(0.43));
        float rivet = smoothstep(0.035, 0.020, length(corner));
        grass = mix(vec3(0.052, 0.054, 0.054), vec3(0.076, 0.076, 0.070), plate) * (0.35 + 1.3 * steel.z);
        grass = mix(grass, vec3(0.150, 0.146, 0.138), steel.w * 0.45);
        grass = mix(grass, vec3(0.062, 0.040, 0.024), smoothstep(0.55, 0.85, mid.b * 0.6 + fine.b * 0.4) * 0.6);
        grass *= 1.0 - 0.35 * smoothstep(0.50, 0.80, big.g);
        grass = mix(grass * (1.0 - 0.75 * seam), vec3(0.15, 0.12, 0.08), rivet * 0.7);
        slope = (steel.xy * 255.0 - 128.0) / 100.0 * 0.6;
        ao = 1.0;
        rough = 0.55;
    }

    vec4 blade = vec4(0.5), crumb = vec4(0.5);
    vec2 bladeTilt = vec2(0.0), crumbTilt = vec2(0.0);
    if (uNear > 0.0 && uTheater != 2) {
        // Single blades, crumbs and grains.
        blade = texture(uSurface, vec3(vec2(p.x * 0.93 + p.y * 0.37, p.y * 0.93 - p.x * 0.37) / 21.0, uTheater == 1 || uLook == 3 ? 10.0 : uLook == 0 || uLook == 5 ? 7.0 : 8.0));
        crumb = texture(uSurface, vec3(vec2(p.x * 0.79 - p.y * 0.61, p.y * 0.79 + p.x * 0.61) / 17.0, 8.0));
        bladeTilt = (blade.xy * 255.0 - 128.0) / 100.0 * uNear;
        crumbTilt = (crumb.xy * 255.0 - 128.0) / 100.0 * uNear;
        grass *= mix(1.0, 0.30 + 1.40 * blade.z, 0.62 * uNear);
        soil *= mix(1.0, 0.35 + 1.30 * crumb.z, 0.70 * uNear);
        slope += bladeTilt * 0.55;
    }
    vec3 base = grass;
    // Where two kinds of ground meet, the higher one shows: grass between stones instead of a soft fade.
    float bare = uLook != 0 && uLook != 5 ? 0.0 : uTheater == 0 ? smoothstep(0.58, 0.80, mid.a * 0.7 + big.r * 0.3) * 0.72 : uTheater == 1 ? smoothstep(0.66, 0.80, mid.b * 0.6 + big.b * 0.4) * 0.8 : 0.0;
    float dirt = max(bare, smoothstep(0.22, 0.70, vKind.w + (mid.g - 0.5) * 0.6));
    dirt = smoothstep(-0.22, 0.22, dirt * 1.7 - 0.85 + (dust.a - height) * 0.55);
    base = mix(base, soil, dirt);
    slope = mix(slope, dust.xy * 0.9 + crumbTilt * 0.7, dirt);
    ao = mix(ao, 0.62 + 0.38 * dust.a, dirt);
    float track = smoothstep(0.24, 0.66, vKind.z + (mid.r - 0.5) * 0.3);
    track = smoothstep(-0.12, 0.12, track * 1.8 - 0.9 + (dust.a - height) * 0.45);
    // Roads are packed hard and light, with loose stones on them.
    vec3 lane = mix(vec3(0.172, 0.146, 0.112), vec3(0.126, 0.102, 0.075), smoothstep(0.35, 0.70, mid.b)) * (0.45 + 1.10 * dust.z) * mix(1.0, 0.45 + 1.10 * crumb.z, 0.6 * uNear);
    if (uLook == 1 || uLook == 2) {
        // Asphalt, mended many times, with cracks.
        float mended = smoothstep(0.62, 0.64, texture(uNoise, floor(p.xy / vec2(19.0, 11.0)) * 0.193).g);
        lane = mix(vec3(0.060, 0.061, 0.063), vec3(0.069, 0.069, 0.069), mended) * (0.55 + 0.90 * dust.z) * (0.85 + 0.30 * big.g);
        lane *= 1.0 - 0.55 * smoothstep(0.030, 0.010, abs(mid.r - 0.5)) * (uLook == 2 ? 1.0 : 0.5);
        if (uLook == 2) lane = mix(lane, vec3(0.120, 0.110, 0.097) * (0.5 + dust.z), smoothstep(0.42, 0.78, mid.a * 0.5 + big.a * 0.5) * 0.55);
    } else if (uLook == 3) {
        lane *= vec3(1.75, 1.35, 0.95);
    } else if (uLook == 4) {
        lane = vec3(0.105, 0.088, 0.078) * (0.45 + 1.10 * dust.z);
    } else if (uLook == 5) {
        lane *= vec3(1.05, 0.92, 0.80);
    }
    base = mix(base, lane, track);
    slope = mix(slope, dust.xy * 0.65 + crumbTilt * 0.6, track);
    ao = mix(ao, 0.75 + 0.25 * dust.a, track);
    float shore = smoothstep(-0.12, 0.12, smoothstep(0.04, 0.40, vKind.x + (mid.g - 0.5) * 0.16) * 1.8 - 0.9 + (grain.a - height) * 0.35);
    base = mix(base, beach, shore);
    slope = mix(slope, grain.xy * 0.9, shore);
    ao = mix(ao, 1.0, shore);
    // Wet sand and the bottom of the sea.
    float wet = smoothstep(0.36, 0.50, vKind.x);
    base = mix(base, vec3(0.055, 0.060, 0.050), smoothstep(0.50, 0.85, vKind.x));
    base *= 1.0 - 0.50 * wet;
    rough = mix(rough, 0.35, wet * step(vKind.x, 0.7));
    float steep = smoothstep(0.93, 0.76, n.z + (slab.a - 0.5) * 0.16 + (mid.r - 0.5) * 0.10) * step(0.02, vKind.y);
    if (uTheater == 2 && p.z > 0.05) {
        // Panels with a brass rail on the sides, bare dark concrete on top.
        float along = abs(fract((p.x + p.y) / 12.0) - 0.5);
        vec3 panel = vec3(0.075, 0.088, 0.078) * (0.75 + 0.5 * fine.r) * (1.0 - 0.6 * smoothstep(0.46, 0.49, along));
        panel = mix(panel, vec3(0.36, 0.23, 0.09), smoothstep(1.1, 0.6, abs(p.z - 10.5)));
        panel *= 0.45 + 0.55 * smoothstep(0.0, 5.0, p.z);
        base = mix(panel, vec3(0.026, 0.027, 0.030) * (0.7 + 0.6 * mid.g), smoothstep(14.0, 14.9, p.z));
        rough = 0.7;
        steep = 0.0;
        slope = vec2(0.0);
    }
    vec3 fire = vec3(0.0);
    if (uLook == 1 || uLook == 2) {
        // Pavement around the houses, with a kerb.
        float walk = smoothstep(0.30, 0.34, vKind.y);
        vec2 rim = (0.5 - abs(fract(p.xy / 6.0) - 0.5)) * 6.0;
        float px = fwidth(p.x) + fwidth(p.y);
        float joint = smoothstep(0.08 + px * 0.6, 0.08, min(rim.x, rim.y)) * min(1.0, 0.5 / max(px, 0.5));
        float each = fract(sin(dot(floor(p.xy / 6.0), vec2(12.98, 78.23))) * 43758.5453);
        vec3 slabs = vec3(0.245, 0.236, 0.214) * (0.80 + 0.22 * each) * (0.62 + 0.70 * grain.z) * (1.0 - 0.5 * joint);
        if (uLook == 2) slabs = mix(slabs * 0.66, vec3(dot(soil, vec3(0.4))) * vec3(1.22, 1.08, 0.90), smoothstep(0.40, 0.62, mid.a));
        base = mix(base, slabs, walk);
        base = mix(base, vec3(0.30, 0.29, 0.27) * (0.7 + 0.5 * fine.g) * (uLook == 2 ? 0.55 : 0.85), smoothstep(0.26, 0.30, vKind.y) * smoothstep(0.42, 0.38, vKind.y));
        slope *= 1.0 - 0.6 * walk;
        steep = 0.0;
    } else if (uLook == 4) {
        // Embers in cracks near the lava and in the rough.
        float crack = 1.0 - smoothstep(0.0, 0.035, abs(texture(uNoise, p.xy / 74.0 + 0.3).r + (fine.g - 0.5) * 0.10 - 0.5));
        float hot = max(smoothstep(0.10, 0.42, vKind.x), 0.75 * smoothstep(0.35, 0.8, vKind.w)) * (1.0 - track);
        fire = vec3(1.9, 0.42, 0.05) * crack * hot * (0.65 + 0.35 * sin(uTime * 0.9 + p.x * 0.05 + p.y * 0.03));
    }
    base = mix(base, stone, steep);
    ao = mix(ao, 0.45 + 0.55 * slab.a, steep);
    if (uWet > 0.0 && uTheater == 0) {
        // Rain darkens the ground and fills the hollows.
        float pool = smoothstep(uLook == 1 || uLook == 2 ? 0.60 : 0.52, uLook == 1 || uLook == 2 ? 0.70 : 0.64, mid.g * 0.55 + big.a * 0.45 + (0.5 - height) * 0.10) * uWet * (1.0 - steep) * smoothstep(0.94, 0.99, n.z);
        base *= mix(1.0, 0.80, uWet);
        rough = mix(rough, 0.55, uWet * 0.8);
        base = mix(base, base * 0.45, pool);
        rough = mix(rough, 0.10, pool);
        slope *= 1.0 - 0.92 * pool;
        fine.rg = mix(fine.rg, vec2(0.5) + (texture(uNoise, p.xy / 7.0 + uTime * 0.21).rg - 0.5) * 0.35 * uRain, pool);
    }
    n = normalize(n - (vec3(slope, 0.0) + (vec3(fine.r, fine.g, 0.5) - 0.5) * vec3(0.25, 0.25, 0.0)) * (1.0 - steep)
                  - rugged * 1.1 * steep);
    base *= 0.82 + 0.36 * fine.a;
    oColor = finish(shade(base, p, n, ao, rough, 0.0, fire), p, 1.0);
    if (uTheater != 2 || p.z < 0.05) oColor.a = 1.0 - uMark;
}
)";

static const char WATER_VERTEX[] = R"(
layout(location = 0) in vec2 aCorner;
uniform mat4 uView;
out vec3 vWorld;
void main()
{
    vWorld = vec3(aCorner * 3072.0, -2.2);
    gl_Position = uView * vec4(vWorld, 1.0);
}
)";

static const char WATER_FRAGMENT[] = R"(
uniform sampler2D uWater;
uniform sampler2DArray uSurface;
in vec3 vWorld;
out vec4 oColor;
void main()
{
    vec3 p = vWorld;
    float w = texture(uWater, (p.xy / 24.0 + 0.5) / 129.0).r;
    w += (texture(uNoise, p.xy / 57.0).g - 0.5) * 0.10;
    if (w < 0.36) discard;
    float depth = smoothstep(0.40, 0.95, w);
    if (uLook == 4) {
        // Lava: a dark skin that drifts and tears, white hot below it.
        vec2 drift = vec2(uTime * 0.0045, uTime * 0.0028);
        vec4 a = texture(uNoise, p.xy / 150.0 + drift);
        vec4 b = texture(uNoise, p.xy / 47.0 - drift * 1.7 + (a.rg - 0.5) * 0.35);
        vec4 c = texture(uNoise, p.yx / 15.0 + drift * 2.0);
        float skin = a.g * 0.45 + b.r * 0.40 + c.g * 0.15;
        float seam = 1.0 - smoothstep(0.0, 0.085, abs(skin - 0.5));
        float heat = clamp(seam + smoothstep(0.52, 0.36, w) * 0.8 + smoothstep(0.58, 0.72, skin) * 0.5, 0.0, 1.0);
        vec3 crust = mix(vec3(0.030, 0.022, 0.020), vec3(0.085, 0.034, 0.020), c.b) * (0.6 + 0.8 * sunlight(p, vec3(0.0, 0.0, 1.0)));
        vec3 melt = mix(vec3(0.50, 0.035, 0.003), vec3(1.5, 0.27, 0.018), heat * heat) * (0.86 + 0.14 * sin(uTime * 0.8 + a.b * 12.0));
        // From far away the seams are finer than a pixel and flow together.
        float far = smoothstep(0.5, 2.0, fwidth(p.x));
        oColor = finish(mix(crust, melt, mix(smoothstep(0.12, 0.70, heat), 0.22 + 0.45 * smoothstep(0.35, 0.65, a.g * 0.6 + b.r * 0.4), far * 0.75)), p, 1.0);
        return;
    }
    vec4 a = texture(uNoise, p.xy / 120.0 + vec2(uTime * 0.010, uTime * 0.006));
    vec4 b = texture(uNoise, p.xy / 41.0 - vec2(uTime * 0.014, uTime * -0.011));
    vec4 c = texture(uNoise, p.yx / 17.0 + vec2(uTime * 0.03, uTime * 0.02));
    // Two trains of waves that cross, small ripples on them.
    vec4 s1 = texture(uSurface, vec3(p.xy / 118.0 + vec2(a.b * 0.10 + uTime * 0.006, uTime * 0.019), 10.0));
    vec4 s2 = texture(uSurface, vec3(vec2(p.x * 0.80 + p.y * 0.60, p.y * 0.80 - p.x * 0.60) / 71.0 + vec2(b.r * 0.08, uTime * 0.027), 10.0));
    vec2 wave = (s1.xy + s2.xy) * 2.55 - 2.56;
    float breeze = 0.45 + 0.85 * smoothstep(0.35, 0.65, texture(uNoise, p.xy / 700.0 + uTime * 0.0016).b);
    vec3 n = normalize(vec3((a.rg - 0.5) * 0.07 + (b.gb - 0.5) * 0.12 + (c.rb - 0.5) * 0.24 - wave * 0.30 * breeze, 1.0));
    vec3 v = normalize(uEye - p);
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
    float lit = sunlight(p, vec3(0.0, 0.0, 1.0)) * overcast(p.xy);
    // Green and clear at the shore, blue and dark outside; the flanks of the waves let light through.
    vec3 body = mix(vec3(0.050, 0.150, 0.128), vec3(0.010, 0.046, 0.066), depth) * (0.75 + 0.5 * a.b);
    body *= 1.0 + 0.55 * (s1.a + s2.a - 1.0) * breeze;
    vec3 color = body * (0.50 + 1.25 * lit) * (0.80 + 0.45 * max(dot(n, SUN), 0.0));
    float web = 1.0 - smoothstep(0.0, 0.10, abs(b.r + c.g * 0.35 - 0.67));
    color += vec3(0.060, 0.100, 0.080) * web * (1.0 - depth) * lit;
    color += fresnel * heaven(reflect(-v, n), 0.10) * 1.05;
    vec3 h = normalize(SUN + v);
    float glint = max(dot(n, h), 0.0);
    color += vec3(2.6, 2.3, 1.8) * (pow(glint, 420.0) * 1.1 + pow(glint, 46.0) * 0.045) * lit;
    float swell = sin(w * 46.0 - uTime * 1.6 + a.b * 6.0) * 0.5 + 0.5;
    float foam = smoothstep(0.56, 0.40, w) * smoothstep(0.45, 0.85, swell * 0.6 + b.a * 0.6);
    color = mix(color, vec3(0.72, 0.78, 0.80) * (0.5 + 0.6 * lit), foam * 0.75);
    color *= mix(vec3(1.0), vec3(0.34, 0.40, 0.55), uNight);
    for (int i = 0; i < uLampCount; i++) {
        float r = length(uLamp[i].xyz - p) / uLamp[i].w;
        if (r < 1.0) color += uLampColor[i].rgb * (1.0 - r) * (1.0 - r) * 0.22;
    }
    oColor = finish(color, p, mix(0.55, 0.96, smoothstep(0.38, 0.62, w)));
}
)";

static const char DECAL_VERTEX[] = R"(
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec4 iRect;
layout(location = 2) in vec4 iColor;
layout(location = 3) in vec2 iKind;
uniform mat4 uView;
out vec3 vWorld;
out vec2 vUv;
flat out vec4 vColor;
flat out vec4 vRect;
flat out vec2 vKind;
void main()
{
    vUv = aCorner;
    vRect = iRect;
    vColor = iColor;
    vKind = iKind;
    vWorld = vec3(iRect.xy + aCorner * iRect.zw, 0.12);
    gl_Position = uView * vec4(vWorld, 1.0);
}
)";

static const char DECAL_FRAGMENT[] = R"(
uniform sampler2DArray uSurface;
in vec3 vWorld;
in vec2 vUv;
flat in vec4 vColor;
flat in vec4 vRect;
flat in vec2 vKind;
out vec4 oColor;
void main()
{
    vec3 p = vWorld;
    vec4 mid = texture(uNoise, p.xy / 57.0);
    vec4 fine = texture(uNoise, p.xy / 13.0);
    vec2 q = vUv * 2.0 - 1.0;
    float d = length(q) + (mid.r - 0.5) * 0.55;
    vec3 n = vec3(0.0, 0.0, 1.0);
    vec3 base;
    float alpha;
    int kind = int(vKind.x + 0.5);
    float power = vKind.y / 255.0;
    vec4 dust = texture(uSurface, vec3(p.xy / 64.0, 8.0));
    vec4 slabs = texture(uSurface, vec3(p.xy / 48.0, 2.0));
    vec2 tilt = (dust.xy * 255.0 - 128.0) / 100.0;
    if (kind == 0) {
        float size = 0.45 + 0.4 * power;
        float r = d / size;
        n = normalize(vec3(q * (r < 0.8 ? 1.1 : -0.7) * smoothstep(1.25, 0.8, r), 1.0));
        base = mix(vec3(0.045, 0.034, 0.024), vec3(0.15, 0.105, 0.06), smoothstep(0.3, 1.0, r)) * (0.2 + 1.6 * dust.z);
        alpha = smoothstep(1.25, 0.85, r) * 0.95;
    } else if (kind == 1) {
        base = vec3(0.022, 0.020, 0.018) * (0.6 + fine.r);
        alpha = smoothstep(0.75 + 0.35 * power, 0.15, d + (fine.a - 0.5) * 0.3) * 0.85;
    } else if (kind == 2) {
        vec2 slab = abs(fract(p.xy / 12.0) - 0.5);
        float seam = smoothstep(0.455, 0.49, max(slab.x, slab.y));
        float slabTone = fract(sin(dot(floor(p.xy / 12.0), vec2(41.31, 289.97))) * 43758.5453);
        base = vec3(0.225, 0.216, 0.198) * (0.80 + 0.22 * slabTone) * (0.70 + 0.5 * mid.g) * (0.30 + 1.35 * slabs.z) * (1.0 - 0.6 * seam);
        tilt = (slabs.xy * 255.0 - 128.0) / 100.0 * 0.8;
        // Cracks, oil and the tracks of heavy vehicles.
        float crack = 1.0 - smoothstep(0.0, 0.012, abs(texture(uNoise, p.xy / 130.0).a - 0.5));
        base *= 1.0 - 0.5 * crack * smoothstep(0.45, 0.6, mid.a);
        base *= 1.0 - 0.45 * smoothstep(0.60, 0.72, texture(uNoise, p.yx / 80.0).b);
        base = mix(base, vec3(0.10, 0.085, 0.06), smoothstep(0.58, 0.75, mid.b) * 0.5);
        vec2 e = min(vUv * vRect.zw, (1.0 - vUv) * vRect.zw);
        alpha = smoothstep(0.0, 2.2, min(e.x, e.y) + (fine.g - 0.5) * 3.0);
    } else if (kind == 5) {
        // Darkness below and beside a thing that stands on the ground.
        float shade = 1.0 - smoothstep(0.25, 1.0, length(q * q) + 0.18 * abs(q.x * q.y));
        alpha = shade * shade * 0.62 * power * sight(p.xy);
        oColor = vec4(0.0, 0.0, 0.0, alpha);
        return;
    } else if (kind == 8) {
        // Light of a street lamp: it adds to what lies there and hides nothing.
        float far = min(1.0, length(q));
        float light = (1.0 - far) * (1.0 - far) * (0.75 + 0.5 * dust.z) * power * sight(p.xy);
        oColor = vec4(vColor.rgb * light, 0.0);
        return;
    } else if (kind == 9) {
        vec2 e = min(vUv * vRect.zw, (1.0 - vUv) * vRect.zw);
        base = vColor.rgb * (0.45 + 1.1 * dust.z);
        alpha = smoothstep(0.0, 0.5, min(e.x, e.y)) * smoothstep(1.05 - power, 1.25 - power, fine.g * 0.5 + mid.a * 0.5 + 0.35) * 0.8;
    } else if (kind == 7) {
        // Trampled earth and gravel around a building.
        vec2 e = min(vUv * vRect.zw, (1.0 - vUv) * vRect.zw);
        float inside = 7.0 - length(max(vec2(7.0) - e, 0.0));
        base = mix(uLook == 3 ? vec3(0.300, 0.205, 0.115) : uLook == 4 ? vec3(0.062, 0.050, 0.045) : uLook == 1 ? vec3(0.130, 0.122, 0.108) : vec3(0.118, 0.090, 0.056), vec3(0.150, 0.145, 0.140), uSnow) * (0.35 + 1.3 * dust.z) * (0.75 + 0.5 * mid.g);
        alpha = smoothstep(0.5, 5.5, inside + (mid.r - 0.5) * 9.0 + (fine.g - 0.5) * 3.5) * 0.88;
    } else if (kind == 6) {
        // Two ruts; caterpillars leave cross bars, wheels a fine tread.
        vec2 way = normalize(vColor.rg * 2.0 - 1.0);
        vec2 from = p.xy - vRect.xy - vRect.zw * 0.5;
        float along = dot(from, way), beside = abs(dot(from, vec2(-way.y, way.x)));
        float gauge = vColor.b * 255.0 / 16.0, half_length = floor(vKind.y / 2.0) / 8.0 + 0.15;
        bool caterpillar = mod(vKind.y, 2.0) > 0.5;
        float broad = caterpillar ? 1.45 : 0.75, off = abs(beside - gauge);
        float rut = smoothstep(broad, broad - 0.45, off + (fine.r - 0.5) * 0.9) * step(abs(along), half_length);
        float bars = caterpillar ? 0.62 + 0.38 * smoothstep(0.25, 0.55, abs(fract(dot(p.xy, way) / 1.5) - 0.5) * 2.0) : 0.8;
        base = mix(vec3(0.060, 0.045, 0.028), vec3(0.170, 0.165, 0.165), uSnow) * (0.5 + dust.z);
        alpha = rut * bars * vColor.a * mix(0.85, 0.62, uSnow) * (0.55 + 0.9 * mid.g);
    } else if (kind == 3) {
        // Ground stained by ore. The edge follows the noise of the land, so the cells flow together.
        base = vColor.rgb * (0.15 + 1.7 * dust.z);
        float edge = length(q) + (mid.g - 0.5) * 1.3 + (fine.b - 0.5) * 0.5;
        alpha = smoothstep(1.05, 0.15, edge) * (0.30 + 0.40 * power) * vColor.a;
    } else {
        vec2 e = min(vUv, 1.0 - vUv);
        float border = 1.0 - smoothstep(0.05, 0.09, min(e.x, e.y));
        alpha = vColor.a * (0.38 + 0.55 * border);
        oColor = vec4(vColor.rgb * alpha, alpha);
        return;
    }
    if (alpha < 0.01) discard;
    n = normalize(n - vec3(tilt, 0.0) + (vec3(fine.r, fine.g, 1.0) - vec3(0.5, 0.5, 0.0)) * vec3(0.3, 0.3, 0.0));
    vec4 c = finish(shade(base, p, n, 0.9, 0.9, 0.0, vec3(0.0)), p, 1.0);
    oColor = vec4(c.rgb * alpha, alpha);
}
)";

static const char PUFF_VERTEX[] = R"(
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec4 iPlace;  // position, radius
layout(location = 2) in vec4 iLook;   // heat, alpha, seed, stretch
layout(location = 3) in vec4 iAxis;   // direction of streaks, kind
uniform mat4 uView;
uniform vec3 uRight;
uniform vec3 uUp;
uniform vec3 uFrom;
out vec3 vWorld;
out vec2 vUv;
flat out vec4 vLook;
flat out float vKind;
void main()
{
    vec2 c = aCorner * 2.0 - 1.0;
    vUv = c;
    vLook = iLook;
    vKind = iAxis.w;
    if (vKind > 3.5 && vKind < 4.5) {
        vWorld = iPlace.xyz + vec3(c * iPlace.w, 0.0); // Lies on the ground.
    } else if (iLook.w > 0.0) {
        vec3 along = normalize(iAxis.xyz + vec3(0.0001));
        vec3 side = normalize(cross(along, uFrom - iPlace.xyz));
        vWorld = iPlace.xyz + along * c.y * iLook.w + side * c.x * iPlace.w;
    } else {
        float a = iLook.z * 6.28;
        vec2 r = vec2(c.x * cos(a) - c.y * sin(a), c.x * sin(a) + c.y * cos(a));
        vWorld = iPlace.xyz + (uRight * r.x + uUp * r.y) * iPlace.w;
    }
    // A cloud is round: its front is nearer than its middle, so that it covers what stands in it.
    float front = vKind < 0.5 && iLook.w <= 0.0 ? min(iPlace.w, 14.0) : 0.0;
    gl_Position = uView * vec4(vWorld + normalize(uFrom - vWorld) * front, 1.0);
}
)";

static const char PUFF_FRAGMENT[] = R"(
in vec3 vWorld;
in vec2 vUv;
flat in vec4 vLook;
flat in float vKind;
out vec4 oColor;
vec3 fire(float t)
{
    vec3 c = mix(vec3(0.25, 0.02, 0.0), vec3(1.6, 0.30, 0.03), smoothstep(0.0, 0.35, t));
    c = mix(c, vec3(3.6, 1.55, 0.28), smoothstep(0.3, 0.7, t));
    return mix(c, vec3(5.5, 4.4, 2.6), smoothstep(0.7, 1.0, t));
}
void main()
{
    float d = length(vUv);
    float see = sight(vWorld.xy);
    if (vKind > 4.5 && vKind < 5.5) {
        float a = (1.0 - vUv.x * vUv.x) * (1.0 - abs(vUv.y)) * vLook.y * see; // A drop in flight.
        oColor = vec4(vec3(0.62, 0.68, 0.74) * a, a * 0.8);
        return;
    }
    if (d > 1.0) discard;
    if (vKind > 6.5) {
        float a = smoothstep(1.0, 0.35, d) * vLook.y * see; // A flake.
        oColor = vec4(vec3(0.90, 0.93, 0.97) * a, a);
        return;
    }
    if (vKind > 5.5) {
        // A piece of something, with corners.
        float turn = atan(vUv.y, vUv.x) + vLook.z * 9.0;
        if (d > 0.62 + 0.30 * abs(sin(turn * 1.5 + vLook.z * 5.0))) discard;
        oColor = vec4(vec3(0.075, 0.068, 0.060) * (0.7 + 1.3 * max(0.0, vUv.y - vUv.x)) * see, see);
        return;
    }
    if (vKind > 3.5) {
        // A ring on the ground: the blast of an explosion, or a drop (heat 1).
        float edge = vLook.x > 0.5 ? smoothstep(0.55, 0.85, d) * smoothstep(1.0, 0.85, d) : smoothstep(0.35, 0.90, d) * smoothstep(1.0, 0.90, d);
        float a = edge * vLook.y * see;
        if (vLook.x < 0.5) a *= 0.55 + 0.9 * texture(uNoise, vWorld.xy / 23.0).g;
        oColor = vec4((vLook.x > 0.5 ? vec3(0.70, 0.76, 0.82) : vec3(0.78, 0.70, 0.58)) * a, a);
        return;
    }
    if (vKind > 1.5) {
        // Electric or water coloured glow.
        float a = pow(1.0 - d, 2.0) * vLook.y;
        vec3 c = vKind > 2.5 ? vec3(0.75, 0.85, 0.92) : vec3(0.75, 1.3, 3.2);
        float solid = vKind > 2.5 ? a * 0.8 : 0.0;
        oColor = vec4(c * a * see, solid * see);
        return;
    }
    vec4 noise = texture(uNoise, vUv * 0.16 + vec2(vLook.z * 7.3, vLook.z * 3.1 - uTime * 0.02));
    vec4 fine = texture(uNoise, vUv * 0.43 + vec2(vLook.z * 2.7, vLook.z * 5.9));
    vec2 curl = (fine.rb - 0.5) * 0.55;
    vec4 lump = texture(uNoise, (vUv + curl) * 0.27 + vec2(vLook.z * 4.1, vLook.z * 1.9 - uTime * 0.03));
    float thick = noise.r * 0.50 + lump.g * 0.42 + fine.g * 0.22;
    float shape = (1.0 - d * d) - thick * (0.35 + 0.75 * d);
    if (vLook.w > 0.0) shape = (1.0 - vUv.x * vUv.x) * (1.0 - abs(vUv.y));
    float cover = smoothstep(0.0, 0.62, shape) * vLook.y;
    if (cover < 0.005) discard;
    float heat = vLook.x;
    vec3 c;
    float solid;
    if (heat > 0.0) {
        float t = clamp(heat * (0.45 + shape * 1.05), 0.0, 1.0);
        c = fire(t) * cover;
        solid = cover * mix(0.75, 0.15, t);
        c = c / (1.0 + c * 0.35);
    } else {
        // Billows: the side towards the sun is bright, folds between the lumps are dark, thin edges glow a little.
        vec4 sunward = texture(uNoise, (vUv + curl + vec2(-0.30, 0.34)) * 0.27 + vec2(vLook.z * 4.1, vLook.z * 1.9 - uTime * 0.03));
        float light = 0.60 + 0.34 * dot(normalize(vec3(vUv, 0.6)), normalize(vec3(-0.5, 0.6, 0.5)));
        light += clamp((sunward.g - lump.g) * 1.5, -0.30, 0.30) + 0.16 * (1.0 - smoothstep(0.0, 0.5, shape));
        c = (vKind > 0.5 ? vec3(0.95, 0.96, 0.98) : vec3(0.62, 0.58, 0.53)) * (1.0 + heat) * light * (0.75 + 0.5 * fine.r) * cover;
        solid = cover;
    }
    oColor = vec4(c * see, solid * see);
}
)";

static const char BAR_VERTEX[] = R"(
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec4 aColor;
uniform vec2 uSize;
out vec4 vColor;
void main()
{
    vColor = aColor;
    gl_Position = vec4(aPosition.x / uSize.x * 2.0 - 1.0, 1.0 - aPosition.y / uSize.y * 2.0, 0.0, 1.0);
}
)";

static const char BAR_FRAGMENT[] = R"(
in vec4 vColor;
out vec4 oColor;
void main() { oColor = vec4(vColor.rgb * vColor.a, vColor.a); }
)";

// Goes with PANEL_VERTEX.
static const char PAINTING_FRAGMENT[] = R"(
uniform sampler2D uPicture;
uniform float uAlpha;
in vec2 vUv;
out vec4 oColor;
void main()
{
    oColor = vec4(texture(uPicture, vUv).rgb * uAlpha, uAlpha);
}
)";

static const char INK_VERTEX[] = R"(
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aColor;
uniform vec2 uSize;
out vec4 vColor;
out vec2 vUv;
void main()
{
    vColor = aColor;
    vUv = aUv;
    gl_Position = vec4(aPosition.x / uSize.x * 2.0 - 1.0, 1.0 - aPosition.y / uSize.y * 2.0, 0.0, 1.0);
}
)";

static const char INK_FRAGMENT[] = R"(
uniform sampler2D uFont;
in vec4 vColor;
in vec2 vUv;
out vec4 oColor;
void main()
{
    float cover = texture(uFont, max(vUv, 0.0)).r;
    float far = length(vUv + vec2(4.0, 0.0)); // From the middle of a round dot.
    float spot = clamp((1.0 - far) / max(fwidth(far), 0.001) + 0.5, 0.0, 1.0);
    float a = vColor.a * (vUv.x < -2.0 ? spot : vUv.x < 0.0 ? 1.0 : cover);
    oColor = vec4(vColor.rgb * a, a);
}
)";

// --- after the scene ---------------------------------------------------------------------------------------------------

static const char POST_VERTEX[] = R"(
layout(location = 0) in vec2 aCorner;
out vec2 vUv;
void main()
{
    vUv = aCorner;
    gl_Position = vec4(aCorner * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Corners and the foot of things get less light from the sky. Works on the depth of the picture at half its size.
static const char HOLLOW_FRAGMENT[] = R"(
uniform highp sampler2D uDepth;
uniform vec4 uLens;  // tangents of half the opening angles, near, far
uniform vec4 uPart;  // the scene inside of the texture: offset and size
uniform float uReach; // radius in texture coordinates at distance 1
in vec2 vUv;
out vec4 oColor;
vec3 place(vec2 uv)
{
    float z = texture(uDepth, uPart.xy + uv * uPart.zw).r * 2.0 - 1.0;
    z = 2.0 * uLens.z * uLens.w / (uLens.w + uLens.z - z * (uLens.w - uLens.z));
    return vec3((uv * 2.0 - 1.0) * uLens.xy * z, z);
}
void main()
{
    vec3 p = place(vUv);
    vec3 n = normalize(cross(dFdy(p), dFdx(p)));
    if (n.z > 0.0) n = -n;
    vec2 cell = mod(floor(gl_FragCoord.xy), 4.0);
    float turn = (cell.x * 4.0 + mod(cell.y * 7.0 + cell.x * 2.0, 4.0)) * 0.3927;
    float radius = uReach / p.z, aspect = uLens.x / uLens.y;
    float sum = 0.0;
    for (int i = 0; i < 9; i++) {
        float t = (float(i) + 0.5) / 9.0, a = turn + float(i) * 2.3999;
        vec3 v = place(vUv + vec2(cos(a), sin(a) * aspect) * radius * t) - p;
        float d = dot(v, v);
        sum += max(dot(v, n) - 0.35, 0.0) / (d + 6.0) * smoothstep(400.0, 120.0, d);
    }
    oColor = vec4(clamp(1.0 - sum * 0.62, 0.0, 1.0));
}
)";

// Halves the picture; the first time only what shines stays.
static const char SHRINK_FRAGMENT[] = R"(
uniform sampler2D uPicture;
uniform vec4 uPart;
uniform vec2 uTexel;
uniform bool uFirst;
in vec2 vUv;
out vec4 oColor;
vec3 pick(vec2 at)
{
    vec3 c = texture(uPicture, at).rgb;
    if (!uFirst) return c;
    float top = max(c.r, max(c.g, c.b));
    // Light and fire have a colour, sunlit walls hardly any.
    float tint = (top - min(c.r, min(c.g, c.b))) / max(top, 0.01);
    return c * smoothstep(0.80, 1.0, top) * smoothstep(0.35, 0.80, tint);
}
void main()
{
    vec2 at = uPart.xy + vUv * uPart.zw;
    vec3 sum = pick(at) * 0.5;
    sum += pick(at + uTexel * vec2(1.0, 1.0)) * 0.125 + pick(at + uTexel * vec2(-1.0, 1.0)) * 0.125;
    sum += pick(at + uTexel * vec2(1.0, -1.0)) * 0.125 + pick(at + uTexel * vec2(-1.0, -1.0)) * 0.125;
    oColor = vec4(sum, 1.0);
}
)";

static const char GROW_FRAGMENT[] = R"(
uniform sampler2D uPicture;
uniform vec2 uTexel;
in vec2 vUv;
out vec4 oColor;
void main()
{
    vec3 sum = texture(uPicture, vUv + uTexel * vec2(1.0, 0.5)).rgb + texture(uPicture, vUv + uTexel * vec2(-0.5, 1.0)).rgb
             + texture(uPicture, vUv + uTexel * vec2(-1.0, -0.5)).rgb + texture(uPicture, vUv + uTexel * vec2(0.5, -1.0)).rgb;
    oColor = vec4(sum * 0.25, 1.0);
}
)";

static const char LENS_FRAGMENT[] = R"(
uniform sampler2D uPicture;
uniform sampler2D uHollow;
uniform sampler2D uShine;
uniform vec4 uPart;
uniform vec2 uTexel;
uniform vec2 uSoft;  // a pixel of the hollow
uniform float uUse;  // of the hollow
uniform highp sampler2D uDepth;
uniform vec4 uLens;  // tangents of half the opening angles, near, far
uniform float uStep; // width of the light on edges in pixels
in vec2 vUv;
out vec4 oColor;
void main()
{
    vec2 at = uPart.xy + vUv * uPart.zw;
    vec3 c = texture(uPicture, at).rgb;
    vec3 near = texture(uPicture, at + vec2(uTexel.x, 0.0)).rgb + texture(uPicture, at - vec2(uTexel.x, 0.0)).rgb
              + texture(uPicture, at + vec2(0.0, uTexel.y)).rgb + texture(uPicture, at - vec2(0.0, uTexel.y)).rgb;
    c = max(c + clamp((c - near * 0.25) * 0.38, -0.07, 0.07), 0.0);
    if (uUse > 0.0) {
        float open = texture(uHollow, vUv + uSoft * vec2(-1.0, -1.0)).r + texture(uHollow, vUv + uSoft * vec2(1.0, -1.0)).r
                   + texture(uHollow, vUv + uSoft * vec2(-1.0, 1.0)).r + texture(uHollow, vUv + uSoft * vec2(1.0, 1.0)).r;
        // Edges catch the light and creases hold the dirt. On a plane the stored depth changes evenly, so only bends are left.
        float made = texture(uPicture, at).a;
        vec2 one = uTexel * uStep;
        float d = texture(uDepth, at).r;
        float e = texture(uDepth, at + vec2(one.x, 0.0)).r, w = texture(uDepth, at - vec2(one.x, 0.0)).r;
        float n = texture(uDepth, at + vec2(0.0, one.y)).r, s = texture(uDepth, at - vec2(0.0, one.y)).r;
        float ne = texture(uDepth, at + one).r, sw = texture(uDepth, at - one).r;
        float nw = texture(uDepth, at + vec2(-one.x, one.y)).r, se = texture(uDepth, at + vec2(one.x, -one.y)).r;
        // The neighbours count as well, or slanted edges would look like dashes.
        float across = (2.0 * (e + w - 2.0 * d) + (ne + nw - 2.0 * n) + (se + sw - 2.0 * s)) * 0.25;
        float along = (2.0 * (n + s - 2.0 * d) + (ne + se - 2.0 * e) + (nw + sw - 2.0 * w)) * 0.25;
        float z = uLens.z * uLens.w / (uLens.w - d * (uLens.w - uLens.z));
        // Depth of the bend in units of what the step covers on the ground.
        float unit = z * (uLens.w - uLens.z) / (uLens.z * uLens.w) * 0.5 * uPart.z / (uLens.x * one.x);
        vec2 bend = vec2(across, along) * unit;
        vec2 edge = smoothstep(vec2(0.18), vec2(0.70), bend) * smoothstep(vec2(4.6), vec2(2.0), bend);
        vec2 crease = smoothstep(vec2(0.25), vec2(1.10), -bend) * smoothstep(vec2(9.0), vec2(3.0), -bend);
        // What shines by itself keeps its light and shows no edges.
        float own = smoothstep(0.80, 1.0, max(c.r, max(c.g, c.b)));
        made *= 1.0 - own;
        c *= 1.0 - 0.30 * max(crease.x, crease.y) * made;
        c += (0.10 + 0.32 * c) * max(edge.x, edge.y) * smoothstep(0.02, 0.30, c.g + c.r) * 0.42 * made;
        c *= mix(vec3(1.0), pow(vec3(open * 0.25), vec3(1.10, 1.02, 0.90)), uUse * (1.0 - own));
    }
    vec3 shine = texture(uShine, vUv).rgb;
    c = 1.0 - (1.0 - min(c, 1.0)) * (1.0 - min(shine * 0.55, 0.9));
    vec2 q = vUv - 0.5;
    c *= 1.0 - 0.42 * dot(q, q);
    oColor = vec4(c, 1.0);
}
)";

// The small map knows one colour and one kind of land for every cell. Between the cells the borders become curves: of the nine cells
// around a point the kind with the greatest share wins, and the shares of a quadratic spline change smoothly.
static const char CHART_FRAGMENT[] = R"(
uniform sampler2D uPicture;
uniform float uCellsPerPixel;
in vec2 vUv;
out vec4 oColor;
const int WATER = 2, ROCK = 4, ORE = 7, GEMS = 8, WALL = 9, TREES = 32;
float dice(vec2 at)
{
    uvec2 q = uvec2(ivec2(at) + 512) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    return float(n >> 8) / 16777215.0;
}
float noise(vec2 at)
{
    vec2 i = floor(at), f = at - i;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(dice(i), dice(i + vec2(1, 0)), f.x), mix(dice(i + vec2(0, 1)), dice(i + vec2(1, 1)), f.x), f.y);
}
float height(int kind)
{
    return kind == WATER ? -0.6 : kind == ROCK ? 0.9 : kind == WALL ? 0.7 : kind == ORE || kind == GEMS ? 0.35 : 0.0;
}
void main()
{
    vec2 cell = vUv * 128.0;
    vec2 at = cell + 0.45 * (vec2(noise(cell * 0.9), noise(cell * 0.9 + 37.0)) - 0.5); // Nature draws no straight lines.
    vec2 middle = floor(at), f = at - middle - 0.5;
    vec3 wx = vec3(0.5 * (0.5 - f.x) * (0.5 - f.x), 0.75 - f.x * f.x, 0.5 * (0.5 + f.x) * (0.5 + f.x));
    vec3 wy = vec3(0.5 * (0.5 - f.y) * (0.5 - f.y), 0.75 - f.y * f.y, 0.5 * (0.5 + f.y) * (0.5 + f.y));
    vec3 dx = vec3(f.x - 0.5, -2.0 * f.x, f.x + 0.5), dy = vec3(f.y - 0.5, -2.0 * f.y, f.y + 0.5);
    vec4 color[9];
    int kind[9];
    float share[9];
    float known = 0.0, trees = 0.0;
    bool isMixed = false;
    vec2 slope = vec2(0.0);
    for (int i = 0; i < 9; i++) {
        int x = i % 3, y = i / 3;
        vec4 c = texelFetch(uPicture, clamp(ivec2(middle) + ivec2(x - 1, y - 1), ivec2(0), ivec2(127)), 0);
        int k = int(c.a * 255.0 + 0.5);
        float w = wx[x] * wy[y];
        vec2 change = vec2(dx[x] * wy[y], wx[x] * dy[y]);
        if (k >= TREES) {
            k -= TREES;
            trees += w;
            slope += change * 0.8;
        }
        color[i] = c;
        kind[i] = k;
        isMixed = isMixed || k != kind[0];
        share[i] = k == 0 ? 0.0 : w;
        known += share[i];
        slope += change * height(k);
    }
    float first = 0.0, second = 0.0;
    vec3 one = vec3(0.0), two = vec3(0.0);
    int best = 0;
    for (int i = 0; i < (isMixed ? 9 : 1); i++) { // Mostly all nine are the same.
        if (kind[i] == 0) {
            continue;
        }
        float sum = 0.0;
        vec3 mixed = vec3(0.0);
        bool isNew = true;
        for (int j = 0; j < 9; j++) {
            if (kind[j] == kind[i]) {
                isNew = isNew && j >= i;
                sum += share[j];
                mixed += share[j] * color[j].rgb;
            }
        }
        if (isNew && sum > first) {
            second = first;
            two = one;
            first = sum;
            one = mixed / max(sum, 1e-4);
            best = kind[i];
        } else if (isNew && sum > second) {
            second = sum;
            two = mixed / max(sum, 1e-4);
        }
    }
    vec3 land = mix(two, one, 0.5 + 0.5 * clamp((first - second) / max(1.5 * uCellsPerPixel, 0.12), 0.0, 1.0));
    float grain = 0.6 * noise(cell * 0.8) + noise(cell * 0.3 + 11.0) - 0.8;
    if (best == WATER) {
        land *= 1.0 + 0.08 * grain + 0.55 * clamp(1.0 - first, 0.0, 0.5); // Shallow at the shore.
    } else if (best == ORE || best == GEMS) {
        land *= 0.80 + 0.40 * noise(cell * 1.5);
    } else {
        land *= 1.0 + (best == ROCK ? 0.36 : 0.20) * grain;
    }
    float crowns = smoothstep(0.30, 0.55, trees + 0.5 * (noise(cell * 1.9 + 5.0) - 0.5));
    land *= mix(vec3(1.0), vec3(0.46, 0.58, 0.48), crowns);
    land *= 1.0 + clamp(0.42 * dot(slope, vec2(0.7, 0.7)), -0.34, 0.34); // Light from the upper left.
    oColor = vec4(mix(vec3(0.051, 0.067, 0.082), land, smoothstep(0.30, 0.75, known)), 1.0);
}
)";

static const char PANEL_VERTEX[] = R"(
layout(location = 0) in vec2 aCorner;
uniform vec4 uTarget;
uniform vec4 uSource;
uniform vec2 uSize;
out vec2 vUv;
void main()
{
    vec2 p = uTarget.xy + aCorner * uTarget.zw;
    vUv = uSource.xy + aCorner * uSource.zw;
    gl_Position = vec4(p.x / uSize.x * 2.0 - 1.0, 1.0 - p.y / uSize.y * 2.0, 0.0, 1.0);
}
)";

// The interface is an 8 bit picture. Colours are looked up first and filtered afterwards.
static const char PANEL_FRAGMENT[] = R"(
uniform sampler2D uPixels;
uniform sampler2D uPalette;
uniform vec4 uSource;
uniform float uSharp;
uniform bool uClear;
in vec2 vUv;
out vec4 oColor;
vec4 pick(ivec2 at)
{
    at = clamp(at, ivec2(uSource.xy), ivec2(uSource.xy + uSource.zw) - 1);
    int i = int(texelFetch(uPixels, at, 0).r * 255.0 + 0.5);
    if (uClear && i == 0) return vec4(0.0);
    return vec4(texelFetch(uPalette, ivec2(i, 0), 0).rgb, 1.0);
}
void main()
{
    vec2 p = vUv - 0.5;
    vec2 f = fract(p);
    ivec2 at = ivec2(floor(p));
    f = clamp((f - 0.5) * uSharp + 0.5, 0.0, 1.0);
    oColor = mix(mix(pick(at), pick(at + ivec2(1, 0)), f.x), mix(pick(at + ivec2(0, 1)), pick(at + ivec2(1, 1)), f.x), f.y);
    // Steps become slopes: where both neighbours beside a corner agree and this pixel differs, they cut the corner off.
    if (uSharp > 1.0) {
        ivec2 here = ivec2(floor(vUv));
        vec2 off = fract(vUv) - 0.5;
        ivec2 way = ivec2(off.x < 0.0 ? -1 : 1, off.y < 0.0 ? -1 : 1);
        vec4 own = pick(here), side = pick(here + ivec2(way.x, 0)), above = pick(here + ivec2(0, way.y));
        if (distance(side, above) < 0.16 && distance(own, side) > 0.24 && distance(own, above) > 0.24
            && (distance(pick(here - ivec2(way.x, 0)), above) > 0.16 || distance(pick(here - ivec2(0, way.y)), side) > 0.16)) {
            float cut = abs(off.x) + abs(off.y), soft = 0.7 * fwidth(vUv.x);
            oColor = mix(oColor, mix(side, above, 0.5), smoothstep(0.5 - soft, 0.5 + soft, cut));
        }
    }
}
)";

// A building button: backdrop, portrait, name, progress and state.
static const char CARD_FRAGMENT[] = R"(
uniform mediump sampler2DArray uPortraits;
uniform sampler2D uLabels;
uniform float uLines;
uniform vec4 uTarget;
uniform vec4 uClip;
uniform vec4 uCard; // portrait, label, state, progress
uniform vec2 uMood; // dark, evil
in vec2 vUv;
out vec4 oColor;
float label(float line, vec2 at)
{
    if (at.x < 0.0 || at.x > 1.0 || at.y < 0.0 || at.y > 1.0) return 0.0;
    return texture(uLabels, vec2(at.x, (line + clamp(at.y, 0.03, 0.97)) / uLines)).r;
}
void main()
{
    if (gl_FragCoord.x < uClip.x || gl_FragCoord.y < uClip.y || gl_FragCoord.x > uClip.z || gl_FragCoord.y > uClip.w) discard;
    vec2 at = vUv * vec2(4.0, 3.0);
    // Backdrop: a lit wall for people, a glowing haze for machines.
    float lit = 1.0 - smoothstep(0.0, 2.9, distance(at, vec2(1.5, 0.8)));
    vec3 back = mix(mix(vec3(0.17, 0.19, 0.17), vec3(0.62, 0.64, 0.58), lit), mix(vec3(0.10, 0.085, 0.09), vec3(0.62, 0.50, 0.48), lit), uMood.y);
    back *= 1.0 - 0.35 * smoothstep(0.45, 0.85, vUv.y);
    vec4 body = texture(uPortraits, vec3(vUv.x, 1.0 - vUv.y, uCard.x));
    vec3 color = back * (1.0 - body.a) + body.rgb;
    // The name.
    if (vUv.y > 0.80) {
        color = mix(vec3(0.055, 0.058, 0.065), vec3(0.10, 0.105, 0.115), smoothstep(1.0, 0.8, vUv.y));
        color = mix(color, vec3(0.93, 0.91, 0.84), label(uCard.y, vec2(vUv.x, (vUv.y - 0.805) / 0.18)));
    }
    if (uMood.x > 0.5) color = mix(vec3(dot(color, vec3(0.3, 0.6, 0.1))), color, 0.35) * 0.38;
    // The hand of the clock uncovers the picture.
    if (uCard.w < 1.0) {
        vec2 way = at - vec2(2.0, 1.2);
        float turn = fract(atan(way.x, -way.y) / 6.2831853 + 1.0);
        float edge = fwidth(length(way)) / max(0.05, length(way)) / 6.2831853;
        float hidden = smoothstep(uCard.w - edge, uCard.w + edge, turn);
        color *= mix(1.0, 0.30, hidden);
        color += vec3(0.9, 0.7, 0.3) * 0.5 * smoothstep(3.0 * edge, 0.0, abs(turn - uCard.w)) * step(vUv.y, 0.80);
    }
    if (uCard.z > 0.5 && vUv.y < 0.25) {
        vec3 tone = uCard.z < 1.5 ? vec3(0.42, 0.95, 0.42) : vec3(1.0, 0.78, 0.30);
        color = mix(color * 0.12, tone, label(uCard.z - 1.0, vec2(vUv.x, (vUv.y - 0.03) / 0.19)));
        if (vUv.y > 0.232) color = tone * 0.8;
    }
    // A thin frame with cut corners, like the plates of the interface.
    float line = max(1.0, floor(uTarget.w * 0.018 + 0.5));
    vec2 rim = min(vUv, 1.0 - vUv) * uTarget.zw;
    float cut = uTarget.w * 0.075;
    if (rim.x + rim.y < cut - 0.5) discard;
    if (min(rim.x, rim.y) < line || rim.x + rim.y < cut + line * 1.4) {
        color = uCard.z > 0.5 && uCard.z < 1.5 ? vec3(0.42, 0.95, 0.42) : mix(vec3(0.50, 0.42, 0.27), vec3(0.20, 0.17, 0.12), vUv.y);
        if (uMood.x > 0.5) color *= 0.55;
    } else {
        color += vec3(0.10, 0.09, 0.07) * smoothstep(line * 3.0, line, vUv.y * uTarget.w);
    }
    oColor = vec4(color, 1.0);
}
)";

#endif
