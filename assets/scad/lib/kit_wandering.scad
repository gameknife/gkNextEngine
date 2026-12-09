// ============================================================================
// kit_wandering.scad — NextWandering 极地重卡与行星发动机科幻资产库
//
// 纯零件库：只含 module/function 定义，无顶层几何。命名空间前缀 "we_"。
// 常量一律零参 function（use 语义不传播顶层赋值），调用方无需重申常量。
// 放置契约：
//   - 落地件底面 z = 0；带朝向件 front = -y；载具车头朝 +x、轮底 z = 0；
//   - 桥梁沿 x 跨越，桥墩向下延伸入河床/雪谷（zMin < 0 为预期）；
//   - 载具及其全部子件标注 collision = "none"，避免与 Jolt WheeledVehicle 自碰撞；
//   - 绞盘锚点件默认 winch = true，供 LevelIndex 与 FWinchSystem 自动检索。
// ============================================================================

use <gk_texgraph.scad>

// ---- 极寒工业调色板（PT 管线下保持明暗层次清晰、积雪明亮通透） ----
function we_SNOW()      = [0.54, 0.59, 0.66];   // 风蚀积雪
function we_SNOWD()     = [0.36, 0.42, 0.50];   // 阴影背风雪
function we_ICE()       = [0.16, 0.22, 0.28];   // 冻结黑冰
function we_CONC()      = [0.30, 0.33, 0.36];   // 极寒挂霜混凝土
function we_CONCD()     = [0.19, 0.22, 0.26];   // 深污混凝土基座
function we_STEEL()     = [0.22, 0.25, 0.29];   // 行星发动机装甲钢
function we_STEELD()    = [0.13, 0.15, 0.18];   // 深钢结构桁架
function we_ARMOR()     = [0.33, 0.30, 0.25];   // CN171-11 极地土黄灰装甲漆
function we_ARMORD()    = [0.20, 0.19, 0.17];   // 运载车底盘护甲
function we_TANKER()    = [0.46, 0.21, 0.08];   // 极地高可视救援橙
function we_TANKERW()   = [0.46, 0.48, 0.50];   // 极地白条纹
function we_RUBBER()    = [0.06, 0.065, 0.075]; // 越野雪地胎橡胶
function we_GLASS()     = [0.05, 0.08, 0.11];   // 防冻装甲玻璃
function we_HAZARD()    = [0.50, 0.36, 0.06];   // 警示黄/绞盘挂钩
function we_DARK()      = [0.04, 0.045, 0.055]; // 深阴影/洞口
function we_ROCK()      = [0.21, 0.24, 0.28];   // 冰封岩石

// 自发光色（配合 gk_material emission 标度 *50 与线性 HDR Bloom）
function we_PLUME_OUT() = [0.32, 0.72, 1.00];   // 等离子外焰
function we_PLUME_IN()  = [0.82, 0.95, 1.00];   // 等离子炽白核心
function we_FLINT_GLW() = [0.26, 0.84, 1.00];   // 火石反应堆蓝光
function we_LAMP_COLD() = [0.85, 0.94, 1.00];   // 极地冷白探照灯
function we_LAMP_WARM() = [1.00, 0.52, 0.14];   // 工业暖橙警示灯
function we_LAMP_RED()  = [1.00, 0.16, 0.10];   // 尾灯 / 空间站导航红灯

// ---- 确定性伪随机（含平方项避免连续 seed 线性伪影） ----
function we_sq(x) = (x * x + x * 641 + 53) % 65521;
function we_rnd(s, m) = we_sq(we_sq(((s % 65521) + 65521) % 65521) + 19) % m;
function we_rndf(s) = we_rnd(s, 1000) / 999;
function we_rndr(s, a, b) = a + (b - a) * we_rndf(s);

// ---- 专属过程纹理（木星风暴气带） ----
function we_tex_jupiter() =
    let(
        swirl = tx_warp(tx_stripes(0, 7), tx_fbm(3, 5, 3, 301), tx_fbm(2, 4, 3, 303), 0.16),
        fine = tx_warp(tx_stripes(0, 15), tx_fbm(5, 8, 2, 305), 0.5, 0.08),
        bandMix = tx_add(tx_mul(swirl, 0.68), tx_mul(fine, 0.32)),
        cream = tx_palette(0, [0.68, 0.54, 0.38]),
        ochre = tx_palette(1, [0.46, 0.28, 0.16]),
        rust = tx_palette(2, [0.58, 0.31, 0.18]),
        c1 = tx_mix(ochre, cream, tx_smoothstep(bandMix, 0.25, 0.72)),
        c2 = tx_mix(c1, rust, tx_mul(tx_band(bandMix, 0.42, 0.14), 0.55))
    )
    tx_surface(c2, height = bandMix, rough = 0.9, metal = 0.0, tilt = 3, blur = 2);

// ---- 材质包装 ----
module we_m_snow(c = we_SNOW(), s = 4.0)
{
    gk_material(c, roughness = 0.94, metalness = 0.0)
        gk_texture("snow", scale = s, relief = 0.6) children();
}

module we_m_frost(c = we_CONC(), s = 3.2)
{
    gk_material(c, roughness = 0.92, metalness = 0.05)
        gk_texture("frost", scale = s, relief = 0.55) children();
}

module we_m_ice(c = we_ICE(), s = 3.8)
{
    gk_material(c, roughness = 0.26, metalness = 0.05)
        gk_texture("ice", scale = s, relief = 0.45) children();
}

module we_m_steel(c = we_STEEL(), s = 4.0)
{
    gk_material(c, roughness = 0.58, metalness = 0.52)
        gk_texture("frost", scale = s, relief = 0.4) children();
}

module we_m_armor(c = we_ARMOR(), s = 2.6)
{
    gk_material(c, roughness = 0.62, metalness = 0.25)
        gk_texture("frost", scale = s, relief = 0.35) children();
}

module we_m_rubber()
{
    gk_material(we_RUBBER(), roughness = 0.92, metalness = 0.0) children();
}

module we_m_glass()
{
    gk_material(we_GLASS(), roughness = 0.05, metalness = 0.15) children();
}

module we_m_paint(c = we_HAZARD())
{
    gk_material(c, roughness = 0.48, metalness = 0.12) children();
}

module we_m_emit(c, e = 16.0)
{
    gk_material(c, emission = e) children();
}

// ---- 电影级 PBR 印花（kit 专用节点图；色板是绝对颜色，外层材质用白色） ----
// 漆是电介质、露出来的钢是金属：金属度 / 粗糙度按像素由印花给出（乘在外层 gk_material 上），
// 同一块面里就有哑光漆、磨亮的缝边、剥落的钢和霜，高光不再是一整块均匀的塑料光。

// 装甲漆面板：错缝面板的缝下凹发暗、缝边磕碰剥落露钢、竖向污渍流痕、风霜斑块。
//   palette：0 漆，1 露钢，2 污渍，3 霜
function we_tex_plate(rows = 3, cols = 2, chip = 0.05, frost = 0.16, seed = 0) =
    let(
        e = tx_course(rows, cols, 0.5, seed + 1, "edge"),
        seam = tx_step(tx_invert(e), 0.976),
        panel = tx_course(rows, cols, 0.5, seed + 1, "rand"),
        near = tx_invert(tx_min(tx_mul(e, 5), 1)),
        wear = tx_add(tx_mul(tx_fbm(6, 6, 4, seed + 3), 0.55), tx_mul(tx_fbm(24, 24, 2, seed + 5), 0.25), tx_mul(near, 0.35)),
        chipM = tx_top(wear, chip),
        streak = tx_smoothstep(tx_fbm(20, 2, 3, seed + 7), 0.52, 0.82),
        frostF = tx_warp(tx_fbm(4, 4, 4, seed + 9), tx_fbm(3, 3, 2, seed + 11), tx_fbm(3, 3, 2, seed + 13), 0.12),
        frostM = tx_top(frostF, frost),
        mottle = tx_fbm(8, 8, 2, seed + 15),
        paint = tx_mul(tx_palette(0, [0.34, 0.33, 0.30]), tx_add(0.9, tx_mul(panel, 0.14)), tx_add(0.94, tx_mul(mottle, 0.08))),
        grimy = tx_mix(paint, tx_palette(2, [0.09, 0.085, 0.08]), tx_mul(streak, 0.4))
    )
    tx_surface(tx_select(seam, tx_mul(grimy, 0.42),
               tx_select(chipM, tx_mul(tx_palette(1, [0.46, 0.46, 0.47]), tx_add(0.85, tx_mul(mottle, 0.2))),
               tx_select(frostM, tx_mix(grimy, tx_mul(tx_palette(3, [0.80, 0.84, 0.90]), tx_add(0.92, tx_mul(mottle, 0.1))), tx_add(0.5, tx_mul(mottle, 0.35))), grimy))),
               height = tx_select(seam, 0.0, tx_select(chipM, 0.42, tx_select(frostM, tx_add(0.8, tx_mul(mottle, 0.15)),
                                                                                 tx_add(0.66, tx_mul(mottle, 0.05))))),
               rough = tx_select(seam, 1, tx_select(chipM, 0.42, tx_select(frostM, 1, tx_add(0.74, tx_mul(streak, 0.22))))),
               metal = tx_select(chipM, 1, 0), tilt = 12, blur = 1);

// 空间站蒙皮：规则面板（不错缝），每块板各自的明度与粗糙度，少量裸铝板（金属）、深色复合材料板，板内细分隔缝。
//   掠射的太阳在一面环壁上碎成深浅不一的板块高光，而不是一整片均匀的灰。palette：0 白漆，1 深色复合材料，2 裸铝
function we_tex_skin(rows = 4, cols = 4, seed = 0) =
    let(
        e = tx_course(rows, cols, 0, seed + 1, "edge"),
        seam = tx_step(tx_invert(e), 0.972),
        panel = tx_course(rows, cols, 0, seed + 1, "rand"),
        pick = tx_fract(tx_mul(panel, 7.31)),
        sub = tx_course(rows * 3, cols * 2, 0, seed + 2, "edge"),
        line = tx_step(tx_invert(sub), 0.982),
        dark = tx_step(panel, 0.89),
        metalP = tx_mul(tx_step(pick, 0.86), tx_invert(dark)),
        grime = tx_fbm(9, 9, 3, seed + 3),
        grain = tx_fbm(48, 24, 2, seed + 4),
        base = tx_select(dark, tx_palette(1, [0.17, 0.18, 0.20]),
               tx_select(metalP, tx_palette(2, [0.62, 0.63, 0.65]), tx_palette(0, [0.66, 0.68, 0.71]))),
        shade = tx_mul(base, tx_add(0.9, tx_mul(pick, 0.12)), tx_add(0.94, tx_mul(grime, 0.07)))
    )
    tx_surface(tx_select(seam, tx_mul(shade, 0.62), tx_select(line, tx_mul(shade, 0.88), shade)),
               height = tx_select(seam, 0, tx_select(line, 0.5, tx_add(0.7, tx_mul(pick, 0.1), tx_mul(grain, 0.025)))),
               rough = tx_select(seam, 1, tx_select(dark, tx_add(0.88, tx_mul(grain, 0.12)),
                                            tx_select(metalP, tx_add(0.22, tx_mul(grain, 0.12)),
                                                      tx_add(0.50, tx_mul(grime, 0.26))))),
               metal = tx_select(seam, 0, tx_select(metalP, 0.94, 0)), tilt = 7, blur = 1);

// 环形装甲的径向分界由环带几何给出。色板：0 漆面，1 接缝；混合材质另有 2 裸合金、3 陶瓷。
function we_tex_ring_plates(sectors, phase, seed, mixed = false) =
    let(edge = tx_offset(tx_course(1, sectors, 0, seed, "fu"), phase, 0),
        seam = tx_invert(tx_smoothstep(tx_min(edge, tx_invert(edge)), 0.025, 0.05)),
        panel = tx_offset(tx_course(1, sectors, 0, seed, "rand"), phase, 0),
        wear = tx_fbm(15, 20, 3, seed + 1),
        grain = mixed ? tx_fbm(4, 52, 2, seed + 2) : 0,
        alloy = mixed ? tx_step(panel, 0.84) : 0,
        ceramic = mixed ? tx_step(tx_invert(panel), 0.74) : 0,
        paint = tx_palette(0, [0.63, 0.66, 0.70]),
        base = mixed ? tx_select(alloy, tx_palette(2), tx_select(ceramic, tx_palette(3), paint)) : paint,
        shade = tx_mul(base, tx_add(0.81, tx_mul(panel, 0.22), tx_mul(wear, 0.10))),
        rough = mixed ? tx_select(alloy, tx_add(0.28, tx_mul(grain, 0.12)),
                                  tx_select(ceramic, tx_add(0.82, tx_mul(grain, 0.13)), tx_add(0.55, tx_mul(wear, 0.18))))
                      : tx_add(0.63, tx_mul(panel, 0.2)))
    tx_surface(tx_mix(shade, tx_palette(1, [0.12, 0.14, 0.17]), seam),
               height = tx_mix(mixed ? tx_add(0.70, tx_mul(wear, 0.04), tx_mul(grain, 0.02))
                                     : tx_add(0.70, tx_mul(wear, 0.04)), 0.18, seam),
               rough = tx_mix(rough, 0.92, seam), metal = mixed ? tx_mul(0.78, alloy, tx_invert(seam)) : 1,
               tilt = 8, blur = 1);

// 机加工合金的细纹沿 u 方向延伸：在环形压边上顺着圆周走。
function we_tex_brushed() =
    let(grain = tx_fbm(4, 48, 2, 13), tone = tx_fbm(11, 17, 2, 17))
    tx_surface(tx_mul(tx_palette(0), tx_add(0.93, tx_mul(grain, 0.085), tx_mul(tone, 0.04))),
               height = grain, rough = tx_add(0.80, tx_mul(grain, 0.20)), tilt = 2, blur = 1);

// 多层隔热金箔（MLI）：皱褶的金色金属箔，接缝处贴银色胶带。palette：0 金箔，1 胶带
function we_tex_foil(seed = 0) =
    let(cell = tx_cells(9, seed + 1, "edge"),
        cr = tx_add(tx_mul(cell, 0.6), tx_mul(tx_fbm(12, 12, 3, seed + 2), 0.4)),
        crease = tx_step(tx_invert(cell), 0.95),
        tape = tx_step(tx_invert(tx_course(2, 2, 0, seed + 3, "edge")), 0.955))
    tx_surface(tx_select(tape, tx_palette(1, [0.55, 0.56, 0.58]),
                         tx_mul(tx_palette(0, [0.86, 0.64, 0.30]), tx_add(0.76, tx_mul(cr, 0.32)))),
               height = tx_select(tape, 0.9, cr),
               rough = tx_select(tape, 0.79, tx_select(crease, 0.68, tx_sub(0.50, tx_mul(cr, 0.27)))),
               metal = tx_select(tape, 0.12, 0.96), tilt = 17, blur = 1);

// 太阳能电池板：深蓝电池片（光滑）+ 银色栅线与边框。palette：0 电池片，1 栅线
function we_tex_solar(seed = 0) =
    let(e = tx_course(8, 4, 0, seed + 1, "edge"),
        grid = tx_step(tx_invert(e), 0.94),
        cell = tx_course(8, 4, 0, seed + 1, "rand"),
        finger = tx_step(tx_band(tx_stripes(0, 64), 0.5, 0.5), 0.92))
    tx_surface(tx_select(grid, tx_palette(1, [0.55, 0.56, 0.58]),
                         tx_mul(tx_palette(0, [0.036, 0.068, 0.16]), tx_add(0.82, tx_mul(cell, 0.34)), tx_select(finger, 1.5, 1))),
               height = tx_select(grid, 0.7, 0.5), rough = tx_select(grid, 0.32, tx_add(0.08, tx_mul(cell, 0.07))),
               metal = tx_select(grid, 0.76, 0), tilt = 2, blur = 1);

// 炉口高温钢：错缝耐热板，深色氧化钢上的回火色（麦黄 / 紫蓝）斑带、竖向积碳流痕；积碳处粗糙、不再是金属。
//   palette：0 氧化钢，1 麦黄回火色，2 紫蓝回火色
function we_tex_heat(seed = 0) =
    let(e = tx_course(6, 3, 0.5, seed + 1, "edge"),
        seam = tx_step(tx_invert(e), 0.965),
        panel = tx_course(6, 3, 0.5, seed + 1, "rand"),
        t = tx_warp(tx_fbm(3, 6, 4, seed + 2), tx_fbm(2, 2, 2, seed + 3), tx_fbm(2, 2, 2, seed + 4), 0.2),
        soot = tx_smoothstep(tx_fbm(16, 3, 3, seed + 5), 0.5, 0.78),
        temper = tx_mix(tx_palette(1, [0.46, 0.34, 0.20]), tx_palette(2, [0.20, 0.18, 0.30]), tx_smoothstep(t, 0.35, 0.7)),
        steel = tx_mix(tx_palette(0, [0.22, 0.21, 0.21]), temper, tx_mul(tx_smoothstep(t, 0.2, 0.9), 0.65)))
    tx_surface(tx_select(seam, 0.03, tx_mul(steel, tx_add(0.86, tx_mul(panel, 0.2)), tx_sub(1, tx_mul(soot, 0.6)))),
               height = tx_select(seam, 0, tx_add(0.6, tx_mul(panel, 0.2))),
               rough = tx_select(seam, 1, tx_add(0.45, tx_mul(soot, 0.5))),
               metal = tx_select(seam, 0, tx_sub(1, tx_mul(soot, 0.8))), tilt = 10, blur = 1);

// 雪地胎橡胶：细颗粒橡胶，沟里卡着灰白的雪粉（雪粉更粗糙）。palette：0 橡胶，1 雪粉
function we_tex_rubber(seed = 0) =
    let(dust = tx_smoothstep(tx_fbm(10, 10, 3, seed + 1), 0.55, 0.85), grain = tx_fbm(48, 48, 2, seed + 2))
    tx_surface(tx_mix(tx_mul(tx_palette(0, [0.055, 0.058, 0.065]), tx_add(0.9, tx_mul(grain, 0.2))),
                      tx_palette(1, [0.42, 0.45, 0.50]), tx_mul(dust, 0.5)),
               height = tx_add(tx_mul(grain, 0.4), tx_mul(dust, 0.4)), rough = tx_add(0.85, tx_mul(dust, 0.15)), metal = 0,
               tilt = 8, blur = 1);

// 警示斜纹（黄黑 45°），漆面磕碰露钢。palette：0 黄，1 黑，2 露钢
function we_tex_hazard(seed = 0) =
    let(stripe = tx_step(tx_stripes(4, 4), 0.5),
        chip = tx_top(tx_add(tx_mul(tx_fbm(8, 8, 4, seed + 1), 0.7), tx_mul(tx_fbm(28, 28, 2, seed + 2), 0.3)), 0.08))
    tx_surface(tx_select(chip, tx_palette(2, [0.46, 0.46, 0.47]),
                         tx_select(stripe, tx_palette(0, [0.58, 0.40, 0.05]), tx_palette(1, [0.03, 0.03, 0.035]))),
               height = tx_select(chip, 0.4, 0.7), rough = tx_select(chip, 0.42, 0.72), metal = tx_select(chip, 1, 0),
               tilt = 10, blur = 1);

// 巨构立面：每层楼板带与竖向窗间框，窗格是深色光滑玻璃、每格明暗各异，框上有竖向雨痕。
//   盒投影下侧面的 v 沿 +Z，所以楼层永远是水平的。palette：0 墙框，1 玻璃
function we_tex_facade(floors = 3, bays = 4, seed = 0) =
    let(e = tx_course(floors, bays, 0, seed + 1, "edge"),
        win = tx_step(e, 0.18),
        cell = tx_course(floors, bays, 0, seed + 1, "rand"),
        sill = tx_step(tx_invert(e), 0.95),
        grime = tx_smoothstep(tx_fbm(12, 2, 3, seed + 3), 0.5, 0.8),
        wall = tx_mul(tx_palette(0, [0.24, 0.26, 0.29]), tx_sub(1, tx_mul(grime, 0.25))),
        glass = tx_mul(tx_palette(1, [0.06, 0.07, 0.085]), tx_add(0.7, tx_mul(cell, 0.8))))
    tx_surface(tx_select(win, glass, tx_select(sill, tx_mul(wall, 0.6), wall)),
               height = tx_select(win, 0.2, tx_select(sill, 0.5, 0.8)),
               rough = tx_select(win, 0.14, tx_add(0.72, tx_mul(grime, 0.28))),
               metal = tx_select(win, 0, tx_mul(0.4, tx_invert(grime))), tilt = 14, blur = 1);

// ---- PBR 材质包装 ----
function we_STEELBARE() = [0.46, 0.46, 0.47];
module we_m_facade(c = [0.24, 0.26, 0.29], s = 12, floors = 3, bays = 4, seed = 0)
{
    gk_material([1, 1, 1], roughness = 0.9, metalness = 1.0)
        gk_texture(we_tex_facade(floors, bays, seed), palette = [c, [0.06, 0.07, 0.085]], scale = s) children();
}
module we_m_plate(c = we_ARMOR(), s = 2.0, rows = 3, cols = 2, chip = 0.05, frost = 0.16, seed = 0)
{
    gk_material([1, 1, 1], roughness = 0.82, metalness = 1.0)
        gk_texture(we_tex_plate(rows, cols, chip, frost, seed),
                   palette = [c, we_STEELBARE(), [0.085, 0.08, 0.075], [0.68, 0.72, 0.78]], scale = s) children();
}
// 底盘铁件：油污、锈皮与流痕（锈压得很暗，读成脏铁而不是橙色）
module we_m_grime(c = [0.17, 0.17, 0.18], s = 1.6)
{
    gk_material([1, 1, 1], roughness = 0.9, metalness = 1.0)
        gk_texture("rust", palette = [c, [0.15, 0.08, 0.045], [0.055, 0.035, 0.022]], scale = s) children();
}
module we_m_chrome(c = [0.80, 0.81, 0.83]) { gk_material(c, roughness = 0.16, metalness = 1.0) children(); }
module we_m_metal(c = [0.55, 0.56, 0.58], r = 0.38) { gk_material(c, roughness = r, metalness = 1.0) children(); }
module we_m_hose(c = [0.03, 0.03, 0.035]) { gk_material(c, roughness = 0.55, metalness = 0.0) children(); }
module we_m_tire(s = 0.9) { gk_material([1, 1, 1], roughness = 0.95, metalness = 0.0) gk_texture(we_tex_rubber(), scale = s) children(); }
// 驾驶室玻璃：薄片、近乎透明，只留反射；不投影、不进光追场景（C 键驾驶室视角透过它看雪原）
module we_m_cabglass() { gk_material([0.62, 0.70, 0.76, 0.14], roughness = 0.03, shadow = false) children(); }
module we_m_hazard(s = 0.6) { gk_material([1, 1, 1], roughness = 0.9, metalness = 1.0) gk_texture(we_tex_hazard(), scale = s) children(); }
module we_m_skin(c = [0.66, 0.68, 0.71], s = 12, rows = 4, cols = 4, seed = 0, cylinder_radius = 0, polar_caps = false)
{
    gk_material([1, 1, 1], roughness = 0.9, metalness = 1.0)
        gk_texture(we_tex_skin(rows, cols, seed), palette = [c, c * 0.55, [0.62, 0.63, 0.65]], scale = s,
                   cylinder_radius = cylinder_radius, polar_caps = polar_caps) children();
}
module we_m_foil(s = 4, cylinder_radius = 0, polar_caps = false)
{
    gk_material([1, 1, 1], roughness = 1.0, metalness = 1.0)
        gk_texture(we_tex_foil(), scale = s, cylinder_radius = cylinder_radius, polar_caps = polar_caps) children();
}
module we_m_solar(s = 6)
{
    gk_material([1, 1, 1], roughness = 1.0, metalness = 1.0, ior = 1.53)
        gk_texture(we_tex_solar(), scale = s) children();
}
module we_m_heat(s = 30, seed = 0, cylinder_radius = 0)
{
    gk_material([1, 1, 1], roughness = 1.0, metalness = 1.0)
        gk_texture(we_tex_heat(seed), scale = s, cylinder_radius = cylinder_radius, polar_caps = true) children();
}
module we_m_ring_plates(c, joint, radius, repeats, sectors, phase = 0, seed = 0, finish_palette = [])
{
    mixed = len(finish_palette) > 0;
    gk_material([1, 1, 1], roughness = 0.85, metalness = mixed ? 1.0 : 0.4)
        gk_texture(we_tex_ring_plates(sectors, phase, seed, mixed), palette = concat([c, joint], finish_palette),
                   scale = 2 * PI * radius / repeats,
                   cylinder_radius = radius, polar_caps = true) children();
}
module we_m_brushed(c, s = 5, r = 0.26, cylinder_radius = 0)
{
    gk_material([1, 1, 1], roughness = r, metalness = 0.95)
        gk_texture(we_tex_brushed(), palette = [c], scale = s, relief = 0.35,
                   cylinder_radius = cylinder_radius, polar_caps = true) children();
}
// 深色反光玻璃幕墙（不透明：塔楼远看是一块块映着雾光的深色镜面）
module we_m_curtain(c = [0.05, 0.06, 0.075]) { gk_material(c, roughness = 0.1, metalness = 0.0) children(); }

// ---- 几何基元 ----
module we_boxc(s)
{
    cube(s, center = true);
}

module we_slab(s)
{
    translate([0, 0, s[2] * 0.5]) cube(s, center = true);
}

// 两点之间的圆杆（钢缆、斜拉索、管道、桁架斜腹杆）
module we_link(a, b, r = 0.3, fn = 6)
{
    d = b - a;
    L = norm(d);
    if (L > 1e-6)
        translate(a) rotate([0, acos(d[2] / L), atan2(d[1], d[0])]) cylinder(r = r, h = L, $fn = fn);
}

// ============================================================================
// 1. 行星发动机（L2 强制透视巨构）
// ============================================================================

module we_part_plume(scale_k = 1.0, collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            // 喷口底部极亮过热环
            we_m_emit(we_PLUME_IN(), e = 68.0)
                cylinder(r1 = 112, r2 = 88, h = 140, $fn = 16);
            // 中层主等离子柱
            we_m_emit(we_PLUME_OUT(), e = 30.0)
                translate([0, 0, 40]) cylinder(r1 = 104, r2 = 38, h = 3250, $fn = 16);
            // 内芯炽白激波束
            we_m_emit(we_PLUME_IN(), e = 78.0)
                translate([0, 0, 20]) cylinder(r1 = 54, r2 = 15, h = 3450, $fn = 12);
        }
    }
}

module we_mega_engine(scale_k = 1.0, facade = true, collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            // 地下/冰原嵌入防浮空底座裙边 + 第一级锥台
            we_m_frost(we_CONCD(), s = 120.0)
            {
                translate([0, 0, -60]) cylinder(r1 = 560, r2 = 490, h = 75, $fn = 14);
                cylinder(r1 = 490, r2 = 250, h = 230, $fn = 14);
            }
            // 主推进器中上部核心装甲筒
            we_m_steel(we_STEEL(), s = 110.0)
            {
                translate([0, 0, 225]) cylinder(r1 = 245, r2 = 165, h = 455, $fn = 14);
                // 三级承力环梁（随主锥收分）
                translate([0, 0, 210]) cylinder(r1 = 295, r2 = 278, h = 28, $fn = 14);
                translate([0, 0, 415]) cylinder(r1 = 245, r2 = 232, h = 26, $fn = 14);
                translate([0, 0, 610]) cylinder(r1 = 198, r2 = 186, h = 32, $fn = 14);
            }
            // 七根标志性内倾重型承力支臂（位于 [0, -r, z]，rotate([-20,0,0]) 顶端内收）
            we_m_steel(we_STEELD(), s = 110.0)
            {
                for (i = [0 : 6])
                {
                    rotate([0, 0, i * (360 / 7)])
                    {
                        // 主支臂斜梁
                        translate([0, -290, 320]) rotate([-20, 0, 0]) we_boxc([62, 102, 700]);
                        // 支臂外侧脊棱与阶梯加强肋
                        translate([0, -342, 235]) rotate([-20, 0, 0]) we_boxc([34, 48, 420]);
                        // 支臂脚部混凝土承台
                        translate([0, -450, 0]) we_slab([110, 145, 78]);
                    }
                }
            }
            // 支臂间隙间的辅助冷却排气塔（7 座）
            we_m_frost(we_CONC(), s = 16.0)
            {
                for (i = [0 : 6])
                {
                    rotate([0, 0, (i + 0.5) * (360 / 7)])
                        translate([0, -355, 0]) cylinder(r1 = 44, r2 = 30, h = 155, $fn = 8);
                }
            }
            // 顶部导流喷口内壁与发光等离子腔口
            we_m_steel(we_STEELD(), s = 14.0)
                translate([0, 0, 668]) cylinder(r1 = 185, r2 = 164, h = 36, $fn = 14);
            we_m_emit(we_PLUME_OUT(), e = 40.0)
                translate([0, 0, 682]) cylinder(r1 = 148, r2 = 136, h = 32, $fn = 16);

            // 巨构表面微尺度暖橙警示作业灯带（提供冷暖对比与超巨尺度感）
            we_m_emit(we_LAMP_WARM(), e = 22.0)
            {
                for (i = [0 : 6])
                {
                    rotate([0, 0, i * (360 / 7)])
                    {
                        translate([0, -268, 425]) we_boxc([26, 8, 8]);
                        translate([0, -214, 622]) we_boxc([22, 8, 8]);
                        translate([0, -496, 62]) we_boxc([44, 10, 8]);
                    }
                }
            }
        }
    }
    if (facade)
        we_mega_engine_facade(scale_k = scale_k);
    translate([0, 0, 694 * scale_k]) we_part_plume(scale_k = scale_k);
}

// 发动机塔身立面：镜头 t≈23-26 s 贴着巨壁垂直爬升时满屏的竖向装甲肋、横向检修廊与成排舷窗灯。
// 塔身为 14 棱台（z = 225..680，r = 245 -> 165），立面件沿棱面外法线贴附。
function we_tower_r(z) = 245 - (z - 225) * (80 / 455);
function we_tower_a(z) = we_tower_r(z) * cos(180 / 14);

module we_mega_engine_facade(scale_k = 1.0, collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            we_m_steel([0.20, 0.23, 0.27], s = 30.0)
            {
                for (k = [0 : 13])
                {
                    rotate([0, 0, k * (360 / 14) + 360 / 28])
                    {
                        // 棱线竖肋（沿塔身收分倾斜）
                        translate([0, -we_tower_r(452) - 4, 452]) rotate([-10, 0, 0]) we_boxc([9, 10, 460]);
                    }
                    rotate([0, 0, k * (360 / 14)])
                    {
                        // 横向检修廊（每 46 m 一层）
                        for (z = [262 : 46 : 650])
                            translate([0, -we_tower_a(z) - 3.0, z]) we_boxc([2 * we_tower_r(z) * tan(180 / 14) * 0.96, 6, 3.2]);
                        // 立面舱室凸块
                        for (z = [285 : 92 : 640])
                            translate([we_rndr(k * 31 + z, -40, 40), -we_tower_a(z) - 4.5, z + 18]) we_boxc([26, 9, 22]);
                    }
                }
            }
            // 成排舷窗光缝：冷白为主、少量暖橙，越往上越稀
            for (k = [0 : 13])
            {
                rotate([0, 0, k * (360 / 14)])
                {
                    for (z = [272 : 23 : 660], c = [-2 : 2])
                    {
                        seed = k * 977 + z * 7 + c * 31;
                        if (we_rnd(seed, 100) < 62)
                        {
                            w = we_tower_r(z) * tan(180 / 14) * 0.34;
                            if (we_rnd(seed + 5, 100) < 22)
                                we_m_emit(we_LAMP_WARM(), e = 14.0)
                                    translate([c * w, -we_tower_a(z) - 0.9, z]) we_boxc([w * 0.62, 1.2, 1.6]);
                            else
                                we_m_emit([0.78, 0.88, 1.0], e = 9.0)
                                    translate([c * w, -we_tower_a(z) - 0.9, z]) we_boxc([w * 0.62, 1.2, 1.6]);
                        }
                    }
                }
            }
        }
    }
}

module we_mega_engine_far(scale_k = 0.65, collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            we_m_steel(we_STEELD(), s = 26.0)
            {
                translate([0, 0, -60]) cylinder(r1 = 520, r2 = 460, h = 75, $fn = 10);
                cylinder(r1 = 460, r2 = 230, h = 230, $fn = 10);
                translate([0, 0, 225]) cylinder(r1 = 225, r2 = 155, h = 445, $fn = 10);
                for (i = [0 : 6])
                    rotate([0, 0, i * (360 / 7)])
                        translate([0, -280, 315]) rotate([-20, 0, 0]) we_boxc([56, 92, 680]);
            }
            we_m_emit(we_PLUME_OUT(), e = 36.0)
                translate([0, 0, 672]) cylinder(r1 = 144, r2 = 130, h = 30, $fn = 12);
        }
    }
    translate([0, 0, 686 * scale_k]) we_part_plume(scale_k = scale_k);
}

// ============================================================================
// 2. CN171-11 8x8 重型极地运载车（车头 +X，底面 z = 0，全件 collision = "none"）
// ============================================================================

