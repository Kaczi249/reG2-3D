'use strict';

// =====================================================================================================================
// reG2-3D map editor — client
// =====================================================================================================================

const V3 = {
  sub: (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]],
  add: (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]],
  mul: (a, s) => [a[0] * s, a[1] * s, a[2] * s],
  dot: (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2],
  cross: (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]],
  len: (a) => Math.hypot(a[0], a[1], a[2]),
  norm: (a) => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; },
};

const M4 = {
  mul(a, b) {
    const o = new Float32Array(16);
    for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++)
      o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
    return o;
  },
  perspective(fovy, aspect, near, far) {
    const f = 1 / Math.tan(fovy / 2), nf = 1 / (near - far), o = new Float32Array(16);
    o[0] = f / aspect; o[5] = f; o[10] = (far + near) * nf; o[11] = -1; o[14] = 2 * far * near * nf;
    return o;
  },
  lookAt(eye, target, up) {
    const z = V3.norm(V3.sub(eye, target));
    const x = V3.norm(V3.cross(up, z));
    const y = V3.cross(z, x);
    return new Float32Array([
      x[0], y[0], z[0], 0,
      x[1], y[1], z[1], 0,
      x[2], y[2], z[2], 0,
      -V3.dot(x, eye), -V3.dot(y, eye), -V3.dot(z, eye), 1]);
  },
};

// --- face words ------------------------------------------------------------------------------------------------------

const TILE_MASK = 0x3FF, BIT_WALL = 0x400, BIT_BULLET = 0x800, BIT_FLAT = 0x1000;
const SIDE_NAMES = ['left (-x)', 'right (+x)', 'top (-y)', 'bottom (+y)', 'lid (góra)'];
const SIDE_SHORT = ['left', 'right', 'top', 'bottom', 'lid'];

function faceCollides(w) { return ((w & (BIT_WALL | BIT_BULLET)) !== 0) && ((w & BIT_FLAT) === 0); }
function slopeBits(slope) { return slope & 0xFC; }
function shapeName(slope) {
  const sb = slopeBits(slope);
  if (sb === 0 || sb === 0xFC) return 'flat';
  if (sb < 0xB4) return 'ramp';
  if (sb < 0xD4) return 'diag';
  return 'part';
}

// --- tile uv, the game's own mode bits (MapRenderer's side tables + the driver transform) -------------------------

const FLAGS_SIDE = [
  [0x23, 0x33, 0x43, 0x53, 0x63, 0x73, 0x03, 0x13],
  [0x64, 0x74, 0x04, 0x14, 0x24, 0x34, 0x44, 0x54],
  [0x41, 0x49, 0x61, 0x69, 0x01, 0x09, 0x21, 0x29],
  [0x02, 0x0A, 0x22, 0x2A, 0x42, 0x4A, 0x62, 0x6A]];
const FLAGS_LID = [0x00, 0x08, 0x20, 0x28, 0x40, 0x48, 0x60, 0x68];
const ROT_TABLE = [[0, 1, 2, 3], [3, 0, 1, 2], [0, 1, 2, 3], [1, 2, 3, 0]];

function applyTileFlags(flags, uv) {
  const pRot = ROT_TABLE[(flags & 0x60) >> 5];
  const drawFlags = (flags & 0x60) === 0x40 ? (flags ^ 0x18) : flags;
  const flip = ((drawFlags & 8) ? 1 : 0) ^ ((drawFlags & 0x10) ? 3 : 0);
  const src = uv.map((p) => [p[0], p[1]]);
  for (let i = 0; i < 4; i++) {
    const k = pRot[i ^ flip];
    uv[i][0] = src[k][0];
    uv[i][1] = src[k][1];
  }
}

// uv of the four corners of a face in tile pixels (0.5 .. 63.5), in the game's corner order (TL, TR, BR, BL).
function faceTileUv(side, word) {
  const uv = [[0.5, 0.5], [63.5, 0.5], [63.5, 63.5], [0.5, 63.5]];
  const mode = (word >> 13) & 7;
  let flags = side < 4 ? FLAGS_SIDE[side][mode] : FLAGS_LID[mode];
  if ((word & BIT_FLAT) !== 0) flags |= 0x80;
  applyTileFlags(flags, uv);
  return uv;
}

// --- state -----------------------------------------------------------------------------------------------------------

const S = {
  info: null,
  count: 0,
  bx: null, by: null, bl: null, lid: null, left: null, right: null, top: null, bottom: null, arrows: null, slope: null,
  idx: null,
  atlas: null,
  gl: null, prog: null, progSolid: null, atlasTex: null,
  chunks: [],
  editBuf: null, editTris: 0,
  highlightBuf: null,
  edits: [], editMap: new Map(), history: [], future: [],
  pick: null, selectedTile: 1,
  cam: { x: 128, y: 128, z: 16, yaw: 0, pitch: -0.35 },
  keys: new Set(), dragging: false, locked: false,
  opts: {
    levels: [true, true, true, true, true, true, false, false],
    onlyEmpty: false, xray: false, fog: true, autoSave: true,
    speed: 12, far: 200, fov: 75, gamma: 1.0,
  },
  fps: 0, frames: 0, lastFpsTime: 0, faceCount: 0, msgTimer: 0,
};

const $ = (id) => document.getElementById(id);
const MAP_PARAM = new URLSearchParams(location.search).get('map') || '';

function apiUrl(path) {
  const map = S.info ? S.info.map : MAP_PARAM;
  return path + (path.includes('?') ? '&' : '?') + 'map=' + encodeURIComponent(map);
}

function msg(text) {
  const el = $('stMsg');
  el.textContent = text;
  clearTimeout(S.msgTimer);
  S.msgTimer = setTimeout(() => { el.textContent = ''; }, 4000);
}

// --- block access ----------------------------------------------------------------------------------------------------

function blockAt(x, y, level) {
  if (x < 0 || y < 0 || level < 0 || x > 255 || y > 255 || level > 7) return -1;
  return S.idx[(level << 16) | (y << 8) | x];
}

function wordOf(i, side) {
  switch (side) {
    case 0: return S.left[i];
    case 1: return S.right[i];
    case 2: return S.top[i];
    case 3: return S.bottom[i];
    default: return S.lid[i];
  }
}

