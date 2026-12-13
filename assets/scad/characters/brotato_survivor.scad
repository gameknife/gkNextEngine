// ============================================================================
// brotato_survivor.scad - The Brotato3D hero: an N-017 exosuit operator on the
// NextDayz articulated skeleton.
//
// Same contract as nextdayz_survivor.scad (1 unit = 1 m, Z-up, faces -Y, the
// _r bones at -X, weapon frame / IK target / socket bones), so the weapon
// models of brotato_weapons.scad drop straight into the firing hand. The body
// is dressed from the nextdayz_body.scad garment shells; the mission trim is
// ROLECOLOR and takes the selected character colour at runtime.
//
// Runtime contract (Brotato3D FPlayerRigVisual):
//   locomotion  stand_idle, stand_run_f / b / l / r  (one sync group; the body
//               faces the aim, the legs go where the stick points)
//   hold        weapon_ready, weapon_aim  (arms + IK bones; torso / head additive)
//   recoil      recoil_rifle  (additive, retriggered per shot)
//   action      dash  (a single lunging pose, blended in for the dash)
// Locomotion is in-place; the game owns translation.
// ============================================================================

use <../lib/rig_humanoid.scad>
use <nextdayz_body.scad>

$fn = 8;

// --- Skeleton ----------------------------------------------------------------
// Must match the bone_* translations below; the clip generators read it.

SKEL = rh_skeleton([
    ["pelvis_z", 0.94],
    ["hip", [0.105, 0, -0.08]],
    ["thigh", 0.44],
    ["calf", 0.42],
    ["heel", 0.085],
    ["ball", 0.21],
    ["torso_z", 0.02],
    ["shoulder", [0.235, 0, 0.48]],
    ["upperarm", 0.31],
    ["forearm", 0.29]
]);

// --- Weapon hold ---------------------------------------------------------------
// Weapon frame = the weapon model origin; muzzle -Y, top +Z. The rifle stock
// butt sits STOCK behind it. Holds are built from the shoulder pocket so the
// butt stays in the firing-side shoulder whatever the blade and pitch.

POCKET = [-0.14, -0.12, 0.42];
STOCK  = 0.34;

// Right wrist on the grip (inverse of the socket below) and left wrist under
// the handguard, both in weapon space.
GRIP_R = [[0, 0.0837, 0.0547], [-20, 0, 0]];
GRIP_L = [[0.045, -0.20, -0.075], [-160, -30, 0]];

// blade: torso yaw away from the target (right shoulder back), cancelled in
// the weapon frame so the muzzle stays on the body axis. pitch: + = muzzle down.
function nd_shoulder_hold(blade, pitch, pocket = POCKET, inward = 5) =
    let(e = [pitch, 0, blade + inward])
    [pocket - rh_mv(rh_m(e), [0, STOCK, 0]), e];

READY_BLADE = 20;
AIM_BLADE   = 30;
HOLD_READY  = nd_shoulder_hold(READY_BLADE, 14);
HOLD_AIM    = nd_shoulder_hold(AIM_BLADE, 0, [-0.13, -0.12, 0.47]);
HOLD_UP     = nd_shoulder_hold(AIM_BLADE, -38, [-0.13, -0.11, 0.48]);
HOLD_DOWN   = nd_shoulder_hold(AIM_BLADE, 38, [-0.13, -0.14, 0.44]);
// Sprint: rifle across the chest, muzzle up toward the support shoulder.
HOLD_SPRINT = [[0.0, -0.30, 0.30], [-50, 0, 45]];
// Lowered to the firing side, muzzle down (switching, traversal, looting).
HOLD_LOW    = [[-0.24, -0.22, 0.14], [68, 0, -18]];

RIG = [
    ["weapon_bind", HOLD_READY],
    ["grip_r", GRIP_R],
    ["grip_l", GRIP_L],
    ["pole_r", [-0.50, 0.08, 0.12]],
    ["pole_l", [0.45, -0.15, 0.08]]
];

// --- Outfit ------------------------------------------------------------------

ROLECOLOR = [1.00, 0.00, 1.00];

SUIT = [0.055, 0.08, 0.11];
FRAME = [0.22, 0.28, 0.32];
SHELL = [0.66, 0.73, 0.76];
ICE = [0.04, 0.92, 1.00];

module exo(c, p, size, bevel = 0.012)
{
    if (c == ICE) gk_material(c, emission=1.2) translate(p) rf_box(size, bevel);
    else color(c) translate(p) rf_box(size, bevel);
}