module we_part_wheel(side = 1, collision = "none")
{
    // 局部原点 = 轮心，轮轴沿 SCAD Y（引擎 Z）；半径 0.85 m，胎宽 0.58 m
    gk_flatten()
    {
        // 胎体：旋转截面（胎面略鼓、胎肩圆收、胎侧内收到轮辋），胎面外径 0.80 m
        we_m_tire(0.9)
        {
            rotate([90, 0, 0]) rotate_extrude($fn = 32)
                polygon([[0.47, -0.28], [0.66, -0.29], [0.75, -0.275], [0.79, -0.24], [0.80, -0.16], [0.80, 0.16],
                         [0.79, 0.24], [0.75, 0.275], [0.66, 0.29], [0.47, 0.28]]);
            // 20 组人字形深齿雪地花纹（两侧错开半个节距；齿顶 0.845 m、斜置后齿角约 0.85 m -> zMin ≈ 0.00），近景能读出滚动方向
            for (k = [0 : 19], sy = [-1, 1])
                rotate([0, k * 18 + (sy > 0 ? 9 : 0), 0])
                    translate([0, sy * 0.14, 0.81]) rotate([0, 0, sy * 28]) we_boxc([0.10, 0.27, 0.07]);
            // 胎侧外缘一圈防刺护圈（浮凸胶条）
            translate([0, side * 0.282, 0]) rotate([90, 0, 0]) rotate_extrude($fn = 32)
                polygon([[0.62, -0.012], [0.70, -0.012], [0.70, 0.012], [0.62, 0.012]]);
        }
        // 深盘钢圈：轮辋桶 + 外侧轮盘（橄榄灰漆、磕碰露钢）
        gk_material([1, 1, 1], roughness = 0.75, metalness = 1.0)
            gk_texture("chipped", palette = [[0.25, 0.26, 0.24], we_STEELBARE()], scale = 0.45)
        {
            rotate([90, 0, 0]) cylinder(r = 0.475, h = 0.54, center = true, $fn = 24);
            translate([0, side * 0.24, 0]) rotate([90, 0, 0]) cylinder(r = 0.44, h = 0.04, center = true, $fn = 24);
            // 内侧制动鼓
            translate([0, -side * 0.24, 0]) rotate([90, 0, 0]) cylinder(r = 0.36, h = 0.10, center = true, $fn = 18);
        }
        // 锁圈（beadlock）+ 16 颗锁圈螺栓：亮钢
        we_m_metal([0.50, 0.51, 0.53], r = 0.35)
        {
            translate([0, side * 0.275, 0]) rotate([90, 0, 0]) rotate_extrude($fn = 32)
                polygon([[0.455, -0.022], [0.53, -0.022], [0.53, 0.022], [0.455, 0.022]]);
            for (k = [0 : 15])
                rotate([0, k * 22.5 + 11.25, 0]) translate([0, side * 0.302, 0.495])
                    rotate([90, 0, 0]) cylinder(r = 0.016, h = 0.03, center = true, $fn = 6);
        }
        // 10 颗轮毂螺母（镀铬六角）
        we_m_chrome()
            for (k = [0 : 9])
                rotate([0, k * 36, 0]) translate([0, side * 0.27, 0.27])
                    rotate([90, 0, 0]) cylinder(r = 0.032, h = 0.05, center = true, $fn = 6);
        // 外侧轮边减速器盖帽（警示黄漆，中心油封盖）
        we_m_paint(we_HAZARD())
        {
            translate([0, side * 0.29, 0]) rotate([90, 0, 0]) cylinder(r = 0.22, h = 0.08, center = true, $fn = 16);
            translate([0, side * 0.335, 0]) rotate([90, 0, 0]) cylinder(r = 0.14, h = 0.035, center = true, $fn = 14);
        }
        we_m_chrome()
            translate([0, side * 0.355, 0]) rotate([90, 0, 0]) cylinder(r = 0.05, h = 0.022, center = true, $fn = 10);
    }
}

// 通用重载车轮（矿卡、油罐车共用；比运载车的 we_part_wheel 精简，几十台车同屏也压得住面数）：
//   局部原点 = 轮心，轮轴沿 SCAD Y；r 含花纹块的外径，w 胎宽，side 外侧方向（±1），n 花纹块数。
//   斜置花纹块逐块反向错开成折线；深盘轮辋里是黄色轮边盖与一圈轮毂螺母（同 we_part_wheel 的配色），滚动时看得出来
module we_truck_wheel(r = 0.98, w = 0.72, side = 1, n = 14, fn = 16)
{
    hw = w / 2;
    lh = r * 0.065;
    rt = r - lh;
    rb = r * 0.56;
    we_m_tire(0.9)
    {
        rotate([90, 0, 0]) rotate_extrude($fn = fn)
            polygon([[rb, -hw * 0.94], [rt * 0.84, -hw], [rt * 0.96, -hw * 0.9], [rt, -hw * 0.62],
                     [rt, hw * 0.62], [rt * 0.96, hw * 0.9], [rt * 0.84, hw], [rb, hw * 0.94]]);
        for (k = [0 : n - 1])
            rotate([0, k * 360 / n, 0]) translate([0, 0, rt + lh / 2 - 0.01])
                rotate([0, 0, k % 2 == 0 ? 20 : -20]) we_boxc([r * 0.13, w * 0.86, lh + 0.02]);
    }
    // 深盘轮辋：空心轮辋桶 + 内凹的外侧轮盘、内侧制动鼓（橄榄灰漆、磕碰露钢）
    gk_material([1, 1, 1], roughness = 0.75, metalness = 1.0)
        gk_texture("chipped", palette = [[0.25, 0.26, 0.24], we_STEELBARE()], scale = 0.45)
    {
        rotate([90, 0, 0]) difference()
        {
            cylinder(r = rb + 0.01, h = w * 0.9, center = true, $fn = 14);
            cylinder(r = rb - 0.05, h = w, center = true, $fn = 14);
        }
        for (sd = [1, -1])
            translate([0, side * sd * w * 0.3, 0]) rotate([90, 0, 0]) cylinder(r = rb - 0.04, h = 0.04, center = true, $fn = 14);
    }
    // 轮边减速器盖帽（警示黄漆，两级台阶）+ 中心油封盖；8 颗轮毂螺母落在橄榄灰轮盘上，滚动时一圈亮点在转
    we_m_paint(we_HAZARD())
    {
        translate([0, side * (w * 0.3 + 0.05), 0]) rotate([90, 0, 0]) cylinder(r = rb * 0.4, h = 0.08, center = true, $fn = 12);
        translate([0, side * (w * 0.3 + 0.105), 0]) rotate([90, 0, 0]) cylinder(r = rb * 0.26, h = 0.035, center = true, $fn = 10);
    }
    we_m_chrome()
    {
        translate([0, side * (w * 0.3 + 0.13), 0]) rotate([90, 0, 0]) cylinder(r = rb * 0.09, h = 0.02, center = true, $fn = 8);
        for (k = [0 : 7])
            rotate([0, k * 45 + 22.5, 0]) translate([0, side * (w * 0.3 + 0.035), rb * 0.6]) we_boxc([r * 0.055, 0.04, r * 0.055]);
    }
}

module we_part_flint_core(collision = "none")
{
    // 梯形外扩重型矿斗（装满深黑高能矿石）+ 中央嵌入冰蓝火石核心（兼顾视频运矿巨卡剪影与火石任务）
    gk_flatten()
    {
        // 梯形外扩装甲料斗与斜肋加强筋：深钢漆面，斗沿与肋上磕碰露钢更多
        we_m_plate([0.21, 0.22, 0.23], s = 2.2, rows = 3, cols = 2, chip = 0.07, frost = 0.12, seed = 31)
        {
            translate([-2.05, 0, 1.62]) we_boxc([5.60, 2.75, 0.34]);
            for (sy = [-1, 1])
            {
                translate([-2.05, sy * 1.48, 2.52]) rotate([sy * -16, 0, 0]) we_boxc([5.75, 0.18, 1.78]);
                for (dx = [-4.45, -3.25, -2.05, -0.85, 0.35])
                    translate([dx, sy * 1.56, 2.52]) rotate([sy * -16, 0, 0]) we_boxc([0.22, 0.24, 1.82]);
                // 斗壁腰部横向加强筋（与竖肋相交处不共面：筋更薄、更矮）
                translate([-2.05, sy * 1.48, 2.52]) rotate([sy * -16, 0, 0]) translate([0, sy * 0.13, -0.28])
                    we_boxc([5.62, 0.12, 0.14]);
            }
            translate([-4.85, 0, 2.52]) rotate([0, -14, 0]) we_boxc([0.22, 3.30, 1.72]);
            translate([0.72, 0, 2.52]) we_boxc([0.22, 3.15, 1.72]);
            // 前挡板上沿伸出的防溅护檐（盖住驾驶室后方的龙门架间隙）
            translate([0.80, 0, 3.42]) rotate([0, 18, 0]) we_boxc([0.62, 3.25, 0.08]);
        }
        // 斗沿圆管护边（磨得最亮的一圈）与尾门铰链
        we_m_plate([0.20, 0.21, 0.22], s = 0.8, rows = 1, cols = 4, chip = 0.22, frost = 0.2, seed = 33)
        {
            for (sy = [-1, 1])
                translate([-2.05, sy * 1.735, 3.39]) rotate([0, 90, 0]) cylinder(r = 0.075, h = 5.85, center = true, $fn = 10);
            for (sy = [-1, 1])
                translate([-4.78, sy * 0.95, 1.52]) rotate([90, 0, 0]) cylinder(r = 0.10, h = 0.34, center = true, $fn = 10);
        }
        // 斗沿积雪（风把雪压在护边内侧）
        we_m_snow(we_SNOW(), s = 1.2)
            for (sy = [-1, 1])
                translate([-2.3, sy * 1.70, 3.46]) scale([2.6, 0.14, 0.05]) sphere(r = 1, $fn = 10);
        // 斗壁两侧示廓灯（竖肋之间，参考片车身一排暖橙光点）+ 尾部示廓灯 + 前挡板顶灯
        we_m_emit(we_LAMP_WARM(), e = 16.0)
        {
            for (sy = [-1, 1], dx = [-3.85, -2.65, -1.45, -0.25])
                translate([dx, sy * 1.48, 2.52]) rotate([sy * -16, 0, 0]) translate([0, sy * 0.11, -0.55])
                    we_boxc([0.20, 0.06, 0.10]);
            translate([-4.92, -1.48, 3.32]) we_boxc([0.12, 0.22, 0.16]);
            translate([-4.92, 1.48, 3.32]) we_boxc([0.12, 0.22, 0.16]);
            translate([0.65, 0, 3.54]) cylinder(r = 0.12, h = 0.16, $fn = 8);
        }
    }
    // 矿石装载单独成节点：游戏按货舱状态显隐（空车 / 装了别的货时料斗是空的）
    we_part_ore_load(collision = "none");
}

module we_part_ore_load(collision = "none")
{
    gk_flatten()
    {
        // 堆满斗厢的深黑块状高能重元素矿石：底层料堆 + 一圈棱角分明的大块（低 $fn 球压扁 = 多面体碎块）
        gk_material([0.10, 0.11, 0.13], roughness = 0.78, metalness = 0.0)
            gk_texture("rock", scale = 0.9)
        {
            translate([-2.05, 0, 2.68]) we_boxc([5.25, 2.75, 1.25]);
            translate([-2.05, 0, 3.18]) scale([2.55, 1.30, 0.42]) sphere(r = 1, $fn = 12);
            for (k = [0 : 25])
                translate([-4.0 + (k % 9) * 0.52 + we_rndr(k * 7 + 1, -0.12, 0.12),
                           ((floor(k / 9)) - 1) * 0.78 + we_rndr(k * 7 + 2, -0.2, 0.2),
                           3.30 + we_rndr(k * 7 + 3, 0, 0.30) - abs((floor(k / 9)) - 1) * 0.12])
                    rotate([we_rnd(k * 7 + 4, 90), we_rnd(k * 7 + 5, 90), we_rnd(k * 7 + 6, 180)])
                        scale([1.0, we_rndr(k * 7 + 8, 0.7, 1.0), we_rndr(k * 7 + 9, 0.5, 0.75)])
                            sphere(r = we_rndr(k * 7 + 10, 0.24, 0.42), $fn = 5);
        }
        // 矿石里夹着的少量金属光泽矿脉碎块（金属、较光滑：车灯扫过时闪一下）
        gk_material([0.30, 0.31, 0.34], roughness = 0.32, metalness = 1.0)
            for (k = [0 : 7])
                translate([-4.2 + k * 0.68, we_rndr(k * 5 + 40, -1.0, 1.0), 3.42 + we_rndr(k * 5 + 41, 0, 0.15)])
                    rotate([k * 37, k * 53, k * 19]) scale([1.0, 0.7, 0.5]) sphere(r = 0.16, $fn = 4);
        // 料堆顶上的一层薄雪
        we_m_snow(we_SNOW(), s = 1.4)
            for (p = [[-3.6, 0.5], [-1.4, -0.6], [-0.4, 0.7]])
                translate([p[0], p[1], 3.48]) scale([0.9, 0.55, 0.07]) sphere(r = 1, $fn = 10);
        // 嵌入料斗中央的标志性冰蓝火石核心反应堆（顶部透出冷蓝光芒）+ 约束环与托架
        we_m_emit(we_FLINT_GLW(), e = 22.0)
            translate([-2.05, 0, 3.45]) rotate([0, 90, 0]) cylinder(r = 0.36, h = 2.35, center = true, $fn = 14);
        we_m_metal([0.34, 0.36, 0.40], r = 0.3)
        {
            for (dx = [-0.95, -0.32, 0.32, 0.95])
                translate([-2.05 + dx, 0, 3.45]) rotate([0, 90, 0]) cylinder(r = 0.42, h = 0.09, center = true, $fn = 14);
            for (dx = [-1.22, 1.22])
                translate([-2.05 + dx, 0, 3.45]) rotate([0, 90, 0]) cylinder(r = 0.40, h = 0.12, center = true, $fn = 14);
        }
    }
}

// CN171-11 驾驶室外壳与附件（车头 +X；局部坐标与 we_part_chassis 相同，在其 gk_flatten 内合并）
module we_cn_cab()
{
    // 楔形装甲驾驶室：圆角装甲块（倒角接住高光），极地土黄灰漆、错缝面板、缝边剥落与霜斑
    we_m_plate(we_ARMOR(), s = 2.4, rows = 2, cols = 2, chip = 0.06, frost = 0.07, seed = 1)
    {
        // 驾驶室主体下段（腰线以下装甲壳）
        translate([3.25, 0, 2.02]) gk_round_box([4.20, 3.36, 1.20], r = 0.07, segs = 2);
        // 驾驶室后围墙 + 顶棚 + 防雪额檐
        translate([1.42, 0, 3.16]) gk_round_box([0.46, 3.18, 1.12], r = 0.05, segs = 2);
        translate([2.98, 0, 3.68]) gk_round_box([3.58, 3.20, 0.22], r = 0.06, segs = 2);
        translate([4.72, 0, 3.64]) gk_round_box([0.48, 3.18, 0.16], r = 0.04, segs = 2);
        // 两侧 A 柱 / B 柱与窗台，留出宽阔通透的前风挡与侧窗视野
        for (sy = [-1.52, 1.52])
        {
            translate([4.48, sy, 3.12]) rotate([0, 12, 0]) gk_round_box([0.22, 0.20, 1.06], r = 0.03, segs = 2);
            translate([2.82, sy, 3.12]) gk_round_box([0.24, 0.20, 1.02], r = 0.03, segs = 2);
        }
        // 前机盖楔形斜坡装甲
        translate([5.02, 0, 1.98]) rotate([0, 24, 0]) gk_round_box([1.15, 3.16, 0.80], r = 0.06, segs = 2);
        // 车后双侧防翻滚龙门架
        for (sy = [-1.42, 1.42])
            translate([0.85, sy, 2.68]) gk_round_box([0.36, 0.36, 2.25], r = 0.03, segs = 2);
        translate([0.85, 0, 3.74]) gk_round_box([0.36, 3.18, 0.26], r = 0.03, segs = 2);
        for (sy = [-1, 1])
        {
            // 车门外挂装甲板（腰线以上、轮眉以上，比车壳高出 4 cm）
            translate([3.62, sy * 1.70, 2.30]) gk_round_box([1.36, 0.06, 0.56], r = 0.02, segs = 1);
            // 后段侧面附加装甲（两块错开，留出缝）
            translate([1.98, sy * 1.70, 2.36]) gk_round_box([0.92, 0.07, 0.44], r = 0.02, segs = 1);
            translate([4.82, sy * 1.70, 2.36]) gk_round_box([0.70, 0.05, 0.40], r = 0.02, segs = 1);
            // 龙门架斜撑
            translate([0.85, sy * 1.42, 2.1]) rotate([sy * 24, 0, 0]) gk_round_box([0.16, 0.16, 1.3], r = 0.02, segs = 1);
        }
        // 机盖斜面两侧的进气罩
        for (sy = [-1, 1])
            translate([5.02, sy * 1.18, 1.98]) rotate([0, 24, 0]) translate([0, 0, 0.44]) gk_round_box([0.82, 0.52, 0.12], r = 0.03, segs = 1);
    }
    // 机盖斜面中央散热格栅：深色背板 + 8 条横向百叶
    we_m_grime([0.07, 0.075, 0.08], s = 1.0)
        translate([5.02, 0, 1.98]) rotate([0, 24, 0]) translate([0.02, 0, 0.415]) we_boxc([0.86, 1.62, 0.05]);
    we_m_metal([0.20, 0.21, 0.22], r = 0.5)
        for (i = [0 : 7])
            translate([5.02, 0, 1.98]) rotate([0, 24, 0]) translate([-0.36 + i * 0.105, 0, 0.452]) rotate([0, -30, 0])
                we_boxc([0.035, 1.56, 0.07]);
    // 机盖前立面进气格栅（低机位迎面时看到的那一面：朝前下方）+ 驾驶室前脸两块进气窗
    we_m_grime([0.07, 0.075, 0.08], s = 1.0)
    {
        translate([5.02, 0, 1.98]) rotate([0, 24, 0]) translate([0.59, 0, 0.11]) we_boxc([0.04, 1.90, 0.40]);
        for (sy = [-1, 1])
            translate([5.365, sy * 0.88, 2.40]) we_boxc([0.04, 0.86, 0.30]);
    }
    we_m_metal([0.20, 0.21, 0.22], r = 0.5)
    {
        for (i = [0 : 4])
            translate([5.02, 0, 1.98]) rotate([0, 24, 0]) translate([0.618, 0, -0.06 + i * 0.085]) rotate([0, 35, 0])
                we_boxc([0.025, 1.84, 0.06]);
        for (sy = [-1, 1], i = [0 : 3])
            translate([5.40, sy * 0.88, 2.30 + i * 0.066]) rotate([0, 35, 0]) we_boxc([0.02, 0.80, 0.05]);
    }
    // 两侧百叶式散热窗（驾驶室后段，深色凹板 + 5 道百叶）
    for (sy = [-1, 1])
    {
        we_m_grime([0.07, 0.075, 0.08], s = 1.0)
            translate([1.86, sy * 1.73, 2.36]) we_boxc([0.62, 0.04, 0.30]);
        we_m_metal([0.22, 0.23, 0.24], r = 0.5)
            for (i = [0 : 4])
                translate([1.86, sy * 1.755, 2.25 + i * 0.055]) rotate([sy * 35, 0, 0]) we_boxc([0.58, 0.02, 0.05]);
    }
    // 雪：顶棚、机盖、轮眉上压着的积雪（压扁的椭球，一半埋进车身）
    we_m_snow(we_SNOW(), s = 1.4)
    {
        translate([2.2, -0.5, 3.79]) scale([1.05, 0.95, 0.07]) sphere(r = 1, $fn = 12);
        translate([3.6, 0.7, 3.79]) scale([0.8, 0.6, 0.05]) sphere(r = 1, $fn = 12);
        for (sy = [-1, 1])
        {
            translate([3.0, sy * 1.6, 1.95]) scale([1.6, 0.26, 0.05]) sphere(r = 1, $fn = 10);
            translate([-2.6, sy * 1.6, 1.95]) scale([1.8, 0.26, 0.05]) sphere(r = 1, $fn = 10);
        }
    }
    // 前风挡与侧窗玻璃（薄片，C 键驾驶室视角透过它看雪原）
    we_m_cabglass()
    {
        translate([4.47, 0, 3.12]) rotate([0, 12, 0]) we_boxc([0.03, 2.90, 1.04]);
        for (sy = [-1, 1])
        {
            translate([3.64, sy * 1.56, 3.12]) we_boxc([1.52, 0.03, 0.92]);
            translate([2.20, sy * 1.56, 3.12]) we_boxc([1.12, 0.03, 0.92]);
        }
    }
    // 两支雨刮（贴在风挡外侧）
    we_m_hose([0.02, 0.02, 0.022])
        for (sy = [-0.75, 0.55])
            translate([4.47, sy, 3.12]) rotate([0, 12, 0]) translate([0.04, 0, -0.40]) rotate([72, 0, 0])
                we_boxc([0.025, 0.03, 0.78]);
    // 后视镜（A 柱外伸臂 + 深色镜壳 + 朝后的镜面）
    for (sy = [-1, 1])
    {
        we_m_metal([0.18, 0.19, 0.20], r = 0.45)
        {
            we_link([4.42, sy * 1.62, 3.32], [4.70, sy * 2.02, 3.40], 0.025, 6);
            we_link([4.42, sy * 1.62, 2.80], [4.70, sy * 2.02, 2.90], 0.025, 6);
            translate([4.74, sy * 2.06, 3.12]) gk_round_box([0.10, 0.30, 0.58], r = 0.03, segs = 2);
        }
        we_m_chrome([0.70, 0.74, 0.78])
            translate([4.685, sy * 2.06, 3.12]) we_boxc([0.02, 0.25, 0.52]);
    }
    // 外侧登车梯（第一、二桥之间，挂在轮眉外缘）+ 车门扶手
    we_m_plate([0.20, 0.21, 0.22], s = 0.8, rows = 1, cols = 3, chip = 0.2, frost = 0.2, seed = 41)
        for (sy = [-1, 1])
        {
            for (x = [2.53, 2.87])
                translate([x, sy * 1.97, 1.20]) we_boxc([0.05, 0.05, 1.52]);
            for (z = [0.62, 0.98, 1.34, 1.70])
                translate([2.70, sy * 1.97, z]) we_boxc([0.36, 0.14, 0.035]);
            translate([2.70, sy * 1.86, 1.97]) we_boxc([0.40, 0.18, 0.04]);
        }
    we_m_paint(we_HAZARD())
        for (sy = [-1, 1])
        {
            we_link([2.62, sy * 1.76, 2.05], [2.62, sy * 1.76, 3.25], 0.022, 6);
            translate([2.62, sy * 1.72, 2.05]) we_boxc([0.05, 0.08, 0.05]);
            translate([2.62, sy * 1.72, 3.25]) we_boxc([0.05, 0.08, 0.05]);
        }
    we_m_chrome()
        for (sy = [-1, 1])
            translate([3.05, sy * 1.75, 2.44]) we_boxc([0.22, 0.03, 0.045]);
    // 车顶：空调机组、行李护栏、两根鞭状天线、旋转警示灯底座
    we_m_plate([0.30, 0.29, 0.26], s = 1.0, rows = 2, cols = 2, chip = 0.05, frost = 0.2, seed = 51)
    {
        translate([1.95, 0.55, 3.92]) gk_round_box([0.90, 1.10, 0.28], r = 0.04, segs = 2);
        translate([3.20, 0, 3.83]) cylinder(r = 0.20, h = 0.07, $fn = 12);
    }
    we_m_grime([0.07, 0.075, 0.08], s = 1.0)
        translate([1.95, 0.55, 4.055]) cylinder(r = 0.30, h = 0.02, $fn = 16);
    we_m_metal([0.20, 0.21, 0.22], r = 0.5)
    {
        for (sy = [-1, 1])
        {
            translate([2.85, sy * 1.46, 3.94]) rotate([0, 90, 0]) cylinder(r = 0.025, h = 2.7, center = true, $fn = 6);
            for (x = [1.6, 2.5, 3.4, 4.1])
                translate([x, sy * 1.46, 3.79]) cylinder(r = 0.02, h = 0.15, $fn = 6);
        }
        for (sy = [-1, 1])
        {
            translate([1.45, sy * 1.30, 3.79]) cylinder(r = 0.04, h = 0.08, $fn = 8);
            translate([1.45, sy * 1.30, 3.87]) cylinder(r1 = 0.012, r2 = 0.006, h = 1.5, $fn = 4);
        }
    }
    // 车顶远光探照灯的灯壳（镜片在 we_cn_lights）与额檐上的灯排横梁
    we_m_metal([0.14, 0.15, 0.16], r = 0.45)
    {
        for (sy = [-0.88, 0.88])
        {
            translate([4.33, sy, 3.84]) gk_round_box([0.18, 0.50, 0.34], r = 0.03, segs = 2);
            translate([4.38, sy, 3.74]) we_boxc([0.10, 0.08, 0.12]);
        }
        translate([4.90, 0, 3.92]) we_boxc([0.10, 2.70, 0.08]);
        for (sy = [-1, 1])
            translate([4.90, sy * 1.30, 3.79]) we_boxc([0.10, 0.08, 0.26]);
        for (k = [0 : 5])
            translate([4.90, -1.05 + k * 0.42, 4.02]) we_boxc([0.12, 0.30, 0.15]);
    }
}

// 大梁、悬挂、桥壳、油箱、管线、挡泥板（底盘铁件：油污、锈皮）
module we_cn_frame()
{
    // 主大梁纵梁 + 后部平板车架与侧边防撞裙梁
    we_m_plate(we_ARMORD(), s = 2.6, rows = 2, cols = 3, chip = 0.08, frost = 0.08, seed = 61)
    {
        translate([0.0, 0, 1.18]) we_boxc([10.9, 2.25, 0.56]);
        translate([-1.95, 0, 1.48]) we_boxc([6.45, 3.30, 0.24]);
    }
    we_m_grime([0.15, 0.15, 0.16], s = 1.4)
    {
        // 大梁槽钢上下翼缘（凸出梁侧 6 cm，读出 C 形截面）
        for (sy = [-1, 1], z = [0.925, 1.445])
            translate([0, sy * 1.16, z]) we_boxc([10.6, 0.10, 0.07]);
        // 横梁（避开 8 只轮子）
        for (x = [-5.0, -2.7, 0.0, 2.7, 5.0])
            translate([x, 0, 0.88]) we_boxc([0.18, 2.50, 0.20]);
        // 4 根桥壳 + 差速器包
        for (ax = [3.80, 1.55, -1.55, -3.80])
        {
            translate([ax, 0, 0.85]) rotate([90, 0, 0]) cylinder(r = 0.13, h = 2.30, center = true, $fn = 10);
            translate([ax, 0.18, 0.85]) scale([1.0, 0.9, 0.95]) sphere(r = 0.30, $fn = 12);
            for (sy = [-1, 1])
                translate([ax, sy * 1.08, 0.85]) rotate([90, 0, 0]) cylinder(r = 0.20, h = 0.14, center = true, $fn = 12);
        }
        // 传动轴
        we_link([3.8, 0.18, 0.85], [-3.8, 0.18, 0.85], 0.07, 8);
        // 储气筒（大梁下方）
        for (sy = [-0.62, 0.62])
            translate([0.0, sy, 0.63]) rotate([0, 90, 0]) cylinder(r = 0.14, h = 1.05, center = true, $fn = 10);
    }
    // 减振器：深色缸筒 + 镀铬活塞杆（梁外侧与轮胎内侧之间）
    for (ax = [3.80, 1.55, -1.55, -3.80], sy = [-1, 1])
    {
        we_m_grime([0.12, 0.12, 0.13], s = 0.8)
            translate([ax - 0.42, sy * 1.19, 0.92]) cylinder(r = 0.05, h = 0.36, $fn = 8);
        we_m_chrome()
            translate([ax - 0.42, sy * 1.19, 1.26]) cylinder(r = 0.022, h = 0.22, $fn = 8);
    }
    // 双侧圆筒油箱（轴2与轴3之间）+ 不锈钢绑带 + 加油口
    we_m_plate([0.24, 0.24, 0.22], s = 1.2, rows = 1, cols = 2, chip = 0.06, frost = 0.12, seed = 71)
        for (sy = [-1, 1])
            translate([0.0, sy * 1.40, 1.05]) rotate([0, 90, 0]) cylinder(r = 0.29, h = 1.22, center = true, $fn = 16);
    we_m_metal([0.50, 0.51, 0.53], r = 0.3)
        for (sy = [-1, 1])
        {
            for (dx = [-0.38, 0.38])
                translate([dx, sy * 1.40, 1.05]) rotate([0, 90, 0]) cylinder(r = 0.302, h = 0.05, center = true, $fn = 16);
            translate([0.2, sy * 1.52, 1.29]) cylinder(r = 0.07, h = 0.08, $fn = 10);
        }
    // 液压与气路软管（沿大梁上翼缘，带下垂）
    we_m_hose()
        for (sy = [-1, 1])
        {
            gk_sweep([[2.6, sy * 1.235, 1.36], [1.6, sy * 1.235, 1.30], [0.0, sy * 1.235, 1.335], [-1.6, sy * 1.235, 1.30],
                      [-3.0, sy * 1.235, 1.32], [-4.6, sy * 1.235, 1.36]], 0.022, fn = 6, cap = "flat");
            gk_sweep([[2.6, sy * 1.215, 1.24], [1.5, sy * 1.215, 1.19], [0.0, sy * 1.215, 1.22], [-1.5, sy * 1.215, 1.18],
                      [-3.2, sy * 1.215, 1.21]], 0.016, fn = 6, cap = "flat");
        }
    // 轮眉护板 + 轮眉外缘的橡胶挡泥唇边
    we_m_plate(we_ARMORD(), s = 1.6, rows = 1, cols = 3, chip = 0.1, frost = 0.18, seed = 81)
        for (sy = [-1.58, 1.58])
        {
            translate([2.68, sy, 1.88]) gk_round_box([4.75, 0.66, 0.14], r = 0.03, segs = 1);
            translate([-2.68, sy, 1.88]) gk_round_box([4.75, 0.66, 0.14], r = 0.03, segs = 1);
        }
    we_m_hose([0.035, 0.035, 0.04])
        for (sy = [-1, 1], x = [2.68, -2.68])
            translate([x, sy * 1.905, 1.77]) we_boxc([4.70, 0.03, 0.12]);
    // 尾部挡泥帘（最后一桥后方）
    we_m_tire(0.6)
        for (sy = [-1, 1])
            translate([-4.78, sy * 1.55, 1.02]) rotate([0, -6, 0]) we_boxc([0.03, 0.62, 0.78]);
}

// 前后保险杠、绞盘、拖钩、尾部排气、尾灯壳
module we_cn_ends()
{
    // 前重型破冰保险杠 + 后重型拖挂保险杠
    we_m_plate([0.19, 0.19, 0.18], s = 1.4, rows = 2, cols = 3, chip = 0.12, frost = 0.12, seed = 91)
    {
        translate([5.62, 0, 1.14]) gk_round_box([0.62, 3.40, 0.72], r = 0.05, segs = 2);
        translate([-5.42, 0, 1.16]) gk_round_box([0.48, 3.32, 0.58], r = 0.05, segs = 2);
        // 前保险杠下沿的破冰铲唇
        translate([5.78, 0, 0.80]) rotate([0, 35, 0]) we_boxc([0.40, 3.30, 0.08]);
    }
    // 保险杠两端黄黑警示斜纹护角
    we_m_hazard(0.5)
    {
        for (sy = [-1, 1])
        {
            translate([5.945, sy * 1.55, 1.00]) we_boxc([0.04, 0.26, 0.36]);
            translate([-5.675, sy * 1.42, 1.00]) we_boxc([0.04, 0.44, 0.24]);
        }
    }
    // 绞盘滚筒 + 钢缆缠绕 + 导缆滚轮
    we_m_grime([0.14, 0.14, 0.15], s = 0.8)
    {
        translate([5.86, 0, 1.12]) rotate([90, 0, 0]) cylinder(r = 0.24, h = 1.05, center = true, $fn = 14);
        for (sy = [-1, 1])
            translate([5.86, sy * 0.55, 1.12]) rotate([90, 0, 0]) cylinder(r = 0.30, h = 0.06, center = true, $fn = 14);
    }
    we_m_metal([0.30, 0.31, 0.32], r = 0.55)
        for (i = [0 : 7])
            translate([5.86, -0.44 + i * 0.126, 1.12]) rotate([90, 0, 0]) cylinder(r = 0.252, h = 0.10, center = true, $fn = 14);
    we_m_chrome()
        for (sy = [-1, 1])
            translate([6.03, sy * 0.13, 1.12]) cylinder(r = 0.035, h = 0.30, center = true, $fn = 8);
    // 前拖钩（U 形，警示黄）
    we_m_paint(we_HAZARD())
        for (sy = [-1, 1])
        {
            for (dz = [-0.07, 0.07])
                translate([6.00, sy * 0.92, 0.88 + dz]) we_boxc([0.20, 0.06, 0.05]);
            translate([6.085, sy * 0.92, 0.88]) we_boxc([0.05, 0.06, 0.19]);
        }
    // 车后防翻滚立柱改为圆管竖排气：隔热罩 + 斜切防雨帽，管口积碳
    for (sy = [-1.42, 1.42])
    {
        we_m_heat(0.9, seed = 5)
        {
            translate([-4.95, sy, 1.52]) cylinder(r = 0.13, h = 1.80, $fn = 12);
            translate([-4.95, sy, 3.32]) rotate([0, 20, 0]) cylinder(r = 0.15, h = 0.12, $fn = 12);
        }
        we_m_grime([0.10, 0.10, 0.11], s = 0.6)
            translate([-4.95, sy, 2.15]) cylinder(r = 0.165, h = 0.80, $fn = 12);
        we_m_metal([0.30, 0.31, 0.32], r = 0.5)
            for (z = [2.12, 2.97])
                translate([-4.95, sy, z]) cylinder(r = 0.18, h = 0.04, $fn = 12);
    }
    // 尾灯组合壳（红色尾灯镜片在 we_cn_lights，旁边是琥珀转向灯与白色倒车灯）
    we_m_metal([0.10, 0.10, 0.11], r = 0.5)
        for (sy = [-1, 1])
            translate([-5.655, sy * 1.28, 1.32]) we_boxc([0.07, 0.76, 0.30]);
    // 后拖挂销座
    we_m_grime([0.12, 0.12, 0.13], s = 0.6)
        translate([-5.72, 0, 0.98]) we_boxc([0.18, 0.40, 0.22]);
}