function cellIsAir(x, y, level) {
  const i = blockAt(x, y, level);
  if (i < 0) return true;
  if (S.arrows[i] !== 0) return false;
  return ((S.lid[i] | S.left[i] | S.right[i] | S.top[i] | S.bottom[i]) & TILE_MASK) === 0;
}

const NEIGHBOUR = [[-1, 0], [1, 0], [0, -1], [0, 1]];

function faceVisible(i, side) {
  const w = wordOf(i, side);
  const tile = w & TILE_MASK;
  if (S.opts.onlyEmpty) {
    if (tile !== 0) return false;
  } else if (tile === 0 && !faceCollides(w)) {
    return false;
  }
  if (side === 4) return true;
  if (S.opts.xray) return true;
  return cellIsAir(S.bx[i] + NEIGHBOUR[side][0], S.by[i] + NEIGHBOUR[side][1], S.bl[i]);
}

// --- geometry of a face: 4 corners in the game's corner order (TL, TR, BR, BL of the tile) ---------------------------

function faceCorners(x, y, level, side) {
  const z0 = level, z1 = level + 1;
  if (side === 4) {  // lid: +z, TL=(x,y) TR=(x+1,y) BR=(x+1,y+1) BL=(x,y+1)
    return [[x, y, z1], [x + 1, y, z1], [x + 1, y + 1, z1], [x, y + 1, z1]];
  }
  if (side === 0) {  // left, plane x, normal -x : TL=(y,z1) TR=(y+1,z1) BR=(y+1,z0) BL=(y,z0)
    return [[x, y, z1], [x, y + 1, z1], [x, y + 1, z0], [x, y, z0]];
  }
  if (side === 1) {  // right, plane x+1, normal +x : TL=(y+1,z1) TR=(y,z1) BR=(y,z0) BL=(y+1,z0)
    return [[x + 1, y + 1, z1], [x + 1, y, z1], [x + 1, y, z0], [x + 1, y + 1, z0]];
  }
  if (side === 2) {  // top, plane y, normal -y : TL=(x,z1) TR=(x+1,z1) BR=(x+1,z0) BL=(x,z0)
    return [[x, y, z1], [x + 1, y, z1], [x + 1, y, z0], [x, y, z0]];
  }
  return [[x + 1, y + 1, z1], [x, y + 1, z1], [x, y + 1, z0], [x + 1, y + 1, z0]];  // bottom, normal +y
}

// Writes the 4 vertices (x,y,z,u,v) in TRIANGLES order (0,1,2, 0,2,3 — both windings are drawn, no culling).
function writeFace(out, at, x, y, level, side, word) {
  const c = faceCorners(x, y, level, side);
  const tile = word & TILE_MASK;
  const tx = (tile % S.info.atlasCols) * S.info.tilePx;
  const ty = Math.floor(tile / S.info.atlasCols) * S.info.tilePx;
  const inv = 1 / S.info.atlasSize;
  const uv = faceTileUv(side, word);
  const order = [0, 1, 2, 0, 2, 3];
  for (let k = 0; k < 6; k++) {
    const j = order[k];
    const o = at + k * 5;
    out[o] = c[j][0]; out[o + 1] = c[j][1]; out[o + 2] = c[j][2];
    out[o + 3] = (tx + uv[j][0]) * inv; out[o + 4] = (ty + uv[j][1]) * inv;
  }
}

// --- mesh ------------------------------------------------------------------------------------------------------------

const CHUNK = 32;

function buildMesh() {
  const gl = S.gl;
  for (const ch of S.chunks) { if (ch.vbo) gl.deleteBuffer(ch.vbo); }
  S.chunks = [];
  const counts = new Map();
  S.faceCount = 0;
  for (let i = 0; i < S.count; i++) {
    const cx = S.bx[i] >> 5, cy = S.by[i] >> 5, lv = S.bl[i];
    const key = (lv << 8) | (cy << 4) | cx;
    for (let side = 0; side < 5; side++) {
      if (!faceVisible(i, side)) continue;
      counts.set(key, (counts.get(key) || 0) + 1);
      S.faceCount++;
    }
  }
  for (const [key, n] of counts) {
    const arr = new Float32Array(n * 6 * 5);
    let at = 0;
    const cx = key & 15, cy = (key >> 4) & 15, lv = key >> 8;
    const x0 = cx * CHUNK, y0 = cy * CHUNK;
    for (let y = y0; y < y0 + CHUNK; y++) {
      for (let x = x0; x < x0 + CHUNK; x++) {
        const i = blockAt(x, y, lv);
        if (i < 0) continue;
        for (let side = 0; side < 5; side++) {
          if (!faceVisible(i, side)) continue;
          writeFace(arr, at, x, y, lv, side, wordOf(i, side));
          at += 30;
        }
      }
    }
    const vbo = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    gl.bufferData(gl.ARRAY_BUFFER, arr, gl.STATIC_DRAW);
    S.chunks.push({
      vbo, n: n * 6, level: lv,
      cx: x0 + CHUNK / 2, cy: y0 + CHUNK / 2, cz: lv + 0.5,
    });
  }
  $('stCount').textContent = S.count.toLocaleString('pl') + ' bloków · ' + S.faceCount.toLocaleString('pl') + ' ścian';
}

// --- edits -----------------------------------------------------------------------------------------------------------

function editKey(x, y, level, side) { return ((side * 8 + level) * 256 + y) * 256 + x; }

function editAt(x, y, level, side) { return S.editMap.get(editKey(x, y, level, side)); }

function pushHistory() {
  S.history.push(JSON.stringify(S.edits));
  if (S.history.length > 200) S.history.shift();
  S.future.length = 0;
}

function setEdit(x, y, level, side, word, tile) {
  pushHistory();
  const key = editKey(x, y, level, side);
  const old = S.editMap.get(key);
  if (old) {
    old.word = word; old.tile = tile;
  } else {
    const e = { x, y, level, side, tile, word };
    S.edits.push(e);
    S.editMap.set(key, e);
  }
  refreshEdits();
}

function removeEdit(x, y, level, side) {
  const key = editKey(x, y, level, side);
  if (!S.editMap.has(key)) return;
  pushHistory();
  S.editMap.delete(key);
  S.edits = S.edits.filter((e) => editKey(e.x, e.y, e.level, e.side) !== key);
  refreshEdits();
}

