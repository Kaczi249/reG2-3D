#ifndef REG2_VK_UNIFORMS
in vec2 aCorner;
in vec2 aUv;
#else
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec2 aUv;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec3 uCentre;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec2 uSize;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uAngle;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uShadowPass;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uDamage;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uLampBroken;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uFlat;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uSpriteDepthZ;
#endif
#ifndef REG2_VK_UNIFORMS
// Turn 654: the effect pass flag (1 for the port's own effect quads, 0 for the game's sprite cards; the fragment
// stage reads the same uniform). Vulkan gets it from the SpriteFrame block (sprite_frame.glsl), the GL program
// from models_sprite.frag.glsl's declaration.
uniform float uSpriteSoft;
#endif
#ifndef REG2_VK_UNIFORMS
out vec2 vUv;
out vec3 vWorld;
CAMERA_GLSL
LIGHT_GLSL
#else
layout(location = 0) out vec2 vUv;
layout(location = 1) out vec3 vWorld;
#include "shader/camera.glsl"
#include "shader/light.glsl"
#endif
void main()
{
  float c = cos(uAngle), s = sin(uAngle);
  // The quad's +x is the art's right and +y its top (the UVs carry v=0 at the top row).
  vec2 corner = vec2(aCorner.x * uSize.x, aCorner.y * uSize.y);
  vec3 w;
// A card laid flat lies in the map plane in the depth passes too: a flat picture lifted off the floor (the crane's
// art) has to throw the shadow of its own silhouette onto the ground, not the shadow of an upright card.
  vec2 onGround = vec2(corner.x * c - corner.y * s, -corner.x * s - corner.y * c);
  // A decal on the ground: the game's own Sprite::Draw quad, turned in the map plane by the sprite's angle
  // (x' = x cos + y sin, y' = -x sin - y cos in world xy — the map's y grows south, the art's top is -y).
  // A billboard: the quad faces the camera, so the sprite is readable from wherever the view is. Straight
  // above, the billboard plane IS the ground plane and the art turns in it exactly as the game's own sprite
  // turns (Sprite::Draw / UpdateRotatedBoundingBox, world y down, so the screen-space angle is opposite).
  // From the side the art stays upright: rolling it by the object's ground angle turned a phone booth
  // standing 90 degrees in the map onto its side and its 180 into an upside-down card.
  // Turn 510: seen from straight above the whole picture also comes down to the sprite's own layer (a standing
  // card's centre is half its height over the bottom edge): a card left hovering over the road was drawn larger and
  // shifted out from the screen centre than the ground under it, and its shadow landed away from the car it
  // belonged to. A tiny lift keeps the flat card off the road's own depth.
  // An effect quad's place is its centre: brought down the same way, a blast lay under the road.
  vec2 spun = vec2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);
  float down = clamp(-uFwd.z, 0.0, 1.0);
  float lying = smoothstep(0.80, 0.95, down);
  // Turn 654: an effect quad's angle is a turn in the camera's own plane (uSoftFx/uSpriteSoft pass): the beam cone
  // of a headlight is built with atan2f(up·dir, right·dir) of the beam as the camera sees it, a rain streak with its
  // screen slant, a fireball with its spin. It used to be dropped outside the top-down view (turn = corner), so a
  // beam drawn from behind a car lay along the screen's own x axis instead of along the road. The game's sprite cards
  // keep the old rule: their uAngle is the object's ground yaw and must not roll the card from the side.
  float effect = step(0.5, uSpriteSoft);
  // Lying down, a card follows the map: in the camera's plane its near half sank into the road, and it turned with the
  // camera, as soon as the view change tilted the view.
  // In the eyes of a tilted head a standing card stays upright: its axes are the camera's without the tilt.
  vec3 across = uRight, upright = uUp;
  if (abs(uRight.z) > 1e-3)
  {
    float level = max(length(vec2(uRight.z, uUp.z)), 1e-4);
    across = (uRight * uUp.z - uUp * uRight.z) / level;
    upright = (uRight * uRight.z + uUp * uUp.z) / level;
  }
  vec3 card = mix(across * corner.x + upright * corner.y, vec3(onGround, 0.0), lying);
  vec3 turn = mix(card, uRight * spun.x + uUp * spun.y, effect);
  vec3 centre = uCentre - vec3(0.0, 0.0, (1.0 - effect) * lying * (uSize.y * 0.5 - 0.02));
  if (uShadowPass > 0.5)
  {
    // A depth pass draws the card the colour pass shows: the camera-facing billboard, stood up in the camera's
    // own right/up axes. It used to be an upright card at the sprite's own rotation (the card the top-down view
    // casts), and the shadow then belonged to a picture standing at another angle than the one on screen: turned
    // a quarter of a turn the shadow slid away from the object it was meant to be under (turn 265). A flat card
    // (the crane's art, a decal) still lies on the ground and throws its silhouette straight down; looking straight
    // down, the standing card is the same flat, sprite-angled picture the colour pass shows.
    w = uFlat > 0.5 ? uCentre + vec3(onGround.x, onGround.y, 0.0)
                    : centre + turn;
  }
  else
  {
    w = uFlat > 0.5 ? uCentre + vec3(onGround.x, onGround.y, 0.0)
                    : centre + turn;
  }
  vUv = aUv;
  vWorld = w;
  vec3 dir;
  // The stand-in is a flat cut-out: it only has to be in the depth map, not to shade itself.
  gl_Position = uShadowPass > 1.5 ? ProjectLamp(w) :
                (uShadowPass > 0.5 ? ProjectLight(w) : ProjectWorld(w, dir));
  // Turn 633: the top-down 3D view depth-tests its cards at the game's own sprite layer (uSpriteDepthZ, the top of
  // the layer whose blocks the classic 2D renderer draws before the sprite): a ramp surface under the card then
  // cannot clip it, while higher geometry still covers it. The card keeps its own world position on screen.
  if (uShadowPass < 0.5 && uSpriteDepthZ > 0.0)
  {
    vec3 dirDepth;
    vec4 layerPoint = ProjectWorld(vec3(w.x, w.y, uSpriteDepthZ), dirDepth);
    gl_Position.z = layerPoint.z * (gl_Position.w / layerPoint.w);
  }
  // Below zero (turn 1164): the depth of a place that share of the way nearer to the eye, for a gun's aim dot. It lies on a
  // surface, and its quad sank into a slanting one and into the bodies and cars it was on.
  if (uShadowPass < 0.5 && uSpriteDepthZ < 0.0)
  {
    vec3 dirNearer;
    vec4 nearer = ProjectWorld(mix(w, uEye, -uSpriteDepthZ), dirNearer);
    gl_Position.z = nearer.z * (gl_Position.w / nearer.w);
  }
#ifdef REG2_VK_UNIFORMS
  gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
  // The shadow maps keep GL's Y (world.vert.glsl).
  if (uShadowPass < 0.5) { gl_Position.y = -gl_Position.y; }
#endif
}