// 车厢内：座椅、操控台屏幕（C 键驾驶室第一人称视角）
module we_cn_interior()
{
    // 标志性球形方向盘 + 操控立柱 + 仪表台
    we_m_steel(we_STEELD(), s = 1.0)
    {
        translate([4.02, 0.0, 2.52]) we_boxc([0.78, 2.75, 0.36]);
        translate([3.72, 0.55, 2.68]) rotate([0, -25, 0]) cylinder(r = 0.07, h = 0.38, center = true, $fn = 8);
    }
    we_m_paint([0.44, 0.48, 0.54])
        translate([3.68, 0.55, 2.94]) sphere(r = 0.20, $fn = 14);
    we_m_emit(we_FLINT_GLW(), e = 12.0)
        translate([3.68, 0.55, 2.94]) rotate([90, 0, 0]) cylinder(r = 0.206, h = 0.035, center = true, $fn = 14);
    we_m_emit(we_LAMP_WARM(), e = 9.0)
    {
        translate([4.12, 0.55, 2.76]) we_boxc([0.08, 0.72, 0.14]);
        translate([4.12, -0.48, 2.76]) we_boxc([0.08, 0.85, 0.14]);
    }
    // 两块倾斜的蓝绿操控屏（中控台）
    we_m_emit([0.30, 0.75, 0.85], e = 5.0)
        for (sy = [-0.05, -0.95])
            translate([3.86, sy, 2.78]) rotate([0, -35, 0]) we_boxc([0.02, 0.34, 0.20]);
    // 驾驶 / 副驾座椅（镜头在座椅前方，椅背不挡视线）
    gk_material([0.06, 0.065, 0.07], roughness = 1.0, sheen = 0.35)
        for (sy = [0.55, -0.75])
        {
            translate([2.40, sy, 2.78]) gk_round_box([0.50, 0.52, 0.12], r = 0.04, segs = 2);
            translate([2.08, sy, 3.06]) rotate([0, -10, 0]) gk_round_box([0.12, 0.50, 0.62], r = 0.04, segs = 2);
        }
}

// 灯：前大灯（加灯框与护网）、圆形雾灯、车顶灯排、警示灯、尾灯组合、侧示廓灯
module we_cn_lights()
{
    // 双前大灯 + 车顶双远光探照灯
    we_m_emit(we_LAMP_COLD(), e = 56.0)
    {
        // 镜片外表面 x = 6.00，突出保险杠 x = 5.93；背面嵌进保险杠。
        for (sy = [-1, 1])
            translate([5.93, sy * 1.08, 1.42]) we_boxc([0.14, 0.64, 0.32]);
        translate([4.52, -0.88, 3.84]) we_boxc([0.28, 0.44, 0.28]);
        translate([4.52, 0.88, 3.84]) we_boxc([0.28, 0.44, 0.28]);
    }
    // 大灯灯框（比镜片低 3 cm）与两道护网横杆（在镜片外 3 cm）
    we_m_metal([0.12, 0.12, 0.13], r = 0.4)
        for (sy = [-1, 1])
        {
            translate([5.925, sy * 1.08, 1.42]) difference()
            {
                we_boxc([0.09, 0.76, 0.42]);
                we_boxc([0.2, 0.66, 0.34]);
            }
            for (dz = [-0.07, 0.07])
                translate([6.03, sy * 1.08, 1.42 + dz]) we_boxc([0.025, 0.74, 0.025]);
        }
    // 车顶额檐灯排（6 只冷白小灯）
    we_m_emit(we_LAMP_COLD(), e = 30.0)
        for (k = [0 : 5])
            translate([4.97, -1.05 + k * 0.42, 4.02]) we_boxc([0.03, 0.24, 0.10]);
    // 圆形琥珀雾灯：镀铬灯碗 + 镜片
    for (sy = [-1, 1])
    {
        we_m_chrome()
            translate([5.95, sy * 1.25, 0.98]) rotate([0, 90, 0]) cylinder(r = 0.12, h = 0.06, center = true, $fn = 14);
        we_m_emit([1.0, 0.70, 0.30], e = 24.0)
            translate([5.99, sy * 1.25, 0.98]) rotate([0, 90, 0]) cylinder(r = 0.095, h = 0.04, center = true, $fn = 14);
    }
    // 旋转警示灯：暖橙灯芯外罩一层透明罩
    we_m_emit(we_LAMP_WARM(), e = 24.0)
        translate([3.20, 0.0, 3.90]) cylinder(r = 0.12, h = 0.16, $fn = 10);
    // 侧示廓灯（驾驶室前角）
    we_m_emit(we_LAMP_WARM(), e = 16.0)
        for (sy = [-1, 1])
            translate([5.26, sy * 1.71, 2.46]) we_boxc([0.16, 0.06, 0.08]);
    // 尾灯组合：红色尾灯 + 琥珀转向灯 + 白色倒车灯
    we_m_emit(we_LAMP_RED(), e = 18.0)
    {
        translate([-5.66, -1.24, 1.32]) we_boxc([0.10, 0.42, 0.20]);
        translate([-5.66, 1.24, 1.32]) we_boxc([0.10, 0.42, 0.20]);
    }
    we_m_emit(we_LAMP_WARM(), e = 14.0)
        for (sy = [-1, 1])
            translate([-5.665, sy * 1.55, 1.32]) we_boxc([0.09, 0.12, 0.18]);
    we_m_emit([0.90, 0.92, 0.95], e = 6.0)
        for (sy = [-1, 1])
            translate([-5.665, sy * 0.96, 1.32]) we_boxc([0.09, 0.08, 0.18]);
    // 龙门架横梁顶上的 3 只琥珀示廓灯（参考片驾驶室后方一排暖光）
    we_m_emit(we_LAMP_WARM(), e = 18.0)
        for (sy = [-0.9, 0, 0.9])
            translate([0.85, sy, 3.90]) we_boxc([0.12, 0.20, 0.07]);
}

module we_part_chassis(collision = "none")
{
    gk_flatten()
    {
        we_cn_frame();
        we_cn_cab();
        we_cn_ends();
        we_cn_interior();
        we_cn_lights();

        // 四个高可视明黄色绞盘挂钩点（前/后/左/右，与 WinchSystem 4 挂点对齐）
        we_m_paint(we_HAZARD())
        {
            translate([5.98, 0.0, 1.12]) we_boxc([0.24, 0.36, 0.24]);
            translate([-5.70, 0.0, 1.16]) we_boxc([0.24, 0.36, 0.24]);
            translate([0.20, 1.72, 1.48]) we_boxc([0.36, 0.18, 0.24]);
            translate([0.20, -1.72, 1.48]) we_boxc([0.36, 0.18, 0.24]);
            // 车头警示斜条纹
            translate([5.72, 0.0, 1.54]) we_boxc([0.14, 2.60, 0.14]);
        }
    }
}

// speed：长镜头里这台车沿车头方向匀速巡航的速度（m/s，0 = 停驻），游戏按 f(shotTime) 驱动
module we_veh_transport(id = "cn171_373", slot = 0, speed = 6.2, collision = "none")
{
    we_part_chassis(collision = "none");
    we_part_flint_core(collision = "none");
    // 4 轴 8 轮，轮心 z = 0.85 -> 底面 z = 0.0
    for (ax = [3.80, 1.55, -1.55, -3.80])
    {
        for (sy = [-1, 1])
            translate([ax, sy * 1.55, 0.85]) we_part_wheel(side = sy, collision = "none");
    }
}

// ============================================================================
// 3. 极地补给油罐车（南线加油站 + 重型绞盘锚点）
// ============================================================================

module we_veh_fuel_tanker(winch = true)
{
    // 车头 +X、轮底 z = 0。驾驶室、底盘、罐体、灯具拆成 we_tk_* 几块，在本 gk_flatten 里合并成一个节点
    gk_flatten()
    {
        we_tk_chassis();
        we_tk_cab();
        we_tk_tank();
        we_tk_lights();
        if (winch)
            we_tk_winch();
        for (ax = [2.85, -0.95, -2.85], sy = [-1, 1])
            translate([ax, sy * 1.22, 0.68]) we_truck_wheel(r = 0.68, w = 0.46, side = sy, n = 12);
    }
}

// 油罐车底盘：主梁、警示斜纹前保险杠与后防撞梁、双桥挡泥板与挡泥皮、铝合金燃油箱、工具箱、踏步、排气管与进气管
module we_tk_chassis()
{
    we_m_plate(we_ARMORD(), s = 2.4, rows = 2, cols = 3, chip = 0.08, frost = 0.06, seed = 81)
    {
        translate([0.0, 0, 0.96]) we_boxc([8.4, 2.35, 0.48]);
        for (sy = [-1, 1])
        {
            translate([-1.9, sy * 1.22, 1.45]) we_boxc([3.3, 0.58, 0.05]);
            for (x = [-3.5, -1.9, -0.3])
                translate([x, sy * 1.06, 1.32]) we_boxc([0.08, 0.22, 0.26]);
        }
        translate([0.95, 1.33, 0.92]) gk_round_box([1.5, 0.5, 0.56], r = 0.03, segs = 1);
        // 进气管（驾驶室后左侧）
        translate([1.6, -1.0, 1.2]) cylinder(r = 0.13, h = 2.0, $fn = 10);
        translate([1.6, -1.0, 3.25]) we_boxc([0.3, 0.3, 0.2]);
    }
    we_m_hazard(0.5)
    {
        translate([4.25, 0, 0.85]) gk_round_box([0.3, 2.6, 0.42], r = 0.04, segs = 1);
        translate([-4.32, 0, 0.6]) we_boxc([0.22, 2.4, 0.28]);
    }
    we_m_grime([0.15, 0.15, 0.16], s = 1.4)
    {
        for (sy = [-1, 1])
            translate([-4.15, sy * 0.8, 0.62]) we_boxc([0.12, 0.1, 0.36]);
        for (ax = [2.85, -0.95, -2.85])
            translate([ax, 0, 0.68]) rotate([90, 0, 0]) cylinder(r = 0.14, h = 2.0, center = true, $fn = 10);
        for (ax = [-0.95, -2.85])
            translate([ax, 0, 0.68]) scale([1, 0.8, 1]) sphere(r = 0.26, $fn = 10);
        for (x = [0.45, 1.45])
            translate([x, -1.3, 0.92]) rotate([0, 90, 0]) difference()
            {
                cylinder(r = 0.32, h = 0.06, center = true, $fn = 14);
                cylinder(r = 0.28, h = 0.1, center = true, $fn = 14);
            }
        // 立式排气管（驾驶室后右侧）
        translate([1.6, 1.0, 1.2]) cylinder(r = 0.09, h = 2.35, $fn = 10);
    }
    // 抛光铝燃油箱
    we_m_metal([0.62, 0.63, 0.65], r = 0.28)
        translate([0.95, -1.3, 0.92]) rotate([0, 90, 0]) cylinder(r = 0.3, h = 1.6, center = true, $fn = 14);
    we_m_metal([0.42, 0.42, 0.44], r = 0.45)
    {
        translate([1.6, 1.0, 2.0]) cylinder(r = 0.13, h = 0.7, $fn = 12);
        translate([1.6, 1.0, 3.57]) rotate([0, 20, 0]) cylinder(r = 0.12, h = 0.04, center = true, $fn = 10);
        for (sy = [-1, 1], z = [0.45, 0.78])
            translate([3.75, sy * 1.3, z]) we_boxc([0.38, 0.26, 0.04]);
        for (sy = [-1, 1])
            translate([3.75, sy * 1.43, 0.62]) we_boxc([0.38, 0.02, 0.4]);
    }
    we_m_chrome()
        translate([0.95, 1.59, 0.98]) we_boxc([0.2, 0.04, 0.06]);
    we_m_hose([0.04, 0.04, 0.045])
        for (sy = [-1, 1])
            translate([-3.58, sy * 1.22, 0.9]) we_boxc([0.04, 0.56, 1.1]);
}

// 油罐车驾驶室：圆角橙色装甲壳（掏出轮拱、黑色轮眉），带框风挡与侧窗、雨刷、后视镜、格栅、车灯、遮阳檐、气喇叭
module we_tk_cab()
{
    we_m_plate(we_TANKER(), s = 2.0, rows = 2, cols = 2, chip = 0.06, frost = 0.035, seed = 41)
        difference()
        {
            translate([2.95, 0, 1.98]) gk_round_box([2.25, 2.48, 1.62], r = 0.08, segs = 2);
            for (sy = [-1, 1])
                translate([2.85, sy * 1.22, 0.68]) rotate([90, 0, 0]) cylinder(r = 0.76, h = 0.7, center = true, $fn = 18);
        }
    we_m_hose([0.05, 0.05, 0.055])
        for (sy = [-1, 1])
            translate([2.85, sy * 1.22, 0.68]) rotate([90, 0, 0]) difference()
            {
                cylinder(r = 0.84, h = 0.56, center = true, $fn = 18);
                cylinder(r = 0.76, h = 0.7, center = true, $fn = 18);
                translate([0, -0.4, 0]) cube([2, 1.32, 1], center = true);
            }
    we_m_glass()
    {
        translate([4.09, 0, 2.28]) we_boxc([0.06, 2.02, 0.66]);
        for (sy = [-1, 1])
            translate([3.35, sy * 1.25, 2.3]) we_boxc([1.0, 0.04, 0.55]);
    }
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
    {
        translate([4.1, 0, 2.28]) difference()
        {
            we_boxc([0.1, 2.18, 0.82]);
            we_boxc([0.3, 2.0, 0.64]);
        }
        translate([4.11, 0, 2.28]) we_boxc([0.08, 0.06, 0.64]);
        translate([4.12, 0, 2.83]) rotate([0, -10, 0]) we_boxc([0.36, 2.3, 0.05]);
        for (sy = [-1, 1])
        {
            translate([3.35, sy * 1.26, 2.3]) difference()
            {
                we_boxc([1.14, 0.06, 0.69]);
                we_boxc([1.0, 0.2, 0.55]);
            }
            translate([4.14, sy * 0.5, 1.98]) rotate([0, 0, sy * 4]) we_boxc([0.03, 0.8, 0.03]);
            we_link([3.95, sy * 1.22, 2.55], [4.15, sy * 1.55, 2.6], 0.025, 6);
            translate([4.15, sy * 1.58, 2.4]) we_boxc([0.07, 0.2, 0.42]);
        }
        translate([2.95, 0, 2.77]) cylinder(r = 0.2, h = 0.18, $fn = 12);
    }
    we_m_grime([0.10, 0.10, 0.11], s = 0.8)
        translate([4.09, 0, 1.55]) we_boxc([0.05, 1.4, 0.5]);
    we_m_chrome()
    {
        for (i = [0 : 3])
            translate([4.12, 0, 1.36 + i * 0.13]) we_boxc([0.03, 1.32, 0.04]);
        for (sy = [-1, 1])
        {
            translate([4.09, sy * 0.92, 1.5]) we_boxc([0.04, 0.34, 0.24]);
            translate([2.1, sy * 0.35, 2.86]) rotate([0, 90, 0]) cylinder(r1 = 0.05, r2 = 0.09, h = 0.45, $fn = 8);
            translate([3.0, sy * 1.26, 1.95]) we_boxc([0.22, 0.05, 0.05]);
            translate([3.92, sy * 1.27, 1.2]) cylinder(r = 0.022, h = 0.8, $fn = 6);
        }
    }
    // 车灯玻璃（停车时不亮：镀铬反光杯 + 清玻璃）
    gk_material([0.72, 0.76, 0.80], roughness = 0.05, metalness = 0.4)
        for (sy = [-1, 1])
            translate([4.1, sy * 0.92, 1.5]) we_boxc([0.04, 0.3, 0.2]);
}

// 油罐：错缝橙漆罐身 + 两端碟形封头、白色反光带、深色加强箍、顶部格栅走台与鞍座、三个人孔、折叠护栏、后爬梯、
//   尾部卸油阀、两侧危险品菱形标牌
module we_tk_tank()
{
    we_m_plate(we_TANKER(), s = 2.6, rows = 1, cols = 3, chip = 0.05, frost = 0.035, seed = 43)
    {
        translate([-1.35, 0, 2.15]) rotate([0, 90, 0]) cylinder(r = 1.05, h = 5.45, center = true, $fn = 24);
        for (sx = [-1, 1])
            translate([-1.35 + sx * 2.725, 0, 2.15]) scale([0.28, 1, 1]) sphere(r = 1.05, $fn = 24);
        for (x = [-3.0, -1.35, 0.3])
            translate([x, 0, 2.95]) cylinder(r = 0.3, h = 0.47, $fn = 14);
    }
    we_m_plate(we_TANKERW(), s = 2.6, rows = 1, cols = 2, chip = 0.05, frost = 0.03, seed = 45)
        translate([-1.35, 0, 2.15]) rotate([0, 90, 0]) cylinder(r = 1.07, h = 1.45, center = true, $fn = 24);
    we_m_plate(we_ARMORD(), s = 1.2, rows = 1, cols = 2, chip = 0.12, frost = 0.1, seed = 47)
    {
        for (x = [-3.55, -2.6, -0.1, 0.85])
            translate([x, 0, 2.15]) rotate([0, 90, 0]) difference()
            {
                cylinder(r = 1.09, h = 0.1, center = true, $fn = 24);
                cylinder(r = 1.0, h = 0.2, center = true, $fn = 24);
            }
        for (x = [-3.2, -1.35, 0.5])
            translate([x, 0, 3.12]) we_boxc([0.12, 0.9, 0.18]);
    }
    we_m_metal([0.32, 0.33, 0.35], r = 0.55)
    {
        translate([-1.35, 0, 3.24]) we_boxc([4.4, 0.95, 0.06]);
        for (i = [0 : 10])
            translate([-3.45 + i * 0.42, 0, 3.285]) we_boxc([0.035, 0.95, 0.03]);
        // 尾部卸油管与阀
        translate([-4.25, 0.5, 1.12]) rotate([0, 90, 0]) cylinder(r = 0.1, h = 0.4, center = true, $fn = 10);
    }
    we_m_metal([0.50, 0.51, 0.53], r = 0.4)
        for (x = [-3.0, -1.35, 0.3])
        {
            translate([x, 0, 3.42]) cylinder(r = 0.33, h = 0.06, $fn = 14);
            translate([x + 0.3, 0, 3.42]) we_boxc([0.1, 0.16, 0.08]);
        }
    we_m_paint(we_HAZARD())
    {
        for (x = [-3.45, -1.35, 0.75], sy = [-1, 1])
            translate([x, sy * 0.45, 3.27]) cylinder(r = 0.025, h = 0.75, $fn = 6);
        for (sy = [-1, 1], z = [3.65, 4.02])
            translate([-1.35, sy * 0.45, z]) rotate([0, 90, 0]) cylinder(r = 0.028, h = 4.25, center = true, $fn = 6);
    }
    // 后爬梯（偏左，避开卸油阀）
    we_m_metal([0.40, 0.41, 0.43], r = 0.5)
    {
        for (y = [-0.8, -0.3])
        {
            translate([-4.48, y, 0.75]) cylinder(r = 0.025, h = 3.0, $fn = 6);
            we_link([-4.48, y, 3.75], [-3.55, y, 3.75], 0.025, 6);
        }
        for (z = [0.95 : 0.3 : 3.55])
            translate([-4.48, -0.55, z]) we_boxc([0.04, 0.5, 0.035]);
    }
    we_m_paint([0.62, 0.07, 0.05])
    {
        translate([-4.48, 0.5, 1.12]) rotate([0, 90, 0]) cylinder(r = 0.12, h = 0.04, center = true, $fn = 10);
        for (sy = [-1, 1])
            translate([-3.1, sy * 1.075, 2.15]) rotate([0, 45, 0]) we_boxc([0.34, 0.08, 0.34]);
    }
    we_m_paint([0.80, 0.80, 0.78])
        for (sy = [-1, 1])
            translate([-3.1, sy * 1.065, 2.15]) rotate([0, 45, 0]) we_boxc([0.42, 0.06, 0.42]);
}

// 油罐车灯具：顶部双信标（带底座）、驾驶室顶示廓灯、底盘侧示廓灯、尾灯与转向灯（带框）
module we_tk_lights()
{
    we_m_emit(we_LAMP_WARM(), e = 26.0)
    {
        translate([2.95, 0, 2.94]) cylinder(r = 0.18, h = 0.24, $fn = 8);
        translate([-3.65, 0, 3.42]) cylinder(r = 0.16, h = 0.22, $fn = 8);
    }
    we_m_emit(we_LAMP_WARM(), e = 12.0)
    {
        for (y = [-0.5, 0, 0.5])
            translate([3.8, y, 2.81]) we_boxc([0.08, 0.12, 0.06]);
        for (x = [-3.85, -1.9, 1.9], sy = [-1, 1])
            translate([x, sy * 1.19, 0.96]) we_boxc([0.14, 0.04, 0.08]);
        for (sy = [-1, 1])
            translate([-4.44, sy * 0.7, 0.6]) we_boxc([0.04, 0.2, 0.14]);
    }
    we_m_emit(we_LAMP_RED(), e = 16.0)
        for (sy = [-1, 1])
            translate([-4.44, sy * 1.0, 0.6]) we_boxc([0.04, 0.28, 0.14]);
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
    {
        translate([-3.65, 0, 3.26]) cylinder(r = 0.18, h = 0.17, $fn = 12);
        for (sy = [-1, 1])
            translate([-4.45, sy * 0.88, 0.6]) difference()
            {
                we_boxc([0.06, 0.6, 0.22]);
                we_boxc([0.2, 0.5, 0.16]);
            }
    }
}

// 油罐车前绞盘（绞盘锚点的看得见的部分）：卷筒 + 侧板 + 缠绕钢缆 + 黄色拖环
module we_tk_winch()
{
    we_m_grime([0.14, 0.14, 0.15], s = 0.8)
    {
        translate([4.28, 0, 1.22]) rotate([90, 0, 0]) cylinder(r = 0.15, h = 0.9, center = true, $fn = 12);
        for (sy = [-1, 1])
            translate([4.28, sy * 0.48, 1.22]) we_boxc([0.36, 0.06, 0.4]);
    }
    we_m_hose([0.05, 0.05, 0.055])
        translate([4.28, 0, 1.22]) rotate([90, 0, 0]) cylinder(r = 0.165, h = 0.84, center = true, $fn = 12);
    we_m_hazard(0.4)
        translate([4.5, 0, 1.0]) rotate([90, 0, 0]) difference()
        {
            cylinder(r = 0.12, h = 0.05, center = true, $fn = 10);
            cylinder(r = 0.07, h = 0.1, center = true, $fn = 10);
        }
}

// ============================================================================
// 4. 地下城地表出入口与可升降重型钢闸门（front = -y，通道沿 +y 出洞）
// ============================================================================

module we_part_portal_gate(collision = "none")
{
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 3.0)
        {
            we_slab([14.2, 1.35, 10.6]);
            // 横向重型防爆加强肋
            for (gz = [1.8, 4.2, 6.6, 9.0])
                translate([0, 0.68, gz]) we_boxc([13.8, 0.34, 0.45]);
        }
        // 门底醒目黄黑警示带
        we_m_paint(we_HAZARD())
            translate([0, 0.66, 0.48]) we_boxc([13.6, 0.16, 0.62]);
    }
}

module we_bldg_portal()
{
    gk_flatten()
    {
        // 主混凝土防爆隧道侧墙 + 顶板 + 翼墙
        we_m_frost(we_CONC(), s = 4.2)
        {
            translate([-9.5, 0, 0]) we_slab([4.8, 28, 13.5]);
            translate([9.5, 0, 0]) we_slab([4.8, 28, 13.5]);
            translate([0, 0, 11.4]) we_slab([24.2, 28, 3.4]);
            // 出口外侧倾斜防雪挡风翼墙
            translate([-13.2, 14.5, 0]) rotate([0, 0, 18]) we_slab([2.6, 12, 9.5]);
            translate([13.2, 14.5, 0]) rotate([0, 0, -18]) we_slab([2.6, 12, 9.5]);
        }
        // 门眉工业铭牌背板 + FreeType 标语（原创编号，无版权 logo）
        we_m_steel(we_STEELD(), s = 2.0)
            translate([0, 14.15, 13.0]) we_boxc([13.6, 0.35, 1.9]);
        we_m_paint(we_HAZARD())
            translate([0, 14.34, 12.1]) we_boxc([13.2, 0.10, 0.18]);
        we_m_emit(we_LAMP_COLD(), e = 10.0)
            translate([0, 14.38, 12.65])
                rotate([90, 0, 180])
                    linear_extrude(height = 0.08)
                        text("CN-03 SURFACE GATE", size = 0.85, halign = "center", valign = "center");

        // 隧道顶部与门洞暖橙防寒照明灯带
        we_m_emit(we_LAMP_WARM(), e = 22.0)
        {
            for (ty = [-10, -3, 4, 11])
            {
                translate([-6.8, ty, 9.8]) we_boxc([0.45, 2.2, 0.25]);
                translate([6.8, ty, 9.8]) we_boxc([0.45, 2.2, 0.25]);
            }
            translate([-7.4, 14.2, 10.6]) sphere(r = 0.42, $fn = 10);
            translate([7.4, 14.2, 10.6]) sphere(r = 0.42, $fn = 10);
        }
    }
    translate([0, 11.6, 0]) we_part_portal_gate();
}

// ============================================================================
// 5. 3 号火石中继交付坪（终点目标）
// ============================================================================

module we_part_relay_beacon(collision = "none")
{
    gk_flatten()
    {
        we_m_emit(we_FLINT_GLW(), e = 38.0)
            translate([0, 0, 15.8]) sphere(r = 1.45, $fn = 14);
        we_m_emit(we_PLUME_IN(), e = 54.0)
            translate([0, 0, 16.5]) cylinder(r1 = 0.45, r2 = 0.20, h = 14.0, $fn = 10);
    }
}

module we_bldg_relay_pad()
{
    gk_flatten()
    {
        // 八角形强化混凝土坪台
        we_m_frost(we_CONC(), s = 3.6)
            cylinder(r1 = 17.5, r2 = 16.6, h = 0.48, $fn = 8);
        // 内圈黄黑作业边界线
        we_m_paint(we_HAZARD())
        {
            for (k = [0 : 7])
                rotate([0, 0, k * 45])
                    translate([0, -13.6, 0.48]) we_slab([8.8, 0.48, 0.06]);
        }
        // 中继通信控制舱与高压逆变箱（放在北偏东侧，不挡停机坪中心交付区）
        we_m_steel(we_STEEL(), s = 2.4)
        {
            translate([10.5, 9.5, 0.45]) we_slab([5.8, 4.2, 3.6]);
            // 中央外置灯塔桁架（放在平台北缘，给车辆留出宽敞驶入坪）
            translate([0, 11.8, 0.45]) cylinder(r1 = 1.45, r2 = 0.72, h = 14.8, $fn = 8);
        }
        // 四角蓝色导引立柱灯
        for (sx = [-1, 1], sy = [-1, 1])
        {
            we_m_steel(we_STEELD(), s = 1.8)
                translate([sx * 11.2, sy * 11.2, 0.45]) we_slab([0.9, 0.9, 2.8]);
            we_m_emit(we_FLINT_GLW(), e = 24.0)
                translate([sx * 11.2, sy * 11.2, 3.45]) we_boxc([0.55, 0.55, 1.35]);
        }
    }
    translate([0, 11.8, 0]) we_part_relay_beacon();
}

// ============================================================================
// 6. 冰封摩天楼废墟、北线黑冰断桥与绞盘锚点道具
// ============================================================================

module we_bldg_frozen_tower(h = 120, tilt = 10, seed = 1)
{
    w = 24 + we_rnd(seed + 1, 10);
    d = 20 + we_rnd(seed + 2, 10);
    gk_flatten()
    {
        rotate([0, tilt, 0])
        {
            // 主楼体（向下扎入 -10 m 防止倾斜穿帮露底）
            we_m_frost(we_CONC(), s = 6.5)
                translate([0, 0, (h - 10) * 0.5]) we_boxc([w, d, h + 10]);
            // 冰封立面幕墙带
            we_m_glass()
            {
                for (z = [14 : 18 : h - 14])
                    translate([0, 0, z]) we_boxc([w + 0.35, d - 3.0, 5.2]);
            }
            // 屋顶设备间与折断天线
            we_m_steel(we_STEELD(), s = 4.0)
            {
                translate([0, 0, h]) we_slab([w * 0.55, d * 0.55, 7.5]);
                translate([w * 0.12, 0, h + 7.5]) cylinder(r1 = 0.65, r2 = 0.15, h = 18.0, $fn = 6);
            }
        }
    }
}

module we_road_ice_bridge(length = 48, deck_z = 5.4, winch = true)
{
    // 沿 X 跨越（桥宽 12 m），桥墩深扎至 z = -6 m 适应雪谷起伏
    gk_flatten()
    {
        // 光滑黑冰路面（极低摩擦力视觉语言）
        we_m_ice(we_ICE(), s = 4.2)
            translate([0, 0, deck_z]) we_boxc([length, 11.6, 0.88]);
        // 桥体混凝土纵梁与两侧防撞护栏
        we_m_frost(we_CONC(), s = 3.8)
        {
            translate([0, 0, deck_z - 0.82]) we_boxc([length, 10.2, 0.95]);
            for (sy = [-5.85, 5.85])
                translate([0, sy, deck_z + 0.62]) we_boxc([length, 0.55, 0.92]);
            // 4 根双排深埋桥墩
            for (dx = [-length * 0.36, length * 0.36], sy = [-3.6, 3.6])
                translate([dx, sy, (deck_z - 6.8) * 0.5]) we_boxc([2.2, 2.2, deck_z + 6.4]);
        }
        // 护栏端部暖橙警示灯
        we_m_emit(we_LAMP_WARM(), e = 16.0)
        {
            for (sy = [-5.85, 5.85])
                translate([-length * 0.48, sy, deck_z + 1.25]) sphere(r = 0.22, $fn = 8);
        }
    }
}

module we_prop_pylon(winch = true)
{
    // 四腿内收极地高压桁架电塔（rx 与 py 同号，ry 与 px 反号 -> 严格上窄下宽！）
    h = 24.0;
    tl = 6.2;
    r0 = 2.05;
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 2.8)
        {
            // 四腿底座混凝土墩（严格对齐腿底落点 r_base = r0 + (h/2)*tan(tl) ≈ 3.35）
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 3.35, sy * 3.35, 0]) we_slab([1.25, 1.25, 1.15]);
            // 4 根主内收角钢腿
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * r0, sy * r0, h * 0.5])
                    rotate([sy * tl, sx * -tl, 0]) we_boxc([0.36, 0.36, h]);
            // 随塔身收分的 4 层圈梁（rz = r0 + (h/2 - z) * tan(tl)）
            for (z = [5.0, 10.5, 16.0, 21.5])
            {
                rz = r0 + (h * 0.5 - z) * tan(tl);
                for (sy = [-1, 1])
                    translate([0, sy * rz, z]) we_boxc([rz * 2.05, 0.24, 0.24]);
                for (sx = [-1, 1])
                    translate([sx * rz, 0, z]) we_boxc([0.24, rz * 2.05, 0.24]);
            }
            // 上下两层高压导线横担
            translate([0, 0, 17.6]) we_boxc([10.4, 0.55, 0.55]);
            translate([0, 0, 22.0]) we_boxc([7.8, 0.48, 0.48]);
        }
        // 底部警示绞盘挂环带
        we_m_paint(we_HAZARD())
            translate([0, 0, 2.2]) we_boxc([5.8, 0.28, 0.28]);
        // 横担两端的悬垂绝缘子串（导线挂在下端：下层 ±5.0 / z 16.3，上层 ±3.7 / z 20.7，见 we_power_span）
        we_m_glass()
        {
            for (sx = [-5.0, 5.0])
                for (k = [0 : 3]) translate([sx, 0, 17.0 - k * 0.22]) cylinder(r = 0.2, h = 0.1, $fn = 8);
            for (sx = [-3.7, 3.7])
                for (k = [0 : 3]) translate([sx, 0, 21.4 - k * 0.22]) cylinder(r = 0.2, h = 0.1, $fn = 8);
        }
        we_m_steel(we_STEELD(), s = 1.0)
        {
            for (sx = [-5.0, 5.0]) translate([sx, 0, 16.3]) cylinder(r = 0.05, h = 1.1, $fn = 4);
            for (sx = [-3.7, 3.7]) translate([sx, 0, 20.7]) cylinder(r = 0.05, h = 1.1, $fn = 4);
        }
        // 塔顶航空警示暖橙灯
        we_m_emit(we_LAMP_WARM(), e = 24.0)
            translate([0, 0, h + 0.45]) sphere(r = 0.42, $fn = 8);
    }
}