function refreshEdits() {
  buildEditLayer();
  renderEditList();
  $('editCount').textContent = String(S.edits.length);
  if (S.opts.autoSave) saveEdits(true);
}

function buildEditLayer() {
  const gl = S.gl;
  if (S.editBuf) { gl.deleteBuffer(S.editBuf); S.editBuf = null; }
  S.editTris = 0;
  if (!S.edits.length) return;
  const arr = new Float32Array(S.edits.length * 6 * 5);
  let at = 0;
  for (const e of S.edits) {
    writeFace(arr, at, e.x, e.y, e.level, e.side, e.word);
    // lift the quad a hair off the face it covers
    const lift = 0.006;
    const n = SIDE_NORMAL(e.side);
    for (let k = 0; k < 6; k++) {
      const o = at + k * 5;
      arr[o] += n[0] * lift; arr[o + 1] += n[1] * lift; arr[o + 2] += n[2] * lift;
    }
    at += 30;
    S.editTris += 6;
  }
  S.editBuf = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, S.editBuf);
  gl.bufferData(gl.ARRAY_BUFFER, arr, gl.DYNAMIC_DRAW);
}

function SIDE_NORMAL(side) {
  return [[-1, 0, 0], [1, 0, 0], [0, -1, 0], [0, 1, 0], [0, 0, 1]][side];
}

function renderEditList() {
  const box = $('editList');
  box.innerHTML = '';
  const rows = S.edits.slice().sort((a, b) => a.level - b.level || a.y - b.y || a.x - b.x || a.side - b.side);
  for (const e of rows) {
    const row = document.createElement('div');
    row.className = 'row';
    const active = S.pick && S.pick.x === e.x && S.pick.y === e.y && S.pick.level === e.level && S.pick.side === e.side;
    if (active) row.className = 'row active';
    row.innerHTML = `<span>${e.x},${e.y},${e.level} · ${SIDE_SHORT[e.side]} · kafel ${e.tile}</span><span>${e.word.toString(16).padStart(4, '0')}</span>`;
    row.onclick = () => { S.pick = { x: e.x, y: e.y, level: e.level, side: e.side }; updatePickPanel(); focusPick(); };
    box.appendChild(row);
  }
}

function saveEdits(quiet) {
  const body = JSON.stringify({ edits: S.edits });
  fetch(apiUrl('/api/edits'), { method: 'POST', headers: { 'Content-Type': 'application/json' }, body })
    .then((r) => r.json())
    .then((j) => { if (!quiet) msg('zapisano ' + j.count + ' edycji → ' + j.path); })
    .catch((e) => msg('błąd zapisu: ' + e));
}

function loadEdits() {
  return fetch(apiUrl('/api/edits')).then((r) => r.json()).then((list) => {
    S.edits = list || [];
    S.editMap = new Map();
    for (const e of S.edits) S.editMap.set(editKey(e.x, e.y, e.level, e.side), e);
    buildEditLayer();
    renderEditList();
    $('editCount').textContent = String(S.edits.length);
  });
}

// --- webgl -----------------------------------------------------------------------------------------------------------

const VERT = `#version 300 es
in vec3 aPos; in vec2 aUv;
uniform mat4 uViewProj;
out vec2 vUv; out vec3 vWorld;
void main() { vUv = aUv; vWorld = aPos; gl_Position = uViewProj * vec4(aPos, 1.0); }`;

const FRAG = `#version 300 es
precision highp float;
uniform sampler2D uTex;
uniform vec3 uEye; uniform vec3 uLight; uniform float uGamma; uniform float uFog; uniform float uFar; uniform vec3 uFogCol;
uniform float uUnlit;
in vec2 vUv; in vec3 vWorld;
out vec4 outColor;
void main() {
  vec4 c = texture(uTex, vUv);
  if (c.a < 0.5) discard;
  vec3 col = pow(c.rgb, vec3(1.0 / uGamma));
  if (uUnlit > 0.5) { outColor = vec4(col, 1.0); return; }
  vec3 n = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
  if (!gl_FrontFacing) n = -n;
  float diff = max(dot(n, normalize(uLight)), 0.0);
  float shade = 0.62 + 0.38 * diff;
  col *= shade;
  if (uFog > 0.5) {
    float f = clamp(length(uEye - vWorld) / uFar, 0.0, 1.0);
    col = mix(col, uFogCol, f * f);
  }
  outColor = vec4(col, 1.0);
}`;

const SOLID_VERT = `#version 300 es
in vec3 aPos;
uniform mat4 uViewProj;
void main() { gl_Position = uViewProj * vec4(aPos, 1.0); }`;

const SOLID_FRAG = `#version 300 es
precision highp float;
uniform vec4 uColor;
out vec4 outColor;
void main() { outColor = uColor; }`;

function compile(gl, type, src) {
  const sh = gl.createShader(type);
  gl.shaderSource(sh, src);
  gl.compileShader(sh);
  if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(sh));
  return sh;
}

function makeProgram(gl, vs, fs) {
  const p = gl.createProgram();
  gl.attachShader(p, compile(gl, gl.VERTEX_SHADER, vs));
  gl.attachShader(p, compile(gl, gl.FRAGMENT_SHADER, fs));
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
  return p;
}

function initGL() {
  const canvas = $('view');
  const gl = canvas.getContext('webgl2', { antialias: true, alpha: false });
  if (!gl) throw new Error('WebGL2 nie jest dostępny w tej przeglądarce');
  S.gl = gl;
  S.prog = makeProgram(gl, VERT, FRAG);
  S.progSolid = makeProgram(gl, SOLID_VERT, SOLID_FRAG);
  S.loc = {
    aPos: gl.getAttribLocation(S.prog, 'aPos'), aUv: gl.getAttribLocation(S.prog, 'aUv'),
    uViewProj: gl.getUniformLocation(S.prog, 'uViewProj'), uTex: gl.getUniformLocation(S.prog, 'uTex'),
    uEye: gl.getUniformLocation(S.prog, 'uEye'), uLight: gl.getUniformLocation(S.prog, 'uLight'),
    uGamma: gl.getUniformLocation(S.prog, 'uGamma'), uFog: gl.getUniformLocation(S.prog, 'uFog'),
    uFar: gl.getUniformLocation(S.prog, 'uFar'), uFogCol: gl.getUniformLocation(S.prog, 'uFogCol'),
    uUnlit: gl.getUniformLocation(S.prog, 'uUnlit'),
  };
  S.locSolid = {
    aPos: gl.getAttribLocation(S.progSolid, 'aPos'),
    uViewProj: gl.getUniformLocation(S.progSolid, 'uViewProj'),
    uColor: gl.getUniformLocation(S.progSolid, 'uColor'),
  };
  S.highlightBuf = gl.createBuffer();
  S.atlasTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, S.atlasTex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, $('atlasImg'));
  gl.enable(gl.DEPTH_TEST);
  gl.disable(gl.CULL_FACE);
  gl.clearColor(0.07, 0.09, 0.12, 1);
}

