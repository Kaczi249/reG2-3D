// Temporal anti-aliasing and upscaling, shared by OpenGL (taa.frag.glsl) and Vulkan (vulkan3d/taa.comp.glsl). The 3D
// target is drawn with its projection moved by a part of a pixel, a different one every frame; this pass lays that frame
// over the pictures before it, at the frame's own size whatever size the target has.
// Every pixel's place in the last frame comes from the depth and the two cameras. What moves by itself (cars, people) is
// not in the depth, so the frame names its movers as boxes with the place they had before (uTaa[12..], models3d_draw.cpp
// MovingBoxes): a pixel inside one moves with it. The history is held inside the colours the pixel has around it now
// (variance clipping), which is what keeps uncovered ground and the limbs of a walking body from trailing.
// Rows: 0 eye, near | 1 right, tan x | 2 up, tan y | 3 forward, far | 4 last eye, how near the lens a pixel hangs on the
// camera (the first-person hands) | 5 last right, tan x | 6 last up, tan y | 7 last forward, 1 where there is no history |
// 8 the target's size and its inverse | 9 the output's | 10 the jitter in uv, the number of boxes, the debug view |
// 11 the most frames a pixel remembers, the clipping's width at rest and in motion | then four rows a box: centre and
// half width, last centre and half length, cos and sin of its angle now and before, its half height.
vec3 TaaIn(vec3 c)
{
  c /= 1.0 + max(max(c.r, c.g), c.b); // one lamp's pixel must not outweigh its neighbours
  return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25)));
}
vec3 TaaOut(vec3 y)
{
  vec3 c = max(vec3(y.x + y.y - y.z, y.x + y.z, y.x - y.y - y.z), vec3(0.0));
  return c / max(1.0 - max(max(c.r, c.g), c.b), 0.002);
}
float TaaDepth(float d)
{
  float n = uTaa[0].w, f = uTaa[3].w;
  return 2.0 * n * f / max(f + n - (d * 2.0 - 1.0) * (f - n), 1e-4);
}
// The last picture through a Catmull-Rom filter: a bilinear read softens it a little more with every frame.
vec3 TaaHistory(vec2 uv)
{
  vec2 size = uTaa[9].xy, inv = uTaa[9].zw;
  vec2 at = uv * size, mid = floor(at - 0.5) + 0.5, f = at - mid;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
  vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
  vec2 p0 = (mid - 1.0) * inv, p3 = (mid + 2.0) * inv, p12 = (mid + w2 / w12) * inv;
  vec4 sum = vec4(textureLod(uTaaHistory, p12, 0.0).rgb, 1.0) * (w12.x * w12.y);
  sum += vec4(textureLod(uTaaHistory, vec2(p12.x, p0.y), 0.0).rgb, 1.0) * (w12.x * w0.y);
  sum += vec4(textureLod(uTaaHistory, vec2(p0.x, p12.y), 0.0).rgb, 1.0) * (w0.x * w12.y);
  sum += vec4(textureLod(uTaaHistory, vec2(p3.x, p12.y), 0.0).rgb, 1.0) * (w3.x * w12.y);
  sum += vec4(textureLod(uTaaHistory, vec2(p12.x, p3.y), 0.0).rgb, 1.0) * (w12.x * w3.y);
  return max(sum.rgb / sum.w, vec3(0.0));
}
// rgb the picture, a how many frames are in it.
vec4 TaaResolve(vec2 uv)
{
  vec2 size = uTaa[8].xy;
  vec2 at = (uv + uTaa[10].xy) * size, mid = floor(at);
  float narrow = uTaa[9].x * uTaa[8].z; // a finer output wants a narrower filter over the target's pixels
  vec3 sum = vec3(0.0), m1 = vec3(0.0), m2 = vec3(0.0);
  float weights = 0.0, nearest = 0.0, deepest = 1.0;
  for (int j = -1; j <= 1; j++)
  {
    for (int i = -1; i <= 1; i++)
    {
      vec2 p = mid + vec2(float(i), float(j)) + 0.5;
      vec2 q = clamp(p, vec2(0.5), size - 0.5) * uTaa[8].zw, d = p - at;
      vec3 c = TaaIn(textureLod(uTaaColour, q, 0.0).rgb);
      float w = exp(-2.3 * narrow * narrow * dot(d, d));
      sum += c * w;
      weights += w;
      nearest = max(nearest, w);
      m1 += c;
      m2 += c * c;
      deepest = min(deepest, textureLod(uTaaDepth, q, 0.0).r);
    }
  }
  vec3 now = sum / max(weights, 1e-5);
  float z = TaaDepth(deepest);
  vec2 ndc = uv * 2.0 - 1.0;
  vec3 world = uTaa[0].xyz + uTaa[3].xyz * z + uTaa[1].xyz * (ndc.x * uTaa[1].w * z) + uTaa[2].xyz * (ndc.y * uTaa[2].w * z);
  int boxes = int(uTaa[10].z + 0.5);
  float inBox = 0.0;
  bool onLens = z < uTaa[4].w;
  for (int i = 0; i < REG2_TAA_BOXES; i++)
  {
    if (i >= boxes || onLens) { break; }
    vec4 b0 = uTaa[12 + i * 4], b1 = uTaa[13 + i * 4], turn = uTaa[14 + i * 4];
    vec3 rel = world - b0.xyz;
    vec2 local = vec2(rel.x * turn.x - rel.y * turn.y, rel.x * turn.y + rel.y * turn.x);
    if (abs(local.x) < b0.w && abs(local.y) < b1.w && abs(rel.z) < uTaa[15 + i * 4].x)
    {
      world = b1.xyz + vec3(local.x * turn.z + local.y * turn.w, -local.x * turn.w + local.y * turn.z, rel.z);
      inBox = 1.0;
      break;
    }
  }
  vec3 rel = world - uTaa[4].xyz;
  float pz = dot(rel, uTaa[7].xyz);
  vec2 before = 0.5 + 0.5 * vec2(dot(rel, uTaa[5].xyz) / (max(pz, 1e-3) * uTaa[5].w), dot(rel, uTaa[6].xyz) / (max(pz, 1e-3) * uTaa[6].w));
  if (onLens) { before = uv; pz = 1.0; }
  vec2 inside = step(abs(before - 0.5), vec2(0.5));
  float known = uTaa[7].w > 0.5 || pz < 0.02 ? 0.0 : inside.x * inside.y;
  float frames = 0.0;
  if (known > 0.5)
  {
    m1 /= 9.0;
    vec3 spread = sqrt(max(m2 / 9.0 - m1 * m1, vec3(0.0)));
    float moved = length((uv - before) * uTaa[9].xy);
    spread = spread * mix(uTaa[11].y, uTaa[11].z, clamp(moved * 0.5, 0.0, 1.0)) + 1e-4;
    vec3 past = TaaIn(TaaHistory(before)), off = past - m1;
    vec3 ratio = abs(off / spread);
    float over = max(max(ratio.x, ratio.y), ratio.z);
    past = m1 + (over > 1.0 ? off / over : off);
    frames = min(textureLod(uTaaHistory, before, 0.0).a, uTaa[11].x);
    float total = frames + nearest;
    now = mix(past, now, clamp(nearest / max(total, 1e-4), 0.0, 1.0));
  }
  vec3 colour = TaaOut(now);
  if (uTaa[10].w > 0.5)
  {
    colour = mix(colour, vec3(inBox, 1.0 - known, onLens ? 1.0 : 0.0), 0.5);
  }
  return vec4(colour, min(frames + nearest, uTaa[11].x));
}
