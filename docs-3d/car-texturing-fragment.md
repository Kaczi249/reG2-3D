# Car texturing — extracted fragment for review

> **Turn 305 note:** this is the *old* shader plan path, kept for reference. Since turn 305 a car no longer projects
> the sprite in the fragment shader: the model's own uv addresses a per-sprite **car sheet** (`BuildCarSheet` /
> `CarSheetTexture` in `Source/3D/models3d_draw.cpp`, `PLAN_UV_REGIONS` / `bake_plan_uv` in
> `tools/models/blender/build_car.py`) and the shader samples it at `vUv` like any textured model. `PlanUv` /
> `PlanRimUv` below are only used with `REG2_3D_CARSHEET=0` (A/B). See `docs-3d/README-3D.md`, "Turn 305".


Everything the 3D port uses to put the GTA2 **car sprite** onto the generated **car model** (the "plan texture": the
sprite's top-down picture is projected onto the model's top faces, its rim bands onto the flanks and its end bands onto
the nose/tail). Pulled out of the tree verbatim, with file and line numbers, from the working tree at turn 301 (base
commit `5f5f1b731`), for an external review. No code was changed for this file.

## How the pieces fit

1. **Per sprite, once (`models3d_draw.cpp`)**: the sprite's own opaque rectangle is the base texture; from its pixels
   three derived textures are built on the CPU — the **rim strip** (`BuildRimStrip`, the band of pixels just inside the
   left/right silhouette, used for the flanks), the **end strip** (`BuildEndStrip`, the band just inside the front/rear
   silhouette, used for the nose/tail walls) and the **class map** (`AnalyzeCarSpritePaint`: R=glass, G=paint, A=valid,
   plus the sprite's averaged paint colour, returned to `frame3d.cpp` as `colours[0]`). `UploadSpriteTextures` resamples
   them (Lanczos-3 at a distance-driven tier; the paint texture gets a small blur so the lacquer pass does not sample a
   dither pattern; the class map stays nearest).
2. **Per instance (`AddCar`)**: the sprite key (`mPlanKey`), the car's footprint in cells (`mPlanWidth`/`mPlanHeight`)
   and the four colours read from the recoloured sprite (`ReadCarLook` in `frame3d.cpp`).
3. **Per frame / per draw (`models3d_draw.cpp::Draw`)**: pick one texture tier per sprite (`EnsureSpriteEntry`,
   `CarTextureExact`, `CarTextureTier`, `UploadSpriteTextures`), then per instance set `uPlanTex`, `uPlanRect`,
   `uPlanTexel`, `uPlanSize`, `uPaint`, `uRimOn`, `uRimBand` and bind `uRimTex` (unit 2), `uEndTex` (unit 3),
   `uClassTex` (unit 10). Per draw range: `uPlanPaint = 1` only for a car model whose material name contains `paint`,
   `uGlass = 1` for a `glass` material.
4. **In the fragment shader (`models.frag.glsl`)**: `PlanUv` maps a vertex of the model (model space: x across, z along,
   y up) into the sprite's own opaque rectangle; `PlanRimUv` decides whether the fragment is on a flank (samples the
   rim strip), on an end wall (samples the end strip) or on a top face (samples the sprite directly), and how far above
   the band it is. `main()` samples, smooths the area above the band into a flat panel colour, applies the paint
   "lacquer" (90 % of the sprite's averaged paint on pixels the class map calls paint), then the glass tint.

## Contents

- `Source/3D/shader/models.frag.glsl` — uniforms for the plan mapping, `PlanUv`, `PlanRimUv`, the `main()` sampling
  block (sprite / rim / end, above-band smoothing, paint lacquer, glass tint).
- `Source/3D/models3d_draw.hpp` — the instance fields that carry the plan.
- `Source/3D/models3d_draw.cpp` — `SpriteTex` (per-sprite cache entry), `CarSlot`, `AddCar` overloads,
  `FindSpriteTexture` / `FindSpriteClass` / `SpriteBands` / `FindSpriteRim`, the rim and end strip builders
  (`RimRow`, `BandSize`, `ClampDepth`, `SmoothDepth`, `BuildRimStrip`, `EndRow`, `BuildEndStrip`), the upscale
  (`SpriteUpscale`, `Lanczos3`, `LanczosTable`, `UpscaleLanczos`, `BlurPaintTexture`, `SetSpriteTexParams`),
  the sprite paint analyser (`AnalyzeCarSpritePaint`), `UploadSpriteTextures`, the tier helpers
  (`CartexScaleOverride`, `CarTextureExact`, `CarTextureTier`), `EnsureSpriteEntry`, `SpriteTexture`,
  `CarPaintSample`, and the three blocks of `Draw` that drive all of it (tier choice, per-instance uniforms,
  per-material `uPlanPaint` / `uGlass`).
- `Source/3D/frame3d.cpp` — `ReadCarLook` (paint/dark/bright/tail colours from the recoloured sprite) and the live
  car's `AddCar` call.

---

## 1. Shader — `Source/3D/shader/models.frag.glsl`

### Uniforms of the plan mapping, `PlanUv`, `PlanRimUv`

`Source/3D/shader/models.frag.glsl` lines 23–177:

```c
uniform vec3 uColour;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uCrack;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uHasTexture;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uPlanTex;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec4 uPlanRect;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec3 uPlanSize;
#endif
// The paint cluster of the car sprite (AnalyzeCarSpritePaint): a clean, averaged lacquer for the body panels, so a
// flat panel is one colour the light can shade instead of a magnified photograph of the artist's pixels.
#ifndef REG2_VK_UNIFORMS
uniform vec3 uPaint;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uGrime;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uCloth;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uPlanPaint;
#endif
// One texel of the sprite texture in uv. With the sprite's own texels being the map's texel density, this is
// what tells the shader how tall a rim band really is in the world (see PlanRimUv).
#ifndef REG2_VK_UNIFORMS
uniform vec2 uPlanTexel;
#endif
// The rim textures (built at sprite load): 32-column strips of the band just inside the silhouette — the left
// and right flank rims (uRimTex) and the front and rear rims over the width (uEndTex). When a sprite has them,
// the flanks and the ends read those bands; the fallback below still stretches the plan the old way.
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uRimTex;
#endif
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uEndTex;
#endif
// Per-pixel class map of the sprite (R glass, G paint): the top faces read it so a screen is glass only where
// the art drew glass, not across the whole rectangular band the mesh was built from.
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uClassTex;
#endif
// A bumper bar: 1 on the car_bumper material, 0 everywhere else. Its face has no sprite art (a top-down sprite
// never drew the bar's front), so it reads our own generated texture through the model's own uv instead.
#ifndef REG2_VK_UNIFORMS
uniform float uBumper;
#endif
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uDetail;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uRimOn;
#endif
// How many texels the bands were measured to be: x = the rim columns per side, y = the rear band's rows, z = the
// front band's. Every sprite has its own band size, so the uv cannot assume a constant.
#ifndef REG2_VK_UNIFORMS
uniform vec3 uRimBand;
#endif
// The sprite's art projected onto the model at draw time: the top faces read the sprite as a plan, the flanks
// read half of its width from the sill up to the roof line, and the two ends read the sprite's front/rear band.
// The model carries no sprite uv, so none of the game's own art layout is copied into a model file.
// The game's sprite art has the car's *rear* on its first row and its front on the last one (Draw::DrawFigure
// puts uv (0, 0) at the car's left-rear corner), while the model's front is -z: the art's v runs backwards
// along the body, hence (0.5 - p.z / uPlanSize.y) everywhere below.
vec2 PlanUv(vec3 p, vec3 n)
{
  float u0 = uPlanRect.x, v0 = uPlanRect.y, su = uPlanRect.z, sv = uPlanRect.w;
  vec3 q = normalize(n);
  float t = clamp(p.y / max(uPlanSize.z, 1e-4), 0.0, 1.0);
  float along = 0.5 - p.z / uPlanSize.y;
  if (q.y > 0.7)
  {
    return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v0 + along * sv);
  }
  if (abs(q.x) >= abs(q.z) && abs(q.x) > 0.15)
  {
    float side = q.x > 0.0 ? 1.0 : -1.0;
    return vec2(u0 + su * 0.5 + side * (1.0 - t) * su * 0.5, v0 + along * sv);
  }
// A face looking at the front or the back: only the very end of the body reads the sprite's end band. A
// raked windscreen is such a face too (its normal leans forward hard once the screens follow the sprite's own
// window rows), and it sits well inside the silhouette — reading the end band there painted the windscreen with
// the bumper's pixels. Depth inside the silhouette decides, the same test PlanRimUv makes.
  float texelZ = uPlanSize.y * uPlanTexel.y / max(uPlanRect.w, 1e-4);
  float insideZ = (0.5 * uPlanSize.y - abs(p.z)) / max(texelZ, 1e-5);
  float endBand = max(1.0, q.z <= 0.0 ? uRimBand.z : uRimBand.y);
  if (insideZ > endBand + 0.5)
  {
    return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v0 + along * sv);
  }
  float v = q.z <= 0.0 ? (v0 + sv - t * sv * 0.26) : (v0 + t * sv * 0.26);
  return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v);
}
// Where a flank or an end falls in the rim textures. Returns xy = uv, z = 0 for a top face (no rim), 1 for a
// flank (uRimTex), 2 for an end (uEndTex). Column 0 of a band is the outermost pixel of the silhouette and the
// last column is where the top surface begins; the band is uRimBand texels wide, whose size the sprite's own
// pixels were measured for (see BandSize in models3d_draw.cpp).
vec4 PlanRimUv(vec3 p, vec3 n)
{
  vec3 q = normalize(n);
  if (q.y > 0.55) { return vec4(0.0); }
  float height = max(uPlanSize.z, 1e-4);
  float t = clamp(p.y / height, 0.0, 1.0);
// How far inside the sprite's opaque rectangle this point is, in the art's own texels. A face well inside the
// silhouette is the top of the car — the bonnet, the roof, and a raked windscreen, which the sprite draws as
// rows of its plan — and reads the plan. Only the last band of texels along the outline is the body's side,
// and only that reads the strips. (Deciding by the normal alone sent a windscreen — a face tilted 50 degrees,
// not a wall — into the front strip, so a window wore the pixels of the bumper.)
  float texelX = uPlanSize.x * uPlanTexel.x / max(uPlanRect.z, 1e-4);
  float texelZ = uPlanSize.y * uPlanTexel.y / max(uPlanRect.w, 1e-4);
  float insideX = (0.5 * uPlanSize.x - abs(p.x)) / max(texelX, 1e-5);
  float insideZ = (0.5 * uPlanSize.y - abs(p.z)) / max(texelZ, 1e-5);
// A band is a handful of the art's own texels — the pixels of the car's side in the top-down picture — and the
// art is drawn at the map's texel density, so a band of four texels is four texels of the car's height, not the
// whole flank. Stretching it over a flank twenty texels tall is what turned a car's side (and its nose) into
// vertical streaks. So the band is placed at the true scale from the sill up, and the face above it keeps the
// band's innermost pixel — where the top surface begins, that is the body's own colour.
  if (abs(q.x) >= abs(q.z) && abs(q.x) > 0.15)
  {
    float side = q.x > 0.0 ? 1.0 : 0.0;
    float band = max(1.0, uRimBand.x);
    if (insideX > band + 0.5) { return vec4(0.0); }
    float span = clamp(band * texelX / height * 3.0, 0.20, 1.0);
    float tb = clamp(t / span, 0.0, 1.0);
    float v = uPlanRect.y + (0.5 - p.z / uPlanSize.y) * uPlanRect.w;
// w: how far up the flank above the band's own texels this point is (0 in the band, 1 at the roof line). The
// flank above the band has no art of its own — the top-down picture only drew the band — so the shader smooths
// it into a panel colour instead of stretching the band's last column up the whole side (read as vertical
// stripes along the body).
    float above = clamp((t - span) / max(1e-4, 1.0 - span), 0.0, 1.0);
    return vec4((side * band + tb * (band - 1.0) + 0.5) / (2.0 * band), v, 1.0, above);
  }
// The end strip's first rows are the band under the sprite's first row — the car's rear; then come the rows of
// the band under its last row — the front. So a face whose normal points at -z (the model's front) reads the
// front part.
  float front = q.z <= 0.0 ? 1.0 : 0.0;
  float frontBand = max(1.0, uRimBand.z);
  float rearBand = max(1.0, uRimBand.y);
  float band = mix(rearBand, frontBand, front);
  float base = mix(0.0, rearBand, front);
  if (insideZ > band + 0.5) { return vec4(0.0); }
  float span = clamp(band * texelZ / height * 3.0, 0.20, 1.0);
  float tb = clamp(t / span, 0.0, 1.0);
  float u = uPlanRect.x + (p.x / uPlanSize.x + 0.5) * uPlanRect.z;
  float above = clamp((t - span) / max(1e-4, 1.0 - span), 0.0, 1.0);
  return vec4(u, (base + tb * (band - 1.0) + 0.5) / (rearBand + frontBand), 2.0, above);
}
```

### `main()`: sprite sampling (plan / rim band / end band), above-band panel smoothing, paint lacquer, glass

`Source/3D/shader/models.frag.glsl` lines 263–383:

```c
  vec4 texel = vec4(0.0);
// A negative u says this face is not part of a sprite: a car's glass, tyres and lamps keep their material colour.
// A painted panel of a car samples the game's own sprite, its uv projected from the model-space vertex.
  bool planPaint = uPlanTex > 0.5 && uPlanPaint > 0.5;
  vec2 spriteUv = planPaint ? PlanUv(vPaintLocal, vLocalNrm) : vUv;
  vec4 rimUv = (planPaint && uRimOn > 0.5) ? PlanRimUv(vPaintLocal, vLocalNrm) : vec4(0.0);
  bool bumperFace = uBumper > 0.5;
  if (bumperFace)
  {
    texel = texture(uDetail, vUv);
  }
  else if (uHasTexture > 0.5 && (planPaint || vUv.x >= 0.0))
  {
    // The flanks and the ends read the rim bands (the side of the body the sprite draws just inside its
    // silhouette) instead of the plan; only the top faces sample the sprite itself.
// A car whose sprite gave no rim bands still has flanks to paint, and the plan stretched over a side is the
// smear of the roof's art: without a band, a side or an end wears the lacquer colour the sprite's paint cluster
// measured, which the level's light then shades like any other panel.
    bool noBand = rimUv.z < 0.5 && abs(normalize(vLocalNrm).y) < 0.55 && dot(uPaint, uPaint) > 1e-4;
    if (noBand) { texel = vec4(mix(uPaint, texture(uSheet, spriteUv).rgb, 0.18), 1.0); }
    else if (rimUv.z > 1.5) { texel = texture(uEndTex, rimUv.xy); }
    else if (rimUv.z > 0.5) { texel = texture(uRimTex, rimUv.xy); }
    else { texel = texture(uSheet, spriteUv); }
// Above the band the face has no art of its own: the sprite is a photograph of the roof, and its band is only a
// few texels tall. Stretched over a whole flank that band drew vertical stripes along the car (one column of the
// sprite smeared up the side). So above the band the colour is the average of the strip's last row of texels
// across a few rows of the sprite — a smooth panel the light can shade, with the band's own pixels still at the
// sill where the sprite really drew them, and the top of the falloff at the roof line.
    if (rimUv.w > 0.0)
    {
      float panel = smoothstep(0.10, 0.78, rimUv.w);
      vec3 acc = texel.rgb;
      if (rimUv.z > 1.5)
      {
        float step_u = uPlanTexel.x;
        for (int i = 1; i <= 3; i++)
        {
          acc += texture(uEndTex, rimUv.xy + vec2(float(i) * step_u, 0.0)).rgb;
          acc += texture(uEndTex, rimUv.xy - vec2(float(i) * step_u, 0.0)).rgb;
        }
      }
      else
      {
// The band runs along the body, so a narrow average keeps whatever the sprite painted there — a long bus's
// rows of windows and stripes — smeared up the flank as vertical bars. Average a window in the art's own
// texels (fine + wide taps), which is the body's colour rather than a column of its picture.
        float step_v = uPlanTexel.y;
        acc *= 5.0;
        for (int i = 1; i <= 3; i++)
        {
          acc += texture(uRimTex, rimUv.xy + vec2(0.0, float(i) * step_v)).rgb * 2.0;
          acc += texture(uRimTex, rimUv.xy - vec2(0.0, float(i) * step_v)).rgb * 2.0;
        }
        for (int i = 1; i <= 4; i++)
        {
          acc += texture(uRimTex, rimUv.xy + vec2(0.0, float(i * 5) * step_v)).rgb;
          acc += texture(uRimTex, rimUv.xy - vec2(0.0, float(i * 5) * step_v)).rgb;
        }
        acc /= 25.0;
      }
      if (rimUv.z > 1.5) { acc /= 7.0; }
      texel.rgb = mix(texel.rgb, acc, panel);
    }
    // A sprite sheet is transparent around the art: cutting it keeps the sprite's own silhouette. A plan face
    // lands on such a corner now and then, and there the paint colour is the honest answer, not a hole.
    if (texel.a < 0.4 && uPlanTex < 0.5) { discard; }
// The body paint wears the sprite's averaged paint colour as a lacquer: the class map says which pixels are
// paint, so the windows, stripes, decals and lamps keep the sprite's own pixels (a car stays recognisable) while
// the flat panels stop being a magnified picture — one colour, with only the sprite's broad shading kept.
    if (planPaint && rimUv.z < 0.5 && abs(normalize(vLocalNrm).y) >= 0.55)
    {
      vec4 clsLacquer = texture(uClassTex, spriteUv);
      float baseLum = max(dot(uPaint, vec3(0.299, 0.587, 0.114)), 0.05);
      float texLum = dot(texel.rgb, vec3(0.299, 0.587, 0.114));
// A sprite the analyser could not split into paint/glass (no class map: alpha 0) still has panels: a pixel near
// the paint's own brightness is paint and a dark one is a window or a shadow, so the panel gets the same lacquer
// instead of the sprite's magnified photograph.
      float paintMask = clsLacquer.a > 0.5 ? clsLacquer.g
          : ((texLum > 0.60 * baseLum && texLum < 1.70 * baseLum) ? 1.0 : 0.0);
      if (paintMask > 0.5)
      {
        float shade = clamp(texLum / baseLum, 0.70, 1.35);
        vec3 lacquer = uPaint * mix(0.86, 1.10, clamp((shade - 0.70) / 0.65, 0.0, 1.0));
        texel.rgb = mix(texel.rgb, lacquer, 0.90);
      }
    }
// No unsharp mask and no saturation boost here: the sprite is upscaled four times with Lanczos-3 at load
// (see SpriteTexture) and linearly filtered, so its curves arrive sharp and the mask would only add halos.
  }
  vec3 albedo = texel.a >= 0.4 ? texel.rgb : uColour;
// Glass: the sprite's own window pixels, pulled a little towards the glass's dark tint, with the sky's colour
// on top by a Schlick fresnel at a grazing angle. The tint and the reflection are kept small on purpose: a
// windscreen is one flat face, so it sits inside the fresnel's bright end all at once and the whole window
// turns into the same pale slab the art never had — the sprite draws its windows dark, and that is what a car
// in this street is supposed to look like. The level's light still shades it below (Shade), as the body is.
// Glass per pixel: the faces the model builds as glass are glass, and the class map only turns a paint face into
// glass where the sprite draws a dark window (a mesh that kept the screens inside its paint range). A bright
// pixel over a glass face is not allowed to turn it back into paint: on the bodies whose plan rows under the
// screen hold the radiator grille, that rule painted the grille straight onto the windscreen.
  bool glassFace = uGlass > 0.5;
  if (planPaint && abs(normalize(vLocalNrm).y) >= 0.55)
  {
    vec4 cls = texture(uClassTex, spriteUv);
    float texLum = dot(texel.rgb, vec3(0.299, 0.587, 0.114));
    if (uGlass < 0.5 && cls.r > 0.5 && texLum < 0.32) { glassFace = true; }
  }
  if (glassFace)
  {
// A screen is the glass material's own smoked tint on every face of it (the sprite's plan never goes on glass):
// side windows have no art in a top-down sprite at all, and a screen that read the plan showed whatever rows of
// the picture happened to project under it (a grille, a bumper, a headlight).
    albedo = uColour;
    vec3 gn = normalize(vNrm);
    if (dot(gn, uEye - vWorld) < 0.0) { gn = -gn; }
// the eye's side, as Shade does (the view is mirrored)
    vec3 viewDir = normalize(uEye - vWorld);
    float ndv = max(dot(gn, viewDir), 0.0);
    float fres = 0.05 + 0.95 * pow(1.0 - ndv, 4.0);
    vec3 sky = mix(uSkyColour, mix(uSkyColour, vec3(1.0), 0.40), clamp(gn.z * 0.5 + 0.5, 0.0, 1.0));
    albedo = mix(albedo * 0.90, sky, fres * 0.12);
  }
```

---

## 2. Instance fields — `Source/3D/models3d_draw.hpp`

### Plan texture fields of `Instance`

`Source/3D/models3d_draw.hpp` lines 94–102:

```cpp
    // The sprite this model stands in for, sampled by the model's own faces: a car's top surfaces then carry the art
    // of its own sprite — the stripes, the vents, the shading of that model — instead of a flat paint colour.
    const void* mPlanKey;
    // The car's footprint in cells (from the game's own car table) — with the sprite's own opaque rectangle and the
    // model's top, these drive the sprite mapping the shader computes. Nothing of the original sprite layout is
    // stored in the model file.
    float mPlanWidth;
    float mPlanHeight;
    // How badly the thing this instance draws is damaged, 0 untouched .. 1 wrecked. A car reads it from the car's own
```

---

## 3. Texture construction and draw — `Source/3D/models3d_draw.cpp`

### `struct SpriteTex` — one cached sprite and its derived textures

`Source/3D/models3d_draw.cpp` lines 115–154:

```cpp
struct SpriteTex
{
    const void* mKey;
    GLuint mId;
    // The opaque rectangle of the sprite inside its own canvas, in (u0, v0, du, dv) with v measured from the top
    // row, inset a little (the outer ring of a car sprite is its dark outline). Computed once from the pixels the
    // game handed over, so the sprite mapping needs nothing from the model file.
    float mRect[4];
    // One texel of the sprite texture, in uv: the sprite is uploaded at the game's own resolution, so this is the
    // size of one of the art's pixels.
    float mTexel[2];
    // The rim of the sprite (the band of pixels just inside the silhouette, see BuildRimStrip): a strip of
    // mRimColumns per side, canvas-high, sampled by the flanks of the model instead of the plan. The width is the
    // band the sprite was measured to have, not a constant.
    GLuint mRimId;
    int mRimColumns;
    // The rim along the length: the bands just inside the rear and front silhouette (the bumpers), mEndRear rows
    // first and mEndFront rows after them.
    GLuint mEndId;
    int mEndRear;
    int mEndFront;
    // Per-pixel class map of the same canvas: R = glass, G = paint, A = opaque. Built by AnalyzeCarSpritePaint
    // and sampled by PlanUv on the top faces so the screens follow the sprite's own pixels.
    GLuint mClassId;
    std::vector<unsigned int> mClassSource;
    // The sprite's original pixels and the strips cut from them, kept so the textures can be resampled out of the
    // art itself when the car's size on screen changes (CarTextureScale): nothing is upscaled twice.
    int mScale;
    int mSourceW, mSourceH;
    std::vector<unsigned int> mSource;
    std::vector<unsigned int> mRimSource;
    int mRimW;
    std::vector<unsigned int> mEndSource;
    int mEndH;
    // The paint layer recovered by the pixel analyzer: the paint base sampled from the sprite itself, and whether
    // the source pixels were already normalised (flat paint + high-pass detail) for this car.
    bool mPaintDone;
    bool mNeedsUpload;
    float mPaintColour[3];
};
```

### `CarSlot` — maps a material name to the car's colour slot

`Source/3D/models3d_draw.cpp` lines 515–535:

```cpp
int CarSlot(const char* pName)
{
    if (!pName)
    {
        return 0;
    }
    if (strstr(pName, "lamp_rear"))
    {
        return 3;
    }
    if (strstr(pName, "tyre") || strstr(pName, "underbody") || strstr(pName, "glass") || strstr(pName, "trim") ||
        strstr(pName, "bumper"))
    {
        return 1;
    }
    if (strstr(pName, "chrome") || strstr(pName, "lamp") || strstr(pName, "rim"))
    {
        return 2;
    }
    return 0;
}
```

### `AddCar` overloads — an instance stores `mPlanKey`, `mPlanWidth`, `mPlanHeight`

`Source/3D/models3d_draw.cpp` lines 970–1018:

```cpp
void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3])
{
    Add(model, x, y, z, scale, angle);
    sInstances.back().mHasCarColours = true;
    memcpy(sInstances.back().mCarColours, colours, sizeof(sInstances.back().mCarColours));
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture)
{
    AddCar(model, x, y, z, scale, angle, colours);
    sInstances.back().mPlanKey = pTexture;
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture, float damage)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture);
    sInstances.back().mDamage = damage < 0.0f ? 0.0f : (damage > 1.0f ? 1.0f : damage);
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture, float damage, unsigned int damageBits)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture, damage);
    sInstances.back().mDamageBits = damageBits;
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture, float damage, unsigned int damageBits, float planWidth, float planHeight,
            const float* pDoors, bool siren, float turret, float lampFront, float lampRear, float wreck)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture, damage, damageBits);
    sInstances.back().mPlanWidth = planWidth;
    sInstances.back().mWreck = wreck < 0.0f ? 0.0f : (wreck > 1.0f ? 1.0f : wreck);
    sInstances.back().mPlanHeight = planHeight;
    sInstances.back().mSiren = siren;
    sInstances.back().mTurretAngle = turret;
    sInstances.back().mLampFront = lampFront;
    sInstances.back().mLampRear = lampRear;
    if (pDoors)
    {
        for (int d = 0; d < 4; d++)
        {
            const float open = pDoors[d];
            sInstances.back().mDoors[d] = open < 0.0f ? 0.0f : (open > 1.0f ? 1.0f : open);
        }
    }
}
```

### `FindSpriteTexture` — the sprite's own opaque rectangle and one-texel step

`Source/3D/models3d_draw.cpp` lines 1525–1547:

```cpp
bool FindSpriteTexture(const void* pKey, GLuint* pId, float rect[4], float texel[2] = nullptr)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            if (pId)
            {
                *pId = sSpriteTextures[i].mId;
            }
            if (rect)
            {
                memcpy(rect, sSpriteTextures[i].mRect, sizeof(sSpriteTextures[i].mRect));
            }
            if (texel)
            {
                memcpy(texel, sSpriteTextures[i].mTexel, sizeof(sSpriteTextures[i].mTexel));
            }
            return true;
        }
    }
    return false;
}
```

### `FindSpriteClass` — the class map texture of a sprite

`Source/3D/models3d_draw.cpp` lines 1550–1560:

```cpp
static GLuint FindSpriteClass(const void* pKey)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            return sSpriteTextures[i].mClassId;
        }
    }
    return 0;
}
```

### `SpriteBands` — the rim/end texture ids and band sizes

`Source/3D/models3d_draw.cpp` lines 1564–1571:

```cpp
struct SpriteBands
{
    GLuint mRim;
    GLuint mEnd;
    float mRimColumns;
    float mEndRear;
    float mEndFront;
};
```

### `FindSpriteRim`

`Source/3D/models3d_draw.cpp` lines 1573–1588:

```cpp
bool FindSpriteRim(const void* pKey, SpriteBands* pBands)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            pBands->mRim = sSpriteTextures[i].mRimId;
            pBands->mEnd = sSpriteTextures[i].mEndId;
            pBands->mRimColumns = static_cast<float>(sSpriteTextures[i].mRimColumns);
            pBands->mEndRear = static_cast<float>(sSpriteTextures[i].mEndRear);
            pBands->mEndFront = static_cast<float>(sSpriteTextures[i].mEndFront);
            return true;
        }
    }
    return false;
}
```

### `RimRow` — left/right depth inside the silhouette at one sprite row

`Source/3D/models3d_draw.cpp` lines 1611–1672:

```cpp
static void RimRow(const unsigned int* pRow, int w, int* pX0, int* pX1, int* pDepthLeft, int* pDepthRight)
{
    int x0 = w;
    int x1 = -1;
    for (int x = 0; x < w; x++)
    {
        if (((pRow[x] >> 24) & 0xFFu) != 0u)
        {
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
        }
    }
    *pX0 = x0;
    *pX1 = x1;
    *pDepthLeft = 0;
    *pDepthRight = 0;
    if (x1 - x0 + 1 < 6)
    {
        return;
    }
    const int span = x1 - x0 + 1;
    float lum[256];
    const int n = span < 256 ? span : 256;
    for (int i = 0; i < n; i++)
    {
        const unsigned int p = pRow[x0 + i];
        const float r = static_cast<float>(p & 0xFFu);
        const float g = static_cast<float>((p >> 8) & 0xFFu);
        const float b = static_cast<float>((p >> 16) & 0xFFu);
        lum[i] = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
    }
    // The row's bright level (the top surface) as an 85th percentile: a rough selection is enough, the threshold
    // below only separates the shaded band from the top.
    float scratch[256];
    memcpy(scratch, lum, sizeof(float) * static_cast<size_t>(n));
    const int rank = (n * 85) / 100;
    for (int i = 0; i <= rank && i < n; i++)
    {
        int m = i;
        for (int j = i + 1; j < n; j++)
        {
            if (scratch[j] < scratch[m]) m = j;
        }
        const float t = scratch[i];
        scratch[i] = scratch[m];
        scratch[m] = t;
    }
    const float top = scratch[rank < n ? rank : n - 1];
    if (top < 0.16f)
    {
        // A row with no contrast (a dark sprite, a black car): a fixed share of the span.
        *pDepthLeft = *pDepthRight = (span * 15) / 100;
        return;
    }
    const int limit = (span * 45) / 100 > 2 ? (span * 45) / 100 : 2;
    int dl = 0;
    while (dl < limit && lum[dl] < 0.8f * top) dl++;
    int dr = 0;
    while (dr < limit && lum[n - 1 - dr] < 0.8f * top) dr++;
    *pDepthLeft = dl < 1 ? 1 : dl;
    *pDepthRight = dr < 1 ? 1 : dr;
}
```

### `BandSize`

`Source/3D/models3d_draw.cpp` lines 1674–1692:

```cpp
static int BandSize(const std::vector<int>& depths)
{
    std::vector<int> values;
    values.reserve(depths.size());
    for (size_t i = 0; i < depths.size(); i++)
    {
        if (depths[i] > 0)
        {
            values.push_back(depths[i]);
        }
    }
    if (values.empty())
    {
        return 0;
    }
    std::sort(values.begin(), values.end());
    const int median = values[values.size() / 2];
    return median < kBandMin ? kBandMin : (median > kBandMax ? kBandMax : median);
}
```

### `ClampDepth`

`Source/3D/models3d_draw.cpp` lines 1694–1734:

```cpp
static void ClampDepth(std::vector<int>* pDepths)
{
    const int n = static_cast<int>(pDepths->size());
    std::vector<int> out = *pDepths;
    // `near`/`far` are empty macros in MinGW's minwindef.h (the Win32 headers), so the window is named `nearby`.
    std::vector<int> nearby;
    for (int i = 0; i < n; i++)
    {
        if ((*pDepths)[static_cast<size_t>(i)] <= 0)
        {
            continue;
        }
        nearby.clear();
        for (int j = i - 5; j <= i + 5; j++)
        {
            if (j < 0 || j >= n)
            {
                continue;
            }
            const int value = (*pDepths)[static_cast<size_t>(j)];
            if (value > 0)
            {
                nearby.push_back(value);
            }
        }
        if (nearby.empty())
        {
            continue;
        }
        std::sort(nearby.begin(), nearby.end());
        const int median = nearby[nearby.size() / 2];
        const int limit = median * 2 > kBandMin ? median * 2 : kBandMin;
        int value = out[static_cast<size_t>(i)];
        if (value > limit)
        {
            value = limit;
        }
        out[static_cast<size_t>(i)] = value < 1 ? 1 : value;
    }
    pDepths->swap(out);
}
```

### `SmoothDepth`

`Source/3D/models3d_draw.cpp` lines 1739–1770:

```cpp
static void SmoothDepth(const std::vector<int>& in, int window, std::vector<int>* pOut)
{
    const int n = static_cast<int>(in.size());
    const int half = window / 2;
    pOut->assign(in.begin(), in.end());
    for (int i = 0; i < n; i++)
    {
        if (in[static_cast<size_t>(i)] <= 0)
        {
            continue;
        }
        int sum = 0, count = 0;
        for (int j = i - half; j <= i + half; j++)
        {
            if (j < 0 || j >= n)
            {
                continue;
            }
            const int value = in[static_cast<size_t>(j)];
            if (value <= 0)
            {
                continue;
            }
            sum += value;
            count++;
        }
        if (count > 0)
        {
            (*pOut)[static_cast<size_t>(i)] = (sum + count / 2) / count;
        }
    }
}
```

### `BuildRimStrip` — the flank band, both sides side by side

`Source/3D/models3d_draw.cpp` lines 1772–1829:

```cpp
static std::vector<unsigned int> BuildRimStrip(const unsigned int* pSrc, int w, int h, int* pWidth, int* pColumns)
{
    *pColumns = 0;
    *pWidth = 0;
    std::vector<int> x0s(static_cast<size_t>(h)), x1s(static_cast<size_t>(h)), dl(static_cast<size_t>(h)),
        dr(static_cast<size_t>(h));
    for (int y = 0; y < h; y++)
    {
        int l = 0, r = 0;
        RimRow(pSrc + static_cast<size_t>(y) * static_cast<size_t>(w), w, &x0s[static_cast<size_t>(y)],
               &x1s[static_cast<size_t>(y)], &l, &r);
        dl[static_cast<size_t>(y)] = l;
        dr[static_cast<size_t>(y)] = r;
    }
    // The two sides are measured apart: a sprite lit from one side has a deeper band there, and the strip has to be
    // wide enough for the deeper one.
    ClampDepth(&dl);
    ClampDepth(&dr);
    std::vector<int> dlSmooth, drSmooth;
    SmoothDepth(dl, 5, &dlSmooth);
    SmoothDepth(dr, 5, &drSmooth);
    const int leftColumns = BandSize(dlSmooth);
    const int rightColumns = BandSize(drSmooth);
    const int columns = leftColumns > rightColumns ? leftColumns : rightColumns;
    if (columns <= 0 || leftColumns <= 0)
    {
        return std::vector<unsigned int>();
    }
    *pColumns = columns;
    *pWidth = columns * 2;
    std::vector<unsigned int> out(static_cast<size_t>(columns * 2) * static_cast<size_t>(h), 0);
    for (int y = 0; y < h; y++)
    {
        const unsigned int* pRow = pSrc + static_cast<size_t>(y) * static_cast<size_t>(w);
        const int x0 = x0s[static_cast<size_t>(y)];
        const int x1 = x1s[static_cast<size_t>(y)];
        const int dlv = dlSmooth[static_cast<size_t>(y)];
        const int drv = drSmooth[static_cast<size_t>(y)];
        if (dlv <= 0 || drv <= 0 || x1 < x0)
        {
            continue;
        }
        unsigned int* pOut = &out[static_cast<size_t>(y) * static_cast<size_t>(columns * 2)];
        for (int k = 0; k < columns; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(columns - 1);
            int xl = x0 + static_cast<int>(t * static_cast<float>(dlv > 1 ? dlv - 1 : 0) + 0.5f);
            int xr = x1 - static_cast<int>(t * static_cast<float>(drv > 1 ? drv - 1 : 0) + 0.5f);
            if (xl < x0) xl = x0;
            if (xl > x1) xl = x1;
            if (xr < x0) xr = x0;
            if (xr > x1) xr = x1;
            pOut[k] = (pRow[xl] & 0x00FFFFFFu) | 0xFF000000u;
            pOut[columns + k] = (pRow[xr] & 0x00FFFFFFu) | 0xFF000000u;
        }
    }
    return out;
}
```

### `EndRow`

`Source/3D/models3d_draw.cpp` lines 1835–1893:

```cpp
static void EndRow(const unsigned int* pSrc, int w, int h, int x, int* pY0, int* pY1, int* pDepthTop, int* pDepthBottom)
{
    int y0 = h;
    int y1 = -1;
    for (int y = 0; y < h; y++)
    {
        if (((pSrc[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] >> 24) & 0xFFu) != 0u)
        {
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    }
    *pY0 = y0;
    *pY1 = y1;
    *pDepthTop = 0;
    *pDepthBottom = 0;
    if (y1 - y0 + 1 < 6)
    {
        return;
    }
    const int span = y1 - y0 + 1;
    float lum[512];
    const int n = span < 512 ? span : 512;
    for (int i = 0; i < n; i++)
    {
        const unsigned int p = pSrc[static_cast<size_t>(y0 + i) * static_cast<size_t>(w) + static_cast<size_t>(x)];
        const float r = static_cast<float>(p & 0xFFu);
        const float g = static_cast<float>((p >> 8) & 0xFFu);
        const float b = static_cast<float>((p >> 16) & 0xFFu);
        lum[i] = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
    }
    float scratch[512];
    memcpy(scratch, lum, sizeof(float) * static_cast<size_t>(n));
    const int rank = (n * 85) / 100;
    for (int i = 0; i <= rank && i < n; i++)
    {
        int m = i;
        for (int j = i + 1; j < n; j++)
        {
            if (scratch[j] < scratch[m]) m = j;
        }
        const float t = scratch[i];
        scratch[i] = scratch[m];
        scratch[m] = t;
    }
    const float top = scratch[rank < n ? rank : n - 1];
    if (top < 0.16f)
    {
        *pDepthTop = *pDepthBottom = (span * 15) / 100;
        return;
    }
    const int limit = (span * 45) / 100 > 2 ? (span * 45) / 100 : 2;
    int dt = 0;
    while (dt < limit && lum[dt] < 0.8f * top) dt++;
    int db = 0;
    while (db < limit && lum[n - 1 - db] < 0.8f * top) db++;
    *pDepthTop = dt < 1 ? 1 : dt;
    *pDepthBottom = db < 1 ? 1 : db;
}
```

### `BuildEndStrip` — the nose/tail band, rear rows then front rows

`Source/3D/models3d_draw.cpp` lines 1895–1951:

```cpp
static std::vector<unsigned int> BuildEndStrip(const unsigned int* pSrc, int w, int h, int* pHeight, int* pRear,
                                               int* pFront)
{
    *pRear = 0;
    *pFront = 0;
    *pHeight = 0;
    std::vector<int> y0s(static_cast<size_t>(w)), y1s(static_cast<size_t>(w)), dt(static_cast<size_t>(w)),
        db(static_cast<size_t>(w));
    for (int x = 0; x < w; x++)
    {
        int t = 0, b = 0;
        EndRow(pSrc, w, h, x, &y0s[static_cast<size_t>(x)], &y1s[static_cast<size_t>(x)], &t, &b);
        dt[static_cast<size_t>(x)] = t;
        db[static_cast<size_t>(x)] = b;
    }
    ClampDepth(&dt);
    ClampDepth(&db);
    std::vector<int> dtSmooth, dbSmooth;
    SmoothDepth(dt, 5, &dtSmooth);
    SmoothDepth(db, 5, &dbSmooth);
    const int rear = BandSize(dtSmooth);
    const int front = BandSize(dbSmooth);
    if (rear <= 0 || front <= 0)
    {
        return std::vector<unsigned int>();
    }
    *pRear = rear;
    *pFront = front;
    *pHeight = rear + front;
    std::vector<unsigned int> out(static_cast<size_t>(w) * static_cast<size_t>(rear + front), 0);
    for (int x = 0; x < w; x++)
    {
        const int y0 = y0s[static_cast<size_t>(x)];
        const int y1 = y1s[static_cast<size_t>(x)];
        const int dtv = dtSmooth[static_cast<size_t>(x)];
        const int dbv = dbSmooth[static_cast<size_t>(x)];
        if (dtv <= 0 || dbv <= 0 || y1 < y0)
        {
            continue;
        }
        for (int k = 0; k < rear; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(rear - 1);
            const int yt = ClampInt(y0 + static_cast<int>(t * static_cast<float>(dtv > 1 ? dtv - 1 : 0) + 0.5f), y0, y1);
            out[static_cast<size_t>(k) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (pSrc[static_cast<size_t>(yt) * static_cast<size_t>(w) + static_cast<size_t>(x)] & 0x00FFFFFFu) | 0xFF000000u;
        }
        for (int k = 0; k < front; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(front - 1);
            const int yb = ClampInt(y1 - static_cast<int>(t * static_cast<float>(dbv > 1 ? dbv - 1 : 0) + 0.5f), y0, y1);
            out[static_cast<size_t>(rear + k) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (pSrc[static_cast<size_t>(yb) * static_cast<size_t>(w) + static_cast<size_t>(x)] & 0x00FFFFFFu) | 0xFF000000u;
        }
    }
    return out;
}
```

### `SpriteUpscale`

`Source/3D/models3d_draw.cpp` lines 1960–1976:

```cpp
static int SpriteUpscale()
{
    static const int sScale = [] {
        const char* pText = getenv("REG2_3D_SPRITEUPSCALE");
        int scale = pText ? atoi(pText) : 4;
        if (scale < 1)
        {
            scale = 1;
        }
        if (scale > 4)
        {
            scale = 4;
        }
        return scale;
    }();
    return sScale;
}
```

### Lanczos-3 kernel and weight table

`Source/3D/models3d_draw.cpp` lines 1978–2042:

```cpp
static double Lanczos3(double x)
{
    const double pi = 3.14159265358979323846;
    if (x > -1e-9 && x < 1e-9)
    {
        return 1.0;
    }
    if (x <= -3.0 || x >= 3.0)
    {
        return 0.0;
    }
    const double px = pi * x;
    const double qx = px / 3.0;
    return (sin(px) / px) * (sin(qx) / qx);
}

// The Lanczos-3 weights depend only on where an output texel falls inside its source texel, so an integer upscale
// by `scale` has just `scale` weight patterns (one per phase) and they never change. The old loop evaluated the
// kernel with sin() for every tap of every texel — tens of millions of trig calls for one car sprite, which made a
// 4x upload cost ~27 ms and an 8x upload ~100 ms on the main thread (a visible hitch every time a car crossed a
// tier). Build the tables once; the filtering is then plain multiply-adds with the same weights and the same look.
struct LanczosWeights
{
    float mW[8][6];   // normalised weights for taps centre-2 .. centre+3, one row per output phase
    int mShift[8];    // floor of the sub-texel offset: -1 or 0 added to the integer source texel
};

static const LanczosWeights& LanczosTable(int scale)
{
    static LanczosWeights sTables[9];
    static bool sBuilt[9];
    if (scale < 1)
    {
        scale = 1;
    }
    if (scale > 8)
    {
        scale = 8;
    }
    if (!sBuilt[scale])
    {
        sBuilt[scale] = true;
        for (int phase = 0; phase < scale; phase++)
        {
            const double f = (static_cast<double>(phase) + 0.5) / scale - 0.5;
            const int shift = static_cast<int>(floor(f));
            const double frac = f - shift;
            double weights[6];
            double sum = 0.0;
            for (int j = 0; j < 6; j++)
            {
                const double d = static_cast<double>(j - 2);
                weights[j] = Lanczos3(frac - d);
                sum += weights[j];
            }
            const double inv = sum != 0.0 ? 1.0 / sum : 1.0;
            sTables[scale].mShift[phase] = shift;
            for (int j = 0; j < 6; j++)
            {
                sTables[scale].mW[phase][j] = static_cast<float>(weights[j] * inv);
            }
        }
    }
    return sTables[scale];
}
```

### `UpscaleLanczos`

`Source/3D/models3d_draw.cpp` lines 2044–2192:

```cpp
static void UpscaleLanczos(const unsigned int* pSrc, int w, int h, int scale, std::vector<unsigned int>* pOut)
{
    const int outW = w * scale;
    const int outH = h * scale;
    const LanczosWeights& lw = LanczosTable(scale);
    std::vector<float> rows(static_cast<size_t>(outW) * static_cast<size_t>(h) * 4u, 0.0f);
    std::vector<float> srcRow(static_cast<size_t>(w) * 4u);
    for (int y = 0; y < h; y++)
    {
        // Unpack the row once, premultiplied, in floats: every output texel reads it six times, so the shifts and
        // the alpha multiply are done per INPUT texel instead of once per tap.
        const unsigned int* pRow = pSrc + static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; x++)
        {
            const unsigned int p = pRow[x];
            const float a = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
            float* pDst = &srcRow[static_cast<size_t>(x) * 4u];
            pDst[0] = static_cast<float>(p & 255u) * a;
            pDst[1] = static_cast<float>((p >> 8) & 255u) * a;
            pDst[2] = static_cast<float>((p >> 16) & 255u) * a;
            pDst[3] = static_cast<float>((p >> 24) & 255u);
        }
        float* pOutRow = &rows[static_cast<size_t>(y) * static_cast<size_t>(outW) * 4u];
        for (int ox = 0; ox < outW; ox++)
        {
            const int phase = ox % scale;
            const int base = ox / scale + lw.mShift[phase];
            const float* pw = lw.mW[phase];
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int j = 0; j < 6; j++)
            {
                const float weight = pw[j];
                int x = base + j - 2;
                x = x < 0 ? 0 : (x >= w ? w - 1 : x);
                const float* sp = &srcRow[static_cast<size_t>(x) * 4u];
                acc[0] += weight * sp[0];
                acc[1] += weight * sp[1];
                acc[2] += weight * sp[2];
                acc[3] += weight * sp[3];
            }
            float* pDst = pOutRow + static_cast<size_t>(ox) * 4u;
            pDst[0] = acc[0];
            pDst[1] = acc[1];
            pDst[2] = acc[2];
            pDst[3] = acc[3];
        }
    }
    pOut->assign(static_cast<size_t>(outW) * static_cast<size_t>(outH), 0u);
    for (int oy = 0; oy < outH; oy++)
    {
        const int phase = oy % scale;
        const int base = oy / scale + lw.mShift[phase];
        const float* pw = lw.mW[phase];
        const float* rowPtr[6];
        for (int j = 0; j < 6; j++)
        {
            int y = base + j - 2;
            y = y < 0 ? 0 : (y >= h ? h - 1 : y);
            rowPtr[j] = &rows[static_cast<size_t>(y) * static_cast<size_t>(outW) * 4u];
        }
        unsigned int* pDstRow = &(*pOut)[static_cast<size_t>(oy) * static_cast<size_t>(outW)];
        for (int ox = 0; ox < outW; ox++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int j = 0; j < 6; j++)
            {
                const float weight = pw[j];
                const float* pRow = rowPtr[j] + static_cast<size_t>(ox) * 4u;
                acc[0] += weight * pRow[0];
                acc[1] += weight * pRow[1];
                acc[2] += weight * pRow[2];
                acc[3] += weight * pRow[3];
            }
            float a = acc[3] * (1.0f / 255.0f);
            a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float v = a > 0.0f ? acc[c] / a : 0.0f;
                rgb[c] = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            }
            pDstRow[ox] = (static_cast<unsigned int>(a * 255.0f + 0.5f) << 24) |
                          (static_cast<unsigned int>(rgb[2] + 0.5f) << 16) |
                          (static_cast<unsigned int>(rgb[1] + 0.5f) << 8) |
                          static_cast<unsigned int>(rgb[0] + 0.5f);
        }
    }
    // Lanczos keeps the sprite's edges clean but softens the dither and shading inside them a little. A small
    // unsharp on the upscaled texels brings that contrast back without the halos the old mask added.
    std::vector<unsigned int> sharp(static_cast<size_t>(outW) * static_cast<size_t>(outH));
    const std::vector<unsigned int>& basePixels = *pOut;
    for (int oy = 0; oy < outH; oy++)
    {
        for (int ox = 0; ox < outW; ox++)
        {
            const size_t at = static_cast<size_t>(oy) * static_cast<size_t>(outW) + static_cast<size_t>(ox);
            const unsigned int centre = basePixels[at];
            sharp[at] = centre;
            const float ca = static_cast<float>((centre >> 24) & 255u) * (1.0f / 255.0f);
            if (ca <= 0.0f)
            {
                continue;
            }
            float sum[3] = {0.0f, 0.0f, 0.0f};
            float weight = 0.0f;
            for (int dy = -1; dy <= 1; dy++)
            {
                const int y = oy + dy;
                if (y < 0 || y >= outH)
                {
                    continue;
                }
                const unsigned int* pRow = &basePixels[static_cast<size_t>(y) * static_cast<size_t>(outW)];
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int x = ox + dx;
                    if (x < 0 || x >= outW)
                    {
                        continue;
                    }
                    const float w = (dx == 0 ? 2.0f : 1.0f) * (dy == 0 ? 2.0f : 1.0f);
                    const unsigned int p = pRow[x];
                    const float a = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
                    sum[0] += w * a * static_cast<float>(p & 255u);
                    sum[1] += w * a * static_cast<float>((p >> 8) & 255u);
                    sum[2] += w * a * static_cast<float>((p >> 16) & 255u);
                    weight += w * a;
                }
            }
            if (weight <= 0.0f)
            {
                continue;
            }
            const float here[3] = {static_cast<float>(centre & 255u), static_cast<float>((centre >> 8) & 255u),
                                   static_cast<float>((centre >> 16) & 255u)};
            float sharpened[3];
            for (int c = 0; c < 3; c++)
            {
                const float blur = sum[c] / weight;
                const float v = here[c] + 0.60f * (here[c] - blur);
                sharpened[c] = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            }
            sharp[at] = (centre & 0xFF000000u) | (static_cast<unsigned int>(sharpened[2] + 0.5f) << 16) |
                        (static_cast<unsigned int>(sharpened[1] + 0.5f) << 8) |
                        static_cast<unsigned int>(sharpened[0] + 0.5f);
        }
    }
    pOut->swap(sharp);
}
```

### `BlurPaintTexture`

`Source/3D/models3d_draw.cpp` lines 2212–2300:

```cpp
static void BlurPaintTexture(std::vector<unsigned int>& px, int w, int h, float sigma)
{
    if (sigma < 0.25f || w < 3 || h < 3 || px.empty())
    {
        return;
    }
    const int radius = static_cast<int>(ceilf(sigma * 2.2f));
    if (radius < 1)
    {
        return;
    }
    std::vector<float> kernel(static_cast<size_t>(radius * 2 + 1));
    float total = 0.0f;
    for (int i = -radius; i <= radius; i++)
    {
        const float v = expf(-static_cast<float>(i * i) / (2.0f * sigma * sigma));
        kernel[static_cast<size_t>(i + radius)] = v;
        total += v;
    }
    for (float& v : kernel)
    {
        v /= total;
    }
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<float> a(count * 4u, 0.0f);
    std::vector<float> b(count * 4u, 0.0f);
    for (size_t i = 0; i < count; i++)
    {
        const unsigned int p = px[i];
        const float alpha = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
        a[i * 4 + 0] = static_cast<float>(p & 255u) * alpha;
        a[i * 4 + 1] = static_cast<float>((p >> 8) & 255u) * alpha;
        a[i * 4 + 2] = static_cast<float>((p >> 16) & 255u) * alpha;
        a[i * 4 + 3] = static_cast<float>(p >> 24);
    }
    const auto clampIndex = [](int v, int hi) { return v < 0 ? 0 : (v >= hi ? hi - 1 : v); };
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sx = clampIndex(x + k, w);
                const float* sp = &a[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(sx)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            float* dp = &b[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
            for (int c = 0; c < 4; c++)
            {
                dp[c] = acc[c];
            }
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sy = clampIndex(y + k, h);
                const float* sp = &b[(static_cast<size_t>(sy) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            const float alpha = acc[3] * (1.0f / 255.0f);
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float v = alpha > 0.001f ? (acc[c] / alpha) / 255.0f : 0.0f;
                rgb[c] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            }
            const float alphaClamped = acc[3] < 0.0f ? 0.0f : (acc[3] > 255.0f ? 255.0f : acc[3]);
            px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (static_cast<unsigned int>(alphaClamped + 0.5f) << 24) |
                (static_cast<unsigned int>(rgb[2] * 255.0f + 0.5f) << 16) |
                (static_cast<unsigned int>(rgb[1] * 255.0f + 0.5f) << 8) |
                static_cast<unsigned int>(rgb[0] * 255.0f + 0.5f);
        }
    }
}
```

### `SetSpriteTexParams`

`Source/3D/models3d_draw.cpp` lines 2310–2350:

```cpp
static void SetSpriteTexParams(const GLFuncs& gl, bool upscaled)
{
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, upscaled ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (upscaled)
    {
        // The upscaled texture is sampled at nearly 1:1 on a close car (its tier is chosen for that). The
        // trilinear mip blend pulled in the next level as soon as the car was a few percent smaller than the
        // upload, which is what softened the art; a half-level bias keeps the top level in use a little longer
        // without aliasing, while distant cars still filter down the mip chain.
        gl.glTexParameterf(GL_TEXTURE_2D, 0x8501, -0.5f); // GL_TEXTURE_LOD_BIAS
    }
    static bool sProbed;
    static bool sAniso;
    static float sMax = 1.0f;
    if (!sProbed)
    {
        sProbed = true;
        GLint numExtensions = 0;
        gl.glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);
        for (GLint i = 0; i < numExtensions; i++)
        {
            const char* pName = reinterpret_cast<const char*>(gl.glGetStringi(GL_EXTENSIONS, i));
            if (pName && (!strcmp(pName, "GL_EXT_texture_filter_anisotropic") ||
                          !strcmp(pName, "GL_ARB_texture_filter_anisotropic")))
            {
                sAniso = true;
                GLint maxAniso = 1;
                gl.glGetIntegerv(0x84FF, &maxAniso); // GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
                sMax = static_cast<float>(maxAniso < 16 ? maxAniso : 16);
                break;
            }
        }
    }
    if (sAniso && sMax > 1.0f && upscaled)
    {
        gl.glTexParameterf(GL_TEXTURE_2D, 0x84FE, sMax < 8.0f ? sMax : 8.0f); // GL_TEXTURE_MAX_ANISOTROPY_EXT
    }
}
```

### `FindSpriteEntry`

`Source/3D/models3d_draw.cpp` lines 2352–2362:

```cpp
static SpriteTex* FindSpriteEntry(const void* pKey)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            return &sSpriteTextures[i];
        }
    }
    return nullptr;
}
```

### Paint analyser input type and helpers (`CarSample`, `PixelR/G/B/Lum`, `PackRGB`, `MedianOf`, `NearestCentre`)

`Source/3D/models3d_draw.cpp` lines 2364–2429:

```cpp
// The car sprite pixel analyzer. The sprite is already lit: the body paint is brighter on the roof and darker in
// the shade, and chrome, glass and lamps are painted into the same pixels. This pass separates those layers: the
// paint's baked gradient is flattened to one sampled base colour while the local high-pass detail (panel lines,
// vents, dither) survives, and everything that is not paint (stripes, glass, lamps, tyres, trim) is left alone. The
// model renderer then lights the flat paint with the level's lamps/sun and adds the dynamic reflections in Shade.
struct CarSample
{
    float mR, mG, mB, mLum;
};

static float PixelR(unsigned int c)
{
    return static_cast<float>(c & 0xFFu) / 255.0f;
}
static float PixelG(unsigned int c)
{
    return static_cast<float>((c >> 8) & 0xFFu) / 255.0f;
}
static float PixelB(unsigned int c)
{
    return static_cast<float>((c >> 16) & 0xFFu) / 255.0f;
}
static float PixelLum(unsigned int c)
{
    return 0.299f * PixelR(c) + 0.587f * PixelG(c) + 0.114f * PixelB(c);
}
static unsigned int PackRGB(float r, float g, float b, unsigned int alpha)
{
    const auto channel = [](float v) -> unsigned int
    {
        const int i = static_cast<int>(v * 255.0f + (v >= 0.0f ? 0.5f : -0.5f));
        return static_cast<unsigned int>(i < 0 ? 0 : (i > 255 ? 255 : i));
    };
    return alpha | (channel(b) << 16) | (channel(g) << 8) | channel(r);
}
static float MedianOf(std::vector<float>& values)
{
    if (values.empty())
    {
        return 0.0f;
    }
    const size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + middle, values.end());
    return values[middle];
}
static int NearestCentre(const CarSample centres[5], const CarSample& sample)
{
    int best = 0;
    float bestDistance = -1.0f;
    for (int i = 0; i < 5; i++)
    {
        const float dr = sample.mR - centres[i].mR;
        const float dg = sample.mG - centres[i].mG;
        const float db = sample.mB - centres[i].mB;
        const float d = dr * dr + dg * dg + db * db;
        if (bestDistance < 0.0f || d < bestDistance)
        {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

// Processes the sprite's pixels in place and returns the sampled paint base. `REG2_3D_CARPAINT=0` leaves the pixels
// as the game drew them (A/B switch) but still returns the sampled paint colour.
```

### `AnalyzeCarSpritePaint` — k-means paint/glass/trim split, class map + averaged paint colour

`Source/3D/models3d_draw.cpp` lines 2430–2851:

```cpp
static bool AnalyzeCarSpritePaint(std::vector<unsigned int>& pixels, int w, int h, float paintOut[3],
                                  std::vector<unsigned int>* pClass = nullptr)
{
    static const bool sPaintOff = [] {
        const char* pText = getenv("REG2_3D_CARPAINT");
        return pText && pText[0] == '0';
    }();
    // The lacquer is painted darker than the sprite's own pixels (REG2_3D_PAINTSHADE, 0.80 by default): the sprite is
    // the flat top-down art, drawn with the game's own light in it, and the 3D body under the sun, the sky's sheen
    // and the street's reflection came out a fifth brighter than the car the top-down view draws.
    static const float sPaintShade = [] {
        float value = 0.80f;
        if (const char* pText = getenv("REG2_3D_PAINTSHADE"))
        {
            const float parsed = static_cast<float>(atof(pText));
            if (parsed > 0.2f && parsed <= 1.5f)
            {
                value = parsed;
            }
        }
        return value;
    }();
    const float shade = sPaintShade;
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<CarSample> all;
    all.reserve(count);
    std::vector<size_t> positions;
    positions.reserve(count);
    for (size_t i = 0; i < count; i++)
    {
        const unsigned int colour = pixels[i];
        if ((colour >> 24) == 0u)
        {
            continue;
        }
        CarSample sample;
        sample.mR = PixelR(colour);
        sample.mG = PixelG(colour);
        sample.mB = PixelB(colour);
        sample.mLum = PixelLum(colour);
        all.push_back(sample);
        positions.push_back(i);
    }
    if (all.size() < 16)
    {
        return false;
    }
    // k-means (k=5) on a bounded sample, deterministic quantile-luma seeding: the same split into paint, bright and
    // dark clusters the Python scanner uses, without a per-pixel random.
    const int k = 5;
    std::vector<size_t> order(all.size());
    for (size_t i = 0; i < order.size(); i++)
    {
        order[i] = i;
    }
    std::sort(order.begin(), order.end(), [&all](size_t a, size_t b) { return all[a].mLum < all[b].mLum; });
    CarSample centres[5];
    for (int i = 0; i < k; i++)
    {
        const size_t at = (order.size() * static_cast<size_t>(2 * i + 1)) / static_cast<size_t>(2 * k);
        centres[i] = all[order[at < order.size() ? at : order.size() - 1]];
    }
    std::vector<size_t> sample;
    const size_t step = all.size() > 4096 ? all.size() / 4096 : 1;
    for (size_t i = 0; i < all.size(); i += step)
    {
        sample.push_back(i);
    }
    for (int iteration = 0; iteration < 12; iteration++)
    {
        double sum[5][3] = {};
        int used[5] = {};
        for (size_t s = 0; s < sample.size(); s++)
        {
            const CarSample& point = all[sample[s]];
            const int c = NearestCentre(centres, point);
            sum[c][0] += point.mR;
            sum[c][1] += point.mG;
            sum[c][2] += point.mB;
            used[c]++;
        }
        for (int c = 0; c < k; c++)
        {
            if (used[c] > 0)
            {
                centres[c].mR = static_cast<float>(sum[c][0] / used[c]);
                centres[c].mG = static_cast<float>(sum[c][1] / used[c]);
                centres[c].mB = static_cast<float>(sum[c][2] / used[c]);
                centres[c].mLum = 0.299f * centres[c].mR + 0.587f * centres[c].mG + 0.114f * centres[c].mB;
            }
        }
    }
    int counts[5] = {};
    std::vector<unsigned char> labels(all.size());
    for (size_t i = 0; i < all.size(); i++)
    {
        labels[i] = static_cast<unsigned char>(NearestCentre(centres, all[i]));
        counts[labels[i]]++;
    }
    std::vector<float> allLum;
    allLum.reserve(all.size());
    for (size_t i = 0; i < all.size(); i++)
    {
        allLum.push_back(all[i].mLum);
    }
    const float medianLum = MedianOf(allLum);
    bool paintCluster[5] = {};
    bool anyPaint = false;
    for (int c = 0; c < k; c++)
    {
        const float share = static_cast<float>(counts[c]) / static_cast<float>(all.size());
        if (share < 0.02f)
        {
            continue;
        }
        if (!(centres[c].mLum < medianLum * 0.62f || centres[c].mLum > medianLum * 1.45f))
        {
            paintCluster[c] = true;
            anyPaint = true;
        }
    }
    if (!anyPaint)
    {
        int largest = 0;
        for (int c = 1; c < k; c++)
        {
            if (counts[c] > counts[largest])
            {
                largest = c;
            }
        }
        paintCluster[largest] = true;
    }
    std::vector<float> rr, gg, bb;
    for (size_t i = 0; i < all.size(); i++)
    {
        if (paintCluster[labels[i]])
        {
            rr.push_back(all[i].mR);
            gg.push_back(all[i].mG);
            bb.push_back(all[i].mB);
        }
    }
    float base[3] = {MedianOf(rr), MedianOf(gg), MedianOf(bb)};
    // Refine against the paint's chromaticity: shaded and lit paint joins the median, tyres and glass do not.
    const auto refinePaint = [&all](float baseColour[3])
    {
        const float baseSum = std::max(1e-4f, baseColour[0] + baseColour[1] + baseColour[2]);
        const float br = baseColour[0] / baseSum, bg = baseColour[1] / baseSum, bb2 = baseColour[2] / baseSum;
        std::vector<float> r2, g2, b2;
        r2.reserve(all.size() / 2);
        g2.reserve(all.size() / 2);
        b2.reserve(all.size() / 2);
        for (size_t i = 0; i < all.size(); i++)
        {
            const CarSample& s = all[i];
            const float sum = std::max(1e-4f, s.mR + s.mG + s.mB);
            const float dr = s.mR / sum - br, dg = s.mG / sum - bg, db = s.mB / sum - bb2;
            if (dr * dr + dg * dg + db * db < 0.10f * 0.10f)
            {
                r2.push_back(s.mR);
                g2.push_back(s.mG);
                b2.push_back(s.mB);
            }
        }
        if (r2.size() >= 8)
        {
            baseColour[0] = MedianOf(r2);
            baseColour[1] = MedianOf(g2);
            baseColour[2] = MedianOf(b2);
        }
    };
    refinePaint(base);
    paintOut[0] = base[0] * shade;
    paintOut[1] = base[1] * shade;
    paintOut[2] = base[2] * shade;
    if (getenv("REG2_3D_CARPAINTDBG"))
    {
        fprintf(stderr, "[carpaint] %dx%d paint %.3f %.3f %.3f (lum %.3f) opaque %zu, %s\n", w, h, base[0], base[1],
                base[2], 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2], all.size(),
                sPaintOff ? "raw (switch)" : "normalized");
    }
    const float baseLum = std::max(0.08f, 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2]);
    const float baseSum = std::max(1e-4f, base[0] + base[1] + base[2]);
    const float br = base[0] / baseSum, bg = base[1] / baseSum, bb2 = base[2] / baseSum;
    const float baseMax = std::max(base[0], std::max(base[1], base[2]));
    const float baseMin = std::min(base[0], std::min(base[1], base[2]));
    const float baseSat = baseMax > 1e-4f ? (baseMax - baseMin) / baseMax : 0.0f;
    // The per-pixel class map the shader reads: R = glass, G = paint, A = opaque. It is what makes the model's
    // screens follow the sprite's own pixels instead of the rectangular bands the mesh was built from.
    if (pClass)
    {
        pClass->assign(count, 0u);
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                const unsigned int colour = pixels[at];
                if ((colour >> 24) == 0u)
                {
                    continue;
                }
                bool nearEdge = false;
                for (int dy = -1; dy <= 1 && !nearEdge; dy++)
                {
                    const int ny = y + dy;
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx = x + dx;
                        if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                        {
                            nearEdge = true;
                            break;
                        }
                        const size_t n = static_cast<size_t>(ny) * static_cast<size_t>(w) +
                                         static_cast<size_t>(nx);
                        if ((pixels[n] >> 24) == 0u)
                        {
                            nearEdge = true;
                            break;
                        }
                    }
                }
                const float r = PixelR(colour), g = PixelG(colour), b = PixelB(colour);
                const float lum = PixelLum(colour);
                const float sum = std::max(1e-4f, r + g + b);
                const float dr = r / sum - br, dg = g / sum - bg, db = b / sum - bb2;
                const float chromaDistance = std::sqrt(dr * dr + dg * dg + db * db);
                const float ratio = lum / baseLum;
                const float maxC = std::max(r, std::max(g, b));
                const float minC = std::min(r, std::min(g, b));
                const float sat = maxC > 1e-4f ? (maxC - minC) / maxC : 0.0f;
                const bool paintLike = !nearEdge && chromaDistance < 0.13f && ratio > 0.42f && ratio < 2.05f &&
                                       lum > 0.06f && sat >= baseSat * 0.60f;
                const bool glassLike = !nearEdge && !paintLike && lum < baseLum * 1.60f && sat < baseSat * 0.65f;
                (*pClass)[at] = PackRGB(glassLike ? 1.0f : 0.0f, paintLike ? 1.0f : 0.0f, 0.0f,
                                        colour & 0xFF000000u);
            }
        }
    }
    if (sPaintOff)
    {
        return true;
    }
    std::vector<float> lum(count, 0.0f);
    for (size_t i = 0; i < count; i++)
    {
        if ((pixels[i] >> 24) != 0u)
        {
            lum[i] = PixelLum(pixels[i]);
        }
    }
    // Which pixels are paint at all: the interior of the silhouette, in the paint's own hue family — the shaded
    // and the lit panels as well as the base colour, since the artist's highlights are the same paint a few
    // palette steps brighter (they used to fail the bright/dark test and stay as raw pixel blobs on a magnified
    // bonnet). The mask only decides what the shade below is averaged over and written back to.
    std::vector<unsigned char> paintish(count, 0);
    for (int y = 1; y < h - 1; y++)
    {
        for (int x = 1; x < w - 1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int colour = pixels[at];
            if ((colour >> 24) == 0u)
            {
                continue;
            }
            bool nearEdge = false;
            for (int dy = -1; dy <= 1 && !nearEdge; dy++)
            {
                for (int dx = -1; dx <= 1; dx++)
                {
                    const size_t n = static_cast<size_t>(y + dy) * static_cast<size_t>(w) +
                                     static_cast<size_t>(x + dx);
                    if ((pixels[n] >> 24) == 0u)
                    {
                        nearEdge = true;
                        break;
                    }
                }
            }
            if (nearEdge)
            {
                continue;
            }
            const float r = PixelR(colour), g = PixelG(colour), b = PixelB(colour);
            const float sum = std::max(1e-4f, r + g + b);
            const float dr = r / sum - br, dg = g / sum - bg, db = b / sum - bb2;
            const float chromaDistance = std::sqrt(dr * dr + dg * dg + db * db);
            const float ratio = lum[at] / baseLum;
            const float maxC = std::max(r, std::max(g, b));
            const float minC = std::min(r, std::min(g, b));
            const float sat = maxC > 1e-4f ? (maxC - minC) / maxC : 0.0f;
            if (chromaDistance >= 0.22f || ratio <= 0.30f || ratio >= 2.60f || lum[at] <= 0.05f ||
                sat < baseSat * 0.25f)
            {
                continue;
            }
            paintish[at] = 1;
        }
    }
    // The artist's highlights are the same paint a few palette steps brighter, and usually too desaturated to pass
    // the hue test above — left raw they stayed hard white pixel blobs on a magnified bonnet. Grow the mask into
    // bright interior pixels that touch it, so a highlight joins the paint's own shade field and the sheen below
    // fades it in as a gradient instead of stamping it on. Only the bright side is grown: a window, a tyre or a
    // dark shut line beside the paint stays exactly the art's own pixels.
    for (int pass = 0; pass < 2; pass++)
    {
        std::vector<unsigned char> grown = paintish;
        for (int y = 1; y < h - 1; y++)
        {
            for (int x = 1; x < w - 1; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (paintish[at] || (pixels[at] >> 24) == 0u || lum[at] < baseLum * 1.12f)
                {
                    continue;
                }
                bool solid = true;
                bool touches = false;
                for (int dy = -1; dy <= 1 && solid; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const size_t n = static_cast<size_t>(y + dy) * static_cast<size_t>(w) +
                                         static_cast<size_t>(x + dx);
                        if ((pixels[n] >> 24) == 0u)
                        {
                            solid = false;
                            break;
                        }
                        if (paintish[n])
                        {
                            touches = true;
                        }
                    }
                }
                if (solid && touches)
                {
                    grown[at] = 1;
                }
            }
        }
        paintish.swap(grown);
    }
    // The shade field: a Gaussian-weighted average of the paint's own luminance over a wider reach than the old
    // 5x5 box. A box average quantises the gradient into kernel-sized steps, which on a bonnet magnified eight
    // times is the blocky look the lacquer kept; the smooth weights leave a continuous gradient the light shades.
    std::vector<float> blur(count, 0.0f);
    const float kShadeSigma = 2.2f;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!paintish[at])
            {
                continue;
            }
            float sum = 0.0f;
            float weight = 0.0f;
            for (int dy = -4; dy <= 4; dy++)
            {
                const int ny = y + dy;
                if (ny < 0 || ny >= h)
                {
                    continue;
                }
                for (int dx = -4; dx <= 4; dx++)
                {
                    const int nx = x + dx;
                    if (nx < 0 || nx >= w)
                    {
                        continue;
                    }
                    const size_t n = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                    if (!paintish[n])
                    {
                        continue;
                    }
                    const float wgt =
                        expf(-(static_cast<float>(dx * dx + dy * dy)) / (2.0f * kShadeSigma * kShadeSigma));
                    sum += lum[n] * wgt;
                    weight += wgt;
                }
            }
            blur[at] = weight > 0.0f ? sum / weight : lum[at];
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int colour = pixels[at];
            if ((colour >> 24) == 0u)
            {
                continue;
            }
            if (!paintish[at])
            {
                continue;
            }
            // A lacquer, not a photograph: the smooth shading the artist painted survives, the pixel noise does
            // not, and a highlight the art drew as a few bright pixels becomes a soft sheen instead of a blob.
            const float ratio = blur[at] / std::max(baseLum, 0.12f);
            const float detail = std::max(0.60f, std::min(1.42f,
                1.0f + (ratio - 1.0f) * 0.62f + (lum[at] - blur[at]) / std::max(baseLum, 0.16f) * 0.10f));
            const float highlight = std::max(0.0f, std::min(0.65f, (ratio - 1.30f) / 0.50f * 0.65f));
            float outR = base[0] * detail * shade;
            float outG = base[1] * detail * shade;
            float outB = base[2] * detail * shade;
            const float sheen = std::max(base[0], std::max(base[1], base[2])) * shade;
            outR += (sheen * 1.35f - outR) * highlight;
            outG += (sheen * 1.35f - outG) * highlight;
            outB += (sheen * 1.35f - outB) * highlight;
            pixels[at] = PackRGB(outR, outG, outB, colour & 0xFF000000u);
        }
    }
    return true;
}
```

### `UploadSpriteTextures` — resample and upload the sprite and its derived textures

`Source/3D/models3d_draw.cpp` lines 2856–2950:

```cpp
static void UploadSpriteTextures(const GLFuncs& gl, SpriteTex* pEntry, int scale)
{
    if (!pEntry || pEntry->mSource.empty())
    {
        return;
    }
    sDbgUploads++;
    const int previousScale = pEntry->mScale;
    if (pEntry->mId)
    {
        gl.glDeleteTextures(1, &pEntry->mId);
        pEntry->mId = 0;
    }
    if (pEntry->mRimId)
    {
        gl.glDeleteTextures(1, &pEntry->mRimId);
        pEntry->mRimId = 0;
    }
    if (pEntry->mEndId)
    {
        gl.glDeleteTextures(1, &pEntry->mEndId);
        pEntry->mEndId = 0;
    }
    if (pEntry->mClassId)
    {
        gl.glDeleteTextures(1, &pEntry->mClassId);
        pEntry->mClassId = 0;
    }
    const int scaleUsed = scale < 1 ? 1 : scale;
    const bool upscaled = scaleUsed > 1;
    std::vector<unsigned int> scaled;
    const auto upload = [&](const std::vector<unsigned int>& src, int w, int h, GLuint* pId, bool paintBlur) {
        if (src.empty() || w <= 0 || h <= 0)
        {
            return;
        }
        const unsigned int* pPixels = &src[0];
        int uploadW = w;
        int uploadH = h;
        if (upscaled)
        {
            UpscaleLanczos(&src[0], w, h, scaleUsed, &scaled);
            if (paintBlur)
            {
                BlurPaintTexture(scaled, w * scaleUsed, h * scaleUsed,
                                 PaintBlurSigma() * static_cast<float>(scaleUsed));
            }
            pPixels = &scaled[0];
            uploadW = w * scaleUsed;
            uploadH = h * scaleUsed;
        }
        gl.glGenTextures(1, pId);
        gl.glBindTexture(GL_TEXTURE_2D, *pId);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, uploadW, uploadH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pPixels);
        gl.glGenerateMipmap(GL_TEXTURE_2D);
        SetSpriteTexParams(gl, upscaled);
#if defined(REG2_VK3D)
        // The Vulkan model pass (V2) samples the same bytes with the same filter.
        PortVkModels::RegisterTexture(*pId, pPixels, uploadW, uploadH,
                                      upscaled ? PortVkModels::kSpriteMips : PortVkModels::kNearest);
#endif
    };
    upload(pEntry->mSource, pEntry->mSourceW, pEntry->mSourceH, &pEntry->mId, true);
    if (!pEntry->mRimSource.empty() && pEntry->mRimW > 0)
    {
        upload(pEntry->mRimSource, pEntry->mRimW, pEntry->mSourceH, &pEntry->mRimId, false);
    }
    if (!pEntry->mEndSource.empty() && pEntry->mEndH > 0)
    {
        upload(pEntry->mEndSource, pEntry->mSourceW, pEntry->mEndH, &pEntry->mEndId, false);
    }
    if (!pEntry->mClassSource.empty())
    {
        // The class map stays at the art's own resolution: the shader samples it with NEAREST so a pixel's class
        // never bleeds into its neighbour.
        gl.glGenTextures(1, &pEntry->mClassId);
        gl.glBindTexture(GL_TEXTURE_2D, pEntry->mClassId);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pEntry->mSourceW, pEntry->mSourceH, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, &pEntry->mClassSource[0]);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#if defined(REG2_VK3D)
        PortVkModels::RegisterTexture(pEntry->mClassId, &pEntry->mClassSource[0], pEntry->mSourceW,
                                      pEntry->mSourceH, PortVkModels::kNearest);
#endif
    }
    pEntry->mScale = scaleUsed;
    if (getenv("REG2_3D_CARTEXDBG"))
    {
        fprintf(stderr, "[cartex] %p %dx%d scale %d -> %d\n", pEntry->mKey, pEntry->mSourceW, pEntry->mSourceH,
                previousScale, scaleUsed);
    }
}
```

### `CartexScaleOverride`

`Source/3D/models3d_draw.cpp` lines 2952–2972:

```cpp
static int CartexScaleOverride()
{
    static const int sScale = [] {
        const char* pText = getenv("REG2_3D_CARTEXSCALE");
        if (!pText || !pText[0])
        {
            return 0;
        }
        int scale = atoi(pText);
        if (scale < 1)
        {
            scale = 1;
        }
        if (scale > 8)
        {
            scale = 8;
        }
        return scale;
    }();
    return sScale;
}
```

### `CarTextureExact` — how many texels per sprite texel this car needs on screen

`Source/3D/models3d_draw.cpp` lines 2977–2992:

```cpp
static float CarTextureExact(const SpriteTex& entry, float planHeight, float distance, float tanHalfFov, int viewportH)
{
    static const bool sFixed = getenv("REG2_3D_SPRITEUPSCALE") != NULL;
    if (sFixed || entry.mSource.empty() || entry.mSourceH <= 0 || planHeight <= 0.05f || distance <= 0.05f ||
        tanHalfFov <= 0.05f || viewportH <= 0)
    {
        return 0.0f;
    }
    const float srcCar = static_cast<float>(entry.mSourceH) * entry.mRect[3];
    if (srcCar < 1.0f)
    {
        return 0.0f;
    }
    const float pxPerCell = static_cast<float>(viewportH) / (2.0f * distance * tanHalfFov);
    return pxPerCell * planHeight / srcCar;
}
```

### `CarTextureTier`

`Source/3D/models3d_draw.cpp` lines 2997–3040:

```cpp
static int CarTextureTier(const SpriteTex& entry, float exact)
{
    int tier;
    // `exact` is screen pixels per source texel. The old thresholds (2.75 / 5.5, and 3.3 / 6.6 with hysteresis)
    // let a texture stay one tier below the demand until the car was visibly magnifying its pixels: a 4x upload of
    // a 56-pixel car covered a car 300 screen pixels tall, which is the soft look the models kept. Switching one
    // half-step earlier keeps the upload just above 1:1, with the hysteresis still wide enough not to thrash.
    if (entry.mScale <= 0 || (entry.mScale != 2 && entry.mScale != 4 && entry.mScale != 8))
    {
        tier = exact >= 3.4f ? 8 : (exact >= 1.7f ? 4 : 2);
    }
    else
    {
        tier = entry.mScale;
        if (tier == 2 && exact > 2.4f)
        {
            tier = 4;
        }
        else if (tier == 4 && exact < 1.45f)
        {
            tier = 2;
        }
        else if (tier == 4 && exact > 4.8f)
        {
            tier = 8;
        }
        else if (tier == 8 && exact < 3.2f)
        {
            tier = 4;
        }
    }
    // Do not let the longest edge grow past 2048 texels: a wide bus canvas at 8x still fits, while the cap keeps a
    // huge mod sprite from allocating an outsized target.
    int maxScale = 2048 / (entry.mSourceW > entry.mSourceH ? entry.mSourceW : entry.mSourceH);
    if (maxScale < 1)
    {
        maxScale = 1;
    }
    if (tier > maxScale)
    {
        tier = maxScale;
    }
    return tier;
}
```

### `EnsureSpriteEntry` — build the derived textures of one sprite

`Source/3D/models3d_draw.cpp` lines 3045–3195:

```cpp
static SpriteTex* EnsureSpriteEntry(const void* pKey, bool carPaint)
{
    if (SpriteTex* pExisting = FindSpriteEntry(pKey))
    {
        // The same sprite may have been first built for a billboard (raw pixels) and then asked for as a car's plan
        // texture: normalise it now and mark it for one re-upload. The entry is updated in place so keys and textures
        // stay one per sprite.
        if (carPaint && !pExisting->mPaintDone)
        {
            pExisting->mPaintDone = true;
            float paint[3];
            if (AnalyzeCarSpritePaint(pExisting->mSource, pExisting->mSourceW, pExisting->mSourceH, paint,
                                      &pExisting->mClassSource))
            {
                memcpy(pExisting->mPaintColour, paint, sizeof(paint));
                int rimW = 0, rimColumns = 0;
                pExisting->mRimSource = BuildRimStrip(pExisting->mSource.data(), pExisting->mSourceW,
                                                      pExisting->mSourceH, &rimW, &rimColumns);
                pExisting->mRimW = rimW;
                pExisting->mRimColumns = rimColumns;
                int endH = 0, endRear = 0, endFront = 0;
                pExisting->mEndSource = BuildEndStrip(pExisting->mSource.data(), pExisting->mSourceW,
                                                       pExisting->mSourceH, &endH, &endRear, &endFront);
                pExisting->mEndH = endH;
                pExisting->mEndRear = endRear;
                pExisting->mEndFront = endFront;
                pExisting->mNeedsUpload = true;
            }
        }
        return pExisting;
    }
    SpriteSource source;
    // The key that reaches the loader from the draw loop has to be the same kind of object the billboard path hands it
    // (a game STexture). Logged, because a bad key is a crash inside the loader, not an error it can report.
    if (getenv("REG2_3D_SPRITETEXDBG"))
    {
        fprintf(stderr, "[spritetex] key %p\n", pKey);
    }
    if (!sSpriteLoader || !sSpriteLoader(pKey, &source) || !source.mPixels || source.mWidth <= 0 ||
        source.mHeight <= 0)
    {
        SpriteTex failed;
        failed.mKey = pKey;
        failed.mId = 0;
        failed.mRect[0] = failed.mRect[1] = failed.mRect[2] = failed.mRect[3] = 0.0f;
        failed.mTexel[0] = failed.mTexel[1] = 0.0f;
        failed.mRimId = 0;
        failed.mRimColumns = 0;
        failed.mEndId = 0;
        failed.mClassId = 0;
        failed.mEndRear = 0;
        failed.mEndFront = 0;
        failed.mScale = 0;
        failed.mSourceW = failed.mSourceH = 0;
        failed.mRimW = 0;
        failed.mEndH = 0;
        failed.mPaintDone = false;
        failed.mNeedsUpload = false;
        failed.mPaintColour[0] = failed.mPaintColour[1] = failed.mPaintColour[2] = 0.0f;
        sSpriteTextures.push_back(failed);
        return &sSpriteTextures.back();
    }
    SpriteTex entry;
    entry.mKey = pKey;
    entry.mId = 0;
    entry.mRimId = 0;
    entry.mEndId = 0;
    entry.mClassId = 0;
    entry.mScale = 0;
    entry.mRimW = 0;
    entry.mEndH = 0;
    entry.mSourceW = source.mWidth;
    entry.mSourceH = source.mHeight;
    entry.mSource.assign(source.mPixels,
                         source.mPixels + static_cast<size_t>(source.mWidth) * static_cast<size_t>(source.mHeight));
    entry.mPaintDone = false;
    entry.mNeedsUpload = false;
    entry.mPaintColour[0] = entry.mPaintColour[1] = entry.mPaintColour[2] = 0.0f;
    if (carPaint)
    {
        float paint[3];
        if (AnalyzeCarSpritePaint(entry.mSource, entry.mSourceW, entry.mSourceH, paint, &entry.mClassSource))
        {
            memcpy(entry.mPaintColour, paint, sizeof(paint));
            entry.mPaintDone = true;
        }
    }
    // The sprite's own opaque rectangle, from its pixels: the art sits inside the canvas with a margin, and the
    // outer ring of a car sprite is the dark outline — inset it a little so it does not smear onto a flank.
    int minX = source.mWidth, minY = source.mHeight, maxX = -1, maxY = -1;
    for (int y = 0; y < source.mHeight; y++)
    {
        for (int x = 0; x < source.mWidth; x++)
        {
            if ((source.mPixels[static_cast<size_t>(y) * static_cast<size_t>(source.mWidth) + x] >> 24) == 0u)
            {
                continue;
            }
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
        }
    }
    if (maxX < minX || maxY < minY)
    {
        minX = 0;
        minY = 0;
        maxX = source.mWidth - 1;
        maxY = source.mHeight - 1;
    }
    // The sprite pages are authored at twice the game's sprite pixels; 0.75 of a game pixel is the same inset there
    // as 1.5 in the authoring page the tools measured from.
    const float inset = 0.75f;
    const float spanX = static_cast<float>(maxX - minX) - inset * 2.0f;
    const float spanY = static_cast<float>(maxY - minY) - inset * 2.0f;
    entry.mRect[0] = (static_cast<float>(minX) + inset) / static_cast<float>(source.mWidth);
    entry.mRect[1] = (static_cast<float>(minY) + inset) / static_cast<float>(source.mHeight);
    entry.mRect[2] = spanX / static_cast<float>(source.mWidth);
    entry.mRect[3] = spanY / static_cast<float>(source.mHeight);
    entry.mTexel[0] = 1.0f / static_cast<float>(source.mWidth);
    entry.mTexel[1] = 1.0f / static_cast<float>(source.mHeight);
    // The band's size comes from the sprite's own pixels (BandSize): the strip is as wide as the band the
    // measure is sure about, so no band is stretched over a fixed 16 columns.
    entry.mRimColumns = 0;
    entry.mEndRear = 0;
    entry.mEndFront = 0;
    {
        int rimW = 0, rimColumns = 0;
        entry.mRimSource = BuildRimStrip(entry.mSource.data(), entry.mSourceW, entry.mSourceH, &rimW, &rimColumns);
        entry.mRimW = rimW;
        entry.mRimColumns = rimColumns;
    }
    {
        int endH = 0, endRear = 0, endFront = 0;
        entry.mEndSource = BuildEndStrip(entry.mSource.data(), entry.mSourceW, entry.mSourceH, &endH, &endRear,
                                        &endFront);
        entry.mEndH = endH;
        entry.mEndRear = endRear;
        entry.mEndFront = endFront;
    }
    sSpriteTextures.push_back(entry);
    SpriteTex* pEntry = &sSpriteTextures.back();
    if (getenv("REG2_3D_SPRITEBANDS"))
    {
        fprintf(stderr, "[spritebands] %dx%d rect %.3f %.3f %.3f %.3f texel %.4f %.4f rim %d cols, end rear %d front %d\n",
                source.mWidth, source.mHeight, pEntry->mRect[0], pEntry->mRect[1], pEntry->mRect[2], pEntry->mRect[3],
                pEntry->mTexel[0], pEntry->mTexel[1], pEntry->mRimColumns, pEntry->mEndRear, pEntry->mEndFront);
    }
    return pEntry;
}
```

### `SpriteTexture`

`Source/3D/models3d_draw.cpp` lines 3197–3212:

```cpp
GLuint SpriteTexture(const GLFuncs& gl, const void* pKey, int wantedScale = 0, bool carPaint = false)
{
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, carPaint);
    if (!pEntry || pEntry->mSource.empty())
    {
        return 0;
    }
    const bool needsUpload = pEntry->mNeedsUpload || pEntry->mId == 0;
    const int target = wantedScale > 0 ? wantedScale : (needsUpload ? SpriteUpscale() : 0);
    if (target > 0 && (target != pEntry->mScale || pEntry->mNeedsUpload))
    {
        UploadSpriteTextures(gl, pEntry, target);
        pEntry->mNeedsUpload = false;
    }
    return pEntry->mId;
}
```

### `CarPaintSample`

`Source/3D/models3d_draw.cpp` lines 3214–3229:

```cpp
bool CarPaintSample(const void* pKey, float out[3])
{
    if (!pKey)
    {
        return false;
    }
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, true);
    if (!pEntry || !pEntry->mPaintDone)
    {
        return false;
    }
    out[0] = pEntry->mPaintColour[0];
    out[1] = pEntry->mPaintColour[1];
    out[2] = pEntry->mPaintColour[2];
    return out[0] + out[1] + out[2] > 0.01f;
}
```

### `Draw`: per-sprite texture tier choice

`Source/3D/models3d_draw.cpp` lines 4698–4773:

```cpp
    const bool planTiers = colorPass && sPlanTexture && !PortPass3D::ReflectionClipOn();
    const double planT0 = planTiers ? NowMs() : 0.0;
    if (planTiers)
    {
        std::vector<const void*> keys;
        keys.reserve(sInstances.size());
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const void* pKey = sInstances[i].mPlanKey;
            if (!pKey)
            {
                continue;
            }
            bool known = false;
            for (size_t k = 0; k < keys.size(); k++)
            {
                if (keys[k] == pKey)
                {
                    known = true;
                    break;
                }
            }
            if (!known)
            {
                keys.push_back(pKey);
            }
        }
        // Create the entries first (this can grow sSpriteTextures, so no entry pointer is kept across calls), then
        // find them again to rank and upload.
        for (size_t k = 0; k < keys.size(); k++)
        {
            EnsureSpriteEntry(keys[k], true);
        }
        const int overrideScale = CartexScaleOverride();
        for (size_t k = 0; k < keys.size(); k++)
        {
            SpriteTex* pEntry = FindSpriteEntry(keys[k]);
            if (!pEntry || pEntry->mSource.empty())
            {
                continue;
            }
            int tier = overrideScale;
            if (tier <= 0)
            {
                float bestExact = 0.0f;
                for (size_t i = 0; i < sInstances.size(); i++)
                {
                    const Instance& inst = sInstances[i];
                    if (inst.mPlanKey != keys[k])
                    {
                        continue;
                    }
                    const float dx = inst.mX - viewCam.mEye.mX;
                    const float dy = inst.mY - viewCam.mEye.mY;
                    const float dz = inst.mZ - viewCam.mEye.mZ;
                    const float exact =
                        CarTextureExact(*pEntry, inst.mPlanHeight, sqrtf(dx * dx + dy * dy + dz * dz),
                                        viewCam.mTanHalfFov, viewportH);
                    if (exact > bestExact)
                    {
                        bestExact = exact;
                    }
                }
                tier = bestExact > 0.0f ? CarTextureTier(*pEntry, bestExact)
                                        : (pEntry->mScale > 0 ? pEntry->mScale : SpriteUpscale());
            }
            if (tier > 0 && (pEntry->mId == 0 || tier != pEntry->mScale))
            {
                UploadSpriteTextures(gl, pEntry, tier);
            }
        }
    }
    if (planT0 > 0.0)
    {
        sDbgPlanMs += NowMs() - planT0;
    }
```

### `Draw`: per-instance plan uniforms and texture units

`Source/3D/models3d_draw.cpp` lines 4853–4918:

```cpp
        // The model's own texture comes from the game's memory, not from a shipped sheet: the sprite this body stands
        // in for is looked up through the game's texture cache and uploaded on the spot, so nothing has to be exported
        // and every colour variant works without an asset file. REG2_3D_NOSPRITETEX=1 falls back to the sheets.
        GLuint sprite = 0;
        if (colorPass)
        {
            if (sPlanTexture && instance.mPlanKey)
            {
                sprite = SpriteTexture(gl, instance.mPlanKey, 0, true);
            }
            else if (sSpriteTexture && instance.mSpriteKey)
            {
                sprite = SpriteTexture(gl, instance.mSpriteKey);
            }
        }
        const bool planActive = sprite && instance.mPlanKey;
        gl.glUniform1f(uPlanTex, planActive ? 1.0f : 0.0f);
        const GLuint classTex = planActive ? FindSpriteClass(instance.mPlanKey) : 0;
        gl.glActiveTexture(GL_TEXTURE0 + 10);
        gl.glBindTexture(GL_TEXTURE_2D, classTex);
        gl.glActiveTexture(GL_TEXTURE0);
        // The rim textures of the same sprite (the bands just inside its silhouette): the flanks and the ends of
        // the model sample them instead of the plan. Texture units 2 and 3; unit 0 is the sprite, unit 1 the shadow.
        static const bool sRimOn = getenv("REG2_3D_NORIM") == NULL;
        SpriteBands bands = {0, 0, 1.0f, 1.0f, 1.0f};
        if (planActive && sRimOn)
        {
            FindSpriteRim(instance.mPlanKey, &bands);
        }
        const bool rimReady = bands.mRim && bands.mEnd && bands.mRimColumns > 0.0f && bands.mEndRear > 0.0f &&
                              bands.mEndFront > 0.0f;
        gl.glUniform1f(uRimOn, rimReady ? 1.0f : 0.0f);
        gl.glUniform3f(uRimBand, rimReady ? bands.mRimColumns : 1.0f, rimReady ? bands.mEndRear : 1.0f,
                       rimReady ? bands.mEndFront : 1.0f);
        gl.glActiveTexture(GL_TEXTURE2);
        gl.glBindTexture(GL_TEXTURE_2D, rimReady ? bands.mRim : 0);
        gl.glActiveTexture(GL_TEXTURE3);
        gl.glBindTexture(GL_TEXTURE_2D, rimReady ? bands.mEnd : 0);
        // Our own detail texture (the bumper bar's rubber): unit 11 keeps clear of the top-down light grid's units.
        gl.glActiveTexture(GL_TEXTURE0 + 11);
        gl.glBindTexture(GL_TEXTURE_2D, sDetailTex.mLoaded ? sDetailTex.mId : 0);
        gl.glActiveTexture(GL_TEXTURE0);
        // The sprite mapping the shader runs: the sprite's own opaque rectangle (from its pixels) and the car's
        // footprint and height (from the game's car table and the model's bounds). Set per instance, before the
        // material loop picks which materials are paint.
        float planRect[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float planTexel[2] = {0.0f, 0.0f};
        float modelTop = 0.0f;
        if (pModel)
        {
            for (size_t m = 0; m < pModel->mMeshes.size(); m++)
            {
                if (pModel->mMeshes[m].mMax[1] > modelTop)
                {
                    modelTop = pModel->mMeshes[m].mMax[1];
                }
            }
        }
        if (planActive)
        {
            FindSpriteTexture(instance.mPlanKey, nullptr, planRect, planTexel);
        }
        gl.glUniform4f(uPlanRect, planRect[0], planRect[1], planRect[2], planRect[3]);
        gl.glUniform2f(uPlanTexel, planTexel[0], planTexel[1]);
        gl.glUniform3f(uPlanSize, instance.mPlanWidth, instance.mPlanHeight, modelTop);
        gl.glUniform3f(uPaint, instance.mCarColours[0][0], instance.mCarColours[0][1], instance.mCarColours[0][2]);
```

### `Draw`: `carGlass` from the material name

`Source/3D/models3d_draw.cpp` lines 5241–5252:

```cpp
                    shininess = 90.0f;
                }
                if (material.mName && strstr(material.mName, "glass") != nullptr)
                {
                    // The builder writes the glass with full alpha (an opaque material in the file), so the
                    // translucency test above never saw it: the windows took the paint's highlight instead of the
                    // tight one glass gets. The name says what it is.
                    carGlass = true;
                    spec = 0.18f;
                    shininess = 96.0f;
                }
                // A window's glass still casts its shadow, but it is pushed `glassPush` into the body in the depth
```

### `Draw`: per-material `uPlanPaint`

`Source/3D/models3d_draw.cpp` lines 5407–5415:

```cpp
            // The painted panels wear the sprite's plan (the mask in the shader decides which pixels are lacquer);
            // the glass is the material's own tint and reads nothing of the picture. The tyres, rims, chrome and
            // lamps keep their own materials, painted from the sprite's dark and bright palette entries.
            gl.glUniform1f(uPlanPaint,
                           (pModel && pModel->mKind == 0 && planActive && range.mMaterial >= 0 &&
                            static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size() &&
                            pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName[0] &&
                            strstr(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName, "paint") != nullptr)
                               ? 1.0f
```

### `Draw`: per-material `uGlass`

`Source/3D/models3d_draw.cpp` lines 5429–5429:

```cpp
            gl.glUniform1f(uGlass, carGlass ? 1.0f : 0.0f);
```

---

## 4. Who feeds it — `Source/3D/frame3d.cpp`

### `ReadCarLook` — the car's four colours from its recoloured sprite

`Source/3D/frame3d.cpp` lines 3155–3183:

```cpp
void ReadCarLook(const STexture* pTexture, float colours[4][3])
{
    for (int i = 0; i < 4; i++)
    {
        colours[i][0] = colours[i][1] = colours[i][2] = 0.7f;
    }
    colours[3][0] = 0.75f;
    colours[3][1] = 0.10f;
    colours[3][2] = 0.08f;
    SpriteBox box;
    if (!pTexture || !SpriteBounds(pTexture, &box))
    {
        return;
    }
    static const float kBody[4] = {0.20f, 0.28f, 0.80f, 0.72f};
    static const float kAll[4] = {0.05f, 0.05f, 0.95f, 0.95f};
    static const float kRear[4] = {0.08f, 0.70f, 0.92f, 0.98f};
    // The body paint comes from the pixel analyzer's chromaticity cluster (the paint without the sprite's baked
    // reflections); the old dominant-colour sample is the fallback when the sprite cannot be read.
    if (!PortModels3DDraw::CarPaintSample(pTexture, colours[0]))
    {
        SampleSpriteColour(pTexture, box, kBody, kDominant, colours[0]);
    }
    // The dark parts are the darkest readable colour, the bright ones the brightest: the lamps of a dark car still
    // read as lights. The tail lamps come from the sprite's rear band, the reddest pixel there.
    SampleSpriteColour(pTexture, box, kAll, kDarkest, colours[1]);
    SampleSpriteColour(pTexture, box, kAll, kBrightest, colours[2]);
    SampleSpriteColour(pTexture, box, kRear, kReddest, colours[3]);
}
```

### `ReadCarPlan` — the car's footprint in cells from the game's car table

`Source/3D/frame3d.cpp` lines 4559–4569:

```cpp
void ReadCarPlan(const Car* pCar, float* pWidth, float* pLength)
{
    *pWidth = 0.0f;
    *pLength = 0.0f;
    if (const car_info* pCarInfo =
            gGtx_0x106C ? gGtx_0x106C->get_car_info_4BF1F0(static_cast<u8>(pCar->mCarInfoIdx)) : nullptr)
    {
        *pWidth = static_cast<float>(pCarInfo->w) / 64.0f;
        *pLength = static_cast<float>(pCarInfo->h) / 64.0f;
    }
}
```

### Live car → `AddCar(..., colours, pSpriteTexture, ...)`, plan footprint and doors

`Source/3D/frame3d.cpp` lines 4919–4985:

```cpp
    if (Car* pCar = p->AsCar())
    {
        const int model = PortModels3D::FindCar(pCar->mCarInfoIdx);
        if (model >= 0)
        {
            float colours[4][3];
            ReadCarLook(pSpriteTexture, colours);
            // The car's own damage, the number the top-down view picks its sprite with: 0 clean, 32001 a wreck.
            // Read, never written — the model shows what the game's car has taken, the game keeps its own state.
            float damage = static_cast<float>(pCar->mDamage) / 16000.0f;
            damage = damage < 0.0f ? 0.0f : (damage > 1.0f ? 1.0f : damage);
            // The footprint of the car sprite, in cells, from the game's own car table: the renderer projects the
            // sprite onto the model from this and the sprite texture's own bounds, so no sprite layout is stored in
            // the model file.
            float planWidth = 0.0f, planLength = 0.0f;
            ReadCarPlan(pCar, &planWidth, &planLength);
            float doors[4];
            ReadCarDoors(pCar, doors);
            // The roof turret's own turn: the game keeps the angle on the attached cannon sprite (the tank's cannon,
            // the fire truck's water cannon, the gun jeep's machine gun), relative to the car's own facing — the
            // same number the top-down view draws the attached sprite at (Sprite rotation + mOffsetRot).
            float turret = 0.0f;
            if (pCar->IsTank() || pCar->IsFireTruck() || pCar->IsGunJeep())
            {
                for (AttachedSprite* a = pCar->mAttachments.mP18; a; a = a->mpNext)
                {
                    Object* pAttached = a->mpSprite ? a->mpSprite->AsObject2C() : nullptr;
                    if (!pAttached || !pAttached->mDefinition)
                    {
                        continue;
                    }
                    const s32 attachedModel = pAttached->mDefinition->mObjectIdx;
                    if (attachedModel == objects::water_cannon_114 || attachedModel == objects::tank_cannon_148 ||
                        attachedModel == 248)
                    {
                        turret = ToF(a->mOffsetRot.rValue) * kAng16ToRadians;
                        break;
                    }
                }
            }
            // The car's own lit lamps, from the same delta bits the game draws its sprite with: headlights
            // (FrontRightHeadlight_6 / FrontLeftHeadlight_23) and brake lights (BackRightBrakeLight_5 /
            // BackLeftBrakeLight_22). Damage clears the bit the lamp is on, so a smashed lamp stays dark.
            const unsigned int lampBits = pCar->mDamagedAreas.GetRaw();
            const float lampFront = (lampBits & ((1u << 6) | (1u << 23))) != 0u ? 1.0f : 0.0f;
            const float lampRear = (lampBits & ((1u << 5) | (1u << 22))) != 0u ? 1.0f : 0.0f;
            // A wreck: the game's own `IsMaxDamage()` (mDamage at 32001) — the burnt-out body sits on its springs.
            const float wreck = pCar->IsMaxDamage() ? 1.0f : 0.0f;
            if (getenv("REG2_3D_CARDBG") && (pCar->mDamagedAreas.GetRaw() != 0u || pCar->mDamage > 0))
            {
                // What the model is given for one car: the damage number and the corner flags, so a car that was
                // hit in the game can be checked against the dent it shows.
                static unsigned sLastLog[16];
                static int sCarDbgCount;
                const unsigned slot = pCar->mCarInfoIdx & 15u;
                if ((sCarDbgCount++ % 240) == 0 || sLastLog[slot] != (pCar->mDamagedAreas.GetRaw() ^
                                                                     (static_cast<unsigned>(pCar->mDamage) << 8)))
                {
                    sLastLog[slot] = pCar->mDamagedAreas.GetRaw() ^ (static_cast<unsigned>(pCar->mDamage) << 8);
                    LogLine("[cardbg] car %d damage %d bits 0x%08x dent %.2f\n", static_cast<int>(pCar->mCarInfoIdx),
                            static_cast<int>(pCar->mDamage), pCar->mDamagedAreas.GetRaw(), damage);
                }
            }
            PortModels3DDraw::AddCar(model, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p), kCarScale,
                                     ToF(p->mRotation.rValue) * kAng16ToRadians, colours, pSpriteTexture, damage,
                                     pCar->mDamagedAreas.GetRaw(), planWidth, planLength, doors,
                                     pCar->AreEmergencyLightsOn(), turret, lampFront, lampRear, wreck);
```

---

## Review notes (what to look at)

Known weak points visible in-game (turn 299 screenshots):

- `PlanUv`'s top branch samples the sprite wherever the model's top face lands, and a model's arch lips / fender domes
  sit exactly over the sprite's wheel pixels: those surfaces get the sprite's tyre/arch colours, not body paint.
- Every vertical nose/tail wall is painted from `uEndTex`: `u` runs across the car's width in sprite columns and `v`
  runs over only the first/last few sprite rows, so a tall cap shows the sprite's end row as vertical stripes
  (a "curtain"); the top-down art has no information about a vertical wall.
- The above-band smoothing (`smoothstep(0.10, 0.78, rimUv.w)`, 25-tap average along the strip) makes the upper flank a
  flat panel, and the paint lacquer (`mix(texel.rgb, lacquer, 0.90)` on top faces where the class map says paint)
  flattens the bonnet/roof to 90 % of one averaged colour — the sprite's own shading, stripes and vents on the top
  surfaces are mostly gone.
- Glass (`glassFace`) is the material's tint only — the sprite's plan never goes on glass, so side windows are flat
  dark rectangles.
- `PlanUv`'s end branch outside the end band uses a hard-coded `0.26` of the length as the cap size.