module we_prop_light_mast(winch = true)
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 2.0)
            we_slab([1.4, 1.4, 1.1]);
        we_m_steel(we_STEEL(), s = 2.0)
        {
            translate([0, 0, 1.0]) cylinder(r1 = 0.28, r2 = 0.16, h = 11.2, $fn = 8);
            translate([0, 0, 12.2]) we_boxc([2.6, 0.32, 0.32]);
        }
        we_m_paint(we_HAZARD())
            translate([0, 0, 2.0]) cylinder(r = 0.30, h = 0.35, $fn = 8);
        we_m_emit(we_LAMP_COLD(), e = 30.0)
        {
            translate([-0.95, 0, 11.95]) we_boxc([0.55, 0.38, 0.22]);
            translate([0.95, 0, 11.95]) we_boxc([0.55, 0.38, 0.22]);
        }
    }
}

module we_prop_boulder(seed = 1, winch = true)
{
    // 粗犷覆雪冻岩（多块错落叠加，可做天然绞盘锚点）
    sx = we_rndr(seed + 1, 2.8, 4.4);
    sy = we_rndr(seed + 2, 2.4, 3.8);
    sz = we_rndr(seed + 3, 2.0, 3.2);
    gk_flatten()
    {
        we_m_frost(we_ROCK(), s = 2.4)
        {
            translate([0, 0, sz * 0.42]) rotate([8, -11, we_rnd(seed + 4, 180)])
                scale([sx, sy, sz]) sphere(r = 0.55, $fn = 8);
            translate([sx * 0.32, -sy * 0.22, sz * 0.28]) rotate([-12, 16, 45])
                scale([sx * 0.65, sy * 0.65, sz * 0.65]) sphere(r = 0.50, $fn = 8);
        }
        // 岩顶风积雪帽
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, 0, sz * 0.78]) scale([sx * 0.72, sy * 0.68, sz * 0.26]) sphere(r = 0.52, $fn = 8);
    }
}

// ============================================================================
// 7. L3 宇宙天幕：木星与领航员国际空间站
// ============================================================================

module we_sky_jupiter(collision = "none")
{
    gk_flatten()
    {
        // 主气态行星球体 + 程序化水平风暴云带（温和自发光模拟太阳背照反射）
        gk_material([1.0, 1.0, 1.0], emission = 1.35)
            gk_texture(we_tex_jupiter(), scale = 2400.0, relief = 0.05)
                sphere(r = 1480, $fn = 36);
        // 大红斑外涡与核心
        we_m_emit([0.66, 0.30, 0.18], e = 1.65)
            translate([-220, -1410, -180]) scale([1.65, 0.22, 0.88]) sphere(r = 265, $fn = 20);
        we_m_emit([0.76, 0.38, 0.22], e = 1.85)
            translate([-210, -1452, -175]) scale([1.15, 0.16, 0.58]) sphere(r = 165, $fn = 16);
    }
}

module we_sky_station(collision = "none")
{
    gk_flatten()
    {
        // 领航员空间站离心环 + 径向辐条 + 中轴居住对接舱 + 太阳能翼板
        we_m_emit([0.56, 0.64, 0.75], e = 2.4)
        {
            difference()
            {
                cylinder(r = 98, h = 16, center = true, $fn = 32);
                cylinder(r = 74, h = 22, center = true, $fn = 32);
            }
            // 4 根径向连接辐条
            for (k = [0 : 3])
                rotate([0, 0, k * 90]) we_boxc([172, 10, 10]);
            // 中轴主体与推进段
            cylinder(r = 14, h = 180, center = true, $fn = 14);
            translate([0, 0, -68]) cylinder(r1 = 22, r2 = 14, h = 42, center = true, $fn = 14);
        }
        // 太阳能电池翼板
        we_m_emit([0.16, 0.28, 0.48], e = 1.8)
        {
            for (sx = [-1, 1])
                translate([sx * 82, 0, -56]) we_boxc([110, 26, 2.5]);
        }
        // 标志性红光 AI 镜头导航灯
        we_m_emit(we_LAMP_RED(), e = 28.0)
            translate([0, 0, 96]) sphere(r = 6.2, $fn = 12);
    }
}

// ============================================================================
// 8. 目标长镜头核心工业与宇宙巨构（对应视频 00:02..00:55 全流程调度）
// ============================================================================

// Beat 2 (t=5-10s): 极地矿坑高耸斜拉塔吊/吊臂（全带 winch = true 绞盘锚点）
//   swing / swing_period / swing_phase：上塔（吊臂 + 配重 + 司机室）绕塔身往复回转的摆角（度）、周期（秒）、相位（度）
module we_prop_crane(h = 46, jib = 34, yaw = 0, winch = true, swing = 0, swing_period = 40, swing_phase = 0)
{
    gk_flatten()
    {
        // 重型混凝土承台底座（底面 z = 0）
        we_m_frost(we_CONC(), s = 3.0)
            we_slab([4.6, 4.6, 2.2]);
        // 警示黄绞盘挂环带
        we_m_paint(we_HAZARD())
            translate([0, 0, 2.3]) we_boxc([4.2, 4.2, 0.35]);
        // 桁架主塔身（4 角立柱 + 节段横撑）
        we_m_steel(we_STEEL(), s = 4.0)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 1.15, sy * 1.15, h * 0.5 + 1.0]) we_boxc([0.34, 0.34, h]);
            for (z = [6 : 7 : h])
            {
                translate([0, -1.15, z]) we_boxc([2.4, 0.22, 0.22]);
                translate([0,  1.15, z]) we_boxc([2.4, 0.22, 0.22]);
                translate([-1.15, 0, z]) we_boxc([0.22, 2.4, 0.22]);
                translate([ 1.15, 0, z]) we_boxc([0.22, 2.4, 0.22]);
            }
        }
    }
    rotate([0, 0, yaw])
        we_part_crane_top(h = h, jib = jib, anim_swing = swing, anim_period = swing_period, anim_phase = swing_phase,
                          collision = "none");
}

// 塔吊回转上塔：局部原点 = 塔身轴线底部，绕 SCAD Z 回转；吊臂沿 +X
module we_part_crane_top(h = 46, jib = 34, anim_swing = 0, anim_period = 40, anim_phase = 0, anim_axis = "z",
                         collision = "none")
{
    // 吊钩滑车挂在吊臂下沿（吊臂在 0.78 跨处的高度减去半高）
    ty = h + 1.0 + jib * (0.13 + 0.32 * tan(16)) - 1.3;
    gk_flatten()
    {
        we_m_steel([0.36, 0.39, 0.43], s = 4.0)
        {
            // 塔尖拉索桅杆
            translate([0, 0, h + 4.5]) we_boxc([1.8, 1.8, 7.0]);
            // 前倾长吊臂（沿 +X，微仰 16°）
            translate([jib * 0.46, 0, h + 1.0 + jib * 0.13])
                rotate([0, -16, 0]) we_boxc([jib, 1.75, 1.85]);
            // 后平衡臂与配重块
            translate([-11.0, 0, h + 0.6]) we_boxc([16.0, 1.65, 1.55]);
            translate([-17.5, 0, h - 0.6]) we_boxc([4.2, 3.2, 2.6]);
            // 顶端斜拉钢索
            translate([jib * 0.40, 0, h + 6.0]) rotate([0, 14, 0]) we_boxc([jib * 0.85, 0.16, 0.16]);
            // 垂吊起吊钢索（滑车 → 吊钩）
            translate([jib * 0.78, 0, (ty + h * 0.21) * 0.5]) we_boxc([0.16, 0.16, ty - h * 0.21]);
        }
        // 醒目明黄司机操纵室 + 红光航空障碍灯 + 探照白灯
        we_m_paint(we_HAZARD())
            translate([1.9, 1.65, h - 1.2]) we_boxc([2.6, 1.8, 2.5]);
        we_m_emit(we_LAMP_RED(), e = 28.0)
        {
            translate([0, 0, h + 8.4]) sphere(r = 0.55, $fn = 8);
            translate([jib * 0.92, 0, h + 1.2 + jib * 0.26]) sphere(r = 0.48, $fn = 8);
        }
        we_m_emit(we_LAMP_COLD(), e = 24.0)
            translate([6.0, 0, h - 0.8]) we_boxc([0.8, 1.4, 0.45]);
        // 吊钩滑车与吊钩
        we_m_paint(we_HAZARD())
            translate([jib * 0.78, 0, h * 0.21]) we_boxc([0.9, 0.7, 1.1]);
        we_m_steel(we_STEELD(), s = 1.5)
            translate([jib * 0.78, 0, ty]) we_boxc([1.6, 2.1, 0.7]);
    }
}

// Beat 3 (t=9-18s): 超巨型斗轮挖掘机（Bucket-Wheel Excavator，视频核心巨物！）
//   scale_k    : 整机缩放（矿坑主机 1.6 ≈ 履带高 10 m、拱门净空 15 m、斗轮直径 40 m）
//   boom_pitch : 斗轮长臂仰角（度），斗轮毂始终落在长臂 90% 处
//   slew       : 上部回转体（长臂 + 配重 + 主塔）相对履带底盘的回转角；履带隧道始终沿局部 +X，
//                镜头可贴地沿 +X 从两排履带之间穿过，同时从侧面看到长臂剪影。
//   wheel_spin : 斗轮转速（度/秒，负值 = 外侧斗齿向上挖掘）；slew_swing / slew_period：上部回转体
//                绕回转中心的往复摆角与周期（0 = 不摆）。三层节点：履带底盘（本节点）→ 回转体 → 斗轮。
module we_mega_bwe(scale_k = 1.0, boom_pitch = 26, slew = 0, wheel_spin = -10, slew_swing = 0, slew_period = 48,
                   collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            // 1. 双排超巨型门式履带底盘（中间留出 18 m 宽 × 9.2 m 高大拱门）
            we_m_steel(we_STEELD(), s = 6.0)
            {
                for (sy = [-12.5, 12.5])
                {
                    translate([0, sy, 3.3]) we_boxc([32.0, 5.4, 6.4]);
                    translate([15.5, sy, 3.3]) rotate([90, 0, 0]) cylinder(r = 3.3, h = 5.6, center = true, $fn = 12);
                    translate([-15.5, sy, 3.3]) rotate([90, 0, 0]) cylinder(r = 3.3, h = 5.6, center = true, $fn = 12);
                    for (tx = [-13.5 : 3.0 : 13.5])
                    {
                        translate([tx, sy, 0.15]) we_boxc([1.15, 5.8, 0.35]);
                        translate([tx, sy, 6.55]) we_boxc([1.15, 5.8, 0.35]);
                    }
                    for (tx = [-8.0, 8.0])
                        translate([tx, sy, 8.5]) we_boxc([3.8, 4.4, 5.2]);
                }
                // 门式承重横桥（底面 z = 9.4 m）+ 底面检修舱口圈
                translate([0, 0, 11.4]) we_boxc([20.0, 31.0, 4.0]);
            }
            // 履带内侧的巨型负重轮（镜头贴地穿越拱门时左右压过来的大轮子）
            we_m_steel([0.30, 0.31, 0.32], s = 3.0)
            {
                for (sy = [-9.6, 9.6], tx = [-11.0 : 4.4 : 11.0])
                    translate([tx, sy, 3.0]) rotate([90, 0, 0]) cylinder(r = 2.1, h = 0.9, center = true, $fn = 14);
            }
            we_m_paint(we_HAZARD())
            {
                for (sy = [-9.15, 9.15], tx = [-11.0 : 4.4 : 11.0])
                    translate([tx, sy, 3.0]) rotate([90, 0, 0]) cylinder(r = 0.7, h = 0.12, center = true, $fn = 8);
            }
            we_m_paint(we_DARK())
            {
                for (hx = [-6.0, 0.0, 6.0], hy = [-8.0, 0.0, 8.0])
                    translate([hx, hy, 9.36]) cylinder(r = 1.7, h = 0.1, center = true, $fn = 12);
            }
            we_m_emit(we_LAMP_WARM(), e = 18.0)
            {
                for (sy = [-8.5, 8.5])
                {
                    translate([10.5, sy, 9.2]) we_boxc([1.4, 1.2, 0.7]);
                    translate([-10.5, sy, 9.2]) we_boxc([1.4, 1.2, 0.7]);
                }
            }
        }
    }
    scale([scale_k, scale_k, scale_k]) rotate([0, 0, slew])
        we_part_bwe_upper(boom_pitch = boom_pitch, wheel_spin = wheel_spin, anim_swing = slew_swing,
                          anim_period = slew_period, collision = "none");
}

// 斗轮机上部回转体（局部原点 = 回转中心，未缩放的整机坐标）：主塔、长臂、配重、拉杆与灯；斗轮另成子节点
module we_part_bwe_upper(boom_pitch = 26, wheel_spin = -10, anim_swing = 0, anim_period = 48, anim_axis = "z",
                         collision = "none")
{
    p = boom_pitch;
    bl = 68.0;
    pv = [1.4, 0, 20.1];
    dir = [cos(p), 0, sin(p)];
    bc = pv + dir * (bl * 0.5);
    wc = pv + dir * (bl * 0.905);
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 6.0)
        {
            // 巨型回转支承环 + 中心立柱主塔（高 62 m）
            translate([0, 0, 13.4]) cylinder(r = 8.4, h = 5.2, $fn = 14);
            for (sx = [-3.8, 3.8], sy = [-3.8, 3.8])
                translate([sx, sy, 40.0]) we_boxc([1.35, 1.35, 48.0]);
            for (tz = [22, 32, 42, 52, 62])
            {
                translate([0, -3.8, tz]) we_boxc([8.6, 0.9, 0.9]);
                translate([0,  3.8, tz]) we_boxc([8.6, 0.9, 0.9]);
                translate([-3.8, 0, tz]) we_boxc([0.9, 8.6, 0.9]);
                translate([ 3.8, 0, tz]) we_boxc([0.9, 8.6, 0.9]);
            }
            // 回转平台司机室/电气舱
            translate([-6.5, 0, 20.5]) we_boxc([9.0, 11.0, 5.5]);
        }
        // 2. 68 m 桁架斗轮长臂（沿 +X，仰角 boom_pitch）
        we_m_steel([0.26, 0.30, 0.35], s = 6.5)
        {
            translate(bc) rotate([0, -p, 0])
            {
                for (sy = [-3.4, 3.4], sz = [-2.8, 2.8])
                    translate([0, sy, sz]) we_boxc([bl, 0.95, 0.95]);
                for (bx = [-30 : 6.0 : 30])
                {
                    translate([bx, 0, -2.8]) we_boxc([0.75, 7.2, 0.75]);
                    translate([bx, 0,  2.8]) we_boxc([0.75, 7.2, 0.75]);
                    for (sy = [-3.4, 3.4])
                    {
                        translate([bx, sy, 0]) we_boxc([0.75, 0.75, 5.8]);
                        translate([bx + 3.0, sy, 0]) rotate([0, 42, 0]) we_boxc([0.45, 0.45, 7.4]);
                    }
                }
                translate([0, 0, -1.6]) we_boxc([bl - 2.0, 3.6, 0.65]);
            }
            for (sy = [-2.8, 2.8])
                we_link([0, sy, 64.0], wc + [0, sy, 4.0], 0.32, 6);
            // 后部配重桁架与混凝土巨型配重块（沿 -X）
            translate([-25.0, 0, 27.0]) rotate([0, 14, 0]) we_boxc([46.0, 5.4, 4.4]);
            translate([-45.0, 0, 21.5]) we_boxc([10.0, 9.5, 8.8]);
            for (sy = [-2.6, 2.6])
                we_link([0, sy, 64.0], [-44.0, sy, 26.0], 0.32, 6);
        }
        // 长臂上的矿石输送带（深黑矿料）
        we_m_frost([0.10, 0.11, 0.13], s = 2.0)
            translate(bc + [0, 0, 0.6]) rotate([0, -p, 0]) we_boxc([bl - 6.0, 2.6, 0.5]);
        // 巨兽作业警示红灯 + 长臂暖橙工地照明灯带
        we_m_emit(we_LAMP_RED(), e = 24.0)
        {
            translate([0, 0, 64.5]) sphere(r = 0.85, $fn = 8);
            translate(wc + [0, 0, 13.8]) sphere(r = 0.75, $fn = 8);
            translate([-45.0, 0, 26.4]) sphere(r = 0.7, $fn = 8);
        }
        we_m_emit(we_LAMP_WARM(), e = 18.0)
        {
            for (s = [0.12 : 0.13 : 0.86])
                translate(pv + dir * (bl * s) + [0, 0, 3.4]) we_boxc([1.6, 5.2, 0.55]);
        }
    }
    translate(wc) we_part_bwe_wheel(anim_spin = wheel_spin, collision = "none");
}

// 16 斗旋转斗轮（直径 25 m，未缩放）：局部原点 = 轮毂，轮轴沿 SCAD Y
module we_part_bwe_wheel(anim_spin = -10, anim_axis = "y", collision = "none")
{
    gk_flatten()
    {
        we_m_steel([0.24, 0.27, 0.31], s = 5.0)
        {
            difference()
            {
                rotate([90, 0, 0]) cylinder(r = 12.6, h = 3.0, center = true, $fn = 20);
                rotate([90, 0, 0]) cylinder(r = 8.6, h = 3.8, center = true, $fn = 20);
            }
            rotate([90, 0, 0]) cylinder(r = 2.8, h = 5.6, center = true, $fn = 12);
            for (k = [0 : 7])
                rotate([0, k * (180 / 8), 0]) we_boxc([23.0, 1.15, 1.15]);
        }
        we_m_steel(we_STEELD(), s = 3.0)
        {
            for (k = [0 : 15])
                rotate([0, k * (360 / 16), 0])
                    translate([13.5, 0, 0]) rotate([0, 24, 0]) we_boxc([2.8, 3.6, 2.0]);
        }
        we_m_paint(we_HAZARD())
        {
            for (k = [0 : 15])
                rotate([0, k * (360 / 16), 0])
                    translate([14.5, 0, 0.45]) rotate([0, 24, 0]) we_boxc([0.85, 3.65, 0.65]);
        }
        // 斗齿：每只铲斗外缘一排短齿（转动时一圈闪过的锯齿剪影）
        we_m_steel([0.40, 0.42, 0.45], s = 1.5)
        {
            for (k = [0 : 15], ty = [-1.2, 0, 1.2])
                rotate([0, k * (360 / 16), 0]) translate([15.0, ty, 0.9]) rotate([0, 24, 0]) we_boxc([0.9, 0.35, 0.35]);
        }
        // 卸料溜槽圈（轮内侧的环形挡板）
        we_m_steel(we_STEELD(), s = 3.0)
            translate([0, 1.9, 0]) rotate([90, 0, 0]) difference()
            {
                cylinder(r = 8.9, h = 0.6, center = true, $fn = 20);
                cylinder(r = 7.6, h = 1.0, center = true, $fn = 20);
            }
    }
}

// Beat 4 (t=18-23s): 巨型矿石斜坡传送带通道（带醒目双排红/蓝导引灯带，沿 +Y 上坡直通行星发动机）
//   pier：桥墩从局部原点向下伸出的深度（坑内斜坡段默认 14 m 即没入坑底；架空平段按离地高度加大）
//   flow：槽道矿料沿局部 +Y（上坡方向）流动的速度（米/秒，0 = 静止）
module we_bldg_conveyor(length = 240, slope = 12, pier = 14, winch = true, flow = 3.0)
{
    gk_flatten()
    {
        rotate([slope, 0, 0])
        {
            // 重型混凝土+装甲钢双轨槽道与两侧护栏墙
            we_m_frost(we_CONC(), s = 7.0)
            {
                translate([0, length * 0.5, 5.4]) we_boxc([16.8, length, 2.4]);
                for (sx = [-8.2, 8.2])
                    translate([sx, length * 0.5, 9.0]) we_boxc([1.6, length, 5.0]);
            }
            we_m_steel(we_STEELD(), s = 6.0)
            {
                // 顶部周期性龙门桁架框
                for (ly = [10 : 20 : length - 6])
                {
                    translate([0, ly, 12.2]) we_boxc([17.6, 1.2, 1.1]);
                    for (sx = [-8.2, 8.2])
                        translate([sx, ly, 11.4]) we_boxc([1.8, 1.2, 2.2]);
                }
            }
            // 廊道内部满载深黑矿石双股传输带与中央分隔脊
            we_m_frost([0.09, 0.10, 0.12], s = 5.0)
                translate([0, length * 0.5, 7.2]) we_boxc([13.2, length - 1.0, 1.2]);
            we_m_steel(we_STEEL(), s = 4.0)
                translate([0, length * 0.5, 8.0]) we_boxc([1.4, length - 1.0, 0.9]);
            // 槽道内双排标志性长条红光导引灯带（精准还原视频 Beat 6 传送带红光轨！）
            we_m_emit(we_LAMP_RED(), e = 24.0)
            {
                for (ly = [8 : 14 : length - 6])
                {
                    translate([-3.8, ly, 8.05]) we_boxc([0.55, 6.5, 0.35]);
                    translate([ 3.8, ly, 8.05]) we_boxc([0.55, 6.5, 0.35]);
                }
            }
            // 两侧护栏外缘冷蓝工控示廓灯
            we_m_emit(we_FLINT_GLW(), e = 16.0)
            {
                for (ly = [12 : 18 : length - 6])
                {
                    translate([-8.8, ly, 11.6]) we_boxc([0.45, 3.8, 0.45]);
                    translate([ 8.8, ly, 11.6]) we_boxc([0.45, 3.8, 0.45]);
                }
            }
        }
        // 下方重型支撑桥墩（深入地下防止悬空）
        we_m_frost(we_CONCD(), s = 6.0)
        {
            for (ly = [16 : 32 : length - 10])
            {
                pz = ly * tan(slope) + 5.2;
                for (sx = [-6.2, 6.2])
                    translate([sx, ly, (pz - pier) * 0.5]) we_boxc([2.6, 2.6, pz + pier]);
            }
        }
    }
    if (flow != 0)
        rotate([slope, 0, 0]) translate([0, 0, 7.8])
            we_part_ore_stream(length = length - 8, lanes = [-5.3, -2.1, 2.1, 5.3], lump = 1.3, anim_slide = flow,
                               anim_repeat = 7.8, collision = "none");
}

// 输送带上流动的矿料：局部原点 = 带面起点，沿 SCAD +Y 排布（每 anim_repeat 米一组 3 块，滑满一组就回绕，
//   看上去是连续流动的料流）。lanes：各股料流的局部 X；lump：块体尺寸。
module we_part_ore_stream(length = 100, lanes = [0], lump = 1.0, anim_slide = 3.0, anim_repeat = 7.8, anim_axis = "y",
                          collision = "none")
{
    n = max(1, floor((length - anim_repeat) / anim_repeat));
    gk_flatten()
    {
        we_m_frost([0.10, 0.11, 0.13], s = 1.2)
        {
            for (li = [0 : len(lanes) - 1], k = [0 : n - 1], j = [0 : 2])
            {
                seed = li * 7 + j * 3;
                translate([lanes[li] + we_rndr(seed + 1, -0.3, 0.3) * lump, (k + j / 3 + we_rndr(seed + 2, 0, 0.12)) * anim_repeat,
                           lump * 0.22])
                    rotate([0, 0, we_rndr(seed + 3, -40, 40)])
                        we_boxc([lump * we_rndr(seed + 4, 0.8, 1.3), lump * we_rndr(seed + 5, 0.7, 1.2),
                                 lump * we_rndr(seed + 6, 0.35, 0.6)]);
            }
        }
        we_m_snow(we_SNOW(), s = 1.2)
        {
            for (li = [0 : len(lanes) - 1], k = [0 : n - 1])
                translate([lanes[li], (k + 0.5) * anim_repeat, lump * 0.45]) we_boxc([lump * 0.6, lump * 0.7, lump * 0.12]);
        }
    }
}

// Beat 5 (t=24-27s): 穿过高空云海雾层时的立体低模云团环
module we_sky_cloud_ring(collision = "none")
{
    gk_flatten()
    {
        gk_material([0.40, 0.41, 0.44], roughness = 1.0)
        {
            for (k = [0 : 17])
            {
                ang = k * (360 / 18);
                rad = 290 + (k % 3) * 95;
                cz = ((k % 4) - 1.5) * 34;
                rotate([0, 0, ang])
                    translate([rad, 0, cz])
                        scale([1.45, 1.25, 0.50]) sphere(r = 120 + (k % 3) * 26, $fn = 12);
            }
        }
    }
}

// Beat 6 (t=27-31s): 巨型行星发动机俯视炽橙环形喷口（12 辐射桁架清晰不爆白 + 翻滚云环 + 蓝白冲天光束！）
module we_mega_nozzle(collision = "none", clouds = true, plasma_meshes = true)
{
    gk_flatten()
    {
        // 1. 外围重型深钢环形喷口壁（直径 548 m）。井口高出炉膛约 155 m：参考片里斜俯视时远侧的橙色内壁
        //    与炉膛几乎一样高，喷口是一口深井而不是浅盘。钢壁是错缝耐热板：回火色斑带、积碳流痕
        we_m_heat(48.0, seed = 1, cylinder_radius = 253)
            translate([0, 0, 35]) difference()
            {
                cylinder(r = 274, h = 170, center = true, $fn = 36);
                cylinder(r = 232, h = 186, center = true, $fn = 36);
            }
        we_m_heat(48.0, seed = 1)
        {
            // 内壁 36 条竖向深钢散热导流隔板（与炽橙壁面形成清晰明暗条纹！）+ 36 条较薄的中间隔板
            for (k = [0 : 35])
                rotate([0, 0, k * 10])
                    translate([228, 0, 40]) we_boxc([10, 6.5, 156]);
            for (k = [0 : 35])
                rotate([0, 0, k * 10 + 5])
                    translate([226.5, 0, 40]) we_boxc([6, 2.6, 156]);
        }
        // 井沿两道倒角装甲。内圈对齐 36 根隔板，外圈以半个扇区错缝。
        we_m_ring_plates([0.36, 0.30, 0.25], [0.075, 0.056, 0.048], 242, 12, 3, seed = 1)
            rotate_extrude($fn = 72)
                polygon([[233.8, 119.5], [249.5, 119.5], [249.5, 122.3], [248.4, 123.25],
                         [235.1, 123.25], [233.8, 122.2]]);
        we_m_ring_plates([0.30, 0.34, 0.39], [0.055, 0.066, 0.081], 262, 12, 6, phase = 1 / 12, seed = 2)
            rotate_extrude($fn = 72)
                polygon([[251.2, 119.5], [272.5, 119.5], [272.5, 123.2], [271.1, 124.6],
                         [252.6, 124.6], [251.2, 123.2]]);
        // 外圈压扣与外挑检修走廊。
        we_m_metal([0.18, 0.21, 0.24], r = 0.58)
            for (k = [0 : 23])
                rotate([0, 0, k * 15 + 1.0])
                    rotate_extrude(angle = 3, $fn = 72)
                        polygon([[266, 123.9], [273.5, 122], [273.5, 126], [270.5, 128], [266, 128]]);
        we_m_ring_plates([0.25, 0.29, 0.32], [0.055, 0.064, 0.075], 277.5, 12, 6, seed = 3)
            translate([0, 0, 104]) difference()
            {
                cylinder(r = 284, h = 4, center = true, $fn = 72);
                cylinder(r = 271, h = 6, center = true, $fn = 72);
            }
        we_m_heat(48.0, seed = 1)
            for (k = [0 : 35])
                rotate([0, 0, k * 10 + 5]) translate([277.5, 0, 96]) we_boxc([11, 2.5, 14]);
        // 井沿外侧一圈冷却总管（深色粗管，每 30° 一个法兰）
        we_m_grime([0.13, 0.13, 0.14], s = 12)
        {
            translate([0, 0, 86]) rotate_extrude($fn = 72) translate([278.5, 0]) circle(r = 4.2, $fn = 8);
            for (k = [0 : 11])
                rotate([0, 0, k * 30 + 15]) translate([278.5, 0, 86]) rotate([90, 0, 0]) cylinder(r = 5.6, h = 3, center = true, $fn = 8);
        }
        // 2. 内部深红熔融炉膛底盘（压低亮度避免过曝，突出 12 道辐射桁架剪影！）
        we_m_emit([0.92, 0.28, 0.08], e = 1.6)
            translate([0, 0, -34]) cylinder(r = 232, h = 14, $fn = 32);
        // 炉膛两圈同心深钢炉排梁，压在发光底盘上
        for (r = [100, 190])
            we_m_ring_plates([0.31, 0.26, 0.22], [0.055, 0.043, 0.04], r, 12, 2, seed = 3)
                translate([0, 0, -19.5]) difference()
                {
                    cylinder(r = r + 1.6, h = 3, center = true, $fn = 48);
                    cylinder(r = r - 1.6, h = 4, center = true, $fn = 48);
                }
        // 3. 珊瑚橙热辐射内衬：两道轴向错缝的耐热板，中间露出一条薄的隔热槽。
        for (band = [[-35, 43, 0], [44.4, 115, 1 / 6]])
            we_m_emit([0.95, 0.40, 0.22], e = 2.0)
                gk_texture(we_tex_ring_plates(3, band[2], 5), palette = [[1, 0.99, 0.97], [0.62, 0.50, 0.44]],
                           scale = 2 * PI * 226 / 12, cylinder_radius = 226, polar_caps = true, relief = 0)
                    rotate_extrude($fn = 36) translate([226, band[0]]) square([5, band[1] - band[0]]);
        // 4. 12 根标志性奶白金辐射承力桁架 + 双层同心导流环 + 深钢顶部结构翼缘
        we_m_emit([1.0, 0.80, 0.60], e = 2.4)
        {
            for (k = [0 : 11])
                rotate([0, 0, k * 30])
                    translate([118, 0, -10]) we_boxc([216, 11, 14]);
            difference()
            {
                cylinder(r = 154, h = 12, center = true, $fn = 32);
                cylinder(r = 140, h = 18, center = true, $fn = 32);
            }
            difference()
            {
                cylinder(r = 80, h = 14, center = true, $fn = 24);
                cylinder(r = 62, h = 20, center = true, $fn = 24);
            }
            // 中央等离子点火发射井亮环
            translate([0, 0, -14]) cylinder(r = 40, h = 18, $fn = 20);
        }
        we_m_steel(we_STEELD(), s = 24.0)
        {
            // 12 根辐条上表面深钢加强盖板，赋予极强硬表面工业层次
            for (k = [0 : 11])
                rotate([0, 0, k * 30])
                    translate([126, 0, -1]) we_boxc([200, 5.5, 5.5]);
        }
        // 12 根次级径向梁（主辐条之间、低于主辐条）+ 外圈深钢环梁：参考片俯视时辐条之间的梯形框格
        we_m_heat(20.0, seed = 3)
            for (k = [0 : 11])
                rotate([0, 0, k * 30 + 15]) translate([135, 0, -14.5]) we_boxc([186, 5, 6]);
        we_m_ring_plates([0.31, 0.26, 0.22], [0.055, 0.043, 0.04], 200, 12, 3, phase = 1 / 6, seed = 3)
            translate([0, 0, -12]) difference()
            {
                cylinder(r = 204, h = 8, center = true, $fn = 48);
                cylinder(r = 196, h = 10, center = true, $fn = 48);
            }
        // 井沿与辐条上的暖色作业灯（让俯视时的硬边带一圈细碎光点）
        we_m_emit(we_LAMP_WARM(), e = 10.0)
        {
            for (k = [0 : 71])
                if (k % 3 != 0)
                    rotate([0, 0, k * 5 + 2.5]) translate([236.5, 0, 125.0]) we_boxc([1.6, 2.4, 1.2]);
            // 辐条深钢盖板上的导航灯（避开两道导流环）
            for (k = [0 : 11], r = [50, 100, 120, 175, 210])
                rotate([0, 0, k * 30]) translate([r, 0, 2.25]) we_boxc([1.2, 1.6, 1.2]);
        }
        // 独立预览保留几何光丝。长镜头使用有透射渐变的实时喷流。
        if (plasma_meshes)
        {
            for (k = [0 : 79])
            {
                ang = k * 137.508;
                rr = 40 + 185 * sqrt((k + 0.5) / 80);
                len = we_rndr(k * 13 + 3, 900, 2300);
                rad = we_rndr(k * 13 + 5, 0.6, 1.7);
                rotate([0, 0, ang]) translate([rr, 0, -20])
                {
                    we_m_emit([0.95, 0.74, 0.92], e = 2.2)
                        cylinder(r1 = rad, r2 = rad * 0.25, h = len, $fn = 6);
                    we_m_emit([1.0, 0.86, 0.70], e = 16.0)
                        cylinder(r1 = rad * 1.8, r2 = rad * 0.9, h = 14, $fn = 6);
                }
            }
            we_m_emit([0.80, 0.78, 1.0], e = 1.6)
                translate([0, 0, 20]) cylinder(r1 = 12, r2 = 6, h = 2500, $fn = 12);
            we_m_emit(we_PLUME_IN(), e = 2.5)
                translate([0, 0, 24]) cylinder(r1 = 10, r2 = 5.5, h = 2600, $fn = 12);
        }
    }
    if (clouds) we_sky_nozzle_clouds();
}

