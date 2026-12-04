// ============================================================================
// we_suit.scad — NextWandering 极地重型防寒外骨骼宇航服角色 Rig
//
// ScadRig 契约：1 unit = 1 m，Z-up，bone_root 原点落地，面朝 -Y。
// 骨架 pivot 与基础步态复用 kit_char.scad 的 ch_pivot_*() / ch_clip_*()，
// 并配备供暖生命维持背包、全封闭极地头盔与自发光头灯，适应极寒步行勘路。
// ============================================================================

use <../lib/kit_char.scad>

$fn = 10;

function we_suit_shell()  = [0.46, 0.47, 0.49]; // 极地冷灰白防寒外壳
function we_suit_trim()   = [0.48, 0.22, 0.07]; // 高可视极地救援橙肩带
function we_suit_joint()  = [0.16, 0.18, 0.21]; // 深灰抗寒关节/手套/雪地靴
function we_suit_visor()  = [0.08, 0.15, 0.22]; // 镀膜抗冻面罩

module bone_head()
{
    // 全封闭圆形防寒头盔
    gk_material(we_suit_shell(), roughness = 0.42, metalness = 0.15)
        translate([0, 0, 0.155]) sphere(r = 0.175, $fn = 16);
    // 颈环密封金属圈
    gk_material(we_suit_joint(), roughness = 0.5, metalness = 0.55)
        cylinder(r = 0.138, h = 0.055, $fn = 12);
    // 嵌入式宽幅抗寒面罩框 + 护目玻璃（朝 -Y，避免两球相交锯齿）
    gk_material(we_suit_joint(), roughness = 0.5, metalness = 0.45)
        translate([0, -0.132, 0.16]) cube([0.21, 0.08, 0.13], center = true);
    gk_material(we_suit_visor(), roughness = 0.06, metalness = 0.35)
        translate([0, -0.168, 0.16]) cube([0.18, 0.025, 0.095], center = true);
    // 救援橙顶冠识别条
    gk_material(we_suit_trim(), roughness = 0.5)
        translate([0, 0.01, 0.315]) cube([0.055, 0.21, 0.03], center = true);
    // 紧贴头盔两侧耳甲支架 + 内嵌极地自发光头灯
    gk_material(we_suit_joint(), roughness = 0.5, metalness = 0.5)
    {
        translate([-0.162, -0.02, 0.17]) cube([0.055, 0.10, 0.07], center = true);
        translate([0.162, -0.02, 0.17]) cube([0.055, 0.10, 0.07], center = true);
    }
    gk_material([0.85, 0.95, 1.0], emission = 24.0)
    {
        translate([-0.162, -0.072, 0.17]) cube([0.036, 0.018, 0.042], center = true);
        translate([0.162, -0.072, 0.17]) cube([0.036, 0.018, 0.042], center = true);
    }
}

module part_suit_arm()
{
    // 厚重充气保暖臂段 + 救援橙肩甲 + 深灰手套
    gk_material(we_suit_trim(), roughness = 0.55)
        translate([0.04, 0, -0.04]) cube([0.14, 0.15, 0.12], center = true);
    gk_material(we_suit_shell(), roughness = 0.75)
        translate([0.04, 0, -0.22]) cube([0.12, 0.13, 0.28], center = true);
    gk_material(we_suit_joint(), roughness = 0.85)
    {
        translate([0.04, 0, -0.38]) cube([0.115, 0.125, 0.08], center = true);
        translate([0.04, -0.01, -0.49]) cube([0.10, 0.12, 0.14], center = true);
    }
}

module bone_arm_l() { part_suit_arm(); }
module bone_arm_r() { mirror([1, 0, 0]) part_suit_arm(); }

module part_suit_leg()
{
    // 防寒保暖裤腿 + 护膝 + 重型防滑极地雪地靴（脚尖朝 -Y，底面落地）
    gk_material(we_suit_shell(), roughness = 0.80)
        translate([0, 0, -0.26]) cube([0.165, 0.185, 0.44], center = true);
    gk_material(we_suit_joint(), roughness = 0.72)
    {
        // 护膝
        translate([0, -0.095, -0.36]) cube([0.12, 0.045, 0.11], center = true);
        // 小腿靴筒
        translate([0, 0, -0.60]) cube([0.155, 0.175, 0.26], center = true);
        // 宽厚防滑靴底（靴尖朝 -Y）
        translate([0, -0.045, -0.77]) cube([0.165, 0.28, 0.14], center = true);
    }
}