function resize() {
  const canvas = $('view');
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const w = Math.floor(canvas.clientWidth * dpr), h = Math.floor(canvas.clientHeight * dpr);
  if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
}

// --- camera & ray ----------------------------------------------------------------------------------------------------

function camBasis() {
  const cp = Math.cos(S.cam.pitch), sp = Math.sin(S.cam.pitch);
  const cy = Math.cos(S.cam.yaw), sy = Math.sin(S.cam.yaw);
  const fwd = [sy * cp, cy * cp, sp];
  const right = [cy, -sy, 0];
  const up = [-sy * sp, -cy * sp, cp];
  return { fwd, right, up };
}

function screenRay(px, py) {
  const canvas = $('view');
  const w = canvas.clientWidth, h = canvas.clientHeight;
  const { fwd, right, up } = camBasis();
  const tanHalf = Math.tan((S.opts.fov * Math.PI / 180) / 2);
  const aspect = w / h;
  const ndcX = (px / w) * 2 - 1, ndcY = 1 - (py / h) * 2;
  const dir = V3.norm(V3.add(fwd, V3.add(V3.mul(right, ndcX * tanHalf * aspect), V3.mul(up, ndcY * tanHalf))));
  return { origin: [S.cam.x, S.cam.y, S.cam.z], dir };
}

function rayPick(origin, dir) {
  let x = Math.floor(origin[0]), y = Math.floor(origin[1]), z = Math.floor(origin[2]);
  const step = [dir[0] > 0 ? 1 : -1, dir[1] > 0 ? 1 : -1, dir[2] > 0 ? 1 : -1];
  const tDelta = [Math.abs(1 / (dir[0] || 1e-9)), Math.abs(1 / (dir[1] || 1e-9)), Math.abs(1 / (dir[2] || 1e-9))];
  const nextBound = [dir[0] > 0 ? x + 1 : x, dir[1] > 0 ? y + 1 : y, dir[2] > 0 ? z + 1 : z];
  const tMax = [
    (nextBound[0] - origin[0]) / (dir[0] || 1e-9), (nextBound[1] - origin[1]) / (dir[1] || 1e-9),
    (nextBound[2] - origin[2]) / (dir[2] || 1e-9)];
  for (let a = 0; a < 3; a++) if (tMax[a] < 0) tMax[a] = 0;
  const test = (bx, by, bz, side) => {
    const i = blockAt(bx, by, bz);
    if (i < 0) return null;
    if (!faceVisible(i, side)) return null;
    return { i, x: bx, y: by, level: bz, side };
  };
  let guard = 0;
  while (guard++ < 6000) {
    if (tMax[0] < tMax[1] && tMax[0] < tMax[2]) {
      const hit = test(step[0] > 0 ? x : x - 1, y, z, 1);
      if (hit) return hit;
      x += step[0]; tMax[0] += tDelta[0];
    } else if (tMax[1] < tMax[2]) {
      const hit = test(x, step[1] > 0 ? y : y - 1, z, 3);
      if (hit) return hit;
      y += step[1]; tMax[1] += tDelta[1];
    } else {
      const hit = test(x, y, step[2] > 0 ? z : z - 1, 4);
      if (hit) return hit;
      z += step[2]; tMax[2] += tDelta[2];
    }
    if (z < -1) return null;
    if (step[2] > 0 && z > 8) return null;
    if (step[0] < 0 && x < 0) return null;
    if (step[0] > 0 && x > 255) return null;
    if (step[1] < 0 && y < 0) return null;
    if (step[1] > 0 && y > 255) return null;
  }
  return null;
}

// --- picking the mouse -----------------------------------------------------------------------------------------------

function pickAtClient(clientX, clientY) {
  const canvas = $('view');
  const rect = canvas.getBoundingClientRect();
  const px = clientX - rect.left, py = clientY - rect.top;
  const ray = screenRay(px, py);
  const hit = rayPick(ray.origin, ray.dir);
  S.pick = hit;
  updatePickPanel();
  renderEditList();
  return hit;
}

function pickAtCentre() {
  const canvas = $('view');
  return pickAtClient(canvas.getBoundingClientRect().left + canvas.clientWidth / 2,
    canvas.getBoundingClientRect().top + canvas.clientHeight / 2);
}

function updatePickPanel() {
  const box = $('pickinfo');
  const p = S.pick;
  if (!p) {
    box.textContent = 'kliknij w mapę';
    $('btnApply').disabled = true;
    $('btnRemove').disabled = true;
    return;
  }
  const w = wordOf(p.i, p.side);
  const tile = w & TILE_MASK;
  const e = editAt(p.x, p.y, p.level, p.side);
  box.textContent =
    `komórka  x ${p.x}  y ${p.y}  poziom ${p.level}\n` +
    `ściana   ${SIDE_NAMES[p.side]}\n` +
    `słowo    0x${w.toString(16).padStart(4, '0')}  kafel ${tile}  tryb ${(w >> 13) & 7}\n` +
    `flagi    wall ${(w & BIT_WALL) ? 1 : 0}  bullet ${(w & BIT_BULLET) ? 1 : 0}  flat ${(w & BIT_FLAT) ? 1 : 0}\n` +
    `kształt  ${shapeName(S.slope[p.i])} (0x${S.slope[p.i].toString(16).padStart(2, '0')})  strzałki ${S.arrows[p.i].toString(16).padStart(2, '0')}\n` +
    (e ? `EDYCJA   kafel ${e.tile}  0x${e.word.toString(16).padStart(4, '0')}` : 'brak edycji');
  $('btnApply').disabled = false;
  $('btnRemove').disabled = !e;
  if (tile !== 0) $('tileInput').value = String(tile);
  const mode = (w >> 13) & 7;
  $('modeSel').value = String(mode);
  $('flagWall').checked = (w & BIT_WALL) !== 0;
  $('flagBullet').checked = (w & BIT_BULLET) !== 0;
  $('flagFlat').checked = (w & BIT_FLAT) !== 0;
}