module we_sky_nozzle_clouds(collision = "none")
{
    // 环抱井口的几何云海，用于关闭体积云时的对照和回退。
    //    参考片 t≈26-29 s：云团贴着井口外壁翻涌，
    //    顶部高出井沿，把近侧钢壁整个盖住；受光顶面亮灰、背光处深灰；外圈连成铺到 r ≈ 650 m 的云海
    // 5a. 内圈 48 团，每团一个主云球 + 3 个高低错落的副云球，球心压在钢壁外侧；受光面亮灰、背光深灰
    gk_flatten()
    {
        gk_material([0.36, 0.365, 0.38], roughness = 1.0)
        {
            for (k = [0 : 47])
            {
                rad = 26 + we_rndr(k * 7 + 1, 0, 22);
                rr = 268 + rad * 0.95 + we_rndr(k * 7 + 2, 0, 12);
                ang = k * 7.5 + we_rndr(k * 7 + 4, -3, 3);
                // 每 6 团里有一团翻成高耸的云塔（参考片井口两侧高出井沿的积云）
                cz = 116 + we_rndr(k * 7 + 3, -6, 16) + (k % 6 == 2 ? 30 + we_rndr(k * 7 + 6, 0, 24) : 0);
                rotate([0, 0, ang]) translate([rr, 0, cz]) rotate([0, 0, we_rnd(k * 7 + 5, 180)])
                {
                    scale([1.3, 1.15, 0.78]) sphere(r = rad, $fn = 12);
                    for (j = [0 : 2])
                        rotate([0, 0, j * 120 + we_rnd(k * 7 + j, 60)])
                            translate([rad * 0.62, 0, rad * we_rndr(k * 11 + j, 0.15, 0.45)])
                                scale([1.0, 0.95, 0.82]) sphere(r = rad * we_rndr(k * 13 + j, 0.45, 0.7), $fn = 12);
                }
            }
        }
    }
    // 5b. 外圈 90 团扁平云堆，越往外越低，连成云海
    gk_flatten()
    {
        gk_material([0.34, 0.345, 0.36], roughness = 1.0)
        {
            for (k = [0 : 89])
            {
                rad = 36 + we_rndr(k * 7 + 1, 0, 44);
                rr = 330 + 320 * sqrt((k + 0.5) / 90) + we_rndr(k * 7 + 2, -20, 20);
                cz = 62 + we_rndr(k * 7 + 3, 0, 64) - (rr - 330) * 0.06;
                rotate([0, 0, k * 137.508]) translate([rr, 0, cz]) rotate([0, 0, we_rnd(k * 7 + 5, 180)])
                {
                    scale([1.4, 1.2, 0.62]) sphere(r = rad, $fn = 12);
                    for (sy = [-1, 1])
                        translate([rad * 0.2, sy * rad * 0.8, rad * 0.2]) scale([1.15, 1.05, 0.7])
                            sphere(r = rad * 0.64, $fn = 12);
                }
            }
        }
    }
}

// Beat 7-9 (t=30-43s): 一颗连续的地球（局部原点 = 球心，半径 R）。
//   平流层贴地平线 → 俯视云海与成片行星发动机光针 → 拉远成完整球体 → 转到背阳面，全程同一个球，
//   不再在两套缩比地球之间换景。光针集中在球顶（+Z）冠区，主光柱从球顶正中射出。
//   地表是独立球面，运行时为它绑定经纬度底图。回退云单独成组，可独立于地表和光针隐藏。
//   冠区的光针、光点和回退云按最近的块中心分块，几何以块中心为原点：
//   GPU 顶点坐标是半精度浮点（最大 65504、相对精度 1/2048），整颗球放在一个节点里时球面 4.6 km
//   处的精度只有 2-4 m，米级粗细的光针和云团会被量化成折线；分块后块内坐标 < 1.5 km。
function we_earth_tiles(n, max_deg) =
    [for (i = [0 : n - 1]) [acos(1 - (1 - cos(max_deg)) * (i + 0.5) / n), i * 137.508]];
function we_argmax(v, i = 0, best = 0) = i >= len(v) ? best : we_argmax(v, i + 1, v[i] > v[best] ? i : best);
function we_earth_tile_of(d, tiles) =
    we_argmax([for (t = tiles) cos(d[0]) * cos(t[0]) + sin(d[0]) * sin(t[0]) * cos(d[1] - t[1])]);
// 光针 k = 1..jets-1、光点 k = 0..dots-1、积云团 k = 0..puffs-1 的球面方向 [倾角, 方位]
function we_earth_jet_dir(k, jets, cap) = [acos(1 - (1 - cos(cap)) * (k + 0.5) / jets), k * 137.508];
function we_earth_dot_dir(k, cap) =
    [we_rndr(k * 29 + 3, 2, cap + 16), we_rndr(k * 29 + 5, 0, 360) + 9 * sin(k * 7.3)];
function we_earth_puff_dir(k, puffs) =
    [acos(1 - (1 - cos(64)) * (k + 0.5) / puffs) + we_rndr(k * 31 + 1, -0.35, 0.35),
     k * 137.508 + we_rndr(k * 31 + 2, -2, 2)];

module we_sky_earth_arc(R = 4600, cap_deg = 58, jets = 300, dots = 900, puffs = 860, tile_n = 40,
                        collision = "none", plasma_meshes = true)
{
    we_sky_earth_surface(R = R);
    if (plasma_meshes)
    {
        gk_flatten()
        {
            translate([0, 0, R - 2])
            {
                we_m_emit([0.28, 0.68, 1.0], e = 11.5)
                    cylinder(r1 = 16, r2 = 6.0, h = 1900, $fn = 14);
                we_m_emit(we_PLUME_IN(), e = 28.0)
                    cylinder(r1 = 6.4, r2 = 2.2, h = 2000, $fn = 10);
                we_m_emit([0.55, 0.88, 1.0], e = 18.0)
                    cylinder(r1 = 34, r2 = 14, h = 30, $fn = 10);
            }
        }
        tiles = we_earth_tiles(tile_n, cap_deg + 18);
        jt = [for (k = [0 : jets - 1]) we_earth_tile_of(we_earth_jet_dir(k, jets, cap_deg), tiles)];
        dt = [for (k = [0 : dots - 1]) we_earth_tile_of(we_earth_dot_dir(k, cap_deg), tiles)];
        for (i = [0 : tile_n - 1])
            rotate([0, tiles[i][0], tiles[i][1]]) translate([0, 0, R])
                we_sky_earth_tile(R = R, tc = tiles[i], cap_deg = cap_deg, jets = jets,
                                  jet_ids = [for (k = [1 : jets - 1]) if (jt[k] == i) k],
                                  dot_ids = [for (k = [0 : dots - 1]) if (dt[k] == i) k]);
    }
    if (puffs > 0) we_sky_earth_clouds(R = R, puffs = puffs, cap_deg = cap_deg, tile_n = tile_n);
}

module we_sky_earth_surface(R = 4600, collision = "none")
{
    gk_crease(20)
        gk_material([0.045, 0.19, 0.40], roughness = 0.9)
            sphere(r = R, $fn = 96);
}

// 地球冠区的一块（局部原点 = 块中心 tc 的球面点，+Z = 球面法线）。
module we_sky_earth_tile(R = 4600, tc = [0, 0], cap_deg = 58, jets = 300,
                         jet_ids = [], dot_ids = [], collision = "none")
{
    // 元素按球心坐标摆放，再整体变换回块的局部坐标
    translate([0, 0, -R]) rotate([0, -tc[0], 0]) rotate([0, 0, -tc[1]])
    gk_flatten()
    {
        // 行星发动机光针：底座蓝白光点 + 细蓝光外束 + 细白芯（沿球面法线射向太空）
        for (k = jet_ids)
        {
            d = we_earth_jet_dir(k, jets, cap_deg);
            len = we_rndr(k * 17 + 1, 120, 360);
            rotate([0, d[0], d[1]]) translate([0, 0, R - 2])
            {
                we_m_emit([0.50, 0.85, 1.0], e = 12.0)
                    cylinder(r1 = 9, r2 = 3.5, h = 30, $fn = 6);
                we_m_emit([0.26, 0.58, 1.0], e = 2.6)
                    cylinder(r1 = 3.4, r2 = 0.7, h = len, $fn = 5);
                we_m_emit(we_PLUME_IN(), e = 7.0)
                    cylinder(r1 = 1.1, r2 = 0.2, h = len * 1.04, $fn = 4);
            }
        }
        // 远看时铺满大地的成片发动机光点（只有底座，没有光束：参考 t≈37 s 俯视满地蓝点）
        for (k = dot_ids)
        {
            d = we_earth_dot_dir(k, cap_deg);
            rotate([0, d[0], d[1]]) translate([0, 0, R - 1])
                we_m_emit([0.42, 0.78, 1.0], e = we_rndr(k * 29 + 7, 8, 16))
                    cylinder(r1 = we_rndr(k * 29 + 9, 4.5, 7.5), r2 = 2.0, h = 28, $fn = 5);
        }
    }
}

// 地球体积云关闭时显示的网格云。按原冠区布局分块，保留海岸与光针。
module we_sky_earth_clouds(R = 4600, collision = "none", puffs = 860, cap_deg = 58, tile_n = 40)
{
    tiles = we_earth_tiles(tile_n, cap_deg + 18);
    pt = [for (k = [0 : puffs - 1]) we_earth_tile_of(we_earth_puff_dir(k, puffs), tiles)];
    for (i = [0 : tile_n - 1])
        rotate([0, tiles[i][0], tiles[i][1]]) translate([0, 0, R])
            we_sky_earth_cloud_tile(R = R, tc = tiles[i], puffs = puffs,
                                    puff_ids = [for (k = [0 : puffs - 1]) if (pt[k] == i) k]);
}

module we_sky_earth_cloud_tile(R = 4600, tc = [0, 0], puffs = 860, puff_ids = [], collision = "none")
{
    translate([0, 0, -R]) rotate([0, -tc[0], 0]) rotate([0, 0, -tc[1]])
    gk_flatten()
    {
        gk_material([0.95, 0.89, 0.79], roughness = 0.95)
            gk_texture("snow", scale = 40.0, relief = 0.2)
            {
                for (k = puff_ids)
                {
                    d = we_earth_puff_dir(k, puffs);
                    rr = we_rndr(k * 31 + 3, 60, 160);
                    rotate([0, d[0], d[1]]) translate([0, 0, R + 4])
                        rotate([0, 0, we_rndr(k * 31 + 4, 0, 180)])
                            gk_puff_normals(strength = 0.6, upBias = 0.15)
                            {
                                scale([1.5, 1.15, 0.5]) sphere(r = rr, $fn = 9);
                                for (j = [0 : 2])
                                {
                                    a = j * 120 + we_rndr(k * 31 + 10 + j, -35, 35);
                                    lr = rr * we_rndr(k * 31 + 20 + j, 0.45, 0.72);
                                    translate([cos(a) * rr * 1.15, sin(a) * rr * 0.8, rr * we_rndr(k * 31 + 30 + j, 0.0, 0.18)])
                                        scale([1.0, 0.9, 0.62]) sphere(r = lr, $fn = 8);
                                }
                            }
                }
            }
    }
}

// Beat 9-10 (t=38-54s): 地球晨昏大气光环（局部原点 = 地球球心，光环法线 = 镜头最终远离地球的方向 view_dir，
//   正好包住远看时的地球轮廓；靠近地球时不显示，由游戏按长镜头时间切换可见性）。
module we_sky_earth_limb(R = 4600, view_dir = [0, -0.55, 0.835], collision = "none")
{
    vd = view_dir / norm(view_dir);
    gk_flatten()
    {
        rotate([0, acos(vd[2]), atan2(vd[1], vd[0])])
        {
            we_m_emit([0.30, 0.62, 1.0], e = 5.5)
                difference()
                {
                    cylinder(r = R * 1.022, h = 12, center = true, $fn = 160);
                    cylinder(r = R * 1.003, h = 20, center = true, $fn = 160);
                }
            we_m_emit([0.70, 0.86, 1.0], e = 9.0)
                difference()
                {
                    cylinder(r = R * 1.007, h = 14, center = true, $fn = 160);
                    cylinder(r = R * 1.001, h = 22, center = true, $fn = 160);
                }
        }
    }
}

// 太阳（局部原点 = 日心）：炽白核心 + 暖色光晕。场景把它放在地球球心 + 太阳方向 × 距离处，
//   游戏用"日心 - 地球球心"反推深空阶段的平行光方向，保证可见太阳与光影一致。
module we_sky_sun(r = 1350, collision = "none")
{
    gk_flatten()
    {
        we_m_emit([1.0, 0.97, 0.90], e = 900.0)
            sphere(r = r, $fn = 16);
        we_m_emit([1.0, 0.86, 0.66], e = 9.0)
            sphere(r = r * 1.7, $fn = 16);
    }
}

// 星海（局部原点 = 星壳球心）：随机星点 + 一条银河密集带；band_normal 为银河大圆的法线，
//   取与最终镜头视线垂直的方向即可让银河斜穿画面。
// star_r 必须 < 60000：GPU 顶点坐标是半精度浮点（最大 65504），更远的星壳在场景里用 scale() 放大节点，
//   不要直接加大 star_r（超出范围的顶点会变成 inf，整层星空不显示）。
module we_sky_stars(star_r = 52500, band_normal = [0.574, -0.41, 0.709], collision = "none")
{
    bn = band_normal / norm(band_normal);
    gk_flatten()
    {
        for (k = [0 : 899])
        {
            u = we_rndf(k * 7 + 1) * 2 - 1;
            ph = we_rndf(k * 7 + 2) * 360;
            s = sqrt(max(0, 1 - u * u));
            rr = star_r * we_rndr(k * 7 + 3, 0.92, 0.96);
            we_m_emit([0.82, 0.90, 1.0], e = we_rndr(k * 7 + 4, 6, 24))
                translate([s * cos(ph) * rr, s * sin(ph) * rr, u * rr])
                    sphere(r = star_r * we_rndr(k * 7 + 5, 0.0009, 0.0021), $fn = 4);
        }
        rotate([0, acos(bn[2]), atan2(bn[1], bn[0])])
        {
            // 银河：密集星点
            for (k = [0 : 1199])
            {
                ph = we_rndf(k * 11 + 1) * 360;
                lat = (we_rndf(k * 11 + 2) + we_rndf(k * 11 + 3) - 1) * 9;
                rr = star_r * 0.95;
                we_m_emit([0.88, 0.85, 0.92], e = we_rndr(k * 11 + 4, 3, 12))
                    translate([cos(lat) * cos(ph) * rr, cos(lat) * sin(ph) * rr, sin(lat) * rr])
                        sphere(r = star_r * we_rndr(k * 11 + 5, 0.0007, 0.0015), $fn = 4);
            }
            // 银河：暗淡的暖灰星云雾带（压扁的大球，位于星点之后）。三层嵌套、外大内小、外暗内亮，
            //   较亮的小核略靠前，边缘逐级变暗，避免读成实心灰色剪纸
            for (k = [0 : 89], layer = [0 : 2])
            {
                ph = k * 4 + we_rndr(k * 13 + 1, -1.5, 1.5);
                lat = we_rndr(k * 13 + 2, -3.5, 3.5);
                rr = star_r * (1.0 - 0.012 * layer);
                br = we_rndr(k * 13 + 3, 0.55, 1.0);
                sz = star_r * we_rndr(k * 13 + 4, 0.025, 0.05) * (1.0 - 0.3 * layer);
                we_m_emit([0.62, 0.56, 0.52] * br, e = 0.010 + 0.008 * layer)
                    translate([cos(lat) * cos(ph) * rr, cos(lat) * sin(ph) * rr, sin(lat) * rr])
                        rotate([0, 90 - lat, ph])
                            scale([1.0, 2.2, 0.06]) sphere(r = sz, $fn = 10);
            }
        }
    }
}

function we_sta_plate_finishes() = [[0.64, 0.70, 0.76], [0.69, 0.64, 0.56]];

// 空间站环面细节：rin..rout 环带两面（z = ±zf）的双列扇形压板与舷窗。舱段中心在 (k + 0.5) · 360 / bays，
//   rows：舷窗所在半径，sub × step：每个舱段里舷窗的切向排布（度，须落在两根肋之间），seed：亮灯组合，
//   ws：舷窗尺寸倍数（内环离镜头穿越点只有 ~45 m，用小窗）
//   gr：设备箱所在半径（落在面板上、避开舷窗行），grw：设备箱径向尺寸
module we_sta_ring_face(rin, rout, zf, bays, rows, sub, step, seed, ws = 1.0, gr = [], grw = 2.0)
{
    span = 360 / bays;
    rm = (rin + rout) / 2;
    wt = 0.62 * rm * span * PI / 180;
    // 板缝随半径展开，外列错开四分之一个舱段，舷窗与设备箱仍沿原来的行布置。
    for (band = [[rin + 0.55, rm - 0.55, 0, [0.68, 0.70, 0.74], 20],
                 [rm + 0.55, rout - 0.55, 1 / 24, [0.53, 0.58, 0.64], 31]])
        we_m_ring_plates(band[3], [0.16, 0.18, 0.21], (band[0] + band[1]) / 2, bays / 6, 6,
                         phase = band[2], seed = seed + band[4], finish_palette = we_sta_plate_finishes())
            for (sz = [-1, 1])
                scale([1, 1, sz]) rotate_extrude($fn = bays * 3)
                    translate([band[0], zf - 0.25]) square([band[1] - band[0], 0.85]);
    for (k = [0 : bays - 1], j = [0 : sub - 1], ri = [0 : len(rows) - 1], sz = [-1, 1])
    {
        roll = we_rnd(seed * 7919 + k * 131 + j * 17 + ri * 5 + (sz > 0 ? 3 : 0), 100);
        // 沿用已点亮的位置，每扇窗只生成一块镜片。大多数冷白，少量暖橙。
        if (roll >= 46 && roll < 52)
            we_m_emit(roll < 51 ? [0.86, 0.94, 1.0] : we_LAMP_WARM(), e = roll < 51 ? 9.5 : 6.5)
                rotate([0, 0, (k + 0.5) * span + (j - (sub - 1) / 2) * step])
                    translate([rows[ri], 0, sz * (zf + 0.75)]) we_boxc([1.1 * ws, 2.3 * ws, 0.5]);
    }
    // 设备箱按同一组位置分成哑光复材、裸合金与金箔三种表面。
    gk_material([0.24, 0.28, 0.32], roughness = 0.81, metalness = 0.03)
        we_sta_face_boxes(zf, bays, span, wt, gr, grw, seed, 0);
    we_m_foil(s = 3) we_sta_face_boxes(zf, bays, span, wt, gr, grw, seed, 1);
    we_m_brushed([0.61, 0.67, 0.72], s = 2, r = 0.23)
        we_sta_face_boxes(zf, bays, span, wt, gr, grw, seed, 2);
}

module we_sta_face_boxes(zf, bays, span, wt, gr, grw, seed, surface)
{
    for (k = [0 : bays - 1], sz = [-1, 1], g = [0 : len(gr) - 1], j = [0, 1])
    {
        sd = seed * 4099 + k * 173 + g * 31 + j * 7 + (sz > 0 ? 3 : 0);
        roll = we_rnd(sd, 100);
        finish = roll < 20 ? 1 : roll < 42 ? 2 : 0;
        h = we_rndr(sd + 1, 0.35, 1.3);
        tw = wt * we_rndr(sd + 2, 0.08, 0.2);
        a = (k + 0.5) * span + (j - 0.5) * span * 0.36 + we_rndr(sd + 3, -0.05, 0.05) * span;
        if (finish == surface && we_rnd(sd + 4, 100) < 85)
            rotate([0, 0, a]) translate([gr[g], 0, sz * (zf + 0.55 + h / 2)])
                we_boxc([grw * we_rndr(sd + 5, 0.6, 1.0), tw, h]);
    }
}

// 平面桁架段：沿 +X 从 r0 到 r1，上下弦杆在 z = ±zc，n 格竖杆 + 交替斜撑
module we_sta_truss(r0, r1, zc = 8, n = 4)
{
    dx = (r1 - r0) / n;
    for (sz = [-1, 1])
        translate([(r0 + r1) / 2, 0, sz * zc]) we_boxc([r1 - r0, 1.4, 1.4]);
    for (i = [0 : n])
        translate([r0 + i * dx, 0, 0]) we_boxc([1.2, 1.2, 2 * zc]);
    for (i = [0 : n - 1])
        translate([r0 + (i + 0.5) * dx, 0, 0]) rotate([0, (i % 2 == 0 ? 1 : -1) * atan(2 * zc / dx), 0])
            we_boxc([sqrt(dx * dx + 4 * zc * zc), 1.0 + 0.3 * (i % 2), 1.0]);
}

// 散热板：沿 +X 伸出的吊杆上挂 4 块浅色散热板（板面法线 ±Y，高 30），深色横向集管条
module we_sta_radiator(len = 96)
{
    we_m_metal([0.30, 0.33, 0.38], r = 0.51)
        translate([len / 2, 0, 0]) we_boxc([len, 2.4, 2.4]);
    pw = (len - 14) / 4 - 2;
    gk_material([0.77, 0.80, 0.81], roughness = 0.76, metalness = 0.02)
        for (i = [0 : 3])
            translate([14 + i * (pw + 2) + pw / 2, 0, 0]) we_boxc([pw, 0.8, 30]);
    we_m_brushed([0.52, 0.58, 0.63], r = 0.23)
        for (i = [0 : 3], z = [-12 : 6 : 12])
            translate([14 + i * (pw + 2) + pw / 2, 0, z]) we_boxc([pw - 0.5, 1.1, 0.5]);
    we_m_emit(we_LAMP_RED(), e = 14.0)
        translate([len + 0.8, 0, 0]) sphere(r = 1.0, $fn = 8);
}

// 停靠飞船（船身沿 -Z 指向船尾、原点 = 船身中心）：圆柱船身 + 锥形船首 + 喷口 + 侧舱 + 舷窗与航行灯
module we_sta_docked_ship(seed = 1)
{
    we_m_skin([0.66, 0.68, 0.72], s = 8, rows = 3, cols = 4, seed = seed, cylinder_radius = 7.5)
    {
        cylinder(r = 7.5, h = 40, center = true, $fn = 14);
        translate([0, 0, 20]) cylinder(r1 = 7.5, r2 = 3.0, h = 9, $fn = 14);
    }
    // 侧舱包金箔
    we_m_foil(s = 3)
        for (s = [-1, 1])
            translate([0, s * 9.2, -3]) we_boxc([4.0, 3.0, 22]);
    we_m_metal([0.24, 0.25, 0.28], r = 0.42)
    {
        translate([0, 0, -26]) cylinder(r1 = 6.5, r2 = 4.0, h = 6, $fn = 12);
        for (z = [-12, 0, 12])
            translate([0, 0, z]) cylinder(r = 7.9, h = 1.2, center = true, $fn = 14);
    }
    we_m_emit([0.86, 0.94, 1.0], e = 9.0)
        for (z = [-16 : 4 : 16], a = [-35, 0, 35])
            if (we_rnd(seed * 97 + z * 3 + a, 100) < 60)
                rotate([0, 0, a]) translate([-7.6, 0, z]) we_boxc([0.5, 1.4, 1.0]);
    we_m_emit(we_LAMP_RED(), e = 14.0) translate([0, -10.9, -14]) sphere(r = 0.8, $fn = 8);
    we_m_emit([0.3, 1.0, 0.4], e = 14.0) translate([0, 10.9, -14]) sphere(r = 0.8, $fn = 8);
}

// 中轴端盖，+Z 朝外。两道分瓣装甲环围绕信标和轴心，装甲板缝错开。
module we_sta_axial_cap(seed)
{
    gk_material([0.20, 0.23, 0.28], roughness = 0.79, metalness = 0.05)
        translate([0, 0, -0.2]) cylinder(r = 26, h = 1.1, $fn = 20);
    we_m_brushed([0.60, 0.67, 0.72], s = 8, r = 0.20, cylinder_radius = 25.1)
        rotate_extrude($fn = 40) polygon([[24.55, 0.65], [25.65, 0.65], [25.35, 1.48], [24.55, 1.48]]);
    we_m_brushed([0.48, 0.53, 0.60], s = 4, r = 0.29, cylinder_radius = 6.5)
        rotate_extrude($fn = 40) polygon([[5.2, 0.7], [8.0, 0.7], [7.5, 2.0], [5.2, 2.0]]);
    // [内半径, 外半径, 板面高度, 每个平铺分段数, UV 相位]。
    for (band = [[8.4, 16.1, 1.55, 8, 0.0625], [16.8, 24.25, 1.22, 6, 0]])
    {
        radius = (band[0] + band[1]) / 2;
        repeats = round(2 * PI * radius / 76);
        we_m_ring_plates([0.63, 0.66, 0.70], [0.12, 0.14, 0.17], radius, repeats, band[3], phase = band[4],
                         seed = seed, finish_palette = we_sta_plate_finishes())
            rotate_extrude($fn = 40) translate([band[0], 0.72]) square([band[1] - band[0], band[2] - 0.72]);
    }
    gk_material([0.23, 0.26, 0.30], roughness = 0.68, metalness = 0.04)
        translate([0, 0, 0.72]) cylinder(r1 = 5.45, r2 = 5.1, h = 2.0, $fn = 32);
    we_m_chrome([0.60, 0.65, 0.70])
    {
        translate([0, 0, 2.6]) cylinder(r1 = 3.1, r2 = 2.1, h = 1.6, $fn = 24);
        for (a = [0 : 45 : 315])
            rotate([0, 0, a]) translate([6.4, 0, 1.9]) cylinder(r = 0.42, h = 0.24, $fn = 6);
    }
}

function we_sta_dish_z(r) = 0.85 + 2.65 * (r / 12) * (r / 12);

module we_sta_dish()
{
    reflector = [for (r = [12 : -0.75 : 0]) [r, we_sta_dish_z(r)]];
    gk_material([0.58, 0.63, 0.69], roughness = 0.23, metalness = 0.66)
        rotate_extrude($fn = 40) polygon(concat([[0, 0], [1.6, 0], [11.8, 3.05], [12, 3.35]], reflector));
    we_m_metal([0.29, 0.33, 0.37], r = 0.47)
        for (r = [5.25, 9, 11.8])
            rotate_extrude($fn = 40) polygon([[r - 0.16, we_sta_dish_z(r - 0.16) + 0.05],
                                             [r, we_sta_dish_z(r) + 0.05],
                                             [r, we_sta_dish_z(r) - 0.03],
                                             [r - 0.16, we_sta_dish_z(r - 0.16) - 0.03]]);
}

module we_sta_collar_shell(positions)
{
    for (z = positions)
        translate([0, 0, z]) rotate_extrude($fn = 36)
            polygon([[25, -11.9], [36.8, -11.9], [38, -10.7], [38, 10.7], [36.8, 11.9], [25, 11.9]]);
}

// 套环的两面各有内压板、错缝外压板与斜切金属压边，板缝沿半径排布。
module we_sta_collar_faces(positions, inner, outer, trim, joint, finishes)
{
    we_m_brushed(trim, s = 8, r = 0.22, cylinder_radius = 37)
        for (z = positions, side = [-1, 1])
            translate([0, 0, z]) scale([1, 1, side]) rotate_extrude($fn = 36)
                polygon([[36.45, 11.45], [37.4, 11.0], [37.4, 11.75], [36.9, 12.34], [36.45, 12.34]]);
    we_m_ring_plates(inner, joint, 29.2, 2, 6, seed = 7, finish_palette = finishes)
        for (z = positions, side = [-1, 1])
            translate([0, 0, z + side * 11.78]) scale([1, 1, side])
                rotate_extrude($fn = 36) translate([26.2, 0]) square([5.9, 0.52]);
    we_m_ring_plates(outer, joint, 34.6, 3, 6, phase = 1 / 12, seed = 9, finish_palette = finishes)
        for (z = positions, side = [-1, 1])
            translate([0, 0, z + side * 11.78]) scale([1, 1, side])
                rotate_extrude($fn = 36) translate([32.7, 0]) square([3.75, 0.40]);
}

// 轨道空间站（Beat 11）：静止的中央对接中轴 + 绕中轴自转的四层环轮盘（we_sky_station_wheel 独立节点）。
//   本模块局部 SCAD -Y 是中轴；spin / spin_phase：轮盘转速（度/秒）与 t = 0 时的转角（度）。
module we_sky_station_hero(spin = 5, spin_phase = 0, collision = "none")
{
    gk_flatten()
    {
        rotate([90, 0, 0])
        {
            // 中央对接核心塔（沿局部 +Z/-Z 伸出，即 Beat 11 左侧伸向地球的圆柱对接塔！）：白漆蒙皮马赛克
            we_m_skin([0.64, 0.66, 0.70], s = 16, rows = 4, cols = 4, seed = 11, cylinder_radius = 26)
                cylinder(r = 26, h = 478, center = true, $fn = 20);
            for (end = [-1, 1])
                translate([0, 0, end * 239]) scale([1, 1, end]) we_sta_axial_cap(seed = end + 18);
            // 中轴外壳纵向加强肋与分段舱壁（镜头贴着中轴飞过时的硬表面层次）：深色金属
            we_m_metal([0.27, 0.28, 0.31], r = 0.46)
                for (k = [0 : 11])
                    rotate([0, 0, k * 30]) translate([26.5, 0, 0]) we_boxc([2.2, 3.0, 470]);
            we_m_ring_plates([0.32, 0.34, 0.38], [0.11, 0.13, 0.16], 26.8, 2, 6, seed = 11)
                for (z = [-230 : 23 : 230])
                    translate([0, 0, z - 1.1]) rotate_extrude($fn = 20) translate([25.5, 0]) square([2.1, 2.2]);
            // 六道对接套环：侧壁分别包隔热金箔和深灰蒙皮，端面用两道扇形压板收口。
            foilCollars = [-180, -120];
            steelCollars = [-65, 65, 125, 185];
            we_m_foil(s = 6, cylinder_radius = 38, polar_caps = true) we_sta_collar_shell(foilCollars);
            we_m_skin([0.40, 0.42, 0.46], s = 14, rows = 2, cols = 4, seed = 7, cylinder_radius = 38, polar_caps = true)
                we_sta_collar_shell(steelCollars);
            we_sta_collar_faces(foilCollars, [0.59, 0.43, 0.25], [0.48, 0.33, 0.18], [0.74, 0.58, 0.35], [0.13, 0.09, 0.06],
                                [[0.72, 0.55, 0.34], [0.55, 0.46, 0.34]]);
            we_sta_collar_faces(steelCollars, [0.55, 0.58, 0.62], [0.45, 0.48, 0.54], [0.57, 0.64, 0.71], [0.12, 0.14, 0.18],
                                we_sta_plate_finishes());
            // 中轴前端通信翼板：太阳能电池阵（深蓝电池片 + 银色栅线）
            we_m_solar(s = 8)
                for (k = [0 : 3])
                    rotate([0, 0, k * 90 + 22])
                        translate([52, 0, 155]) we_boxc([64, 3.0, 26]);
            // +Z 端两翼主太阳能阵（t≈49-54 s 镜头回看轮盘正面时迎面展开）：桅杆 + 两侧各 4 段电池毯；
            //   方位 120° / 240°，远离镜头贴中轴飞过的 -45°..15° 扇区
            we_m_metal([0.27, 0.28, 0.31], r = 0.46)
                for (az = [120, 240])
                    rotate([0, 0, az]) translate([88.5, 0, 226]) we_boxc([127, 2.4, 2.4]);
            we_m_solar(s = 8)
                for (az = [120, 240], sy = [-1, 1], i = [0 : 3])
                    rotate([0, 0, az]) translate([35 + i * 28.5 + 13.5, sy * 9.2, 226]) we_boxc([27, 16, 0.4]);
            // +Z 端通信天线：偏心桅杆 + 抛物面 + 馈源
            we_m_metal([0.27, 0.28, 0.31], r = 0.46)
            {
                translate([12, 0, 239]) cylinder(r = 1.0, h = 20, $fn = 8);
                translate([12, 0, 260.5]) cylinder(r = 0.4, h = 6, $fn = 6);
            }
            translate([12, 0, 258]) we_sta_dish();
            // 中轴舱段舷窗灯（冷白为主、少量暖橙）
            we_m_emit([0.80, 0.90, 1.0], e = 10.0)
            {
                for (z = [-218 : 23 : 218], k = [0 : 11])
                    if (we_rnd(k * 131 + z * 7 + 400, 100) < 58)
                        rotate([0, 0, k * 30 + 15]) translate([26.3, 0, z + 6]) we_boxc([1.0, 2.4, 1.4]);
            }
            we_m_emit(we_LAMP_WARM(), e = 9.0)
            {
                for (z = [-207 : 46 : 207], k = [0 : 5])
                    rotate([0, 0, k * 60 + 5]) translate([26.3, 0, z]) we_boxc([1.0, 2.0, 1.2]);
            }
            we_m_emit(we_LAMP_RED(), e = 16.0)
            {
                translate([0, 0, 244]) sphere(r = 1.6, $fn = 8);
                translate([0, 0, -244]) sphere(r = 1.6, $fn = 8);
            }
            // 中轴桁架笼（r = 34 六边形，23 m 一节）：镜头 t≈43-47 s 沿中轴（方位 -23°、r≈47）飞过时一节节掠过；
            //   轮毂套环 |z| < 23 处断开，不与转动的套环相交。半光泽钛灰金属
            we_m_metal([0.36, 0.37, 0.40], r = 0.40)
            {
                for (i = [0 : 5], sz = [-1, 1])
                    rotate([0, 0, 30 + i * 60]) translate([34, 0, sz * 129]) we_boxc([1.6, 1.6, 212]);
                for (z = [-230 : 23 : 230], i = [0 : 5])
                    if (abs(z) > 20)
                        rotate([0, 0, 30 + i * 60]) translate([30.8, 0, z]) we_boxc([6.4, 1.2, 1.2]);
                for (b = [0 : 19], i = [0 : 5])
                    if (b != 9 && b != 10)
                        rotate([0, 0, 60 + i * 60]) translate([29.45, 0, -218.5 + b * 23])
                            // 交替宽度让两段斜撑搭接处的侧面错开。
                            rotate([(b % 2 == 0 ? 1 : -1) * 55.9, 0, 0]) we_boxc([1.0 + 0.3 * (b % 2), 1.0, 41.1]);
            }
            // 更密的中轴舷窗（落在加强肋与舱壁之间，跳过对接套环覆盖处；镜头贴着飞过，窗小、亮度低一档）
            we_m_emit([0.80, 0.90, 1.0], e = 6.0)
                for (m = [0 : 58], k = [0 : 23])
                    if (abs(-226 + m * 23 / 3) > 18 && we_rnd(k * 71 + m * 13 + 900, 100) < 42
                        && len([for (c = [-180, -120, -65, 65, 125, 185]) if (abs(-226 + m * 23 / 3 - c) < 13) 1]) == 0)
                        rotate([0, 0, k * 15 + 7.5]) translate([26.3, 0, -226 + m * 23 / 3]) we_boxc([0.8, 1.3, 0.8]);
            // 套环两圈灯带 + 桁架节点灯
            we_m_emit([0.80, 0.90, 1.0], e = 10.0)
            {
                // 套环灯带（t≈44 s 镜头前方沿中轴排开的一串光点；镜头最近只隔 ~30 m，窗做小）
                for (c = [-180, -120, -65, 65, 125, 185], k = [0 : 35], sz = [-1, 1])
                    if (we_rnd(k * 37 + c * 3 + sz * 11 + 1200, 100) < 62)
                        rotate([0, 0, k * 10 + 5]) translate([38.2, 0, c + sz * 6]) we_boxc([0.5, 1.6, 0.8]);
                for (z = [-207 : 46 : 207], i = [0 : 5])
                    rotate([0, 0, 30 + i * 60]) translate([35.0, 0, z]) we_boxc([0.6, 0.9, 0.9]);
            }
            // -Z 端对接舱：三条对接臂各停一艘飞船（避开镜头飞入的 -45°..15° 扇区）
            for (az = [75, 165, 255])
                rotate([0, 0, az])
                {
                    translate([48, 0, -205]) rotate([0, 90, 0])
                        we_m_skin([0.40, 0.42, 0.46], s = 14, rows = 2, cols = 4, seed = 7, cylinder_radius = 4.5)
                        {
                            cylinder(r = 4.5, h = 44, center = true, $fn = 10);
                            translate([0, 0, 23]) cylinder(r = 8, h = 4, center = true, $fn = 14);
                            translate([0, 0, 26.5]) cylinder(r = 3.5, h = 5, center = true, $fn = 10);
                        }
                    we_m_emit(we_LAMP_WARM(), e = 8.0)
                        for (a = [0 : 90 : 270])
                            translate([71, 0, -205]) rotate([a, 0, 0]) translate([0, 0, 8.3]) we_boxc([2.0, 1.2, 0.6]);
                    translate([84, 0, -205]) we_sta_docked_ship(seed = az);
                }
            // +Z 侧散热板（t≈49-54 s 镜头回看轮盘正面时挂在轮盘前方）
            for (az = [90, 180, 270])
                rotate([0, 0, az]) translate([26, 0, 95]) we_sta_radiator(len = 96);
        }
    }
    rotate([90, 0, 0]) we_sky_station_wheel(anim_spin = spin, anim_phase = spin_phase, collision = "none");
}