module part_pelvis()
{
    color(SUIT) ndb_shell_seat();
    color(FRAME) ndb_seat_band(0.055, 0.115, 0.015);
    exo(SHELL, [0,-0.13,0.08], [0.115,0.038,0.065]);
    for (x = [-0.17,0.17]) exo(ROLECOLOR, [x,0,0.04], [0.075,0.17,0.135]);
}

module part_torso()
{
    color(SUIT) ndb_shell_coat();
    exo(ROLECOLOR, [0,-0.105,0.345], [0.36,0.136,0.245], 0.032);
    exo(SHELL, [0,-0.15,0.38], [0.24,0.065,0.118]);
    exo(ICE, [0,-0.19,0.38], [0.14,0.016,0.032], 0.004);
    exo(FRAME, [0,0,0.49], [0.355,0.3,0.065]);
    exo(SUIT, [0,0.19,0.286], [0.38,0.205,0.48], 0.03);
    exo(ROLECOLOR, [0,0.282,0.305], [0.23,0.09,0.42]);
    for (z = [0.23,0.31,0.39])
        exo(ICE,[0,0.333,z],[0.15,0.018,0.033],0.004);
    for (side = [-1,1])
    {
        exo(FRAME,[side*0.185,0.135,0.29],[0.06,0.14,0.47]);
        exo(SHELL,[side*0.174,0.24,0.32],[0.098,0.15,0.4],0.028);
        exo(ICE,[side*0.174,0.24,0.525],[0.075,0.09,0.02],0.005);
    }
}

module part_head()
{
    exo(SHELL,[0,0,0.144],[0.266,0.29,0.285],0.055);
    exo(SUIT,[0,-0.092,0.151],[0.272,0.167,0.15],0.034);
    exo(ICE,[0,-0.168,0.171],[0.202,0.027,0.061],0.009);
    exo(FRAME,[0,-0.132,0.065],[0.126,0.099,0.088]);
    exo(ROLECOLOR,[0,0,0.27],[0.087,0.243,0.049]);
    for (x = [-0.14,0.14]) exo(ROLECOLOR,[x,0,0.136],[0.04,0.12,0.13]);
}

module part_upperarm()
{
    color(SUIT) ndb_shell_sleeve(false);
    exo(ROLECOLOR,[0,0,-0.04],[0.227,0.24,0.202],0.038);
    exo(SHELL,[0,0,-0.089],[0.232,0.245,0.041]);
    exo(FRAME,[0,0.072,-0.196],[0.09,0.063,0.24]);
}
module part_forearm()
{
    color(SUIT) ndb_shell_sleeve(true);
    exo(FRAME,[0,0,-0.15],[0.165,0.17,0.24],0.026);
    exo(ROLECOLOR,[0,0,-0.214],[0.178,0.182,0.107]);
}
module part_hand() { exo(SUIT,[0,0,-0.055],[0.104,0.115,0.147],0.022); }
module part_thigh()
{
    color(SUIT) ndb_shell_leg(false);
    exo(FRAME,[0.086,0,-0.19],[0.056,0.107,0.4]);
    exo(SHELL,[0.097,0,-0.18],[0.065,0.18,0.178]);
}
module part_calf()
{
    color(SUIT) ndb_shell_leg(true);
    exo(ROLECOLOR,[0,-0.065,-0.04],[0.174,0.121,0.166],0.025);
    exo(FRAME,[0.074,0,-0.18],[0.05,0.095,0.365]);
    exo(SHELL,[0,-0.06,-0.23],[0.124,0.076,0.204]);
}
module part_foot()
{
    color(FRAME) ndb_boot_upper();
    color(SUIT) ndb_boot_sole();
}

// --- Bones -------------------------------------------------------------------

module bone_weapon_socket()
{
    // Empty on purpose: the runtime weapon hangs here. Local -Y is the muzzle.
}

module bone_ik_hand_r() {}
module bone_ik_hand_l() {}

module bone_ik_weapon()
{
    translate(GRIP_R[0]) rotate(GRIP_R[1]) bone_ik_hand_r();
    translate(GRIP_L[0]) rotate(GRIP_L[1]) bone_ik_hand_l();
}

module bone_hand_l() { part_hand(); }
module bone_hand_r()
{
    mirror([1, 0, 0]) part_hand();
    translate([0, -0.06, -0.08]) rotate([20, 0, 0]) bone_weapon_socket();
}