function applyToPick() {
  const p = S.pick;
  if (!p) { msg('najpierw wskaż ścianę'); return; }
  const tile = Math.max(0, Math.min(1023, parseInt($('tileInput').value, 10) || 0));
  let word = tile & TILE_MASK;
  if ($('flagWall').checked) word |= BIT_WALL;
  if ($('flagBullet').checked) word |= BIT_BULLET;
  if ($('flagFlat').checked) word |= BIT_FLAT;
  word |= (parseInt($('modeSel').value, 10) & 7) << 13;
  setEdit(p.x, p.y, p.level, p.side, word, tile);
  updatePickPanel();
  msg(`kafel ${tile} → ${p.x},${p.y},${p.level} ${SIDE_SHORT[p.side]}`);
}

function focusPick() {
  const p = S.pick;
  if (!p) return;
  const { fwd } = camBasis();
  const c = faceCorners(p.x, p.y, p.level, p.side);
  const cx = (c[0][0] + c[2][0]) / 2, cy = (c[0][1] + c[2][1]) / 2, cz = (c[0][2] + c[2][2]) / 2;
  S.cam.x = cx - fwd[0] * 6; S.cam.y = cy - fwd[1] * 6; S.cam.z = cz - fwd[2] * 6;
}

// --- the frame -------------------------------------------------------------------------------------------------------

function render(now) {
  const gl = S.gl;
  resize();
  const canvas = $('view');
  gl.viewport(0, 0, canvas.width, canvas.height);
  gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

  const { fwd, right, up } = camBasis();
  const eye = [S.cam.x, S.cam.y, S.cam.z];
  const aspect = canvas.width / canvas.height;
  const proj = M4.perspective((S.opts.fov * Math.PI / 180), aspect, 0.05, Math.max(S.opts.far * 2, 400));
  const view = M4.lookAt(eye, V3.add(eye, fwd), up);
  const viewProj = M4.mul(proj, view);

  gl.useProgram(S.prog);
  gl.uniformMatrix4fv(S.loc.uViewProj, false, viewProj);
  gl.uniform3fv(S.loc.uEye, eye);
  gl.uniform3f(S.loc.uLight, 0.42, 0.38, 0.82);
  gl.uniform1f(S.loc.uGamma, S.opts.gamma);
  gl.uniform1f(S.loc.uFog, S.opts.fog ? 1 : 0);
  gl.uniform1f(S.loc.uFar, S.opts.far);
  gl.uniform3f(S.loc.uFogCol, 0.07, 0.09, 0.12);
  gl.uniform1f(S.loc.uUnlit, 0);
  gl.activeTexture(gl.TEXTURE0);
  gl.bindTexture(gl.TEXTURE_2D, S.atlasTex);
  gl.uniform1i(S.loc.uTex, 0);

  const drawBuf = (vbo, n) => {
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    gl.enableVertexAttribArray(S.loc.aPos);
    gl.vertexAttribPointer(S.loc.aPos, 3, gl.FLOAT, false, 20, 0);
    gl.enableVertexAttribArray(S.loc.aUv);
    gl.vertexAttribPointer(S.loc.aUv, 2, gl.FLOAT, false, 20, 12);
    gl.drawArrays(gl.TRIANGLES, 0, n);
  };

  let drawn = 0;
  const far = S.opts.far;
  for (const ch of S.chunks) {
    if (!S.opts.levels[ch.level]) continue;
    const dx = ch.cx - eye[0], dy = ch.cy - eye[1], dz = ch.cz - eye[2];
    if (Math.hypot(dx, dy, dz) > far + 48) continue;
    drawBuf(ch.vbo, ch.n);
    drawn += ch.n / 6;
  }
  if (S.editBuf) {
    gl.enable(gl.POLYGON_OFFSET_FILL);
    gl.polygonOffset(-1.0, -1.0);
    drawBuf(S.editBuf, S.editTris);
    gl.disable(gl.POLYGON_OFFSET_FILL);
  }

  // the picked face: a translucent sheet just off it
  if (S.pick) {
    const p = S.pick;
    const c = faceCorners(p.x, p.y, p.level, p.side);
    const n = SIDE_NORMAL(p.side);
    const arr = new Float32Array(18 * 3);
    const order = [0, 1, 2, 0, 2, 3];
    for (let k = 0; k < 6; k++) {
      const j = order[k];
      arr[k * 3] = c[j][0] + n[0] * 0.012;
      arr[k * 3 + 1] = c[j][1] + n[1] * 0.012;
      arr[k * 3 + 2] = c[j][2] + n[2] * 0.012;
    }
    gl.useProgram(S.progSolid);
    gl.uniformMatrix4fv(S.locSolid.uViewProj, false, viewProj);
    gl.uniform4f(S.locSolid.uColor, 1.0, 0.72, 0.25, 0.35);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.depthFunc(gl.LEQUAL);
    gl.bindBuffer(gl.ARRAY_BUFFER, S.highlightBuf);
    gl.bufferData(gl.ARRAY_BUFFER, arr, gl.DYNAMIC_DRAW);
    gl.enableVertexAttribArray(S.locSolid.aPos);
    gl.vertexAttribPointer(S.locSolid.aPos, 3, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLES, 0, 6);
    gl.depthFunc(gl.LESS);
    gl.disable(gl.BLEND);
  }

  S.frames++;
  if (now - S.lastFpsTime > 500) {
    S.fps = Math.round(S.frames * 1000 / (now - S.lastFpsTime));
    S.frames = 0;
    S.lastFpsTime = now;
    $('stFps').textContent = S.fps + ' fps · ' + drawn.toLocaleString('pl') + ' ścian';
  }
  $('stCam').textContent = `x ${S.cam.x.toFixed(2)} y ${S.cam.y.toFixed(2)} z ${S.cam.z.toFixed(2)} · yaw ${S.cam.yaw.toFixed(2)} · pitch ${S.cam.pitch.toFixed(2)}`;
}