// 空间站旋转轮盘：局部原点 = 轮心，转轴 = SCAD Z（与中轴同轴）。四层同心环 + 8 根辐条 + 舷窗光缝 + 轮毂套环
module we_sky_station_wheel(anim_spin = 5, anim_phase = 0, anim_axis = "z", collision = "none")
{
    spoke_root = 34;
    spoke_end = 272;
    rail_root = spoke_root + 0.5;
    rail_end = 260;
    gk_flatten()
    {
        // 1. 四层宏伟同心旋转居住与工业环。环体是白漆蒙皮马赛克（每块板明度 / 粗糙度不同、少量裸铝板）
        // [内半径, 外半径, 环高, 挖空高度, 分段数]。用中半径确定各环自己的平铺次数。
        for (ring = [[54, 72, 22, 28, 36], [114, 140, 26, 32, 44], [182, 212, 30, 36, 48], [246, 278, 36, 44, 56]])
            we_m_skin([0.66, 0.68, 0.72], s = 20, rows = 6, cols = 6, seed = 3,
                      cylinder_radius = (ring[0] + ring[1]) / 2, polar_caps = true)
                difference()
                {
                    cylinder(r = ring[1], h = ring[2], center = true, $fn = ring[4]);
                    cylinder(r = ring[0], h = ring[3], center = true, $fn = ring[4]);
                }
        // 外环外挂工业模块：一半白漆蒙皮（另一半包金箔，见下）
        we_m_skin([0.66, 0.68, 0.72], s = 20, rows = 6, cols = 6, seed = 3)
            for (k = [0 : 47])
                if (k % 4 == 2)
                    rotate([0, 0, k * 7.5]) translate([284, 0, 0]) we_boxc([14, 12, 22]);
        we_m_foil(s = 3)
            for (k = [0 : 47])
                if (k % 4 == 0)
                    rotate([0, 0, k * 7.5]) translate([284, 0, 0]) we_boxc([14, 12, 22]);
        // 2. 深色硬表面：周向舱段强化肋骨（48 组外环 + 36 组三环 + 24 组二环）、内衬结构环与辐条。
        //    深灰复合材料蒙皮，和白漆环体拉开明暗层次
        for (ring = [[258, 266, 42, 56, 8], [194, 200, 36, 48, 6]])
        {
            we_m_skin([0.40, 0.42, 0.46], s = 14, rows = 2, cols = 4, seed = 7,
                      cylinder_radius = (ring[0] + ring[1]) / 2, polar_caps = true)
                difference()
                {
                    cylinder(r = ring[1], h = ring[2], center = true, $fn = ring[3]);
                    cylinder(r = ring[0], h = ring[2] + 6, center = true, $fn = ring[3]);
                }
            we_m_ring_plates([0.39, 0.42, 0.47], [0.11, 0.13, 0.16], (ring[0] + ring[1]) / 2,
                             ring[4], 6, phase = 1 / 12, seed = 8,
                             finish_palette = [[0.52, 0.59, 0.66], [0.41, 0.43, 0.45]])
                for (sz = [-1, 1])
                    scale([1, 1, sz]) rotate_extrude($fn = ring[3])
                        translate([ring[0] + 0.45, ring[2] / 2 - 0.08]) square([ring[1] - ring[0] - 0.90, 0.35]);
        }
        we_m_skin([0.40, 0.42, 0.46], s = 14, rows = 2, cols = 4, seed = 7)
        {
            for (k = [0 : 47])
                rotate([0, 0, k * 7.5]) translate([262, 0, 0]) we_boxc([38, 6.5, 44]);
            for (k = [0 : 35])
                rotate([0, 0, k * 10])
                    // 加强肋略低于暗钢环带的两面（z = ±18），让交接处只露出一层表面。
                    translate([197, 0, 0]) we_boxc([34, 5.5, 35.4]);
            for (k = [0 : 23])
                rotate([0, 0, k * 15]) translate([127, 0, 0]) we_boxc([28, 5.0, 32]);
            // 每根辐条从轮毂单向伸出。主辐条略高于内核心环面（z = ±11）。
            for (k = [0 : 3])
                rotate([0, 0, k * 90])
                    translate([(spoke_root + spoke_end) / 2, 0, 0])
                        we_boxc([spoke_end - spoke_root, 14, 22.8]);
            for (k = [0 : 3])
                rotate([0, 0, k * 90 + 45])
                    translate([(spoke_root + rail_end) / 2, 0, 0])
                        we_boxc([rail_end - spoke_root, 8, 12]);
        }
        gk_material([0.38, 0.44, 0.50], roughness = 0.36, metalness = 0.68)
            for (k = [0 : 3], sz = [-1, 1])
                rotate([0, 0, k * 90]) translate([(rail_root + rail_end) / 2, 0, sz * 14])
                    we_boxc([rail_end - rail_root, 6, 6]);
        // 3. 精细微尺度科幻舷窗光缝（细条清晰银白微光，杜绝波点感！）
        we_m_emit([0.86, 0.94, 1.0], e = 9.5)
        {
            for (k = [0 : 47])
            {
                rotate([0, 0, k * 7.5 + 3.75])
                {
                    translate([262, 0, 18.5]) we_boxc([5.2, 1.5, 1.2]);
                    translate([262, 0, -18.5]) we_boxc([5.2, 1.5, 1.2]);
                    translate([250, 0, 18.5]) we_boxc([4.2, 1.4, 1.2]);
                }
            }
            for (k = [0 : 35])
            {
                rotate([0, 0, k * 10 + 5])
                {
                    translate([197, 0, 15.5]) we_boxc([4.5, 1.4, 1.2]);
                    translate([197, 0, -15.5]) we_boxc([4.5, 1.4, 1.2]);
                }
            }
            for (k = [0 : 23])
            {
                rotate([0, 0, k * 15 + 7.5])
                    translate([127, 0, 13.5]) we_boxc([4.0, 1.3, 1.2]);
            }
        }
        // 4. 少量暖琥珀工程舱灯 + 中轴 MOSS 红光导航信标
        we_m_emit(we_LAMP_WARM(), e = 6.5)
        {
            for (k = [0 : 11])
                rotate([0, 0, k * 30 + 12])
                    translate([268, 0, 19.0]) we_boxc([3.2, 1.4, 1.2]);
        }
        // 5. 四层环两面的压纹面板与密集舷窗（ribs 之间的舱段），面板上的设备箱避开舷窗行与暗钢环带
        we_sta_ring_face(54, 72, 11, 24, [58, 63, 68], 5, 2.4, 1, ws = 0.45, gr = [60.5, 65.5], grw = 1.2);
        we_sta_ring_face(114, 140, 13, 24, [118, 122.5, 131.5, 136], 7, 1.7, 2, gr = [124.6, 129.6], grw = 1.6);
        we_sta_ring_face(182, 212, 15, 36, [186, 190.5, 203.5, 208], 5, 1.6, 3, gr = [192.4, 201.6], grw = 1.6);
        we_sta_ring_face(246, 278, 18, 48, [249.5, 253.5, 270.5, 274.5], 5, 1.2, 4, gr = [256, 268], grw = 3.0);
        // 外环外壁三道周向冷却管（落在舷窗行之间）+ 主辐条两侧的输液管（从内核心环外侧起，
        //   不进 r = 38..54 的镜头穿越带）+ 辐条侧面的检修舱盖
        we_m_brushed([0.53, 0.60, 0.67], s = 22, r = 0.24, cylinder_radius = 278.6)
            for (z = [-9, 0, 9])
                translate([0, 0, z]) rotate_extrude($fn = 96) translate([278.6, 0]) circle(r = z == 0 ? 1.0 : 0.75, $fn = 8);
        we_m_brushed([0.54, 0.60, 0.65], s = 10, r = 0.26)
            for (k = [0 : 3], sy = [-1, 1], sz = [-1, 1])
                rotate([0, 0, k * 90]) translate([74, sy * 7.8, sz * 5]) rotate([0, 90, 0])
                    cylinder(r = 1.0, h = 172, $fn = 8);
        gk_material([0.26, 0.30, 0.35], roughness = 0.75, metalness = 0.06)
            for (k = [0 : 3], sy = [-1, 1], r = [86, 100, 152, 166, 224, 236])
                rotate([0, 0, k * 90]) translate([r, sy * 7.15, 0]) we_boxc([7, 0.4, 6]);
        // 外环外壁四排舷窗（跳过肋与外挂模块所在的方位）
        we_m_emit([0.86, 0.94, 1.0], e = 9.0)
            for (m = [0 : 191], z = [-12, -6, 6, 12])
                if (m % 4 != 0 && we_rnd(m * 29 + z * 7 + 1500, 100) < 50)
                    rotate([0, 0, m * 1.875]) translate([278.3, 0, z]) we_boxc([0.5, 2.4, 1.2]);
        // 6. 外缘桁架框（r = 298）：上下弦环 + 竖杆 + 交替斜撑 + 连到外环的径向撑杆，桁架上的探照灯
        we_m_brushed([0.45, 0.51, 0.57], s = 19, r = 0.30, cylinder_radius = 298)
            for (sz = [-1, 1])
                translate([0, 0, sz * 15])
                    difference()
                    {
                        cylinder(r = 299, h = 2, center = true, $fn = 96);
                        cylinder(r = 297, h = 3, center = true, $fn = 96);
                    }
        gk_material([0.28, 0.32, 0.37], roughness = 0.64, metalness = 0.42)
        {
            for (m = [0 : 95])
            {
                rotate([0, 0, m * 3.75]) translate([298, 0, 0]) we_boxc([1.6, 1.6, 30]);
                rotate([0, 0, (m + 0.5) * 3.75]) translate([298, 0, 0])
                    rotate([(m % 2 == 0 ? 1 : -1) * 33, 0, 0]) we_boxc([1.0, 1.0, 35.8]);
            }
            for (k = [0 : 47], sz = [-1, 1])
                rotate([0, 0, k * 7.5]) translate([289.5, 0, sz * 15]) we_boxc([17, 1.2, 1.6]);
        }
        we_m_emit([0.86, 0.94, 1.0], e = 24.0)
            for (k = [0 : 7], sz = [-1, 1])
                rotate([0, 0, k * 45 + 22.5]) translate([300, 0, sz * 15]) sphere(r = 1.8, $fn = 8);
        we_m_emit(we_LAMP_RED(), e = 16.0)
            for (k = [0 : 7])
                rotate([0, 0, k * 45]) translate([300, 0, 15]) sphere(r = 1.2, $fn = 8);
        // 7. 环与环之间的辅助桁架（在 8 根辐条之间）
        gk_material([0.34, 0.37, 0.42], roughness = 0.5, metalness = 0.3)
            for (k = [0 : 7])
                rotate([0, 0, k * 45 + 22.5])
                {
                    we_sta_truss(72, 114, 8, 4);
                    we_sta_truss(140, 182, 8, 4);
                    we_sta_truss(212, 246, 8, 3);
                }
        // 轮毂轴承套环：静止中轴与旋转轮盘的分界（转动时套环上的螺栓座一圈圈掠过）
        we_m_ring_plates([0.47, 0.50, 0.55], [0.12, 0.14, 0.17], 32.25, 2, 6, seed = 15,
                         finish_palette = we_sta_plate_finishes())
            for (side = [-1, 1])
                scale([1, 1, side]) rotate_extrude($fn = 48)
                    translate([28.85, 14.8]) square([6.8, 0.65]);
        we_m_metal([0.34, 0.37, 0.42], r = 0.43)
            difference()
            {
                cylinder(r = 36, h = 30, center = true, $fn = 24);
                cylinder(r = 28.4, h = 36, center = true, $fn = 24);
            }
        we_m_brushed([0.53, 0.59, 0.65], s = 4, r = 0.24)
            for (k = [0 : 11])
                rotate([0, 0, k * 30 + 15]) translate([36.4, 0, 0]) we_boxc([2.0, 4.0, 24]);
    }
}

// ============================================================================
// 9. 长镜头元素补全（对照参考片 00:02..00:56 逐秒拆出的缺失元素）
//    露天矿场：矿用重卡车阵、信号灯、斜拉索堆取料机、矿堆、矿坑台阶、下坑输送栈桥、
//    穹顶生活舱；北侧工业区厂房；发动机基座巨构城；远山。全部是纯装饰静态件（整件压平）。
// ============================================================================

// 矿用重卡（车头 +X、轮底 z = 0）：楔形驾驶室 + 5 轴 + 拱板侧壁矿斗 + 满载矿石 + 一圈暖橙示廓灯。
//   anim_route 为空时是整件压平的静态车；给了路线（SCAD 世界坐标 [x, y, z, ...] 的闭合折线）就沿路线行驶：
//   放在场景根部、原点即可（游戏每帧按路线摆位），5 根轮轴拆成独立节点随里程滚动，车身碰撞体随车走。
//   anim_ground = "terrain" 时轮底贴地形（堆场）；坑内路线用折线自带的 z。
//   车身拆成 we_hl_* 几块（与运载车的 we_cn_* 同一套材质：错缝装甲板、油污铁件、带框玻璃与灯、花纹胎），
//   都在本 module 的 gk_flatten 里合并成一个节点。
module we_veh_ore_hauler(seed = 1, loaded = true, anim_route = [], anim_speed = 6.0, anim_phase = 0, anim_base = 9.0,
                         anim_ground = "")
{
    rolling = len(anim_route) >= 6;
    if (rolling)
        for (ax = [5.6, 2.9, -2.4, -4.4, -6.4])
            translate([ax, 0, 0.98]) we_part_hauler_axle(collision = "none");
    gk_flatten()
    {
        we_hl_frame();
        we_hl_bed();
        we_hl_cab(we_rnd(seed, 2) == 0 ? we_ARMOR() : [0.24, 0.26, 0.29]);
        we_hl_lights();
        if (loaded)
            we_hl_load(seed);
        if (!rolling)
            for (ax = [5.6, 2.9, -2.4, -4.4, -6.4])
                translate([ax, 0, 0.98]) we_hl_wheelset();
    }
}

// 矿卡车架与底盘件：主梁、圆角前保险杠、轴壳与后桥差速器、燃油箱 / 液压油箱、排气管、爬梯、警示条、挡泥皮
module we_hl_frame()
{
    we_m_plate(we_ARMORD(), s = 2.6, rows = 2, cols = 3, chip = 0.08, frost = 0.06, seed = 71)
    {
        translate([0, 0, 1.55]) we_boxc([14.6, 2.5, 0.7]);
        translate([7.2, 0, 1.35]) gk_round_box([0.6, 3.5, 0.8], r = 0.05, segs = 1);
        // 燃油箱（左）与液压油箱（右），夹在第 2、3 轴之间
        translate([0.25, -1.42, 1.3]) rotate([0, 90, 0]) cylinder(r = 0.4, h = 2.6, center = true, $fn = 14);
        translate([0.25, 1.42, 1.3]) gk_round_box([2.4, 0.56, 0.7], r = 0.04, segs = 1);
        // 驾驶室爬梯顶部踏板
        translate([4.25, -1.6, 1.85]) we_boxc([0.4, 0.7, 0.05]);
    }
    we_m_grime([0.15, 0.15, 0.16], s = 1.6)
    {
        for (ax = [5.6, 2.9, -2.4, -4.4, -6.4])
            translate([ax, 0, 0.98]) rotate([90, 0, 0]) cylinder(r = 0.2, h = 2.25, center = true, $fn = 10);
        for (ax = [-2.4, -4.4, -6.4])
            translate([ax, 0, 0.98]) scale([1, 0.8, 1]) sphere(r = 0.36, $fn = 10);
        // 油箱箍带
        for (x = [-0.6, 1.1])
            translate([x, -1.42, 1.3]) rotate([0, 90, 0]) difference()
            {
                cylinder(r = 0.425, h = 0.07, center = true, $fn = 14);
                cylinder(r = 0.38, h = 0.1, center = true, $fn = 14);
            }
        // 立式排气管（驾驶室后方、穿过护檐）
        translate([4.4, 1.35, 2.2]) cylinder(r = 0.1, h = 3.9, $fn = 10);
    }
    we_m_metal([0.42, 0.42, 0.44], r = 0.45)
    {
        translate([4.4, 1.35, 3.0]) cylinder(r = 0.15, h = 1.1, $fn = 12);
        translate([4.4, 1.35, 6.12]) rotate([0, 20, 0]) cylinder(r = 0.13, h = 0.04, center = true, $fn = 10);
        // 爬梯（左侧两轴之间）
        for (lx = [4.06, 4.44])
            translate([lx, -1.95, 0.3]) cylinder(r = 0.025, h = 1.6, $fn = 6);
        for (z = [0.45 : 0.3 : 1.65])
            translate([4.25, -1.95, z]) we_boxc([0.38, 0.06, 0.035]);
    }
    we_m_chrome()
        translate([0.25, -1.42, 1.72]) cylinder(r = 0.08, h = 0.06, $fn = 10);
    we_m_paint(we_HAZARD())
        translate([4.5, -1.72, 2.0]) cylinder(r = 0.03, h = 1.5, $fn = 6);
    we_m_hazard(0.6)
    {
        for (sy = [-1, 1])
            translate([7.51, sy * 1.55, 1.25]) we_boxc([0.06, 0.3, 0.5]);
        translate([-7.42, 0, 1.3]) we_boxc([0.3, 3.0, 0.4]);
    }
    we_m_hose([0.04, 0.04, 0.045])
        for (sy = [-1, 1])
            translate([-7.5, sy * 1.5, 0.82]) we_boxc([0.04, 0.68, 0.62]);
}

// 矿卡斗厢：深钢错缝板，侧壁竖肋 + 腰筋 + 下沿纵梁 + 斗沿圆管护边，后壁加强肋，伸到驾驶室上方的护檐与托板
module we_hl_bed()
{
    we_m_plate([0.22, 0.23, 0.24], s = 2.4, rows = 3, cols = 2, chip = 0.08, frost = 0.06, seed = 73)
    {
        translate([-1.6, 0, 2.05]) we_boxc([11.6, 3.7, 0.3]);
        for (sy = [-1, 1])
        {
            translate([-1.6, sy * 1.86, 3.45]) we_boxc([11.6, 0.18, 2.8]);
            for (rx = [-6.8 : 2.3 : 3.8])
                translate([rx, sy * 1.98, 3.45]) we_boxc([0.26, 0.24, 2.9]);
            translate([-1.6, sy * 1.99, 3.3]) we_boxc([11.6, 0.16, 0.18]);
            translate([-1.6, sy * 1.97, 2.12]) we_boxc([11.66, 0.2, 0.26]);
        }
        translate([-7.35, 0, 3.45]) we_boxc([0.2, 3.7, 2.8]);
        for (y = [-0.9, 0, 0.9])
            translate([-7.5, y, 3.45]) we_boxc([0.2, 0.22, 2.8]);
        translate([4.15, 0, 3.6]) we_boxc([0.2, 3.7, 3.1]);
        translate([5.0, 0, 5.32]) we_boxc([2.4, 3.9, 0.12]);
        for (y = [-1.2, 0, 1.0])
            translate([4.6, y, 5.2]) we_boxc([0.9, 0.12, 0.2]);
    }
    // 斗沿圆管护边：磨得最亮的一圈
    we_m_plate([0.20, 0.21, 0.22], s = 0.8, rows = 1, cols = 4, chip = 0.22, frost = 0.2, seed = 33)
        for (sy = [-1, 1])
            translate([-1.6, sy * 1.9, 4.9]) rotate([0, 90, 0]) cylinder(r = 0.11, h = 11.8, center = true, $fn = 8);
    we_m_snow(we_SNOW(), s = 1.2)
        for (sy = [-1, 1])
            translate([-1.9, sy * 1.88, 4.99]) scale([5.2, 0.12, 0.05]) sphere(r = 1, $fn = 10);
}

// 矿卡驾驶室：圆角装甲壳 + 斜置遮阳顶，带框风挡与侧窗、雨刷、进气格栅、后视镜、门把手、顶部空调与信标座
module we_hl_cab(c)
{
    we_m_plate(c, s = 2.4, rows = 2, cols = 2, chip = 0.06, frost = 0.07, seed = 1)
    {
        translate([5.85, 0, 2.95]) gk_round_box([2.6, 3.3, 2.1], r = 0.07, segs = 2);
        translate([6.9, 0, 4.2]) rotate([0, -22, 0]) we_boxc([1.2, 3.2, 0.9]);
        translate([5.6, 0, 4.25]) gk_round_box([2.0, 3.2, 0.5], r = 0.05, segs = 1);
    }
    we_m_glass()
    {
        translate([7.18, 0, 3.55]) rotate([0, -14, 0]) we_boxc([0.1, 2.9, 0.9]);
        for (sy = [-1, 1])
            translate([6.25, sy * 1.66, 3.4]) we_boxc([1.4, 0.04, 0.75]);
    }
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
    {
        translate([7.2, 0, 3.55]) rotate([0, -14, 0]) difference()
        {
            we_boxc([0.14, 3.06, 1.06]);
            we_boxc([0.3, 2.84, 0.84]);
        }
        translate([7.21, 0, 3.55]) rotate([0, -14, 0]) we_boxc([0.12, 0.07, 0.88]);
        for (sy = [-1, 1])
        {
            translate([6.25, sy * 1.67, 3.4]) difference()
            {
                we_boxc([1.56, 0.07, 0.91]);
                we_boxc([1.4, 0.2, 0.75]);
            }
            translate([7.27, sy * 0.6, 3.15]) rotate([0, -14, 0]) we_boxc([0.03, 0.9, 0.03]);
            we_link([7.05, sy * 1.62, 3.85], [7.3, sy * 2.02, 3.95], 0.03, 6);
            translate([7.3, sy * 2.05, 3.7]) we_boxc([0.08, 0.24, 0.46]);
        }
        // 前脸进气格栅底板
        translate([7.17, 0, 2.5]) we_boxc([0.06, 2.4, 0.72]);
        // 头灯外框
        for (sy = [-1, 1])
            translate([7.54, sy * 1.2, 1.75]) difference()
            {
                we_boxc([0.16, 0.76, 0.44]);
                we_boxc([0.3, 0.62, 0.32]);
            }
    }
    we_m_metal([0.46, 0.47, 0.49], r = 0.4)
        for (i = [0 : 4])
            translate([7.21, 0, 2.2 + i * 0.15]) we_boxc([0.04, 2.3, 0.05]);
    we_m_chrome()
        for (sy = [-1, 1])
            translate([5.15, sy * 1.69, 2.95]) we_boxc([0.26, 0.06, 0.06]);
    we_m_plate([0.26, 0.27, 0.29], s = 1.2, rows = 1, cols = 2, chip = 0.06, frost = 0.3, seed = 3)
    {
        translate([5.15, -0.65, 4.49]) we_slab([0.8, 1.0, 0.3]);
        translate([5.6, 0, 4.49]) cylinder(r = 0.2, h = 0.14, $fn = 12);
    }
    we_m_grime([0.10, 0.10, 0.11], s = 0.6)
        translate([5.15, -0.65, 4.79]) cylinder(r = 0.25, h = 0.03, $fn = 12);
    we_m_metal([0.30, 0.31, 0.33], r = 0.5)
        translate([4.85, 1.35, 4.49]) cylinder(r = 0.015, h = 0.7, $fn = 4);
}

// 矿卡灯具：头灯、斗壁示廓灯（两根竖肋之间、护边下方）、驾驶室信标、尾灯与转向灯（带框）
module we_hl_lights()
{
    we_m_emit(we_LAMP_COLD(), e = 46.0)
        for (sy = [-1, 1])
            translate([7.55, sy * 1.2, 1.75]) we_boxc([0.12, 0.6, 0.3]);
    we_m_emit(we_LAMP_WARM(), e = 20.0)
    {
        for (rx = [-5.65, -3.35, -1.05, 1.25, 3.55], sy = [-1, 1])
            translate([rx, sy * 1.99, 4.62]) we_boxc([0.3, 0.12, 0.16]);
        translate([5.6, 0, 4.62]) cylinder(r = 0.16, h = 0.22, $fn = 8);
        for (sy = [-1, 1])
            translate([-7.48, sy * 1.1, 2.2]) we_boxc([0.1, 0.14, 0.2]);
    }
    we_m_emit(we_LAMP_RED(), e = 16.0)
        for (sy = [-1, 1])
            translate([-7.48, sy * 1.5, 2.2]) we_boxc([0.1, 0.4, 0.2]);
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
        for (sy = [-1, 1])
            translate([-7.5, sy * 1.5, 2.2]) difference()
            {
                we_boxc([0.14, 0.52, 0.32]);
                we_boxc([0.3, 0.42, 0.22]);
            }
}

// 矿卡料堆的两座料丘（每台车按 seed 错开）：[cx, cy, 半长, 半宽, 高]，底面 z = 4.75，压在斗沿圆管（顶 5.01）以下起堆
function we_hl_heaps(seed) = [[-3.6 + we_rndr(seed * 13 + 1, -0.5, 0.5), we_rndr(seed * 13 + 2, -0.3, 0.3), 3.4, 1.55, 0.85],
                              [0.8 + we_rndr(seed * 13 + 3, -0.4, 0.4), we_rndr(seed * 13 + 4, -0.3, 0.3), 3.0, 1.5, 0.7]];
function we_hl_heap_dz(h, x, y) = let(u = (x - h[0]) / h[2], v = (y - h[1]) / h[3]) h[4] * sqrt(max(0, 1 - u * u - v * v));
// 料堆表面高度（碎块与雪片贴着它摆）
function we_hl_heap_z(seed, x, y) = let(hs = we_hl_heaps(seed)) 4.75 + max(0.05, max(we_hl_heap_dz(hs[0], x, y), we_hl_heap_dz(hs[1], x, y)));

// 矿卡满载：斗沿以下的料床 + 两座错开的料丘 + 贴着料丘表面的三排碎块（深黑与浅灰两种岩色）
//   + 少量金属光泽矿脉 + 几片落在料丘上的小雪片（不再是平贴在顶面的大椭圆）
module we_hl_load(seed = 1)
{
    hs = we_hl_heaps(seed);
    gk_material([0.10, 0.11, 0.13], roughness = 0.78, metalness = 0.0)
        gk_texture("rock", scale = 0.9)
    {
        translate([-1.6, 0, 4.3]) we_boxc([11.2, 3.4, 1.0]);
        for (h = hs)
            translate([h[0], h[1], 4.75]) scale([h[2], h[3], h[4]]) sphere(r = 1, $fn = 12);
        for (k = [0 : 26])
            if (k % 3 != 0)
            {
                sd = seed * 31 + k * 7;
                lx = -6.3 + (k % 9) * 1.15 + we_rndr(sd + 1, -0.3, 0.3);
                ly = (floor(k / 9) - 1) * 1.05 + we_rndr(sd + 2, -0.2, 0.2);
                translate([lx, ly, we_hl_heap_z(seed, lx, ly) - 0.08])
                    rotate([we_rnd(sd + 4, 90), we_rnd(sd + 5, 90), we_rnd(sd + 6, 180)])
                        scale([1.0, we_rndr(sd + 8, 0.7, 1.0), we_rndr(sd + 9, 0.5, 0.75)])
                            sphere(r = we_rndr(sd + 10, 0.3, 0.6), $fn = 5);
            }
    }
    gk_material([0.21, 0.21, 0.22], roughness = 0.86, metalness = 0.0)
        gk_texture("rock", scale = 0.7)
        for (k = [0 : 26])
            if (k % 3 == 0)
            {
                sd = seed * 31 + k * 7;
                lx = -6.3 + (k % 9) * 1.15 + we_rndr(sd + 1, -0.3, 0.3);
                ly = (floor(k / 9) - 1) * 1.05 + we_rndr(sd + 2, -0.2, 0.2);
                translate([lx, ly, we_hl_heap_z(seed, lx, ly) - 0.06])
                    rotate([we_rnd(sd + 4, 90), we_rnd(sd + 5, 90), we_rnd(sd + 6, 180)])
                        scale([1.0, we_rndr(sd + 8, 0.7, 1.0), we_rndr(sd + 9, 0.5, 0.75)])
                            sphere(r = we_rndr(sd + 10, 0.25, 0.5), $fn = 5);
            }
    gk_material([0.30, 0.31, 0.34], roughness = 0.32, metalness = 1.0)
        for (k = [0 : 5])
        {
            mx = -6.0 + k * 1.8;
            my = we_rndr(seed * 17 + k, -1.0, 1.0);
            translate([mx, my, we_hl_heap_z(seed, mx, my) + 0.02]) rotate([k * 37, k * 53, k * 19]) scale([1.0, 0.7, 0.5]) sphere(r = 0.22, $fn = 4);
        }
    we_m_snow(we_SNOW(), s = 1.4)
        for (k = [0 : 4])
        {
            sx = -6.2 + k * 2.3 + we_rndr(seed * 19 + k, -0.4, 0.4);
            sy = we_rndr(seed * 19 + k + 20, -0.6, 0.6);
            translate([sx, sy, we_hl_heap_z(seed, sx, sy) - 0.03]) rotate([0, 0, we_rnd(seed * 19 + k + 40, 180)])
                scale([we_rndr(seed * 19 + k + 60, 0.35, 0.6), we_rndr(seed * 19 + k + 80, 0.2, 0.35), 0.05]) sphere(r = 1, $fn = 7);
        }
}

// 矿卡一根轮轴（两只花纹胎 + 轴）：局部原点 = 轴心，轴线沿 SCAD Y。静态车与行驶车共用
module we_hl_wheelset()
{
    for (sy = [-1, 1])
        translate([0, sy * 1.5, 0]) we_truck_wheel(r = 0.98, w = 0.72, side = sy);
    we_m_grime([0.15, 0.15, 0.16], s = 1.6)
        rotate([90, 0, 0]) cylinder(r = 0.16, h = 2.3, center = true, $fn = 8);
}

// 行驶矿卡的一根轮轴（两只轮）：局部原点 = 轴心，轴线沿 SCAD Y；胎面斜置花纹与黄色轮边盖让滚动看得出来
module we_part_hauler_axle(anim_roll = 0.98, collision = "none")
{
    gk_flatten() we_hl_wheelset();
}

