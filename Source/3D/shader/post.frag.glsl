// The post pass (depth of field, motion blur, god rays, lens flare). The GL path declares the inputs as plain
// uniforms; the Vulkan path (vulkan3d/post.frag.glsl) declares them in the PostFrame block (vulkan3d/post_frame.glsl)
// and binds the colour and depth images as samplers, so the body below is compiled by both.
#ifndef REG2_VK_UNIFORMS
in vec2 vUv;
uniform sampler2D uImage;
uniform sampler2D uDepth;
uniform vec2 uTexel;
uniform float uNear;
uniform float uFar;
uniform float uFocus;
uniform float uDof;
uniform float uRays;
uniform float uFlare;
uniform vec2 uSunUv;
uniform float uSunFront;
uniform vec3 uSunColour;
uniform float uTime;
// Camera basis of this frame and of the previous one, for the per-pixel motion vectors of the motion blur: the
// world point under the pixel is rebuilt from the depth target and reprojected into the last frame's camera.
uniform vec3 uEye;
uniform vec3 uRight;
uniform vec3 uUp;
uniform vec3 uFwd;
uniform vec2 uTan;
uniform vec3 uPrevEye;
uniform vec3 uPrevRight;
uniform vec3 uPrevUp;
uniform vec3 uPrevFwd;
uniform vec2 uPrevTan;
uniform float uBlur;
out vec4 oColour;
#endif
float Lin(float d)
{
  float z = d * 2.0 - 1.0;
  return 2.0 * uNear * uFar / max(uFar + uNear - z * (uFar - uNear), 1e-4);
}
float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main()
{
  vec3 col = texture(uImage, vUv).rgb;
  float z = Lin(texture(uDepth, vUv).r);
// Depth of field: the eye's focus is the character (uFocus, cells along the view); a surface off it is blurred
// by its circle of confusion with a small golden-angle disc of the scene (depth-aware so an edge does not smear
// the foreground across the background).
  if (uDof > 0.001)
  {
// The blur is kept off everything the player works with: the character and the street around him stay sharp
// (the first version blurred anything past twice the focus distance, so a car across the road and a sign over
// the roof came out smeared). Only what is far away softens (from six cells past the focus to forty-five), and
// something right against the lens.
    float farCoc = smoothstep(6.0, 45.0, z - uFocus) * 0.60;
    float nearCoc = (1.0 - smoothstep(0.18 * uFocus, 0.55 * uFocus, z)) * 0.50;
    float coc = clamp(farCoc + nearCoc, 0.0, 1.0) * uDof;
    if (coc > 0.02)
    {
      vec2 rad = uTexel * (1.0 + coc * 9.0);
      vec3 acc = col;
      float wsum = 1.0;
      for (int i = 0; i < 10; i++)
      {
        float fi = float(i);
        float a = fi * 2.39996323;
        float r = sqrt((fi + 0.5) / 10.0);
        vec2 p = vUv + vec2(cos(a), sin(a)) * r * rad;
        float zs = Lin(texture(uDepth, p).r);
        float ws = max(1.0 - abs(zs - z) / max(z, 1.0) * 0.7, 0.12);
        acc += texture(uImage, p).rgb * ws;
        wsum += ws;
      }
      col = acc / wsum;
    }
  }
// Motion blur: the world point under the pixel is rebuilt from the depth target (view depth from Lin, the ray from
// the camera basis) and carried into the previous frame's camera — the difference of the two screen positions is
// that point's motion on screen. The colour is the average along that vector (six taps, jittered per pixel so the
// banding of a fixed tap pattern does not show). A pixel whose reprojection lands behind the old camera is left
// alone; the sky (depth 1) only gets the rotation of the view.
  if (uBlur > 0.001)
  {
    vec2 ndc = vUv * 2.0 - 1.0;
    vec3 world = uEye + uFwd * z + uRight * (ndc.x * uTan.x * z) + uUp * (ndc.y * uTan.y * z);
    vec3 rel = world - uPrevEye;
    float pz = dot(rel, uPrevFwd);
    if (pz > 0.05)
    {
      vec2 puv = vec2(0.5) + 0.5 * vec2(dot(rel, uPrevRight) / (pz * uPrevTan.x),
                                      dot(rel, uPrevUp) / (pz * uPrevTan.y));
      vec2 vel = (vUv - puv) * uBlur;
// Clamp the streak by its length: a wall a hand's width from the lens reprojects across half the screen in one
// frame, and letting that through smeared the whole picture into one grey (the blur has to stay a streak, not a
// wash). 0.012 of the frame is about 30 pixels on a 2560 wide target.
      float vl = length(vel);
      vel *= vl > 0.012 ? 0.012 / vl : 1.0;
      if (vl > 1e-5)
      {
        float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        vec3 acc = vec3(0.0);
        for (int i = 0; i < 8; i++)
        {
          float t = (float(i) + jitter) / 8.0 - 0.5;
          acc += texture(uImage, clamp(vUv + vel * t, vec2(0.0), vec2(1.0))).rgb;
        }
        col = acc / 8.0;
      }
    }
  }
  if (uSunFront > 0.0)
  {
    float inside = (uSunUv.x > -0.3 && uSunUv.x < 1.3 && uSunUv.y > -0.3 && uSunUv.y < 1.3) ? 1.0 : 0.0;
    float occ = texture(uDepth, clamp(uSunUv, vec2(0.0), vec2(1.0))).r;
    float vis = step(0.9995, occ) * inside * clamp(uSunFront, 0.0, 1.0);
    if (vis > 0.001)
    {
// God rays: a short radial march toward the sun through the bright sky (the depth mask keeps buildings out of it).
      if (uRays > 0.001)
      {
        vec2 dir = (clamp(uSunUv, vec2(0.0), vec2(1.0)) - vUv) / 12.0;
        vec3 acc = vec3(0.0);
        vec2 p = vUv;
        for (int i = 0; i < 12; i++)
        {
          p += dir;
          vec2 q = clamp(p, vec2(0.0), vec2(1.0));
          vec3 c = texture(uImage, q).rgb;
          float m = max(Luma(c) - 0.86, 0.0) * step(0.9995, texture(uDepth, q).r);
          acc += c * m;
        }
        col += acc / 12.0 * uSunColour * (uRays * vis * 0.45);
      }
// Lens flare: a warm halo around the sun and a row of tinted ghosts mirrored through the screen centre, the
// classic lens signature; the same visibility as the rays (a sun behind a building has none).
      if (uFlare > 0.001)
      {
        vec2 s = clamp(uSunUv, vec2(0.0), vec2(1.0));
        float d = length(vUv - s);
        float halo = exp(-d * 12.0) * 0.12 + exp(-d * 4.0) * 0.025;
        col += uSunColour * halo * (uFlare * vis);
        vec2 v = s - 0.5;
        for (int i = 0; i < 5; i++)
        {
          float k = 0.35 + 0.42 * float(i);
          vec2 g = 0.5 - v * k;
          float gd = length(vUv - g);
          float disc = smoothstep(0.045 + 0.018 * float(i), 0.0, gd);
          vec3 tint = (i == 1 || i == 3) ? vec3(0.45, 0.72, 1.0) : vec3(1.0, 0.74, 0.42);
          col += tint * disc * (uFlare * vis * 0.045 * (1.0 - 0.12 * float(i)));
        }
      }
    }
  }
  oColour = vec4(clamp(col, 0.0, 1.0), 1.0);
}