let lastTime = 0;
function frame(now) {
  const dt = Math.min((now - (lastTime || now)) / 1000, 0.1);
  lastTime = now;
  stepCamera(dt);
  render(now);
  requestAnimationFrame(frame);
}

function stepCamera(dt) {
  const { fwd, right, up } = camBasis();
  const k = S.keys;
  const fast = k.has('ShiftLeft') || k.has('ShiftRight') ? 4 : 1;
  const speed = S.opts.speed * fast * dt;
  const forwardOnly = V3.norm([fwd[0], fwd[1], fwd[2]]);
  if (k.has('KeyW') || k.has('ArrowUp')) { S.cam.x += forwardOnly[0] * speed; S.cam.y += forwardOnly[1] * speed; S.cam.z += fwd[2] * speed; }
  if (k.has('KeyS') || k.has('ArrowDown')) { S.cam.x -= forwardOnly[0] * speed; S.cam.y -= forwardOnly[1] * speed; S.cam.z -= fwd[2] * speed; }
  if (k.has('KeyA') || k.has('ArrowLeft')) { S.cam.x -= right[0] * speed; S.cam.y -= right[1] * speed; }
  if (k.has('KeyD') || k.has('ArrowRight')) { S.cam.x += right[0] * speed; S.cam.y += right[1] * speed; }
  if (k.has('KeyE') || k.has('PageUp')) S.cam.z += speed;
  if (k.has('KeyQ') || k.has('PageDown')) S.cam.z -= speed;
}

// --- input -----------------------------------------------------------------------------------------------------------

function bindInput() {
  const canvas = $('view');
  window.addEventListener('keydown', (ev) => {
    if (ev.target && (ev.target.tagName === 'INPUT' || ev.target.tagName === 'SELECT')) return;
    S.keys.add(ev.code);
    if (ev.ctrlKey && ev.code === 'KeyS') { ev.preventDefault(); saveEdits(); return; }
    if (ev.ctrlKey && ev.code === 'KeyZ') { ev.preventDefault(); undo(); return; }
    if (ev.ctrlKey && ev.code === 'KeyY') { ev.preventDefault(); redo(); return; }
    if (ev.code === 'F5') { ev.preventDefault(); reloadPage(); return; }
    if (ev.code === 'KeyF') { focusPick(); return; }
    if (ev.code === 'Delete' || ev.code === 'Backspace') { if (S.pick) removeEdit(S.pick.x, S.pick.y, S.pick.level, S.pick.side); updatePickPanel(); return; }
    if (ev.code === 'Enter') { applyToPick(); return; }
    if (ev.code.startsWith('Digit')) {
      const n = parseInt(ev.code.slice(5), 10);
      if (n >= 1 && n <= 8) { S.opts.levels[n - 1] = !S.opts.levels[n - 1]; syncOptionsUI(); return; }
    }
  });
  window.addEventListener('keyup', (ev) => S.keys.delete(ev.code));
  window.addEventListener('blur', () => S.keys.clear());

  canvas.addEventListener('mousedown', (ev) => {
    if (ev.button === 0) {
      S.dragging = true;
      S.dragMoved = 0;
      S.downAt = [ev.clientX, ev.clientY];
      canvas.classList.add('looking');
    }
  });
  window.addEventListener('mouseup', (ev) => {
    if (ev.button !== 0) return;
    if (S.dragging && S.dragMoved < 4 && !document.pointerLockElement) {
      pickAtClient(ev.clientX, ev.clientY);
    }
    S.dragging = false;
    canvas.classList.remove('looking');
  });
  window.addEventListener('mousemove', (ev) => {
    if (document.pointerLockElement === canvas) {
      S.cam.yaw += ev.movementX * 0.0025;
      S.cam.pitch = Math.max(-1.55, Math.min(1.55, S.cam.pitch - ev.movementY * 0.0025));
      return;
    }
    if (S.dragging) {
      S.dragMoved += Math.abs(ev.movementX) + Math.abs(ev.movementY);
      S.cam.yaw += ev.movementX * 0.0035;
      S.cam.pitch = Math.max(-1.55, Math.min(1.55, S.cam.pitch - ev.movementY * 0.0035));
    }
  });
  canvas.addEventListener('wheel', (ev) => {
    ev.preventDefault();
    if (ev.shiftKey) {
      S.opts.speed = Math.max(1, Math.min(60, S.opts.speed * (ev.deltaY > 0 ? 0.85 : 1.18)));
      syncOptionsUI();
    } else {
      S.cam.z += (ev.deltaY > 0 ? -1 : 1) * Math.max(0.5, S.opts.speed * 0.15);
    }
  }, { passive: false });
  canvas.addEventListener('dblclick', (ev) => {
    // double click while the pointer is locked picks at the crosshair
    if (document.pointerLockElement === canvas) { pickAtCentre(); return; }
    pickAtClient(ev.clientX, ev.clientY);
  });
  document.addEventListener('pointerlockchange', () => {
    S.locked = document.pointerLockElement === canvas;
    document.body.classList.toggle('locked', S.locked);
  });
}

// --- the tile palette ------------------------------------------------------------------------------------------------

function buildPalette() {
  const canvas = $('paletteCanvas');
  const cell = 56, label = 12, cols = 16;
  const rows = Math.ceil(1024 / cols);
  canvas.width = cols * cell;
  canvas.height = rows * (cell + label);
  const ctx = canvas.getContext('2d');
  ctx.imageSmoothingEnabled = false;
  ctx.fillStyle = '#0c1016';
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  for (let t = 1; t < 1024; t++) {
    const cx = (t % cols) * cell, cy = Math.floor(t / cols) * (cell + label);
    const sx = (t % S.info.atlasCols) * S.info.tilePx, sy = Math.floor(t / S.info.atlasCols) * S.info.tilePx;
    ctx.fillStyle = '#1a212b';
    ctx.fillRect(cx + 2, cy + 2, cell - 4, cell - 4);
    ctx.drawImage($('atlasImg'), sx, sy, S.info.tilePx, S.info.tilePx, cx + 2, cy + 2, cell - 4, cell - 4);
    ctx.fillStyle = '#8b97a8';
    ctx.font = '10px ui-monospace, monospace';
    ctx.textAlign = 'center';
    ctx.fillText(String(t), cx + cell / 2, cy + cell + 10);
  }
  const select = (ev) => {
    const rect = canvas.getBoundingClientRect();
    const px = (ev.clientX - rect.left) * (canvas.width / rect.width);
    const py = (ev.clientY - rect.top) * (canvas.height / rect.height);
    const col = Math.floor(px / cell), row = Math.floor(py / (cell + label));
    const t = row * cols + col;
    if (t < 1 || t > 1023) return;
    S.selectedTile = t;
    $('tileInput').value = String(t);
    ctx.strokeStyle = '#ffb347';
    ctx.lineWidth = 2;
    ctx.strokeRect(col * cell + 1, row * (cell + label) + 1, cell - 2, cell - 2);
    if (ev.detail >= 2) applyToPick();
  };
  canvas.addEventListener('click', select);
  canvas.addEventListener('dblclick', select);
  $('paletteSearch').addEventListener('input', (ev) => {
    const v = parseInt(ev.target.value, 10);
    if (v >= 1 && v <= 1023) {
      $('tileInput').value = String(v);
      S.selectedTile = v;
      const row = Math.floor(v / cols);
      $('paletteWrap').scrollTop = row * (cell + label) - 40;
    }
  });
}