// 矿区交通信号灯（三灯头，go = true 亮绿灯，否则亮红灯）
module we_prop_signal(go = true, winch = true)
{
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 1.6)
        {
            we_slab([1.0, 1.0, 0.6]);
            translate([0, 0, 0.6]) cylinder(r = 0.16, h = 6.6, $fn = 8);
            translate([0, 0, 7.6]) we_boxc([0.7, 0.55, 2.2]);
        }
        we_m_paint(we_HAZARD())
            translate([0, 0, 1.6]) cylinder(r = 0.2, h = 0.5, $fn = 8);
        we_m_emit(go ? [0.30, 1.0, 0.45] : we_LAMP_RED(), e = 40.0)
            translate([0, -0.3, go ? 6.95 : 8.25]) rotate([90, 0, 0]) cylinder(r = 0.24, h = 0.1, center = true, $fn = 10);
        we_m_paint([0.08, 0.09, 0.10])
        {
            translate([0, -0.3, go ? 8.25 : 6.95]) rotate([90, 0, 0]) cylinder(r = 0.24, h = 0.1, center = true, $fn = 10);
            translate([0, -0.3, 7.6]) rotate([90, 0, 0]) cylinder(r = 0.24, h = 0.1, center = true, $fn = 10);
        }
    }
}

// 斜拉索堆取料机：轨道门座 + A 形桅塔 + 仰起的桁架长臂 + 粗白斜拉管索 + 臂端红灯
//   （参考帧 t≈5-8 s 镜头上升时前景交叉划过的大斜杆就是这些斜拉索与长臂）
module we_prop_stacker(boom = 46, pitch = 18, h = 11, winch = true)
{
    tip = [boom * cos(pitch), 0, h + boom * sin(pitch)];
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 3.0)
        {
            for (sy = [-4.2, 4.2])
                translate([0, sy, 0.3]) we_boxc([30, 0.7, 0.6]);
            for (sx = [-3.4, 3.4], sy = [-4.2, 4.2])
                translate([sx, sy, 1.6]) we_boxc([3.0, 1.6, 2.6]);
            translate([0, 0, 4.2]) we_boxc([9.0, 10.0, 2.8]);
            translate([0, 0, 5.6]) cylinder(r = 4.2, h = 1.6, $fn = 12);
            // A 形桅塔
            for (sy = [-2.6, 2.6])
                we_link([-1.5, sy, 7.0], [-0.5, sy * 0.4, h + 20], 0.55, 6);
            we_link([2.5, 0, 7.0], [-0.5, 0, h + 20], 0.5, 6);
        }
        // 桁架长臂（4 弦杆 + 节间横撑与斜腹杆）
        we_m_steel([0.30, 0.33, 0.37], s = 3.0)
        {
            for (sy = [-1.5, 1.5], sz = [-1.2, 1.2])
                we_link([0, sy, h + sz], tip + [0, sy, sz], 0.32, 6);
            for (s = [0.06 : 0.09 : 0.97])
            {
                p = [s * boom * cos(pitch), 0, h + s * boom * sin(pitch)];
                translate(p) rotate([0, -pitch, 0])
                {
                    we_boxc([0.35, 3.2, 0.35]);
                    for (sy = [-1.5, 1.5])
                    {
                        we_boxc([0.35, 0.35, 2.6]);
                        translate([0, sy, 0]) rotate([0, 48, 0]) we_boxc([0.25, 0.25, 3.4]);
                    }
                }
            }
            // 配重尾臂
            we_link([0, 0, h], [-16, 0, h + 3], 0.9, 6);
            translate([-17, 0, h + 2]) we_boxc([5.0, 4.5, 4.0]);
        }
        // 粗白斜拉管索（桅塔顶 -> 臂中/臂端；桅塔顶 -> 配重）
        we_m_paint([0.62, 0.64, 0.66])
        {
            we_link([-0.5, 0, h + 20], tip + [0, 0, 1.2], 0.42, 8);
            we_link([-0.5, 0, h + 20], [boom * 0.55 * cos(pitch), 0, h + boom * 0.55 * sin(pitch) + 1.2], 0.36, 8);
            we_link([-0.5, 0, h + 20], [-17, 0, h + 4], 0.42, 8);
        }
        // 臂上输送带矿料
        we_m_frost([0.11, 0.12, 0.14], s = 1.5)
            we_link([2, 0, h + 1.4], tip + [-1, 0, 1.4], 0.7, 4);
        we_m_emit(we_LAMP_RED(), e = 30.0)
        {
            translate(tip + [0, 0, 2.0]) sphere(r = 0.5, $fn = 8);
            translate([-0.5, 0, h + 20.8]) sphere(r = 0.5, $fn = 8);
        }
        we_m_emit(we_LAMP_WARM(), e = 18.0)
        {
            for (s = [0.2 : 0.2 : 0.8])
                translate([s * boom * cos(pitch), 1.7, h + s * boom * sin(pitch) - 1.3]) we_boxc([0.6, 0.25, 0.3]);
        }
    }
}

// 覆雪矿堆：深灰碎矿锥 + 表面滚落大块 + 背风积雪斑
module we_prop_ore_heap(r = 12, h = 7, seed = 1)
{
    gk_flatten()
    {
        we_m_frost([0.15, 0.16, 0.18], s = 1.8)
        {
            rotate([0, 0, we_rnd(seed, 90)]) scale([1.0, we_rndr(seed + 1, 0.75, 1.0), 1.0])
                cylinder(r1 = r, r2 = r * 0.16, h = h, $fn = 9);
            for (k = [0 : 6])
            {
                a = k * 51 + seed * 13;
                d = r * we_rndr(seed * 7 + k, 0.35, 0.9);
                translate([cos(a) * d, sin(a) * d, h * (1 - d / r) * 0.9])
                    rotate([k * 31, k * 17, k * 43]) scale([1.0, 0.8, 0.6])
                        sphere(r = r * we_rndr(seed * 11 + k, 0.07, 0.14), $fn = 6);
            }
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([r * 0.18, -r * 0.12, h * 0.42]) rotate([0, -12, we_rnd(seed + 3, 360)])
                scale([r * 0.62, r * 0.42, h * 0.32]) sphere(r = 1.0, $fn = 8);
    }
}

// 下坑输送栈桥：方形桁架廊道沿局部 +Y 以 pitch 度爬升，顶面皮带满载矿料，节点红灯，等距门式支腿入地
//   flow：带面矿料流速（米/秒，正 = 沿局部 +Y 上坡，负 = 下坡，0 = 静止）
module we_bldg_belt_gallery(length = 120, pitch = 20, legs = 22, winch = true, flow = 2.5)
{
    gk_flatten()
    {
        rotate([pitch, 0, 0])
        {
            we_m_steel([0.30, 0.33, 0.37], s = 3.0)
            {
                for (sx = [-1.8, 1.8], sz = [0, 3.0])
                    translate([sx, length * 0.5, sz]) we_boxc([0.35, length, 0.35]);
                for (ly = [0 : 4 : length])
                {
                    translate([0, ly, 0]) we_boxc([3.9, 0.3, 0.3]);
                    translate([0, ly, 3.0]) we_boxc([3.9, 0.3, 0.3]);
                    for (sx = [-1.8, 1.8])
                    {
                        translate([sx, ly, 1.5]) we_boxc([0.3, 0.3, 3.0]);
                        if (ly + 4 <= length)
                            translate([sx, ly + 2, 1.5]) rotate([37, 0, 0]) we_boxc([0.22, 0.22, 5.0]);
                    }
                }
                // 侧护板（下半）
                for (sx = [-1.95, 1.95])
                    translate([sx, length * 0.5, 0.75]) we_boxc([0.08, length, 1.2]);
            }
            we_m_frost([0.11, 0.12, 0.14], s = 1.5)
                translate([0, length * 0.5, 3.35]) we_boxc([2.4, length, 0.45]);
            we_m_emit(we_LAMP_RED(), e = 28.0)
            {
                for (ly = [6 : 16 : length])
                {
                    translate([-2.05, ly, 3.3]) sphere(r = 0.28, $fn = 6);
                    translate([2.05, ly, 3.3]) sphere(r = 0.28, $fn = 6);
                }
            }
        }
        // 门式支腿：从廊道底伸到局部 z = -legs 以下（埋进坑壁/地面）
        we_m_steel(we_STEELD(), s = 3.0)
        {
            for (ly = [14 : 26 : length - 4])
            {
                y = ly * cos(pitch);
                z = ly * sin(pitch);
                for (sx = [-2.2, 2.2])
                    translate([sx, y, (z - legs) * 0.5]) we_boxc([0.6, 0.6, z + legs]);
                translate([0, y, z - 0.6]) we_boxc([5.0, 0.6, 0.6]);
            }
        }
    }
    if (flow != 0)
        rotate([pitch, 0, 0]) translate([0, flow > 0 ? 1.0 : length - 1.0, 3.58]) rotate([0, 0, flow > 0 ? 0 : 180])
            we_part_ore_stream(length = length - 2, lanes = [0], lump = 0.85, anim_slide = abs(flow), anim_repeat = 4.2,
                               collision = "none");
}

// 露天矿坑台阶（局部原点 = 坑口地面中心，坑底 z = -depth）：
//   一圈圈岩壁台阶 + 台面积雪，坑底是压雪的灰白碎矿面。配合 TERR 的 inline hmap 把地形挖成同尺寸的锥形坑，
//   台阶件每层顶面略高于锥面，完全盖住低分辨率地形，保证镜头贴近时台阶锐利清晰。
module we_mine_pit(r_floor = 60, r_rim = 175, depth = 48, benches = 8, face = 4.5, lift = 2.6, fn = 56)
{
    w = (r_rim - r_floor) / benches;
    bh = depth / benches;
    gk_flatten()
    {
        for (k = [1 : benches])
        {
            ri = r_floor + (k - 1) * w;
            ro = r_floor + k * w;
            zt = -depth + k * bh + lift;
            zb = zt - bh - 6.0;
            s = face / bh;
            z0 = zb - 1;
            z1 = zt + 1;
            r0 = ri + (z0 - (zt - bh)) * s;
            r1 = ri + (z1 - (zt - bh)) * s;
            rotate([0, 0, k * 7])
            {
                we_m_frost([0.20, 0.22, 0.25], s = 5.0)
                    difference()
                    {
                        translate([0, 0, zb]) cylinder(r = ro + 0.6, h = zt - zb, $fn = fn);
                        translate([0, 0, z0]) cylinder(r1 = r0, r2 = r1, h = z1 - z0, $fn = fn);
                    }
                // 台面积雪（台阶外缘留一道岩石边）
                we_m_snow(we_SNOW(), s = 6.0)
                    difference()
                    {
                        translate([0, 0, zt - 0.1]) cylinder(r = ro + 0.6, h = 0.45, $fn = fn);
                        translate([0, 0, zt - 1]) cylinder(r = ri + face + 1.2, h = 3, $fn = fn);
                    }
            }
        }
        // 坑底：被雪压住的灰白碎矿场（深色碎石块由场景另铺）
        we_m_snow([0.42, 0.46, 0.53], s = 4.0)
            translate([0, 0, -depth + lift - 0.4]) cylinder(r = r_floor + 1.0, h = 0.6, $fn = fn);
        we_m_snow(we_SNOWD(), s = 4.0)
        {
            for (k = [0 : 9])
                rotate([0, 0, k * 36 + 11])
                    translate([r_floor * we_rndr(k + 3, 0.2, 0.75), 0, -depth + lift + 0.1])
                        scale([we_rndr(k + 5, 6, 14), we_rndr(k + 7, 4, 9), 0.4]) sphere(r = 1.0, $fn = 8);
        }
    }
}

// 矿坑之字形运输坡道：沿台阶坑壁在方位角 [a0, a1]（度，a0 < a1）之间来回折返，从坑底一路爬到坑口。
//   台阶几何与 we_mine_pit 相同。第 j 段坡道（j = 0 .. benches-1）铺在第 j 级台面（0 = 坑底）外缘、
//   贴着第 j+1 级坡面，从第 j 级爬到第 j+1 级：偶数段朝 a1 爬，奇数段朝 a0 爬；折返处与坑口是掉头平台。
//   we_sb_route() 是配套的闭合行车路线（上行 → 坑口灯泡形掉头 → 下行 → 坑底掉头），直接给
//   we_veh_ore_hauler(anim_route = ...)。上下行车道每段互换内外侧，折返弯互相嵌套、不交叉。
//   （use<> 只导入 module / function，常量写成函数）
function we_sb_road() = 9.1;                 // 路面在台面上的宽度（从坡脚线向坑心）
function we_sb_lane_off() = 4.85;            // 两车道中线离坡脚线的距离
function we_sb_half() = 2.0;                 // 车道离中线的偏移
function we_sb_bulb_r() = 2.0 * 2.0 / 0.8284; // 灯泡形掉头的转弯半径（回程正好错开两条车道）
function we_sb_w(r_floor, r_rim, benches) = (r_rim - r_floor) / benches;
// 第 j 级台面（0 = 坑底）的路面高度（含积雪层）
function we_sb_level(j, depth, benches, lift) = -depth + j * depth / benches + lift + 0.35;
function we_sb_polar(az, r, z) = [r * cos(az), r * sin(az), z];
// 第 j 段坡道的车道半径：偶数段上行走内侧、奇数段上行走外侧
function we_sb_lane(j, r_floor, w, up) = r_floor + j * w - we_sb_lane_off() + (((j % 2 == 0) == up) ? -we_sb_half() : we_sb_half());
function we_sb_lane_pts(az0, az1, r, z0, z1) =
    let (n = max(2, ceil(abs(az1 - az0) * PI / 180 * r / 6)))
        [for (i = [0 : n]) let (t = i / n) we_sb_polar(az0 + (az1 - az0) * t, r, z0 + (z1 - z0) * t)];
// 折返弯：在 az 端点外侧（s = +1 朝大方位角、-1 朝小方位角）从车道 r0 半圆转到车道 r1（只给中间点）
function we_sb_hairpin(az, s, r0, r1, z) =
    let (mid = (r0 + r1) / 2, rho = abs(r1 - r0) / 2, sg = r1 > r0 ? 1 : -1)
        [for (phi = [15 : 15 : 165]) let (v = mid - sg * rho * cos(phi)) we_sb_polar(az + s * rho * sin(phi) / v * 180 / PI, v, z)];
// 灯泡形掉头（只给中间点）：沿 s 方向驶出 az 端点，右 45° → 左 270° → 右 45°，回到向右错开 0.828 R 的车道
function we_sb_bulb(az, s, r0, z, R) =
    let (c2 = [1.4142 * R, 0.4142 * R], c3 = [0, 1.8284 * R],
         loc = concat([for (f = [15 : 15 : 45]) [R * sin(f), -R + R * cos(f)]],
                      [for (t = [247.5 : 22.5 : 495]) c2 + R * [cos(t), sin(t)]],
                      [for (t = [-60 : -15 : -75]) c3 + R * [cos(t), sin(t)]]))
        [for (q = loc) let (r = r0 + s * q[1]) we_sb_polar(az + s * q[0] / r * 180 / PI, r, z)];
function we_sb_route(a0, a1, r_floor = 80, r_rim = 200, depth = 52, benches = 9, lift = 2.6) =
    let (w = we_sb_w(r_floor, r_rim, benches), n = benches,
         L = [for (j = [0 : n]) we_sb_level(j, depth, benches, lift)],
         up = [for (j = [0 : n - 1])
                  let (az0 = j % 2 == 0 ? a0 : a1, az1 = j % 2 == 0 ? a1 : a0, s = j % 2 == 0 ? 1 : -1,
                       r = we_sb_lane(j, r_floor, w, true))
                      each concat(we_sb_lane_pts(az0, az1, r, L[j], L[j + 1]),
                                  j < n - 1 ? we_sb_hairpin(az1, s, r, we_sb_lane(j + 1, r_floor, w, true), L[j + 1])
                                            : we_sb_bulb(az1, s, r, L[n], we_sb_bulb_r()))],
         down = [for (j = [n - 1 : -1 : 0])
                    let (az0 = j % 2 == 0 ? a1 : a0, az1 = j % 2 == 0 ? a0 : a1, s = j % 2 == 0 ? -1 : 1,
                         r = we_sb_lane(j, r_floor, w, false))
                        each concat(we_sb_lane_pts(az0, az1, r, L[j + 1], L[j]),
                                    j > 0 ? we_sb_hairpin(az1, s, r, we_sb_lane(j - 1, r_floor, w, false), L[j])
                                          : we_sb_bulb(az1, s, r, L[0], we_sb_bulb_r()))])
        concat(up, down);

// 一段沿方位角铺开的实心路基（顶面从 z0 线性变到 z1，底面 zb），径向 [r_in, r_out]
module we_sb_sector(az0, az1, r_in, r_out, z0, z1, zb, th = 0)
{
    n = max(1, ceil(abs(az1 - az0) * PI / 180 * r_out / 6));
    for (i = [0 : n - 1])
    {
        ta = i / n;
        tb = (i + 1) / n;
        hull()
        {
            for (t = [ta, tb])
            {
                az = az0 + (az1 - az0) * t;
                zt = z0 + (z1 - z0) * t;
                bot = th > 0 ? zt - th : zb;
                rotate([0, 0, az]) translate([(r_in + r_out) / 2, 0, (zt + bot) / 2]) cube([r_out - r_in, 0.05, zt - bot], center = true);
            }
        }
    }
}

module we_pit_switchback(a0 = 180, a1 = 215, r_floor = 80, r_rim = 200, depth = 52, benches = 9, face = 4.5, lift = 2.6)
{
    w = we_sb_w(r_floor, r_rim, benches);
    // 折返 / 坑口掉头平台沿方位角伸出的长度（米）
    land = 12.5;
    gk_flatten()
    {
        for (j = [0 : benches - 1])
        {
            v = r_floor + j * w;
            rin = v - we_sb_road();
            zs = j % 2 == 0 ? we_sb_level(j, depth, benches, lift) : we_sb_level(j + 1, depth, benches, lift);
            ze = j % 2 == 0 ? we_sb_level(j + 1, depth, benches, lift) : we_sb_level(j, depth, benches, lift);
            // 路基：压在第 j 级台面上、靠着第 j+1 级坡面（坡面那一截在低端埋进岩体，高端补齐坡面接上台面）
            we_m_frost([0.20, 0.22, 0.25], s = 5.0)
                we_sb_sector(a0, a1, rin, v + face + 0.6, zs - 0.3, ze - 0.3, we_sb_level(j, depth, benches, lift) - 3.5);
            // 压实的雪路面
            we_m_snow([0.50, 0.53, 0.58], s = 4.0)
                we_sb_sector(a0, a1, rin + 0.9, v + face + 0.6, zs, ze, 0, th = 0.32);
            // 坑心一侧的挡车土埂
            we_m_frost([0.30, 0.32, 0.36], s = 3.0)
                we_sb_sector(a0, a1, rin, rin + 0.9, zs + 0.55, ze + 0.55, we_sb_level(j, depth, benches, lift) - 1.0);
            // 折返平台 / 坑口掉头平台（第 j+1 级高度，接住两段坡道和两条掉头弯；坑口的灯泡形掉头更宽更长）
            {
                last = j == benches - 1;
                az_end = j % 2 == 0 ? a1 : a0;
                sg = j % 2 == 0 ? 1 : -1;
                rl = last ? rin - 3.5 : rin;
                rout = last ? v + face + 0.6 : v + w;
                ext = (last ? 15.5 : land) / ((rl + rout) / 2) * 180 / PI;
                zl = we_sb_level(j + 1, depth, benches, lift);
                zb = we_sb_level(j, depth, benches, lift);
                we_m_frost([0.20, 0.22, 0.25], s = 5.0)
                    we_sb_sector(az_end, az_end + sg * ext, rl, rout, zl - 0.3, zl - 0.3, zb - 3.5);
                we_m_snow([0.50, 0.53, 0.58], s = 4.0)
                    we_sb_sector(az_end, az_end + sg * ext, rl + 0.9, rout, zl, zl, 0, th = 0.32);
                we_m_frost([0.30, 0.32, 0.36], s = 3.0)
                {
                    we_sb_sector(az_end, az_end + sg * ext, rl, rl + 0.9, zl + 0.55, zl + 0.55, zb - 1.0);
                    rotate([0, 0, az_end + sg * ext]) translate([(rl + rout) / 2, -sg * 0.45, zl])
                        we_boxc([rout - rl, 0.9, 1.1]);
                }
            }
        }
        // 土埂上的橙色反光桩（夜里沿坡道勾出之字线）
        for (j = [0 : benches - 1])
        {
            v = r_floor + j * w;
            rin = v - we_sb_road() + 0.45;
            n = max(2, round((a1 - a0) * PI / 180 * rin / 12));
            for (i = [0 : n])
            {
                t = i / n;
                az = a0 + (a1 - a0) * t;
                z = (j % 2 == 0) ? we_sb_level(j, depth, benches, lift) + (we_sb_level(j + 1, depth, benches, lift) - we_sb_level(j, depth, benches, lift)) * t : we_sb_level(j + 1, depth, benches, lift) + (we_sb_level(j, depth, benches, lift) - we_sb_level(j + 1, depth, benches, lift)) * t;
                we_m_steel(we_STEELD(), s = 1.0)
                    translate(we_sb_polar(az, rin, z + 0.4)) cylinder(r = 0.07, h = 1.85, $fn = 5);
                we_m_emit(we_LAMP_WARM(), e = 14.0)
                    translate(we_sb_polar(az, rin, z + 2.25)) cylinder(r = 0.11, h = 0.22, $fn = 6);
            }
        }
    }
}

// 坑内移动照明塔（拖车 + 柴油发电机 + 伸缩桅杆 + 四灯头），朝局部 +X 照
module we_prop_light_tower(h = 9.0, winch = true)
{
    gk_flatten()
    {
        we_m_paint(we_HAZARD())
        {
            translate([0, 0, 0.95]) we_boxc([3.6, 1.7, 1.3]);
            translate([2.5, 0, 0.55]) we_boxc([1.6, 0.2, 0.18]);
        }
        we_m_steel(we_STEELD(), s = 1.5)
        {
            for (sy = [-0.95, 0.95])
                translate([-0.4, sy, 0.42]) rotate([90, 0, 0]) cylinder(r = 0.42, h = 0.3, center = true, $fn = 10);
            for (sx = [-1.6, 1.6], sy = [-1.2, 1.2])
                translate([sx, sy, 0.3]) we_boxc([0.2, 0.2, 0.6]);
            translate([-1.2, 0, 1.6]) cylinder(r1 = 0.16, r2 = 0.10, h = h - 1.2, $fn = 6);
            translate([-1.2, 0, h + 0.35]) we_boxc([0.25, 2.4, 0.18]);
            translate([-1.2, 0, h + 1.05]) we_boxc([0.25, 2.4, 0.18]);
        }
        we_m_emit(we_LAMP_COLD(), e = 36.0)
        {
            for (sy = [-0.62, 0.62], sz = [0.7, 1.4])
                translate([-1.0, sy, h + sz - 0.0]) rotate([0, -18, 0]) we_boxc([0.18, 0.5, 0.42]);
        }
    }
}

// 履带式潜孔钻机（坑内台阶上）：车头 +X、履带底 z = 0；tilt 钻架后仰角（度）。
//   履带、机舱、钻架、灯具拆成 we_dr_* 几块，在本 gk_flatten 里合并成一个节点
module we_veh_drill_rig(tilt = 8, winch = true)
{
    gk_flatten()
    {
        we_dr_tracks();
        we_dr_house();
        we_dr_mast(tilt);
        we_dr_lights(tilt);
    }
}

// 钻机履带：链板环带（两端绕驱动轮 / 导向轮）+ 链板齿，环内是履带架、支重轮、托链轮；黄色轮毂盖；两条履带间的横梁
module we_dr_tracks()
{
    for (sy = [-1.35, 1.35])
    {
        we_m_grime([0.13, 0.13, 0.14], s = 1.2)
        {
            translate([0, sy, 0]) difference()
            {
                hull()
                    for (sx = [-2.4, 2.4])
                        translate([sx, 0, 0.55]) rotate([90, 0, 0]) cylinder(r = 0.55, h = 0.85, center = true, $fn = 16);
                hull()
                    for (sx = [-2.4, 2.4])
                        translate([sx, 0, 0.55]) rotate([90, 0, 0]) cylinder(r = 0.45, h = 1.0, center = true, $fn = 16);
            }
            for (i = [0 : 14], z = [0.03, 1.07])
                translate([-2.24 + i * 0.32, sy, z]) we_boxc([0.12, 0.85, 0.07]);
            for (sx = [-1, 1], a = [-60 : 30 : 60])
                translate([sx * 2.4, sy, 0.55]) rotate([0, sx * a, 0]) translate([sx * 0.58, 0, 0]) we_boxc([0.07, 0.85, 0.12]);
        }
        we_m_plate([0.16, 0.16, 0.17], s = 1.6, rows = 1, cols = 2, chip = 0.1, frost = 0.06, seed = 53)
            translate([0, sy, 0.6]) we_boxc([4.6, 0.6, 0.5]);
        we_m_metal([0.30, 0.30, 0.31], r = 0.5)
        {
            for (sx = [-2.4, 2.4])
                translate([sx, sy, 0.55]) rotate([90, 0, 0]) cylinder(r = 0.44, h = 0.7, center = true, $fn = 16);
            for (rx = [-1.5, -0.5, 0.5, 1.5])
                translate([rx, sy, 0.3]) rotate([90, 0, 0]) cylinder(r = 0.19, h = 0.7, center = true, $fn = 10);
            for (rx = [-1.0, 1.0])
                translate([rx, sy, 0.86]) rotate([90, 0, 0]) cylinder(r = 0.12, h = 0.5, center = true, $fn = 8);
        }
        we_m_paint(we_HAZARD())
            for (sx = [-2.4, 2.4])
                translate([sx, sy + (sy > 0 ? 0.36 : -0.36), 0.55]) rotate([90, 0, 0]) cylinder(r = 0.2, h = 0.06, center = true, $fn = 10);
    }
    we_m_grime([0.15, 0.15, 0.16], s = 1.4)
    {
        translate([0, 0, 0.75]) we_boxc([3.6, 1.0, 0.7]);
        for (x = [-1.2, 1.2])
            translate([x, 0, 0.6]) we_boxc([0.4, 2.2, 0.35]);
    }
}

// 钻机机舱：黄漆错缝板机座与驾驶室、深灰动力舱（侧百叶、后散热格栅、空滤、排气管）、带框车窗、
//   前甲板两侧护栏、左后爬梯与踏板、四只调平支腿
module we_dr_house()
{
    we_m_plate(we_HAZARD(), s = 1.8, rows = 2, cols = 2, chip = 0.10, frost = 0.035, seed = 51)
    {
        translate([-0.4, 0, 1.6]) gk_round_box([4.4, 2.6, 1.0], r = 0.05, segs = 1);
        translate([-1.6, 0.6, 2.9]) gk_round_box([1.7, 1.3, 1.6], r = 0.06, segs = 2);
        // 支腿悬臂与油缸缸筒
        for (lx = [1.5, -2.45], sy = [-1, 1])
        {
            translate([lx, sy * 1.68, 1.75]) we_boxc([0.3, 0.8, 0.25]);
            translate([lx, sy * 2.05, 0.75]) cylinder(r = 0.14, h = 1.1, $fn = 12);
        }
    }
    we_m_plate([0.20, 0.21, 0.22], s = 1.6, rows = 2, cols = 2, chip = 0.08, frost = 0.1, seed = 55)
    {
        translate([-2.6, -0.5, 2.6]) gk_round_box([1.6, 1.4, 1.2], r = 0.05, segs = 1);
        translate([-3.0, -0.5, 1.85]) we_boxc([0.8, 1.2, 0.3]);
        translate([-2.9, -0.2, 3.2]) cylinder(r = 0.18, h = 0.45, $fn = 12);
        translate([-1.8, -1.6, 2.075]) we_boxc([0.45, 0.6, 0.05]);
    }
    we_m_grime([0.10, 0.10, 0.11], s = 0.8)
    {
        for (i = [0 : 4])
            translate([-2.6, -1.22, 2.35 + i * 0.14]) rotate([30, 0, 0]) we_boxc([1.1, 0.03, 0.1]);
        translate([-3.42, -0.5, 2.6]) we_boxc([0.04, 1.1, 0.9]);
        translate([-2.2, -0.9, 3.2]) cylinder(r = 0.08, h = 0.9, $fn = 8);
        // 支腿底板
        for (lx = [1.5, -2.45], sy = [-1, 1])
            translate([lx, sy * 2.05, 0]) cylinder(r = 0.28, h = 0.1, $fn = 12);
    }
    we_m_metal([0.46, 0.47, 0.49], r = 0.4)
    {
        for (i = [0 : 5])
            translate([-3.45, -0.5, 2.22 + i * 0.15]) we_boxc([0.03, 1.05, 0.04]);
        translate([-2.2, -0.9, 4.12]) rotate([0, 20, 0]) cylinder(r = 0.11, h = 0.04, center = true, $fn = 10);
        // 左后爬梯
        for (lx = [-2.0, -1.6])
            translate([lx, -1.9, 0.2]) cylinder(r = 0.025, h = 1.9, $fn = 6);
        for (z = [0.4 : 0.3 : 1.9])
            translate([-1.8, -1.9, z]) we_boxc([0.38, 0.06, 0.035]);
    }
    we_m_chrome()
    {
        for (lx = [1.5, -2.45], sy = [-1, 1])
            translate([lx, sy * 2.05, 0.1]) cylinder(r = 0.07, h = 0.7, $fn = 8);
        translate([-1.2, 1.27, 2.4]) we_boxc([0.2, 0.05, 0.05]);
    }
    we_m_glass()
    {
        translate([-0.74, 0.6, 3.05]) we_boxc([0.06, 1.1, 0.8]);
        translate([-1.6, 1.26, 3.05]) we_boxc([1.2, 0.04, 0.8]);
    }
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
    {
        translate([-0.73, 0.6, 3.05]) difference()
        {
            we_boxc([0.1, 1.24, 0.94]);
            we_boxc([0.3, 1.08, 0.78]);
        }
        translate([-1.6, 1.27, 3.05]) difference()
        {
            we_boxc([1.34, 0.06, 0.94]);
            we_boxc([1.18, 0.2, 0.78]);
        }
    }
    we_m_paint(we_HAZARD())
        for (sy = [-1, 1])
        {
            for (x = [-0.5, 0.55, 1.6])
                translate([x, sy * 1.22, 2.1]) cylinder(r = 0.025, h = 0.85, $fn = 6);
            for (z = [2.55, 2.95])
                translate([0.55, sy * 1.22, z]) rotate([0, 90, 0]) cylinder(r = 0.028, h = 2.1, center = true, $fn = 6);
        }
}

// 钻架：四弦格构黄漆钻架（横撑 + 两侧交替斜撑）、顶部天车与滑轮、根部铰座与防尘罩、动力头与钻杆、
//   侧挂钻杆架、液压胶管；后仰支撑是油缸（缸筒 + 镀铬活塞杆）
module we_dr_mast(tilt = 8)
{
    mp = [2.0 - 0.22 * cos(tilt) - 3.3 * sin(tilt), 0, 0.3 - 0.22 * sin(tilt) + 3.3 * cos(tilt)];
    ma = [0.6, 0, 2.05];
    mm = ma + (mp - ma) * 0.55;
    translate([2.0, 0, 0.3]) rotate([0, -tilt, 0])
    {
        we_m_plate(we_HAZARD(), s = 1.2, rows = 3, cols = 1, chip = 0.14, frost = 0.03, seed = 57)
        {
            for (sx = [-0.22, 0.22], sy = [-0.32, 0.32])
                translate([sx, sy, 6.0]) we_boxc([0.12, 0.12, 12.0]);
            translate([0, 0, 12.1]) we_boxc([0.7, 0.9, 0.5]);
            translate([0, 0, 0.25]) we_boxc([0.7, 0.9, 0.5]);
        }
        we_m_paint(we_HAZARD())
        {
            for (z = [1.1 : 1.1 : 11.0])
            {
                for (sy = [-0.32, 0.32])
                    translate([0, sy, z]) we_boxc([0.44, 0.06, 0.06]);
                for (sx = [-0.22, 0.22])
                    translate([sx, 0, z]) we_boxc([0.06, 0.64, 0.06]);
            }
            for (i = [0 : 8], sy = [-0.32, 0.32])
                we_link([i % 2 == 0 ? -0.22 : 0.22, sy, 1.1 + i * 1.1], [i % 2 == 0 ? 0.22 : -0.22, sy, 2.2 + i * 1.1], 0.03, 4);
        }
        we_m_grime([0.12, 0.12, 0.13], s = 0.8)
        {
            translate([0, 0, 5.2]) we_boxc([0.36, 0.5, 0.7]);
            translate([0, 0, 5.55]) cylinder(r = 0.14, h = 0.4, $fn = 10);
        }
        we_m_metal([0.50, 0.51, 0.53], r = 0.35)
        {
            translate([0, 0, -0.3]) cylinder(r = 0.07, h = 5.2, $fn = 8);
            translate([0.1, 0, 12.45]) rotate([90, 0, 0]) cylinder(r = 0.28, h = 0.14, center = true, $fn = 14);
            for (k = [0 : 2])
                translate([-0.1 + k * 0.1, 0.55, 1.5]) cylinder(r = 0.045, h = 7.0, $fn = 6);
            for (z = [2.0, 8.0])
                translate([0, 0.45, z]) we_boxc([0.36, 0.3, 0.08]);
        }
        we_m_hose([0.04, 0.04, 0.045])
        {
            translate([0, 0, -0.3]) cylinder(r = 0.38, h = 0.35, $fn = 12);
            for (sy = [-0.12, 0.12])
                translate([-0.31, sy, 0.5]) cylinder(r = 0.035, h = 4.5, $fn = 6);
        }
    }
    we_m_grime([0.15, 0.15, 0.16], s = 1.0)
        we_link(ma, mm, 0.12, 8);
    we_m_chrome()
        we_link(mm, mp, 0.06, 8);
}

// 钻机灯具：驾驶室顶两盏冷白工作灯（带灯壳）、钻架中段工作灯、顶部红色航空灯、驾驶室暖色信标（带底座）
module we_dr_lights(tilt = 8)
{
    we_m_emit(we_LAMP_COLD(), e = 30.0)
    {
        translate([-0.7, 1.28, 3.7]) we_boxc([0.3, 0.12, 0.2]);
        translate([-0.7, -0.1, 3.7]) we_boxc([0.3, 0.12, 0.2]);
    }
    we_m_emit(we_LAMP_WARM(), e = 18.0)
        translate([-1.6, 0.6, 3.82]) cylinder(r = 0.14, h = 0.2, $fn = 8);
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
    {
        for (y = [1.28, -0.1])
            translate([-0.92, y, 3.7]) we_boxc([0.18, 0.18, 0.26]);
        translate([-1.6, 0.6, 3.69]) cylinder(r = 0.16, h = 0.14, $fn = 10);
    }
    translate([2.0, 0, 0.3]) rotate([0, -tilt, 0])
    {
        we_m_emit(we_LAMP_COLD(), e = 18.0)
            translate([0.33, 0, 6.0]) we_boxc([0.08, 0.3, 0.2]);
        we_m_metal([0.11, 0.115, 0.12], r = 0.5)
            translate([0.25, 0, 6.0]) we_boxc([0.12, 0.36, 0.26]);
        we_m_emit(we_LAMP_RED(), e = 20.0)
            translate([-0.3, 0, 12.44]) sphere(r = 0.1, $fn = 6);
    }
}

// 两座 we_prop_pylon 之间的 4 根导线（a、b = 塔基 [x, y, z]，塔不旋转：横担沿 X），sag = 跨中下垂（米）
module we_power_span(a, b, sag = 3.2, collision = "none")
{
    gk_flatten()
        we_m_steel([0.12, 0.13, 0.14], s = 1.0)
            for (c = [[-5.0, 16.3], [5.0, 16.3], [-3.7, 20.7], [3.7, 20.7]])
            {
                pa = [a[0] + c[0], a[1], a[2] + c[1]];
                pb = [b[0] + c[0], b[1], b[2] + c[1]];
                for (i = [0 : 7])
                {
                    t0 = i / 8;
                    t1 = (i + 1) / 8;
                    we_link(pa + (pb - pa) * t0 - [0, 0, 4 * sag * t0 * (1 - t0)],
                            pa + (pb - pa) * t1 - [0, 0, 4 * sag * t1 * (1 - t1)], 0.09, 4);
                }
            }
}

// 雪原散布件（W6-3）：集装箱、板房、油桶堆、防雪栅、雪檐。全部底面在 z = 0，局部 +X 为长边
module we_prop_container(seed = 1, stack = 1, winch = true)
{
    cols = [[0.46, 0.20, 0.12], [0.16, 0.26, 0.40], [0.40, 0.42, 0.44], [0.62, 0.48, 0.12], [0.22, 0.30, 0.22]];
    gk_flatten()
    {
        for (k = [0 : stack - 1])
        {
            c = cols[we_rnd(seed * 3 + k, len(cols))];
            dz = k * 2.6;
            yaw = k == 0 ? 0 : we_rndr(seed * 5 + k, -9, 9);
            translate([0, 0, dz]) rotate([0, 0, yaw])
            {
                we_m_paint(c)
                {
                    translate([0, 0, 1.3]) we_boxc([6.06, 2.44, 2.59]);
                    // 侧面压筋
                    for (x = [-2.6 : 0.65 : 2.6], sy = [-1.25, 1.25])
                        translate([x, sy, 1.3]) we_boxc([0.18, 0.08, 2.3]);
                }
                we_m_steel(we_STEELD(), s = 1.0)
                {
                    // 箱门锁杆与角件
                    for (sy = [-0.85, -0.3, 0.3, 0.85])
                        translate([3.05, sy, 1.3]) cylinder(r = 0.04, h = 2.3, center = true, $fn = 4);
                    for (sx = [-2.95, 2.95], sy = [-1.14, 1.14], sz = [0.1, 2.49])
                        translate([sx, sy, sz]) we_boxc([0.2, 0.2, 0.2]);
                }
            }
        }
        we_m_snow(we_SNOW(), s = 1.5)
            translate([0, 0, stack * 2.6 - 0.05]) scale([3.0, 1.2, 0.28]) sphere(r = 1.0, $fn = 10);
        we_m_snow(we_SNOW(), s = 1.5)
            translate([0, -1.5, 0]) scale([3.4, 1.1, 0.7]) sphere(r = 1.0, $fn = 10);
    }
}

module we_prop_hut(seed = 1, winch = true)
{
    lit = we_rnd(seed * 7, 3) != 0;
    gk_flatten()
    {
        we_m_paint(we_rnd(seed, 2) == 0 ? [0.55, 0.30, 0.14] : [0.30, 0.34, 0.38])
            translate([0, 0, 1.55]) we_boxc([6.2, 4.0, 2.7]);
        we_m_steel(we_STEELD(), s = 1.2)
        {
            // 撬装底座 + 门 + 烟囱 + 天线
            for (sy = [-1.6, 1.6]) translate([0, sy, 0.12]) we_boxc([7.0, 0.3, 0.24]);
            translate([3.12, 0.9, 1.25]) we_boxc([0.08, 0.95, 2.0]);
            translate([-2.0, 1.0, 3.2]) cylinder(r = 0.14, h = 1.8, $fn = 6);
            translate([2.2, -1.4, 3.2]) cylinder(r = 0.03, h = 3.0, $fn = 4);
        }
        // 覆雪坡屋顶
        we_m_snow(we_SNOW(), s = 1.5)
            hull()
            {
                translate([0, 0, 2.95]) we_boxc([6.8, 4.6, 0.12]);
                translate([0, 0, 3.75]) we_boxc([6.8, 0.4, 0.1]);
            }
        we_m_snow(we_SNOW(), s = 1.5)
            translate([0, 2.6, 0]) scale([3.6, 1.2, 0.9]) sphere(r = 1.0, $fn = 10);
        if (lit)
            we_m_emit(we_LAMP_WARM(), e = 9.0)
            {
                translate([3.12, -0.7, 1.7]) we_boxc([0.06, 1.0, 0.7]);
                translate([-1.0, -2.02, 1.7]) we_boxc([1.2, 0.06, 0.7]);
            }
        else
            we_m_glass()
                translate([3.12, -0.7, 1.7]) we_boxc([0.06, 1.0, 0.7]);
    }
}

module we_prop_barrels(seed = 1, collision = "none")
{
    cols = [[0.50, 0.12, 0.10], [0.16, 0.30, 0.46], [0.58, 0.48, 0.10], [0.30, 0.32, 0.30]];
    gk_flatten()
    {
        we_m_steel([0.30, 0.24, 0.18], s = 1.0)
            translate([0, 0, 0.07]) we_boxc([2.4, 2.4, 0.14]);
        for (k = [0 : 4 + we_rnd(seed, 3)])
        {
            down = we_rnd(seed * 11 + k, 5) == 0;
            px = we_rndr(seed * 13 + k, -1.6, 1.6);
            py = we_rndr(seed * 17 + k, -1.6, 1.6);
            we_m_paint(cols[we_rnd(seed * 19 + k, len(cols))])
                if (down)
                    translate([px + 1.0, py, 0.3]) rotate([90, 0, we_rndr(seed + k, 0, 180)]) cylinder(r = 0.3, h = 0.9, center = true, $fn = 10);
                else
                    translate([px, py, 0.14]) cylinder(r = 0.3, h = 0.9, $fn = 10);
        }
        we_m_snow(we_SNOW(), s = 1.0)
            translate([0, 0.4, 0]) scale([1.8, 1.3, 0.35]) sphere(r = 1.0, $fn = 8);
    }
}

// 防雪栅：立柱 + 三道横板，背风侧堆着一道雪
module we_prop_snow_fence(length = 18, seed = 1, collision = "none")
{
    gk_flatten()
    {
        we_m_steel([0.34, 0.26, 0.18], s = 1.2)
        {
            for (x = [-length / 2 : 2.5 : length / 2])
                translate([x, 0, 0]) rotate([0, we_rndr(seed + x, -6, 6), 0]) translate([0, 0, 1.1]) we_boxc([0.14, 0.14, 2.3]);
            for (z = [0.8, 1.35, 1.9])
                translate([0, 0, z]) rotate([we_rndr(seed * 3 + z * 10, -2, 2), 0, 0]) we_boxc([length, 0.05, 0.32]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, -1.6, 0]) scale([length * 0.55, 2.4, 1.1]) sphere(r = 1.0, $fn = 12);
    }
}

// 雪檐：风吹出的长条雪垄，一侧缓坡、另一侧陡檐
module we_prop_drift(seed = 1, collision = "none")
{
    l = we_rndr(seed + 1, 8, 18);
    h = we_rndr(seed + 2, 0.8, 1.8);
    gk_flatten()
        we_m_snow(we_SNOW(), s = 3.0)
            hull()
            {
                translate([0, 0, 0]) scale([l * 0.5, h * 2.6, h * 0.5]) sphere(r = 1.0, $fn = 12);
                translate([0, -h * 0.9, h * 0.55]) scale([l * 0.42, h * 0.5, h * 0.45]) sphere(r = 1.0, $fn = 10);
            }
}

// 北侧工业带街区件（W6-4）：占地都在 24 × 20 m 以内、高度 ≤ 26 m（镜头 19-22 s 从 44 m 以上掠过），
//   局部原点在占地中心、底面 z = 0
// 锯齿屋顶车间：一排采光天窗朝北，侧墙一条暖光窗带，山墙大门
module we_bldg_shed(seed = 1)
{
    w = we_rndr(seed + 1, 18, 24);
    d = we_rndr(seed + 2, 11, 15);
    h = we_rndr(seed + 3, 7, 10);
    n = 4;
    gk_flatten()
    {
        we_m_paint(we_rnd(seed, 3) == 0 ? [0.40, 0.36, 0.30] : [0.34, 0.37, 0.40])
            translate([0, 0, h / 2]) we_boxc([w, d, h]);
        we_m_steel(we_STEELD(), s = 2.0)
        {
            for (k = [0 : n - 1])
                translate([-w / 2 + (k + 0.5) * w / n, 0, h])
                    hull()
                    {
                        translate([-w / n / 2, 0, 0.1]) we_boxc([0.1, d, 0.2]);
                        translate([w / n / 2 - 0.1, 0, 1.6]) we_boxc([0.1, d, 0.2]);
                        translate([w / n / 2 - 0.1, 0, 0.1]) we_boxc([0.1, d, 0.2]);
                    }
            translate([w / 2 + 0.05, 0, h * 0.38]) we_boxc([0.12, d * 0.4, h * 0.7]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            for (k = [0 : n - 1])
                translate([-w / 2 + (k + 0.5) * w / n - 0.5, 0, h + 0.75])
                    rotate([0, -atan(1.5 / (w / n)), 0]) we_boxc([w / n * 0.85, d * 0.98, 0.18]);
        we_m_emit(we_rnd(seed * 3, 3) == 0 ? we_LAMP_COLD() : we_LAMP_WARM(), e = 8.0)
        {
            for (sy = [-1, 1])
                translate([0, sy * (d / 2 + 0.05), h * 0.62]) we_boxc([w * 0.86, 0.1, 0.8]);
            for (k = [0 : n - 1])
                translate([-w / 2 + (k + 1) * w / n - 0.2, 0, h + 1.0]) we_boxc([0.1, d * 0.9, 0.7]);
        }
    }
}

// 储罐组：2-4 座立式储罐 + 环梁 + 盘梯 + 罐间管线 + 防火堤
module we_bldg_tank_cluster(seed = 1)
{
    n = 2 + we_rnd(seed, 3);
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 3.0)
            difference()
            {
                translate([0, 0, 0.5]) we_boxc([n * 6.4 + 3, 14, 1.0]);
                translate([0, 0, 0.8]) we_boxc([n * 6.4 + 2, 13, 1.0]);
            }
        for (k = [0 : n - 1])
        {
            r = we_rndr(seed * 5 + k, 2.4, 3.0);
            h = we_rndr(seed * 7 + k, 8, 15);
            x = (k - (n - 1) / 2) * 6.4;
            y = (k % 2) * 1.6 - 0.8;
            we_m_steel(k % 2 == 0 ? [0.62, 0.64, 0.66] : [0.46, 0.50, 0.54], s = 3.0)
            {
                translate([x, y, 0]) cylinder(r = r, h = h, $fn = 16);
                for (z = [h * 0.33, h * 0.66]) translate([x, y, z]) cylinder(r = r + 0.12, h = 0.25, $fn = 16);
            }
            we_m_steel(we_STEELD(), s = 1.0)
            {
                // 盘梯（螺旋一圈的踏板）
                for (i = [0 : 9])
                    translate([x, y, h * i / 10]) rotate([0, 0, i * 30]) translate([r + 0.4, 0, 0]) we_boxc([0.8, 0.6, 0.12]);
                translate([x, y, h]) cylinder(r1 = r, r2 = 0.6, h = 1.0, $fn = 16);
            }
            we_m_snow(we_SNOW(), s = 1.0)
                translate([x, y, h + 0.4]) cylinder(r1 = r * 0.9, r2 = 0.4, h = 0.75, $fn = 16);
            we_m_emit(we_LAMP_RED(), e = 18.0)
                translate([x, y, h + 1.05]) sphere(r = 0.2, $fn = 6);
        }
        we_m_steel([0.34, 0.37, 0.41], s = 2.0)
            translate([0, -5.6, 3.2]) rotate([0, 90, 0]) cylinder(r = 0.45, h = n * 6.4 + 2, center = true, $fn = 8);
        we_m_steel(we_STEELD(), s = 1.0)
            for (x = [-n * 3.2 : 6.4 : n * 3.2]) translate([x, -5.6, 1.4]) we_boxc([0.3, 0.3, 2.8]);
    }
}

// 双曲冷却塔（分段收腰的圆台近似），塔口一圈红色航空灯
module we_bldg_cooling_tower(h = 24, r = 9.5)
{
    z1 = h * 0.72;
    gk_flatten()
    {
        we_m_frost([0.52, 0.55, 0.58], s = 6.0)
            difference()
            {
                union()
                {
                    cylinder(r1 = r, r2 = r * 0.62, h = z1, $fn = 28);
                    translate([0, 0, z1]) cylinder(r1 = r * 0.62, r2 = r * 0.70, h = h - z1, $fn = 28);
                }
                translate([0, 0, 2.6]) cylinder(r1 = r - 0.8, r2 = r * 0.62 - 0.6, h = z1 - 2.6 + 0.01, $fn = 28);
                translate([0, 0, z1]) cylinder(r1 = r * 0.62 - 0.6, r2 = r * 0.70 - 0.6, h = h - z1 + 0.1, $fn = 28);
            }
        // 底部进风口支柱环
        we_m_steel(we_STEELD(), s = 2.0)
            for (k = [0 : 13]) rotate([0, 0, k * 360 / 14]) translate([r - 0.5, 0, 1.3]) we_boxc([0.5, 0.5, 2.6]);
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, 0, h - 0.1]) difference()
            {
                cylinder(r = r * 0.70 + 0.1, h = 0.3, $fn = 28);
                cylinder(r = r * 0.70 - 0.7, h = 1.0, center = true, $fn = 28);
            }
        we_m_emit(we_LAMP_RED(), e = 22.0)
            for (k = [0 : 3]) rotate([0, 0, k * 90 + 20]) translate([r * 0.70, 0, h + 0.3]) sphere(r = 0.35, $fn = 6);
    }
}