module bone_leg_l() { part_suit_leg(); }
module bone_leg_r() { mirror([1, 0, 0]) part_suit_leg(); }

module bone_torso()
{
    // 厚重躯干保暖胸甲 + 防寒骨盆护腰
    gk_material(we_suit_shell(), roughness = 0.72)
        translate([0, 0, 0.28]) cube([0.42, 0.28, 0.56], center = true);
    gk_material(we_suit_joint(), roughness = 0.75)
        translate([0, 0, -0.03]) cube([0.38, 0.24, 0.10], center = true);
    // 胸甲与腰部高可视救援橙织带
    gk_material(we_suit_trim(), roughness = 0.55)
    {
        translate([0, 0, 0.47]) cube([0.44, 0.295, 0.10], center = true);
        translate([0, 0, 0.07]) cube([0.43, 0.295, 0.08], center = true);
    }
    // 胸前恒温监控仪 + 冰蓝呼吸状态指示灯
    gk_material(we_suit_joint(), roughness = 0.5, metalness = 0.45)
        translate([0, -0.155, 0.34]) cube([0.18, 0.055, 0.13], center = true);
    gk_material([0.26, 0.85, 1.0], emission = 16.0)
        translate([0, -0.186, 0.35]) cube([0.09, 0.015, 0.035], center = true);

    // 后背重型循环加热供氧背包（朝 +Y）+ 暖橙低温尾灯
    gk_material(we_suit_shell(), roughness = 0.62, metalness = 0.2)
        translate([0, 0.22, 0.30]) cube([0.34, 0.19, 0.46], center = true);
    gk_material(we_suit_joint(), roughness = 0.5, metalness = 0.55)
    {
        translate([-0.10, 0.28, 0.30]) cylinder(r = 0.065, h = 0.38, center = true, $fn = 10);
        translate([0.10, 0.28, 0.30]) cylinder(r = 0.065, h = 0.38, center = true, $fn = 10);
    }
    gk_material([1.0, 0.45, 0.10], emission = 16.0)
        translate([0, 0.325, 0.47]) cube([0.12, 0.02, 0.04], center = true);

    translate(ch_pivot_head())  bone_head();
    translate(ch_pivot_arm_l()) bone_arm_l();
    translate(ch_pivot_arm_r()) bone_arm_r();
}

module bone_root()
{
    translate(ch_pivot_torso()) bone_torso();
    translate(ch_pivot_leg_l()) bone_leg_l();
    translate(ch_pivot_leg_r()) bone_leg_r();
}

bone_root();

// ---- 动画 clips（复用标准步态并补充深雪急行 run） ----
anim_idle = ch_clip_idle();
anim_walk = ch_clip_walk();
anim_sit  = ch_clip_sit();
anim_wave = ch_clip_wave();
anim_run  = [
    ["bone_leg_l", "rot", [[0.0, [42, 0, 0]], [0.25, [-42, 0, 0]], [0.5, [42, 0, 0]]]],
    ["bone_leg_r", "rot", [[0.0, [-42, 0, 0]], [0.25, [42, 0, 0]], [0.5, [-42, 0, 0]]]],
    ["bone_arm_l", "rot", [[0.0, [-36, 0, 0]], [0.25, [36, 0, 0]], [0.5, [-36, 0, 0]]]],
    ["bone_arm_r", "rot", [[0.0, [36, 0, 0]], [0.25, [-36, 0, 0]], [0.5, [36, 0, 0]]]],
    ["bone_torso", "rot", [[0.0, [10, 0, 0]], [0.25, [10, 0, 0]], [0.5, [10, 0, 0]]]],
    ["bone_root",  "pos", [[0.0, [0, 0, 0.0]], [0.125, [0, 0, 0.05]], [0.25, [0, 0, 0.0]], [0.375, [0, 0, 0.05]], [0.5, [0, 0, 0.0]]]]
];