// --- options ui ------------------------------------------------------------------------------------------------------

function syncOptionsUI() {
  const lv = $('levels');
  lv.innerHTML = '';
  for (let l = 0; l < 8; l++) {
    const cb = document.createElement('input');
    cb.type = 'checkbox'; cb.checked = S.opts.levels[l]; cb.title = 'poziom ' + l;
    cb.onchange = () => { S.opts.levels[l] = cb.checked; };
    lv.appendChild(cb);
  }
  $('optOnlyEmpty').checked = S.opts.onlyEmpty;
  $('optXray').checked = S.opts.xray;
  $('optFog').checked = S.opts.fog;
  $('optAuto').checked = S.opts.autoSave;
  $('optSpeed').value = S.opts.speed; $('speedVal').textContent = S.opts.speed;
  $('optFar').value = S.opts.far; $('farVal').textContent = S.opts.far;
  $('optFov').value = S.opts.fov; $('fovVal').textContent = S.opts.fov;
  $('optGamma').value = S.opts.gamma; $('gammaVal').textContent = S.opts.gamma.toFixed(2);
}

let rebuildTimer = 0;
function scheduleRebuild() {
  clearTimeout(rebuildTimer);
  rebuildTimer = setTimeout(() => buildMesh(), 60);
}

function bindOptions() {
  $('optOnlyEmpty').onchange = (e) => { S.opts.onlyEmpty = e.target.checked; scheduleRebuild(); };
  $('optXray').onchange = (e) => { S.opts.xray = e.target.checked; scheduleRebuild(); };
  $('optFog').onchange = (e) => { S.opts.fog = e.target.checked; };
  $('optAuto').onchange = (e) => { S.opts.autoSave = e.target.checked; };
  $('optSpeed').oninput = (e) => { S.opts.speed = +e.target.value; $('speedVal').textContent = S.opts.speed; };
  $('optFar').oninput = (e) => { S.opts.far = +e.target.value; $('farVal').textContent = S.opts.far; };
  $('optFov').oninput = (e) => { S.opts.fov = +e.target.value; $('fovVal').textContent = S.opts.fov; };
  $('optGamma').oninput = (e) => { S.opts.gamma = +e.target.value; $('gammaVal').textContent = (+e.target.value).toFixed(2); };
}

// --- menu ------------------------------------------------------------------------------------------------------------

function undo() {
  if (!S.history.length) return;
  S.future.push(JSON.stringify(S.edits));
  restoreEdits(S.history.pop());
}

function redo() {
  if (!S.future.length) return;
  S.history.push(JSON.stringify(S.edits));
  restoreEdits(S.future.pop());
}

function restoreEdits(json) {
  S.edits = JSON.parse(json || '[]');
  S.editMap = new Map();
  for (const e of S.edits) S.editMap.set(editKey(e.x, e.y, e.level, e.side), e);
  buildEditLayer();
  renderEditList();
  $('editCount').textContent = String(S.edits.length);
  updatePickPanel();
  if (S.opts.autoSave) saveEdits(true);
}

function reloadPage() {
  if (S.edits.length && !confirm('Odświeżyć stronę? Niezapisane zmiany w pamięci zginą.')) return;
  location.reload();
}