module bone_forearm_l()
{
    part_forearm();
    translate([0, 0, -0.29]) bone_hand_l();
}
module bone_forearm_r()
{
    mirror([1, 0, 0]) part_forearm();
    translate([0, 0, -0.29]) bone_hand_r();
}

module bone_upperarm_l()
{
    part_upperarm();
    translate([0, 0, -0.31]) bone_forearm_l();
}
module bone_upperarm_r()
{
    mirror([1, 0, 0]) part_upperarm();
    translate([0, 0, -0.31]) bone_forearm_r();
}

module bone_head() { part_head(); }

module bone_torso()
{
    part_torso();
    translate([0, 0, 0.58]) bone_head();
    translate([ 0.235, 0, 0.48]) bone_upperarm_l();
    translate([-0.235, 0, 0.48]) bone_upperarm_r();
    translate(HOLD_READY[0]) rotate(HOLD_READY[1]) bone_ik_weapon();
}

module bone_foot_l() { part_foot(); }
module bone_foot_r() { mirror([1, 0, 0]) part_foot(); }

module bone_calf_l()
{
    part_calf();
    translate([0, 0, -0.42]) bone_foot_l();
}
module bone_calf_r()
{
    mirror([1, 0, 0]) part_calf();
    translate([0, 0, -0.42]) bone_foot_r();
}

module bone_thigh_l()
{
    part_thigh();
    translate([0, 0, -0.44]) bone_calf_l();
}
module bone_thigh_r()
{
    mirror([1, 0, 0]) part_thigh();
    translate([0, 0, -0.44]) bone_calf_r();
}

module bone_pelvis()
{
    part_pelvis();
    translate([0, 0, 0.02]) bone_torso();
    translate([ 0.105, 0, -0.08]) bone_thigh_l();
    translate([-0.105, 0, -0.08]) bone_thigh_r();
}

module bone_root()
{
    translate([0, 0, 0.94]) bone_pelvis();
}

bone_root();

// --- Gaits ---------------------------------------------------------------------
// One gait at the base move speed of the game; the runtime cadence-matches it to
// the real speed (move-speed upgrades) instead of blending through walk / sprint.

GAIT_COMMON = [
    ["keys", 32], ["head_level", 0.85], ["gaze_pitch", -2]
];

GAIT_RUN = rh_gait_params(concat(GAIT_COMMON, [
    ["cycle", 0.62], ["speed", 5.0], ["duty", 0.32], ["stride_bias", 0.12],
    ["step_height", 0.18], ["lift_skew", 0.6], ["swing_tangent", 0.35], ["swing_out", 0.02],
    ["heel_strike", 6], ["heel_until", 0.10], ["toe_off", 58], ["toe_from", 0.45], ["swing_pitch", 36],
    ["width", 0.09], ["pelvis", [0, -0.02, -0.11]], ["bob", 0.034], ["bob_sign", -1], ["sway", 0.012],
    ["hip_pitch", 7], ["hip_yaw", 9], ["hip_roll", 4], ["strafe_turn", 45],
    ["torso_lean", 9], ["torso_bounce", 2], ["torso_counter", 1.3], ["strafe_lean", 6],
    ["arm_base", 10], ["arm_swing", 35], ["arm_out", 8], ["elbow_base", 75], ["elbow_swing", 25]
]));

anim_stand_run_f = rh_gait_clip(SKEL, GAIT_RUN, 0);
anim_stand_run_b = rh_gait_clip(SKEL, GAIT_RUN, 180);
anim_stand_run_l = rh_gait_clip(SKEL, GAIT_RUN, 90);
anim_stand_run_r = rh_gait_clip(SKEL, GAIT_RUN, -90);

// --- Stance --------------------------------------------------------------------

function nd_level_head(pelvisRot, torsoRot, gaze = [-2, 0, 0]) =
    [gaze[0] - (pelvisRot[0] + torsoRot[0]) * 0.85,
     gaze[1] - (pelvisRot[1] + torsoRot[1]) * 0.85,
     gaze[2] - (pelvisRot[2] + torsoRot[2]) * 0.85];

