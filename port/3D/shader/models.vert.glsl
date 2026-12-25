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
layout(location = 3) in vec4 aJoints;
layout(location = 4) in vec4 aWeights;
#endif
#ifndef REG2_VK_UNIFORMS
uniform mat4 uBones[48];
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
// Damage on the body: the four corners the game's own damage flags mark, pushed in (front-right, front-left,
// rear-right, rear-left), and the plan size of the model they are measured against.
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
CAMERA_GLSL
LIGHT_GLSL
#else
layout(location = 0) out vec3 vNrm;
layout(location = 1) out vec3 vWorld;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec3 vLocal;
layout(location = 4) out vec3 vLocalNrm;
layout(location = 5) out vec3 vPaintLocal;
#include "shader/camera.glsl"
#include "shader/light.glsl"
#endif
void main()
{
  float c = cos(uAngle), s = sin(uAngle);
  // Skinned: the joints move the vertex in the model's own space before the instance transform.
  vec3 local = aPos;
  vec3 localNrm = aNrm;
  if (uAttach > 0.5)
  {
    // A weapon held in a hand: the whole model rides the hand joint's own matrix (nothing of it is skinned).
    local = (uAttachMatrix * vec4(aPos, 1.0)).xyz;
    localNrm = mat3(uAttachMatrix) * aNrm;
  }
  else if (uSkinned > 0.5)
  {
    vec4 p = vec4(0.0);
    vec3 np = vec3(0.0);
    for (int i = 0; i < 4; i++)
    {
      int joint = int(aJoints[i] + 0.5);
      float w = aWeights[i];
      if (joint >= 0 && w > 0.0)
      {
        p += (uBones[joint] * vec4(aPos, 1.0)) * w;
        np += (mat3(uBones[joint]) * aNrm) * w;
      }
    }
    local = p.xyz;
    localNrm = np;
  }
  // A crushed corner: the block the game flagged is pushed in along the car's own axes, and the displacement
  // depends only on where the vertex stands — the body, the doors, the bumper and the lamps are separate meshes,
  // and pushing along the surface normal moved two surfaces that share a seam in different directions, which
  // tore the corner open and left pieces of bumper hanging in the air (turn 253). A model with no damage gets
  // none of this.
  if (uDent.x + uDent.y + uDent.z + uDent.w > 0.01 && dot(uPlanSize, uPlanSize) > 0.0)
  {
    float hw = uPlanSize.x * 0.5;
    float hl = uPlanSize.y * 0.5;
    float top = uPlanSize.z;
// Above the sill only: the tyres and the arches keep their shape while the wing above them folds in.
    float up = clamp((local.y - top * 0.16) / max(top * 0.55, 1e-4), 0.0, 1.0);
    up = up * up * (3.0 - 2.0 * up);
    vec2 push = vec2(0.0);
    float dent = 0.0;
    for (int c = 0; c < 4; c++)
    {
      float d = c == 0 ? uDent.x : (c == 1 ? uDent.y : (c == 2 ? uDent.z : uDent.w));
      if (d <= 0.001) { continue; }
      // uDent is front-right, front-left, rear-right, rear-left: the sides alternate in x, the ends in z.
      float sx = (c == 0 || c == 2) ? 1.0 : -1.0;
      float sz = c < 2 ? -1.0 : 1.0;
      float fx = clamp(local.x * sx / max(hw, 1e-4), -1.0, 1.0);
      float fz = clamp(local.z * sz / max(hl, 1e-4), -1.0, 1.0);
      float wx = smoothstep(0.30, 1.0, fx);
      float wz = smoothstep(0.25, 1.0, fz);
      float w = wx * wz * up * d;
      dent += w;
      push += vec2(sx * wx, sz * wz) * w;
    }
    dent = min(dent, 1.35);
    local.x -= push.x * hw * 0.62;
    local.z -= push.y * hl * 0.34;
    local.y -= dent * top * 0.14;
// The folded metal buckles: a wave across the crush that follows the body's own axes, so two surfaces at the
// same place still move together.
    float waveArg = local.z * 52.0 + local.x * 31.0;
    float waveH = dent * top * 0.055;
    local.y += sin(waveArg) * waveH;
    local.x += sin(local.z * 44.0) * dent * hw * 0.040;
// Tilt the shading normal with the buckle: without the slope the dented bonnet still reflected the sky like a
// flat mirror across the folds (the metal branch is driven by the vertex normal).
    localNrm = normalize(localNrm + vec3(-cos(waveArg) * 31.0 * waveH, 0.0, -cos(waveArg) * 52.0 * waveH));
  }
// A door panel swings about its hinge: the game keeps each car door's own state (Car_Door::mState and its
// animation frame), the instance carries the open fraction and this turns the panel in the model's own space.
  vPaintLocal = local;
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
  vLocalNrm = localNrm;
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