function exportReport() {
  const rows = S.edits.map((e) => {
    const i = blockAt(e.x, e.y, e.level);
    const before = i >= 0 ? wordOf(i, e.side) : 0;
    return { x: e.x, y: e.y, level: e.level, side: e.side, sideName: SIDE_SHORT[e.side], before: '0x' + before.toString(16),
      beforeTile: before & TILE_MASK, after: '0x' + e.word.toString(16), afterTile: e.word & TILE_MASK };
  });
  const blob = new Blob([JSON.stringify({ map: S.info.map, edits: rows }, null, 1)], { type: 'application/json' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = `edits3d_${S.info.map}_report.json`;
  a.click();
  msg('raport: ' + rows.length + ' edycji');
}

function showHelp(kind) {
  const box = $('help');
  if (kind === 'keys') {
    box.innerHTML = `<h3>Skróty</h3>
      <p><kbd>W</kbd><kbd>A</kbd><kbd>S</kbd><kbd>D</kbd> lot · <kbd>E</kbd>/<kbd>Q</kbd> góra/dół ·
      <kbd>Shift</kbd> szybciej · kółko: wysokość (z Shift: prędkość)</p>
      <p>LPM przeciąganie: obrót kamery · LPM klik: wybór ściany · LPM dwuklik: nałożenie kafla</p>
      <p><kbd>F</kbd> podejdź do wskazanej ściany · <kbd>Enter</kbd> zastosuj kafel · <kbd>Del</kbd> usuń edycję</p>
      <p><kbd>1</kbd>…<kbd>8</kbd> poziomy włącz/wyłącz · <kbd>Ctrl</kbd>+<kbd>S</kbd> zapisz · <kbd>Ctrl</kbd>+<kbd>Z</kbd>/<kbd>Y</kbd> cofnij/ponów</p>`;
  } else {
    box.innerHTML = `<h3>reG2-3D — edytor mapy 3D</h3>
      <p>Edytor czyta mapę wprost z pliku <code>.gmp</code> (bloki, wysokości, ściany) i atlas kafli wytworzony przez
      grę (<code>REG2_3D_TILEATLAS</code>). Edycje lądują w osobnym pliku CSV — plik mapy i styl się nie zmieniają.</p>
      <p>Format wiersza: <code>x,y,level,side,tile,word</code>; <code>side</code> 0 lewa (−x), 1 prawa (+x), 2 górna (−y),
      3 dolna (+y), 4 wieko; <code>word</code> to całe 16-bitowe słowo ściany (kafel + bity wall/bullet/flat/obrót).</p>`;
  }
  box.classList.remove('hidden');
  box.onclick = () => box.classList.add('hidden');
}

function bindMenu() {
  for (const m of document.querySelectorAll('.menu')) {
    m.addEventListener('click', (ev) => {
      const open = m.classList.contains('open');
      for (const x of document.querySelectorAll('.menu')) x.classList.remove('open');
      if (!open) m.classList.add('open');
      ev.stopPropagation();
    });
  }
  document.addEventListener('click', () => {
    for (const x of document.querySelectorAll('.menu')) x.classList.remove('open');
  });
  document.querySelectorAll('.drop button').forEach((b) => {
    b.addEventListener('click', (ev) => {
      const act = b.dataset.act;
      ev.stopPropagation();
      for (const x of document.querySelectorAll('.menu')) x.classList.remove('open');
      switch (act) {
        case 'save': saveEdits(); break;
        case 'reload': loadEdits().then(() => msg('wczytano edycje z pliku')); break;
        case 'report': exportReport(); break;
        case 'reloadmap': reloadPage(); break;
        case 'undo': undo(); break;
        case 'redo': redo(); break;
        case 'remove': if (S.pick) { removeEdit(S.pick.x, S.pick.y, S.pick.level, S.pick.side); updatePickPanel(); } break;
        case 'clear':
          if (confirm('Usunąć wszystkie edycje?')) { pushHistory(); S.edits = []; S.editMap = new Map(); refreshEdits(); }
          break;
        case 'viewiso': S.cam.pitch = -0.62; S.cam.yaw = 0.78; break;
        case 'viewtop': S.cam.pitch = -1.55; S.cam.yaw = 0; break;
        case 'viewground': S.cam.z = 1.6; S.cam.pitch = -0.05; break;
        case 'viewpick': focusPick(); break;
        case 'clearopts':
          S.opts = { levels: S.opts.levels, onlyEmpty: false, xray: false, fog: true, autoSave: S.opts.autoSave,
            speed: 12, far: 200, fov: 75, gamma: 1.0 };
          syncOptionsUI(); scheduleRebuild(); break;
        case 'helpkeys': showHelp('keys'); break;
        case 'about': showHelp('about'); break;
        default: break;
      }
    });
  });
  $('btnApply').onclick = applyToPick;
  $('btnRemove').onclick = () => { if (S.pick) { removeEdit(S.pick.x, S.pick.y, S.pick.level, S.pick.side); updatePickPanel(); } };
  $('btnSave').onclick = () => saveEdits();
  const sel = $('modeSel');
  for (let m = 0; m < 8; m++) {
    const o = document.createElement('option');
    o.value = String(m); o.textContent = String(m);
    sel.appendChild(o);
  }
}

// --- boot ------------------------------------------------------------------------------------------------------------

function decodeBlocks(buf) {
  const dv = new DataView(buf);
  const n = dv.getUint32(0, true);
  S.count = n;
  S.bx = new Uint8Array(n); S.by = new Uint8Array(n); S.bl = new Uint8Array(n);
  S.lid = new Uint16Array(n); S.left = new Uint16Array(n); S.right = new Uint16Array(n);
  S.top = new Uint16Array(n); S.bottom = new Uint16Array(n);
  S.arrows = new Uint8Array(n); S.slope = new Uint8Array(n);
  S.idx = new Int32Array(8 * 65536).fill(-1);
  let at = 4;
  for (let i = 0; i < n; i++) {
    const x = dv.getUint8(at), y = dv.getUint8(at + 1), l = dv.getUint8(at + 2);
    S.bx[i] = x; S.by[i] = y; S.bl[i] = l;
    S.lid[i] = dv.getUint16(at + 3, true);
    S.left[i] = dv.getUint16(at + 5, true);
    S.right[i] = dv.getUint16(at + 7, true);
    S.top[i] = dv.getUint16(at + 9, true);
    S.bottom[i] = dv.getUint16(at + 11, true);
    S.arrows[i] = dv.getUint8(at + 13);
    S.slope[i] = dv.getUint8(at + 14);
    S.idx[(l << 16) | (y << 8) | x] = i;
    at += 15;
  }
}

async function boot() {
  S.info = await (await fetch(apiUrl('/api/info'))).json();
  $('maptitle').textContent = `${S.info.map}.gmp · ${S.info.blocks.toLocaleString('pl')} bloków · edycje: ${S.info.edits}`;
  $('stMap').textContent = S.info.map;
  document.title = `reG2-3D edytor — ${S.info.map}`;

  const mapList = $('maplist');
  for (const m of S.info.maps) {
    const b = document.createElement('button');
    b.textContent = m;
    if (m === S.info.map) b.className = 'active';
    b.onclick = () => { location.href = '?map=' + encodeURIComponent(m); };
    mapList.appendChild(b);
  }

  const atlasImg = new Image();
  atlasImg.id = 'atlasImg';
  await new Promise((res, rej) => { atlasImg.onload = res; atlasImg.onerror = rej; atlasImg.src = '/api/atlas.png'; });
  atlasImg.style.display = 'none';
  document.body.appendChild(atlasImg);

  decodeBlocks(await (await fetch(apiUrl('/api/blocks'))).arrayBuffer());
  initGL();
  bindInput();
  bindMenu();
  bindOptions();
  syncOptionsUI();
  buildPalette();

  const cam = new URLSearchParams(location.search).get('cam');
  S.cam.x = 128; S.cam.y = 128; S.cam.z = 22;
  buildMesh();
  await loadEdits();
  updatePickPanel();

  requestAnimationFrame(frame);
  msg('gotowe — ' + S.count.toLocaleString('pl') + ' bloków');
}

boot().catch((err) => {
  document.body.innerHTML = `<pre style="color:#ff6b6b;padding:24px;white-space:pre-wrap">Błąd edytora:\n${err && err.stack || err}</pre>`;
});