function nd_breath_key(base, phase, depth) =
    let(b = sin(360 * phase),
        pelvisPos = rh_get(base, "pelvis") + [0, 0, -0.006 * b * depth],
        pelvisRot = rh_get(base, "pelvis_rot"),
        torsoRot = rh_get(base, "torso") + [1.2 * b * depth, 0, 0.4 * b * depth])
    concat([["pelvis", pelvisPos], ["pelvis_rot", pelvisRot], ["torso", torsoRot],
            ["head", nd_level_head(pelvisRot, torsoRot)]], base);

function nd_breath_clip(base, cycle, depth) =
    rh_clip_from_poses(concat(rh_lower_bones(), [["bone_torso", "rot"], ["bone_head", "rot"]],
                              [["bone_upperarm_l", "rot"], ["bone_forearm_l", "rot"],
                               ["bone_upperarm_r", "rot"], ["bone_forearm_r", "rot"]]),
                       [for (i = [0 : 8]) cycle * i / 8],
                       [for (i = [0 : 8])
                           let(key = nd_breath_key(base, i / 8, depth))
                           concat(rh_lower_pose(SKEL, key), [rh_get(key, "torso"), rh_get(key, "head")],
                                  rh_get(base, "arms"))],
                       true);

STAND_BASE = [
    ["pelvis", [0, 0.02, -0.06]], ["pelvis_rot", [3, 0, -10]], ["torso", [5, 0, 8]],
    ["foot_l", [0.13, -0.08, 12, 0]], ["foot_r", [-0.15, 0.17, -28, 0]],
    ["arms", [[-8, -6, 0], [-22, 0, 0], [-6, 6, 0], [-18, 0, 0]]]
];

anim_stand_idle = nd_breath_clip(STAND_BASE, 3.2, 1.0);

// --- Weapon holds (upper body) -------------------------------------------------

function nd_hold(weapon, blade, extra = []) =
    concat(extra, [["weapon", weapon], ["torso", [0, 0, -blade]], ["head", [0, 0, blade * 0.9]]]);

anim_weapon_ready = rh_upper_clip(SKEL, RIG, [[0, nd_hold(HOLD_READY, READY_BLADE)]], true);
anim_weapon_aim   = rh_upper_clip(SKEL, RIG, [[0, nd_hold(HOLD_AIM, AIM_BLADE,
                                                   [["head", [6, -8, AIM_BLADE * 0.9]]])]], true);

// Additive kick: starts and ends at identity so it can be retriggered per shot.
anim_recoil_rifle = [
    ["loop", false],
    ["bone_torso", "rot", [[0, [0, 0, 0]], [0.04, [-3.5, 0, -1.2]], [0.11, [-1.0, 0, -0.3]],
                           [0.15, [0.6, 0, 0.2]], [0.2, [0, 0, 0]]]],
    ["bone_head", "rot", [[0, [0, 0, 0]], [0.04, [-2.0, 0, 0]], [0.11, [-0.5, 0, 0]], [0.15, [0.3, 0, 0]],
                          [0.2, [0, 0, 0]]]],
    ["bone_ik_weapon", "pos", [[0, [0, 0, 0]], [0.04, [0, 0.035, 0.008]], [0.11, [0, 0.010, 0.003]],
                               [0.15, [0, -0.004, 0]], [0.2, [0, 0, 0]]]],
    ["bone_ik_weapon", "rot", [[0, [0, 0, 0]], [0.04, [-4.5, 0, 1.0]], [0.11, [-1.2, 0, 0.3]],
                               [0.15, [0.5, 0, 0]], [0.2, [0, 0, 0]]]]
];

// --- Dash ----------------------------------------------------------------------
// A committed lunge: weight thrown forward, rear leg trailing. Held while the
// dash lasts and blended out on the recovery.

HOLD_SQUARE = nd_shoulder_hold(0, 14);

function nd_air_key(pelvis, pelvisRot, torso, footL, footR) =
    [["pelvis", pelvis], ["pelvis_rot", pelvisRot], ["torso", torso],
     ["head", nd_level_head(pelvisRot, torso)], ["foot_l", footL], ["foot_r", footR],
     ["weapon", HOLD_SQUARE]];

anim_dash = rh_body_clip(SKEL, RIG, [
    [0.0, nd_air_key([0, -0.10, -0.26], [30, 0, -6], [16, 0, 6], [0.12, -0.42, 8, 6], [-0.12, 0.46, -14, 62, 0.20])],
    [0.3, nd_air_key([0, -0.10, -0.25], [30, 0, -6], [16, 0, 6], [0.12, -0.42, 8, 6], [-0.12, 0.46, -14, 62, 0.20])]
], true);