// 变电站：门型构架 + 变压器 + 围栏 + 一排瓷瓶
module we_bldg_substation(seed = 1)
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 3.0)
            translate([0, 0, 0.15]) we_boxc([22, 15, 0.3]);
        we_m_steel(we_STEELD(), s = 2.0)
        {
            for (x = [-8, 0, 8])
            {
                for (sy = [-5, 5]) translate([x, sy, 5.5]) we_boxc([0.4, 0.4, 11]);
                translate([x, 0, 11]) we_boxc([0.5, 10.6, 0.5]);
            }
            for (x = [-10.8, 10.8]) translate([x, 0, 1.0]) we_boxc([0.08, 15, 2.0]);
            for (y = [-7.4, 7.4]) translate([0, y, 1.0]) we_boxc([21.6, 0.08, 2.0]);
            for (x = [-10.8 : 2.7 : 10.8], y = [-7.4, 7.4]) translate([x, y, 1.05]) we_boxc([0.12, 0.12, 2.1]);
        }
        we_m_paint([0.30, 0.36, 0.30])
            for (x = [-4, 4])
            {
                translate([x, 0, 1.6]) we_boxc([3.2, 4.4, 3.2]);
                for (sy = [-2.45, 2.45]) translate([x, sy, 1.6]) we_boxc([2.4, 0.5, 2.6]);
            }
        we_m_glass()
            for (x = [-8, 0, 8], sy = [-3, 0, 3]) translate([x, sy, 9.6]) cylinder(r = 0.22, h = 1.4, $fn = 6);
        we_m_snow(we_SNOW(), s = 1.0)
            for (x = [-4, 4]) translate([x, 0, 3.25]) we_boxc([3.0, 4.2, 0.15]);
        we_m_emit(we_LAMP_COLD(), e = 20.0)
            for (x = [-10.6, 10.6]) translate([x, 7.2, 2.4]) we_boxc([0.3, 0.3, 0.2]);
    }
}

// 多层工房：主楼 + 楼梯塔 + 屋顶设备，几层暖 / 冷灯窗
module we_bldg_workshop(seed = 1)
{
    w = we_rndr(seed + 1, 12, 18);
    d = we_rndr(seed + 2, 9, 13);
    fl = 3 + we_rnd(seed, 4);
    h = fl * 3.6;
    gk_flatten()
    {
        we_m_frost(we_rnd(seed * 3, 2) == 0 ? we_CONC() : [0.40, 0.42, 0.45], s = 3.0)
        {
            translate([0, 0, h / 2]) we_boxc([w, d, h]);
            translate([w / 2 + 1.6, d * 0.2, (h + 3) / 2]) we_boxc([3.2, 3.6, h + 3]);
        }
        we_m_steel(we_STEELD(), s = 2.0)
        {
            translate([-w * 0.2, 0, h + 1.0]) we_boxc([w * 0.35, d * 0.5, 2.0]);
            for (k = [0 : 1]) translate([w * 0.2 + k * 2.4, -d * 0.2, h]) cylinder(r = 0.9, h = 2.4, $fn = 10);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, 0, h + 0.08]) we_boxc([w * 0.98, d * 0.98, 0.16]);
        we_m_emit(we_rnd(seed * 5, 2) == 0 ? we_LAMP_WARM() : we_LAMP_COLD(), e = 7.5)
            for (f = [0 : fl - 1])
                if (we_rnd(seed * 31 + f, 4) != 0)
                    for (sy = [-1, 1])
                        translate([0, sy * (d / 2 + 0.05), 1.8 + f * 3.6]) we_boxc([w * 0.8, 0.1, 0.9]);
    }
}

// 厂区围墙：混凝土墙段 + 墙头灯，沿局部 +X 长 length
module we_prop_wall(length = 40)
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 3.0)
        {
            translate([length / 2, 0, 1.5]) we_boxc([length, 0.4, 3.0]);
            for (x = [0 : 6 : length]) translate([x, 0, 1.6]) we_boxc([0.7, 0.7, 3.2]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([length / 2, 0, 3.08]) we_boxc([length, 0.5, 0.16]);
        we_m_emit(we_LAMP_WARM(), e = 14.0)
            for (x = [3 : 18 : length]) translate([x, 0.3, 2.8]) we_boxc([0.3, 0.2, 0.2]);
    }
}

// 铁路专用线：两根钢轨 + 枕木，北侧（局部 +Y）一座带雨棚的装车站台，轨上停着漏斗矿车（沿局部 +X 长 length）
module we_rail_siding(length = 120, wagons = 4)
{
    gk_flatten()
    {
        we_m_steel([0.26, 0.22, 0.18], s = 1.0)
            for (x = [0 : 1.6 : length]) translate([x, 0, 0.08]) we_boxc([0.3, 2.6, 0.16]);
        we_m_steel([0.40, 0.42, 0.44], s = 1.0)
            for (sy = [-0.72, 0.72]) translate([length / 2, sy, 0.24]) we_boxc([length, 0.12, 0.16]);
        // 站台 + 雨棚
        we_m_frost(we_CONC(), s = 3.0)
            translate([length * 0.55, 4.4, 0.6]) we_boxc([length * 0.5, 4.6, 1.2]);
        we_m_steel(we_STEELD(), s = 2.0)
        {
            for (x = [length * 0.32 : 8 : length * 0.78]) translate([x, 5.6, 3.3]) we_boxc([0.3, 0.3, 4.2]);
            translate([length * 0.55, 4.6, 5.5]) we_boxc([length * 0.48, 5.2, 0.25]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([length * 0.55, 4.6, 5.7]) we_boxc([length * 0.47, 5.0, 0.18]);
        we_m_emit(we_LAMP_COLD(), e = 16.0)
            for (x = [length * 0.34 : 12 : length * 0.76]) translate([x, 4.0, 5.25]) we_boxc([1.2, 0.3, 0.12]);
        // 漏斗矿车
        for (k = [0 : wagons - 1])
        {
            x = length * 0.18 + k * 13.5;
            we_m_paint(k % 2 == 0 ? [0.36, 0.20, 0.12] : [0.30, 0.30, 0.32])
                hull()
                {
                    translate([x, 0, 2.9]) we_boxc([12, 3.0, 2.6]);
                    translate([x, 0, 1.2]) we_boxc([7, 1.6, 0.6]);
                }
            we_m_steel(we_STEELD(), s = 1.0)
                for (bx = [-4.6, 4.6], sy = [-0.72, 0.72])
                    translate([x + bx, sy, 0.62]) rotate([90, 0, 0]) cylinder(r = 0.45, h = 0.2, center = true, $fn = 8);
            we_m_frost([0.10, 0.11, 0.13], s = 1.0)
                translate([x, 0, 4.15]) scale([5.4, 1.3, 0.5]) sphere(r = 1.0, $fn = 8);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([x, 0, 4.45]) scale([4.6, 1.0, 0.3]) sphere(r = 1.0, $fn = 8);
        }
    }
}

// 坑底穹顶生活舱（参考帧 t≈14-16 s 右下角那团暖光玻璃穹顶）：环形基座窗带 + 网格肋穹顶 + 内部暖光楼块
module we_bldg_dome_habitat(r = 14)
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 3.0)
            difference()
            {
                cylinder(r = r, h = 4.5, $fn = 24);
                translate([0, 0, 0.6]) cylinder(r = r - 1.2, h = 5, $fn = 24);
            }
        we_m_emit(we_LAMP_WARM(), e = 10.0)
        {
            for (k = [0 : 17])
                rotate([0, 0, k * 20]) translate([r + 0.05, 0, 2.6]) we_boxc([0.2, 2.6, 1.0]);
        }
        // 内部楼块（透过穹顶网格看到的暖光）
        we_m_frost([0.50, 0.46, 0.40], s = 2.0)
        {
            for (k = [0 : 6])
                rotate([0, 0, k * 51]) translate([r * we_rndr(k + 1, 0.1, 0.55), 0, 0.6])
                    we_slab([we_rndr(k + 2, 3, 5), we_rndr(k + 3, 3, 5), we_rndr(k + 4, 3, 7)]);
        }
        we_m_emit([1.0, 0.70, 0.40], e = 7.0)
        {
            for (k = [0 : 6])
                rotate([0, 0, k * 51 + 8]) translate([r * we_rndr(k + 1, 0.1, 0.55), 0, we_rndr(k + 9, 2.0, 5.5)])
                    we_boxc([3.2, 3.2, 0.5]);
        }
        // 网格肋穹顶（经线 + 纬线）
        we_m_steel([0.62, 0.66, 0.70], s = 2.0)
        {
            for (k = [0 : 11])
                rotate([0, 0, k * 30])
                    for (j = [0 : 5])
                        we_link([r * cos(j * 15), 0, 4.5 + r * 0.8 * sin(j * 15)],
                                [r * cos((j + 1) * 15), 0, 4.5 + r * 0.8 * sin((j + 1) * 15)], 0.22, 5);
            for (j = [1 : 4])
                translate([0, 0, 4.5 + r * 0.8 * sin(j * 18)])
                    difference()
                    {
                        cylinder(r = r * cos(j * 18) + 0.2, h = 0.4, center = true, $fn = 24);
                        cylinder(r = r * cos(j * 18) - 0.2, h = 0.6, center = true, $fn = 24);
                    }
        }
        we_m_emit(we_LAMP_RED(), e = 26.0)
            translate([0, 0, 4.9 + r * 0.8]) sphere(r = 0.5, $fn = 8);
    }
}

// 北侧工业区厂房单元（坑北缘到发动机基座之间）：主厂房 + 锯齿屋顶 + 储罐 + 烟囱 + 管廊 + 窗带灯
module we_bldg_plant(seed = 1)
{
    w = we_rndr(seed + 1, 26, 44);
    d = we_rndr(seed + 2, 18, 30);
    h = we_rndr(seed + 3, 12, 26);
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 4.0)
        {
            we_slab([w, d, h]);
            for (k = [0 : 3])
                translate([-w * 0.375 + k * w * 0.25, 0, h]) we_slab([w * 0.24, d, 2.4]);
        }
        we_m_steel(we_STEEL(), s = 3.0)
        {
            // 储罐两座
            for (k = [0 : 1])
                translate([w * 0.5 + 9 + k * 13, d * 0.1, 0]) cylinder(r = 5.5, h = h * 0.9, $fn = 14);
            // 烟囱
            translate([-w * 0.32, d * 0.25, h]) cylinder(r1 = 1.8, r2 = 1.3, h = h * 1.1, $fn = 10);
            // 管廊
            translate([0, -d * 0.5 - 4, h * 0.55]) we_boxc([w + 24, 2.0, 1.4]);
            for (px = [-w * 0.5 : 8 : w * 0.5 + 12])
                translate([px, -d * 0.5 - 4, 0]) we_slab([0.6, 0.6, h * 0.55]);
        }
        we_m_snow(we_SNOW(), s = 3.0)
        {
            translate([0, 0, h + 2.4]) we_boxc([w * 0.98, d * 0.96, 0.4]);
            for (k = [0 : 1])
                translate([w * 0.5 + 9 + k * 13, d * 0.1, h * 0.9]) cylinder(r = 5.6, h = 0.5, $fn = 14);
        }
        we_m_emit(we_rnd(seed, 3) == 0 ? we_LAMP_COLD() : we_LAMP_WARM(), e = 9.0)
        {
            for (z = [3.5 : 5.5 : h - 2])
            {
                translate([0, -d * 0.5 - 0.05, z]) we_boxc([w * 0.8, 0.12, 0.9]);
                translate([0, d * 0.5 + 0.05, z]) we_boxc([w * 0.8, 0.12, 0.9]);
            }
        }
        we_m_emit(we_LAMP_RED(), e = 26.0)
            translate([-w * 0.32, d * 0.25, h * 2.12]) sphere(r = 0.5, $fn = 8);
    }
}

// 发动机基座巨构城（一个扇区；局部原点 = 发动机中心）：环带上层层叠叠的工业巨块，
//   越靠塔身越高，朝外立面带成排冷白/暖橙窗光与红色航空灯（参考帧 t≈21-24 s 的"钢铁城市"）。
module we_mega_engine_city(a0 = -150, a1 = -30, r0 = 470, r1 = 760, seed = 1, collision = "none")
{
    gk_flatten()
    {
        for (ri = [0 : 7])
        {
            rr = r0 + (r1 - r0) * (ri + 0.5) / 8;
            n = floor((a1 - a0) * 3.14159 / 180 * rr / 46);
            for (k = [0 : max(0, n - 1)])
            {
                sd = seed * 7919 + ri * 613 + k * 37;
                a = a0 + (a1 - a0) * (k + we_rndr(sd, 0.15, 0.85)) / max(1, n);
                u = 1 - (rr - r0) / (r1 - r0);
                hh = (18 + 150 * u * u) * we_rndr(sd + 1, 0.55, 1.15);
                bw = we_rndr(sd + 2, 22, 40);
                bd = we_rndr(sd + 3, 18, 34);
                ox = we_rndr(sd + 4, -5, 5);
                oy = we_rndr(sd + 5, -3, 3);
                hu = hh * we_rndr(sd + 6, 0.15, 0.4);
                rotate([0, 0, a]) translate([rr, 0, -6]) rotate([0, 0, 90])
                {
                    // 立面印花：楼板带 + 窗格（深色光滑玻璃），色调逐栋略有不同
                    we_m_facade(we_rnd(sd + 11, 3) == 0 ? [0.25, 0.26, 0.27] : [0.19, 0.21, 0.24], s = 12,
                                floors = 3, bays = 4, seed = we_rnd(sd + 12, 4))
                    {
                        we_slab([bw, bd, hh]);
                        translate([ox, oy, hh]) we_slab([bw * 0.55, bd * 0.6, hu]);
                    }
                    we_m_snow(we_SNOW(), s = 10.0)
                    {
                        translate([0, 0, hh]) we_boxc([bw * 0.98, bd * 0.98, 0.8]);
                        translate([ox, oy, hh + hu]) we_boxc([bw * 0.54, bd * 0.59, 0.5]);
                    }
                    // 屋顶设备：风冷机组箱、排风竖管、卧式储罐（避开退台塔楼，挤在屋面四角）
                    we_m_plate([0.24, 0.25, 0.27], s = 4, rows = 2, cols = 2, chip = 0.05, frost = 0.3, seed = we_rnd(sd + 13, 5))
                        for (c = [0 : 2])
                        {
                            cx = (we_rnd(sd + 20 + c, 2) * 2 - 1) * bw * 0.33;
                            cy = (c % 2 == 0 ? -1 : 1) * bd * 0.30;
                            translate([cx, cy, hh]) we_slab([we_rndr(sd + 23 + c, 3, 6.5), we_rndr(sd + 26 + c, 2.5, 5), we_rndr(sd + 29 + c, 1.4, 3.2)]);
                        }
                    if (we_rnd(sd + 14, 100) < 60)
                        we_m_heat(6, seed = we_rnd(sd + 15, 3))
                            translate([-ox * 0.4 + bw * 0.12, -bd * 0.12, hh]) cylinder(r = we_rndr(sd + 16, 0.8, 1.6), h = we_rndr(sd + 17, 5, 12), $fn = 10);
                    if (we_rnd(sd + 18, 100) < 30)
                        we_m_plate([0.30, 0.31, 0.32], s = 5, rows = 1, cols = 2, chip = 0.04, frost = 0.3, seed = 7)
                            translate([bw * 0.25, bd * 0.08, hh + 2.4]) rotate([0, 90, 0]) cylinder(r = 2.0, h = bw * 0.3, center = true, $fn = 12);
                    if (we_rnd(sd + 7, 100) < 55)
                        we_m_grime([0.13, 0.14, 0.15], s = 6.0)
                            translate([0, -bd * 0.5 - 3, hh * 0.6]) rotate([0, 90, 0])
                                cylinder(r = 2.2, h = bw + 18, center = true, $fn = 8);
                    if (hh > 12)
                    we_m_emit(we_rnd(sd + 8, 100) < 70 ? [0.80, 0.90, 1.0] : we_LAMP_WARM(), e = 8.0)
                    {
                        for (z = [6 : 9 : hh - 4])
                            if (we_rnd(sd + z, 100) < 70)
                                translate([0, bd * 0.5 + 0.1, z]) we_boxc([bw * we_rndr(sd + z + 1, 0.35, 0.85), 0.25, 1.1]);
                    }
                    if (hh > 60)
                        we_m_emit(we_LAMP_RED(), e = 28.0)
                            translate([ox, oy, hh + hu + 1.2]) sphere(r = 1.2, $fn = 6);
                }
            }
        }
    }
}

// 远景冰雪群山（地形之外的低模山体剪影，雾中层层退远）
module we_far_mountain(h = 420, r = 700, seed = 1, collision = "none")
{
    gk_flatten()
    {
        we_m_frost([0.42, 0.46, 0.52], s = 90.0)
        {
            for (k = [0 : 4])
            {
                sd = seed * 31 + k;
                translate([we_rndr(sd, -r * 0.5, r * 0.5), we_rndr(sd + 1, -r * 0.3, r * 0.3), -20])
                    rotate([0, 0, we_rnd(sd + 2, 360)])
                        cylinder(r1 = r * we_rndr(sd + 3, 0.35, 0.6), r2 = r * 0.02, h = h * we_rndr(sd + 4, 0.55, 1.0), $fn = 7);
            }
        }
        we_m_snow([0.70, 0.74, 0.80], s = 70.0)
        {
            for (k = [0 : 4])
            {
                sd = seed * 31 + k;
                hk = h * we_rndr(sd + 4, 0.55, 1.0);
                translate([we_rndr(sd, -r * 0.5, r * 0.5), we_rndr(sd + 1, -r * 0.3, r * 0.3), -20 + hk * 0.45])
                    rotate([0, 0, we_rnd(sd + 2, 360)])
                        cylinder(r1 = r * we_rndr(sd + 3, 0.35, 0.6) * 0.56, r2 = r * 0.01, h = hk * 0.56, $fn = 7);
            }
        }
    }
}
