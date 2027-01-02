#ifndef REG2_VK_UNIFORMS
in vec3 aPos;
in vec3 aNrm;
in vec2 aUv;
in vec4 aJoints;
in vec4 aWeights;
#else
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in uvec4 aJointBits; // turn 1216: 65535 = none
#define aJoints (mix(vec4(aJointBits), vec4(-1.0), equal(aJointBits, uvec4(65535u))))
layout(location = 4) in vec4 aWeights;
#endif
#ifndef REG2_VK_UNIFORMS
// The joints, three rows of each matrix (the fourth is always 0 0 0 1): 64 joints take the 192 vec4 that 48 whole
// matrices took, so a hand has all three phalanges of every finger and the 256 vec4 of a GLES vertex stage still hold.
uniform vec4 uBones[192];
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uSkinned;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uAttach;
#endif
#ifndef REG2_VK_UNIFORMS
uniform mat4 uAttachMatrix;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec3 uOffset;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uScale;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uAngle;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uProne;
#endif
// A car on a ramp leans with it: x is the pitch about the car's own lateral axis (nose up), y the roll about
// its length (right flank up). Applied in the car's own frame, before the facing turn, so the body follows
// the road whichever way it is pointed.
#ifndef REG2_VK_UNIFORMS
uniform vec2 uTilt;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uShadowPass;
#endif
// Depth passes only: a glass pane is pushed in towards the body it sits on, so the pane's own depth never
// reaches the sun/lamp map above the paint under it (the pale bars along the roof rails and the bonnet), while
// a canopy that IS the body's own surface still casts its silhouette.
#ifndef REG2_VK_UNIFORMS
uniform float uShadowPush;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uDamage;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uLampBroken;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uWreck;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uCrack;
#endif
// Damage on the body: how hard each corner the game's own damage flags mark has been hit (bits 2, 3, 1, 0), and the
// plan size of the model.
#ifndef REG2_VK_UNIFORMS
uniform vec4 uDent;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec3 uPlanSize;
#endif
// A door panel swinging open about its hinge (model space); zero on every mesh that is not a door.
#ifndef REG2_VK_UNIFORMS
uniform float uDoorAngle;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec2 uDoorHinge;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uDoorLift;
#endif
// A sliding door's travel along the body in cells (+ towards the rear); zero for every other mesh. With it set,
// uDoorAngle is the bare open fraction and the panel translates instead of turning.
#ifndef REG2_VK_UNIFORMS
uniform float uDoorSlide;
#endif
// A turret (tank cannon, water cannon, machine gun): turned about its own pivot in model space by the game's
// attached-sprite angle; zero on every mesh that is not part of a turret.
#ifndef REG2_VK_UNIFORMS
uniform float uTurretAngle;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec2 uTurretPivot;
#endif
#ifndef REG2_VK_UNIFORMS
out vec3 vNrm;
out vec3 vWorld;
out vec2 vUv;
out vec3 vLocal;
out vec3 vLocalNrm;
// The vertex in the model's space *before* the door rotation: the sprite projection reads this, so a door panel
// carries the same pixels it hides when it is shut while it swings open.
out vec3 vPaintLocal;
// How deep the metal is folded here (0..1) and the tone of its paint (1 = unchanged).
out vec2 vDent;
CAMERA_GLSL
LIGHT_GLSL
#else
layout(location = 0) out vec3 vNrm;
layout(location = 1) out vec3 vWorld;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec3 vLocal;
layout(location = 4) out vec3 vLocalNrm;
layout(location = 5) out vec3 vPaintLocal;
layout(location = 6) out vec2 vDent;
#include "shader/camera.glsl"
#include "shader/light.glsl"
#endif
void main()
{
  float c = cos(uAngle), s = sin(uAngle);
  // Skinned: the joints move the vertex in the model's own space before the instance transform.
  vec3 local = aPos;
  vec3 localNrm = aNrm;
  // (uAttach 2 is a part of a car that turns: below, after the dents.)
  if (uAttach > 0.5 && uAttach < 1.5)
  {
    // A weapon held in a hand: the whole model rides the hand joint's own matrix (nothing of it is skinned).
    local = (uAttachMatrix * vec4(aPos, 1.0)).xyz;
    localNrm = normalize(mat3(uAttachMatrix) * aNrm);
  }
  else if (uSkinned > 0.5)
  {
    vec3 p = vec3(0.0);
    vec3 np = vec3(0.0);
    vec4 joints = aJoints;
    for (int i = 0; i < 4; i++)
    {
      int joint = int(floor(joints[i] + 0.5));
      float w = aWeights[i];
      if (joint >= 0 && w > 0.0)
      {
        vec4 r0 = uBones[joint * 3], r1 = uBones[joint * 3 + 1], r2 = uBones[joint * 3 + 2];
        vec4 at = vec4(aPos, 1.0);
        p += vec3(dot(r0, at), dot(r1, at), dot(r2, at)) * w;
        np += vec3(dot(r0.xyz, aNrm), dot(r1.xyz, aNrm), dot(r2.xyz, aNrm)) * w;
      }
    }
    local = p;
    // The length of a pedestrian's normal is the shade baked into the model (models3d.cpp, COLOR_0): the blend of the
    // joints keeps the direction, the length is the vertex's own.
    localNrm = normalize(np) * length(aNrm);
  }
  // Damage as the car's own sprite draws it (tools/models/carsmith/damage.py): the difference between the whole sprite
  // and the one with the game's damage delta on it, read at every vertex. A car has no skeleton, so the two skinning
  // attributes carry it: aWeights = how deep the metal is folded for the four corners (rear right, rear left, front
  // left, front right: the game's bits 0..3), the low byte of aJoints = the tone of the paint there (128 = unchanged),
  // the high bytes of its first two = depth and tone of the windscreen bit. A model without them has joints of -1.
  // The displacement depends only on the place, never on the normal: two parts that share a seam stay together
  // (turn 253). The sprite's outline does not change with the damage, so the metal goes down and hardly sideways;
  // the wheels get no uDent. `crush` in damage.py is the same sum for the previews: keep the two alike.
  vDent = vec2(0.0, 1.0);
  if (uSkinned < 0.5 && (uAttach < 0.5 || uAttach > 1.5) && aJoints.x >= 0.0 && uPlanSize.z > 0.0 &&
      uDent.x + uDent.y + uDent.z + uDent.w + uCrack > 0.01)
  {
    float top = uPlanSize.z;
    vec4 hit = uDent.wzxy; // uDent: front left, front right, rear left, rear right in the game's bits 2, 3, 1, 0
    vec2 screen = floor(aJoints.xy / 256.0);
    vec4 tone = vec4(aJoints.xy - screen * 256.0, aJoints.zw) / 128.0;
    vec4 dark = mix(vec4(1.0), tone, hit);
    float up = clamp((local.y / top - 0.16) / 0.55, 0.0, 1.0);
    up = up * up * (3.0 - 2.0 * up);
    float dent = min(dot(aWeights, hit) + screen.x / 255.0 * uCrack, 1.0) * up;
    vDent = vec2(dent, dark.x * dark.y * dark.z * dark.w * mix(1.0, screen.y / 128.0, uCrack));
    local.x -= clamp(local.x / 0.12, -1.0, 1.0) * dent * 0.016;
    local.z -= clamp(local.z / 0.20, -1.0, 1.0) * dent * 0.016;
    local.y -= dent * min(top * 0.19, 0.075);
  }
  if (uAttach > 1.5)
  {
    // The steering wheel, about its own column.
    local = (uAttachMatrix * vec4(local, 1.0)).xyz;
    localNrm = mat3(uAttachMatrix) * localNrm;
  }
// A door panel swings about its hinge: the game keeps each car door's own state (Car_Door::mState and its
// animation frame), the instance carries the open fraction and this turns the panel in the model's own space.
  vPaintLocal = local;
  if ((uAttach > 0.5 && uAttach < 1.5) || uSkinned > 0.5) // a body's hair (turn 1204) rides with the head the same way
  {
    vPaintLocal = aPos; // the grain of a held gun is laid on the gun: taken after the hand it slid over it as the hand moved
  }
  if (uDoorSlide != 0.0)
  {
    // A sliding door (the bus, the trains, the vans' side door, the APC's side doors): the panel and its glass
    // travel along the body by the travel the sprite's own frames measured, times the open fraction (uDoorAngle),
    // and lift a centimetre off the flank as they start so they clear the skin they slide over.
    float side = local.x < 0.0 ? -1.0 : 1.0;
    local.z += uDoorSlide * uDoorAngle;
    local.x += side * 0.010 * smoothstep(0.0, 0.25, uDoorAngle);
  }
  else if (uDoorAngle != 0.0 && (uDoorAngle > 0.0005 || uDoorAngle < -0.0005))
  {
    float dc = cos(uDoorAngle), ds = sin(uDoorAngle);
    if (uDoorLift > 1.5)
    {
      // A ramp (the APC's back plate): it folds down about the bottom of the leaf at the tail, turning in the
      // y/z plane — the hinge is (y, z) here.
      vec2 rel = vec2(local.y - uDoorHinge.x, local.z - uDoorHinge.y);
      local.y = uDoorHinge.x + rel.x * dc - rel.y * ds;
      local.z = uDoorHinge.y + rel.x * ds + rel.y * dc;
      localNrm = vec3(localNrm.x, localNrm.y * dc - localNrm.z * ds, localNrm.y * ds + localNrm.z * dc);
    }
    else if (uDoorLift > 0.5)
    {
      // A door that lifts: it turns about the roof line, along the car (the z axis), so its underside comes up
      // towards the sky and the panel stands out of the flank the way the sprite's own opening frames draw it.
      // The hinge is (x, y) here: the outer face of the panel and the top of the door (its glass's own top).
      float side = uDoorHinge.x < 0.0 ? -1.0 : 1.0;
      vec2 rel = vec2(local.x - uDoorHinge.x, local.y - uDoorHinge.y);
      local.x = uDoorHinge.x + rel.x * dc - side * rel.y * ds;
      local.y = uDoorHinge.y + rel.y * dc + side * rel.x * ds;
      localNrm = vec3(localNrm.x * dc - side * localNrm.y * ds, localNrm.y * dc + side * localNrm.x * ds,
                      localNrm.z);
    }
    else if (uDoorLift < 0.0)
    {
      // A folding door (the Karma Bus): the half on the hinge turns out, the other half turns back from the fold,
      // -uDoorLift cells from the hinge, so the open leaf stands out of the flank folded in two.
      vec2 rel = vec2(local.x, local.z) - uDoorHinge;
      float along = uDoorAngle * uDoorHinge.x < 0.0 ? -1.0 : 1.0;
      vec2 fold = vec2(0.0, 0.0);
      vec2 turn = vec2(dc, ds);
      if (rel.y * along > -uDoorLift)
      {
        fold = vec2(0.0, -uDoorLift * along);
        turn.y = -ds;
      }
      rel -= fold;
      local.x = uDoorHinge.x + fold.y * ds + rel.x * turn.x + rel.y * turn.y;
      local.z = uDoorHinge.y + fold.y * dc - rel.x * turn.y + rel.y * turn.x;
      localNrm = vec3(localNrm.x * turn.x + localNrm.z * turn.y, localNrm.y, -localNrm.x * turn.y + localNrm.z * turn.x);
    }
    else
    {
      vec2 rel = vec2(local.x, local.z) - uDoorHinge;
      local.x = uDoorHinge.x + rel.x * dc + rel.y * ds;
      local.z = uDoorHinge.y - rel.x * ds + rel.y * dc;
      localNrm = vec3(localNrm.x * dc + localNrm.z * ds, localNrm.y, -localNrm.x * ds + localNrm.z * dc);
    }
  }
// A turret turns about its pivot: the game's attached-sprite angle is the turret's yaw relative to the hull in
// the sprite's own sense. The model's local z runs the other way through the glTF-to-level turn below, so the
// rotation is by the negative angle — with the positive one the mesh and the gun's shots (which use the game's
// angle) turned in opposite directions: the turret swung left while the shells flew at the crosshair to the right.
  if (uTurretAngle > 0.0005 || uTurretAngle < -0.0005)
  {
    float tc = cos(uTurretAngle), ts = sin(uTurretAngle);
    vec2 rel = vec2(local.x, local.z) - uTurretPivot;
    local.x = uTurretPivot.x + rel.x * tc - rel.y * ts;
    local.z = uTurretPivot.y + rel.x * ts + rel.y * tc;
    localNrm = vec3(localNrm.x * tc - localNrm.z * ts, localNrm.y, localNrm.x * ts + localNrm.z * tc);
  }
  // glTF is Y up and the level is Z up, so the file turns a quarter turn about X on the way in.
  // A body that has gone down tips over about its feet: uProne is the angle (0 standing, a quarter turn lying,
  // positive face down and negative on the back), so the collapse is an animation instead of a cut from one pose
  // to the other. The lift is the model's own thickness — the deepest of the three rigs reaches z -0.0535 in the
  // rest pose, so 0.052 puts the back on the pavement; the old constant 0.13 (the torso's width, not its
  // thickness) left every body lying in the air.
  vec3 base = vec3(local.x, -local.z, local.y);
  vec3 baseNrm = vec3(localNrm.x, -localNrm.z, localNrm.y);
  if (uTilt.x != 0.0 || uTilt.y != 0.0)
  {
    float ct = cos(uTilt.x), st = sin(uTilt.x);
    float cr = cos(uTilt.y), sr = sin(uTilt.y);
    base.yz = vec2(base.y * ct - base.z * st, base.y * st + base.z * ct);
    baseNrm.yz = vec2(baseNrm.y * ct - baseNrm.z * st, baseNrm.y * st + baseNrm.z * ct);
    base.xz = vec2(base.x * cr + base.z * sr, -base.x * sr + base.z * cr);
    baseNrm.xz = vec2(baseNrm.x * cr + baseNrm.z * sr, -baseNrm.x * sr + baseNrm.z * cr);
  }
// A wreck has burnt out and dropped on its suspension: the body is flattened towards the road instead of
// standing on its wheels as tall as a running car.
  base.z *= 1.0 - 0.17 * uWreck;
  // Negative uProne (a body on its back, Instance::mProneDir) used to fail the > guard and skip the whole turn: a
  // body that lay on its back stood upright with its arms sprawled. The lift puts the body on the pavement through
  // the whole collapse: going down on its face it rolls over the toes, which stay at ground level the whole way;
  // falling onto its back it rolls off the heels, and the back (0.052 behind the body's centre, 0.24 up) only
  // meets the road when the body is nearly flat. The old 0.052 * |sin| held an on-the-back body 3 cm in the air
  // for the whole fall.
  if (uProne > 0.001 || uProne < -0.001)
  {
    float cs = cos(uProne), sn = sin(uProne);
    float lift;
    if (uProne > 0.0)
    {
      lift = max(0.0, 0.052 * sn - 0.004 * cs);
    }
    else
    {
      float sa = -sn, ca = cs;
      lift = max(0.0, max(0.020 * sa - 0.004 * ca, 0.052 * sa - 0.240 * ca));
    }
    base = vec3(base.x, base.y * cs + base.z * sn, -base.y * sn + base.z * cs + lift);
    baseNrm = vec3(baseNrm.x, baseNrm.y * cs + baseNrm.z * sn, -baseNrm.y * sn + baseNrm.z * cs);
  }
  vec3 src = base * uScale;
  vec3 w = vec3(src.x * c + src.y * s, -src.x * s + src.y * c, src.z) + uOffset;
  vec3 srcNrm = baseNrm;
  vec3 nrm = normalize(vec3(srcNrm.x * c + srcNrm.y * s, -srcNrm.x * s + srcNrm.y * c, srcNrm.z));
  vNrm = nrm;
  vWorld = w;
  vUv = aUv;
  vLocal = local;
  vLocalNrm = uAttach > 0.5 && uAttach < 1.5 ? aNrm : localNrm;
  vec3 dir;
  if (uShadowPush != 0.0)
  {
    w += nrm * uShadowPush;
  }
// 2 is the lamp's perspective pass, 1 the sun's orthographic one, 0 the view itself.
  gl_Position = uShadowPass > 1.5 ? ProjectLamp(w) :
                (uShadowPass > 0.5 ? ProjectLight(w) : ProjectWorld(w, dir));
#ifdef REG2_VK_UNIFORMS
// The GL clip volume's depth range [-w, w] to Vulkan's [0, w] and the clip-Y convention (docs-3d/VULKAN-3D.md).
  gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
  // The shadow maps keep GL's Y (world.vert.glsl).
  if (uShadowPass < 0.5) { gl_Position.y = -gl_Position.y; }
#endif
}
