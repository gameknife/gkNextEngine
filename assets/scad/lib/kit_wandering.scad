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
function we_ARMOR()     = [0.33, 0.30, 0.25];   // SF-11 极地土黄灰装甲漆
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
    gk_material(c, roughness = 0.88, metalness = 0, ior = 1.62)
        gk_texture("polar_ice", scale = s * 6, relief = 0.62) children();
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

// 连续漆面：结构分缝由模型表达。原来的行列参数只控制磨损斑块的尺度。
//   palette：0 漆，1 露钢，2 污渍，3 霜
function we_tex_plate(rows = 3, cols = 2, chip = 0.05, frost = 0.16, seed = 0) =
    let(
        // 低频风化决定疏密，细碎掉漆和流痕各用不同尺度，避免长梁上一排相同的亮斑。
        weather = tx_fbm(5, 3, 3, seed + 1),
        patches = tx_fbm(11 + 3 * cols, 13 + 3 * rows, 3, seed + 3),
        grain = tx_fbm(83, 89, 2, seed + 5),
        wear = tx_add(tx_mul(weather, 0.18), tx_mul(patches, 0.32), tx_mul(grain, 0.5)),
        chipM = tx_top(wear, chip * 0.28),
        streak = tx_mul(weather, tx_smoothstep(tx_fbm(73, 9, 2, seed + 7), 0.46, 0.78)),
        frostF = tx_warp(tx_fbm(17, 13, 3, seed + 9), weather, tx_fbm(7, 5, 2, seed + 11), 0.09),
        frostM = tx_mul(min(1, frost * 5), tx_smoothstep(tx_mix(frostF, grain, 0.24), 0.57, 0.78)),
        paint = tx_mul(tx_palette(0, [0.34, 0.33, 0.30]), tx_add(0.92, tx_mul(patches, 0.12))),
        grimy = tx_mix(paint, tx_palette(2, [0.09, 0.085, 0.08]), tx_mul(streak, 0.22)),
        steel = tx_mul(tx_palette(1, [0.46, 0.46, 0.47]), tx_add(0.85, tx_mul(grain, 0.2))),
        frosted = tx_mix(grimy, tx_palette(3, [0.80, 0.84, 0.90]), tx_mul(frostM, 0.32))
    )
    tx_surface(tx_select(chipM, steel, frosted),
               height = tx_select(chipM, 0.42, tx_add(0.48, tx_mul(grain, 0.04), tx_mul(frostM, 0.1))),
               rough = tx_select(chipM, 0.42, tx_mix(tx_add(0.72, tx_mul(streak, 0.16), tx_mul(patches, 0.1)), 1, frostM)),
               metal = tx_select(chipM, 1, 0), tilt = 6, blur = 1);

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
                   palette = [c, we_STEELBARE(), [0.085, 0.08, 0.075], [0.68, 0.72, 0.78]], scale = max(5, s * 4)) children();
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
// 极地现浇混凝土（模板缝、冷霜污渍；多孔电介质保持纯哑光避免塑料反光）
module we_m_conc(c = we_CONC(), s = 3.6)
{
    gk_material(c, roughness = 1.0, metalness = 0.0)
        gk_texture("concrete", scale = s, relief = 0.65) children();
}
// 极地工业瓦楞钢板：竖向波纹肋 + 横向搭接缝 + 竖向极地水痕污渍 + 轻霜，无重复豹纹锈斑。
//   palette：0 漆面波纹钢，1 极地深污渍，2 霜雪
function we_tex_corrugated(ribs = 18, frost = 0.10, seed = 0) =
    let(profile = tx_band(tx_stripes(ribs, 0), 0.5, 0.5),
        lap = tx_step(tx_invert(tx_course(2, 2, 0, seed + 1, "edge")), 0.96),
        panel = tx_course(2, 2, 0, seed + 1, "rand"),
        streak = tx_smoothstep(tx_fbm(18, 2, 3, seed + 2), 0.54, 0.84),
        mottle = tx_fbm(6, 6, 3, seed + 3),
        ice = tx_top(tx_add(tx_mul(tx_fbm(5, 5, 3, seed + 4), 0.7), tx_mul(tx_fbm(18, 18, 2, seed + 5), 0.3)), frost),
        base = tx_mul(tx_palette(0, [0.28, 0.31, 0.35]),
                      tx_add(0.84, tx_mul(profile, 0.16), tx_mul(panel, 0.08), tx_mul(mottle, 0.06))),
        weathered = tx_mix(base, tx_palette(1, [0.11, 0.11, 0.12]), tx_mul(streak, 0.36)))
    tx_surface(tx_select(lap, tx_mul(weathered, 0.62), tx_select(ice, tx_palette(2, [0.68, 0.72, 0.78]), weathered)),
               height = tx_select(lap, 0.15, tx_add(tx_mul(profile, 0.72), tx_mul(ice, 0.16))),
               rough = tx_select(ice, 0.94, tx_add(0.74, tx_mul(streak, 0.22))),
               metal = tx_select(ice, 0.0, tx_mul(0.28, tx_invert(streak))), tilt = 14, blur = 1);
// 工业瓦楞钢板（低金属度 + 极地条纹挂霜，防掠射角泛白与豹纹重复）
module we_m_corrugated(c = [0.28, 0.31, 0.35], s = 2.6, ribs = 18, rust = 0.10, seed = 0)
{
    gk_material([1, 1, 1], roughness = 0.92, metalness = 0.24)
        gk_texture(we_tex_corrugated(ribs = ribs, frost = min(0.14, rust), seed = seed),
                   palette = [c, [0.11, 0.105, 0.10], [0.68, 0.72, 0.78]], scale = s, relief = 0.75) children();
}
// 冰封旧城风化砖墙（多孔电介质）
module we_m_brick(c = [0.40, 0.26, 0.21], s = 1.5)
{
    gk_material(c, roughness = 1.0, metalness = 0.0)
        gk_texture("brick", scale = s, relief = 0.75) children();
}
// 工业枕木 / 包装木箱 / 防雪木栅（多孔电介质）
module we_m_wood(c = [0.36, 0.27, 0.18], s = 1.0)
{
    gk_material(c, roughness = 0.96, metalness = 0.0)
        gk_texture("planks", scale = s, relief = 0.65) children();
}
// 通用方形水平框（XY 平面，4 根实心杆拼框，替代昂贵 difference() CSG）
module we_frame_rect(w = 2.0, d = 2.0, bar = 0.2, h = 0.2)
{
    for (sy = [-1, 1]) translate([0, sy * (d * 0.5 - bar * 0.5), 0]) we_boxc([w, bar, h]);
    for (sx = [-1, 1]) translate([sx * (w * 0.5 - bar * 0.5), 0, 0]) we_boxc([bar, max(0.02, d - 2 * bar), h]);
}
// 竖向窗框 / 门框（XZ 平面、法线沿 Y，厚度 depth 沿 Y）
module we_win_frame(w = 2.0, h = 1.0, depth = 0.16, bar = 0.10)
{
    for (sz = [-1, 1]) translate([0, 0, sz * (h * 0.5 - bar * 0.5)]) we_boxc([w, depth, bar]);
    for (sx = [-1, 1]) translate([sx * (w * 0.5 - bar * 0.5), 0, 0]) we_boxc([bar, depth, max(0.02, h - 2 * bar)]);
}
// 凹框工业灯具（沿局部 +X 照射：背壳 + 四边护框 + 发光面，避免漂浮发光块）
module we_flood_lamp(w = 0.6, h = 0.34, depth = 0.18, c = we_LAMP_COLD(), e = 24.0)
{
    we_m_metal([0.13, 0.14, 0.15], r = 0.48)
    {
        translate([-depth * 0.5, 0, 0]) gk_round_box([depth, w + 0.1, h + 0.1], r = 0.02, segs = 1);
        for (sz = [-1, 1]) translate([0.04, 0, sz * (h * 0.5 + 0.02)]) we_boxc([0.14, w + 0.1, 0.04]);
        for (sy = [-1, 1]) translate([0.02, sy * (w * 0.5 + 0.02), 0]) we_boxc([0.10, 0.04, h + 0.06]);
    }
    we_m_emit(c, e = e)
        translate([0.01, 0, 0]) we_boxc([0.04, w, h]);
}
// 带护笼航空 / 警示灯球（底盘 + 发光球 + 十字护笼）
module we_beacon_lamp(r = 0.24, c = we_LAMP_RED(), e = 24.0)
{
    we_m_metal([0.16, 0.17, 0.19], r = 0.45)
    {
        cylinder(r = r * 1.15, h = r * 0.45, $fn = 10);
        for (a = [0, 90])
            rotate([0, 0, a]) translate([0, 0, r * 1.35]) we_boxc([r * 2.35, r * 0.16, r * 0.14]);
        for (k = [0 : 3])
            rotate([0, 0, k * 90]) translate([r * 1.12, 0, r * 0.85]) we_boxc([r * 0.14, r * 0.14, r * 1.0]);
    }
    we_m_emit(c, e = e)
        translate([0, 0, r * 0.95]) sphere(r = r * 0.85, $fn = 8);
}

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
// 2. SF-11 8x8 重型极地运载车（车头 +X，底面 z = 0，全件 collision = "none"）
// ============================================================================

module we_part_wheel(side = 1, collision = "none", equipment = false)
{
    // 局部原点 = 轮心，轮轴沿 SCAD Y（引擎 Z）；半径 0.85 m，胎宽 0.58 m
    gk_flatten()
    {
        // 胎体：旋转截面（胎面略鼓、胎肩圆收、胎侧内收到轮辋），胎面外径 0.80 m
        we_m_tire(0.9)
        {
            rotate([90, 0, 0]) rotate_extrude($fn = 64)
                polygon([[0.47, -0.28], [0.66, -0.29], [0.75, -0.275], [0.79, -0.24], [0.80, -0.16], [0.80, 0.16],
                         [0.79, 0.24], [0.75, 0.275], [0.66, 0.29], [0.47, 0.28]]);
            // 20 组人字形深齿雪地花纹（两侧错开半个节距；齿顶 0.845 m、斜置后齿角约 0.85 m -> zMin ≈ 0.00），近景能读出滚动方向
            for (k = [0 : 19], sy = [-1, 1])
                rotate([0, k * 18 + (sy > 0 ? 9 : 0), 0])
                    {
                    // 咬雪块中间留一道排雪槽，胎肩向下包覆；齿尖仍落在原滚动包络内。
                    translate([0, sy * 0.14, 0.81]) rotate([0, 0, sy * 28])
                        for (dx = [-0.034, 0.034])
                            translate([dx, 0, 0]) we_boxc([0.053, 0.265, 0.062]);
                    translate([-0.064, sy * 0.261, 0.769]) rotate([-sy * 26, 0, 0])
                        we_boxc([0.126, 0.11, 0.078]);
                }
            for (k = [0 : 39])
                rotate([0, k * 9, 0]) translate([0, side * 0.282, 0.728])
                    rotate([0, 22, 0]) we_boxc([0.048, 0.033, 0.08]);
            // 胎侧外缘一圈防刺护圈（浮凸胶条）
            translate([0, side * 0.282, 0]) rotate([90, 0, 0]) rotate_extrude($fn = 32)
                polygon([[0.62, -0.012], [0.70, -0.012], [0.70, 0.012], [0.62, 0.012]]);
        }
        // 深盘钢圈：轮辋桶 + 外侧轮盘（橄榄灰漆、磕碰露钢）
        gk_material([1, 1, 1], roughness = 0.75, metalness = 1.0)
            gk_texture("chipped", palette = [[0.25, 0.26, 0.24], we_STEELBARE()], scale = 0.45)
        {
            rotate([90, 0, 0]) cylinder(r = 0.475, h = 0.43, center = true, $fn = 48);
            // 冲压轮辐盘：深槽内的通风孔与螺母错开。
            rotate([-side * 90, 0, 0])
            {
                rotate_extrude($fn = 48)
                    polygon([[0.415, 0.20], [0.48, 0.20], [0.48, 0.28], [0.44, 0.28], [0.415, 0.24]]);
                translate([0, 0, 0.21]) difference()
                {
                    cylinder(r = 0.43, h = 0.049, $fn = 48);
                    for (k = [0 : 9])
                        rotate([0, 0, k * 36 + 18]) translate([0.354, 0, -0.01])
                            scale([1, 1.48, 1]) cylinder(r = 0.046, h = 0.08, $fn = 12);
                }
            }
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
        we_m_hose()
            translate([0, side * 0.217, 0]) rotate([90, 0, 0]) cylinder(r = 0.41, h = 0.009, center = true, $fn = 40);
        // 随轮转动的中央充放气接头、护套及轮边端盖紧固件。
        rotate([-side * 90, 0, 0])
        {
            we_m_hose()
                gk_sweep([[0, 0, 0.36], [0.06, 0, 0.377], [0.27, 0.04, 0.35],
                          [0.39, 0.025, 0.32], [0.434, 0, 0.27]], 0.017, fn = 10, cap = "flat");
            we_m_metal()
            {
                translate([0.433, 0, 0.255]) cylinder(r = 0.033, h = 0.061, $fn = 6);
                for (k = [0 : 7])
                    rotate([0, 0, k * 45 + 22.5]) translate([0.178, 0, 0.325])
                        cylinder(r = 0.018, h = 0.02, $fn = 6);
            }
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
    if (equipment)
    {
        we_part_ice_studs(collision = "none");
        we_part_snow_lugs(collision = "none");
    }
}

// 两组随轮旋转的轮胎附件由货运模式按车辆配置切换。
module we_part_ice_studs(collision = "none")
{
    gk_flatten()
        we_m_chrome()
            for (k = [0 : 19], sy = [-1, 1])
                rotate([0, k * 18 + (sy > 0 ? 9 : 0), 0])
                    translate([0, sy * 0.14, 0.838]) rotate([0, 0, sy * 28])
                        for (d = [-0.08, 0.08])
                            translate([0.032, d, 0]) cylinder(r = 0.024, h = 0.043, center = true, $fn = 6);
}

module we_part_snow_lugs(collision = "none")
{
    gk_flatten()
        we_m_tire(0.96)
            for (k = [0 : 19], sy = [-1, 1])
                rotate([0, k * 18 + (sy > 0 ? 9 : 0), 0])
                    translate([0, sy * 0.264, 0.739]) rotate([sy * -18, 0, sy * 24])
                        we_boxc([0.125, 0.123, 0.175]);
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

module we_part_flint_core(collision = "none", code = "SF-11")
{
    we_parcel_bay(-5.95);
    // 共用承载板和两侧系固轨，围板与散料独立显隐。
    gk_flatten()
    {
        we_m_plate(we_ARMORD(), s = 2.6, chip = 0.08, frost = 0.08, seed = 61)
            translate([-1.95, 0, 1.48]) we_boxc([6.45, 3.30, 0.24]);
        we_m_plate([0.21, 0.22, 0.23], s = 2.2, rows = 3, cols = 2, chip = 0.07, frost = 0.12, seed = 31)
            translate([-2.05, 0, 1.62]) we_boxc([5.60, 2.75, 0.34]);
        for (sy = [-1, 1])
        {
            we_m_paint([0.16, 0.18, 0.19])
                translate([-2.05, sy * 1.43, 1.62]) we_boxc([5.62, 0.14, 0.26]);
            for (dx = [-4.45, -3.25, -2.05, -0.85, 0.35])
                we_m_paint(we_HAZARD())
                    translate([dx, sy * 1.52, 1.65]) we_boxc([0.28, 0.06, 0.125]);
        }
    }
    we_part_bed_frame(collision = "none", code = code);
    we_part_ore_load(collision = "none");
}

module we_part_bed_frame(collision = "none", code = "SF-11")
{
    gk_flatten()
    {
        we_cn_tailgate(code);
        // 梯形外扩装甲料斗与斜肋加强筋：深钢漆面，斗沿与肋上磕碰露钢更多
        we_m_plate([0.21, 0.22, 0.23], s = 2.2, rows = 3, cols = 2, chip = 0.07, frost = 0.12, seed = 31)
        {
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
        // 纵向隔热瓦留出蓝色观察缝，端部两道锁环与侧支座把护罩扣在托架上。
        translate([-2.05, 0, 3.45]) rotate([0, 90, 0])
        {
            for (a = [108 : 24 : 252])
                rotate([0, 0, a])
                {
                    we_m_metal([0.16, 0.2, 0.24])
                        for (z = [-0.635, 0, 0.635])
                            translate([0.376, 0, z]) gk_round_box([0.052, 0.115, 0.538], r = 0.016, segs = 2);
                    we_m_chrome()
                        for (z = [-0.95, -0.32, 0.32, 0.95])
                            translate([0.42, 0, z]) rotate([0, 90, 0]) cylinder(r = 0.023, h = 0.022, $fn = 6);
                }
            for (dz = [-1.11, 1.11])
            {
                we_m_paint(we_HAZARD())
                    translate([0, 0, dz]) cylinder(r = 0.412, h = 0.064, center = true, $fn = 32);
                we_m_metal()
                    for (sy = [-1, 1])
                        we_link([-0.16, sy * 0.35, dz], [0.2, sy * 0.62, dz], 0.054, 12);
            }
        }
        we_m_emit(we_FLINT_GLW(), e = 10.0)
            translate([-2.05, 0, 3.45]) rotate([0, 90, 0]) cylinder(r = 0.36, h = 2.35, center = true, $fn = 32);
        we_m_metal([0.34, 0.36, 0.40], r = 0.3)
        {
            for (dx = [-0.95, -0.32, 0.32, 0.95])
                translate([-2.05 + dx, 0, 3.45]) rotate([0, 90, 0]) cylinder(r = 0.42, h = 0.09, center = true, $fn = 32);
            for (dx = [-1.22, 1.22])
                translate([-2.05 + dx, 0, 3.45]) rotate([0, 90, 0]) cylinder(r = 0.40, h = 0.12, center = true, $fn = 32);
        }
    }
}

// 与 Ui::GameEmblem 共用双峰轮廓。局部 XY 为印刷面，+Z 朝外。
module _we_snowline_peak(h, depth)
{
    scale([h,h,1]) translate([-0.5,-0.5,0])
    {
        we_m_paint([0.97,0.98,1]) linear_extrude(height=depth)
            polygon([[0.21,0.50],[0.42,0.96],[0.60,0.60],[0.75,0.78],[0.836,0.50]]);
        we_m_paint([0.35,0.45,0.52]) linear_extrude(height=depth)
            polygon([[0,0.04],[0.162,0.39],[0.876,0.39],[1,0.04]]);
        we_m_paint([1,0.235,0.025]) translate([0.5,0.445,depth/2]) we_boxc([1,0.06,depth]);
    }
}

// 横向铭牌：双峰配两行字，宽约为图标高度的 3.4 倍。
module _we_snowline_badge(h, depth=0.012)
{
    translate([-1.19*h,0,0]) _we_snowline_peak(h,depth);
    we_m_paint([0.96,0.97,1])
    {
        translate([0.57*h,0.24*h,0]) linear_extrude(height=depth)
            text("SNOWLINE",size=0.40*h,halign="center",valign="center",$fn=8);
        translate([0.57*h,-0.25*h,0]) linear_extrude(height=depth)
            text("FREIGHT",size=0.44*h,halign="center",valign="center",$fn=8);
    }
}

module _we_fleet_number(code, h)
{
    translate([-1.17*h,0,0]) _we_snowline_peak(h,0.012);
    we_m_paint([0.96,0.97,1]) translate([0.56*h,0,0]) linear_extrude(height=0.012)
        text(code,size=0.68*h,halign="center",valign="center",$fn=8);
}

// 极地改装：门上的编制号随左右门朝外，车顶设备保持在原灯架高度以内。
module we_cn_polar_cab(code = "SF-11")
{
    for (sy = [-1, 1])
    {
        // 密封压条、前铰链和上下锁耳。侧窗后段加外置防冰栅。
        we_m_metal([0.16, 0.18, 0.19])
        {
            for (z = [2.14, 2.49])
            {
                translate([4.33, sy * 1.723, z]) we_boxc([0.24, 0.073, 0.09]);
                translate([4.34, sy * 1.76, z]) cylinder(r = 0.041, h = 0.15, center = true, $fn = 12);
            }
            for (z = [2.79, 3.04, 3.29, 3.54])
                we_link([1.54, sy * 1.61, z], [2.83, sy * 1.61, z], 0.021, 10);
            for (x = [1.6, 2.74])
                translate([x, sy * 1.609, 3.11]) we_boxc([0.054, 0.07, 1.04]);
        }
        we_m_chrome()
            for (z = [2.14, 2.49], x = [4.25, 4.41])
                translate([x, sy * 1.76, z]) rotate([90, 0, 0]) cylinder(r = 0.019, h = 0.026, center = true, $fn = 6);
        we_m_paint([0.77, 0.16, 0.034])
        {
            translate([4.82, sy * 1.728, 2.21]) we_boxc([0.65, 0.014, 0.082]);
            translate([4.8, sy * 2.06, 3.2]) we_boxc([0.028, 0.27, 0.085]);
        }
        // 双高位进气预滤器，伞帽挡雪，卡箍把立管固定到防滚架。
        translate([0.94, sy * 1.78, 0])
        {
            we_m_hose()
            {
                translate([0, 0, 2.02]) cylinder(r = 0.112, h = 1.68, $fn = 24);
                translate([0, 0, 3.64]) cylinder(r = 0.181, h = 0.29, $fn = 24);
                we_link([0, 0, 2.08], [0, -sy * 0.36, 2.08], 0.116, 16);
            }
            we_m_metal([0.22, 0.24, 0.25])
            {
                for (z = [2.24, 3.32])
                {
                    translate([0, 0, z]) cylinder(r = 0.136, h = 0.065, $fn = 24);
                    translate([0, -sy * 0.15, z]) we_boxc([0.17, 0.30, 0.064]);
                }
                for (k = [0 : 4])
                    translate([0, 0, 3.66 + 0.056 * k]) cylinder(r1 = 0.207, r2 = 0.188, h = 0.025, $fn = 24);
            }
            we_m_paint(we_ARMORD())
                translate([0, 0, 3.91]) cylinder(r1 = 0.227, r2 = 0.14, h = 0.076, $fn = 24);
            we_m_paint(we_HAZARD())
                translate([0, 0, 3.57]) cylinder(r = 0.139, h = 0.07, $fn = 24);
        }
        // 加热风挡的外框，沿原玻璃倾角安装。
        translate([4.47, 0, 3.12]) rotate([0, 12, 0])
        {
            we_m_hose()
            {
                translate([0.028, sy * 1.39, 0]) we_boxc([0.056, 0.078, 0.97]);
                translate([0.03, 0, sy * 0.452]) we_boxc([0.06, 2.82, 0.057]);
            }
            we_m_metal()
                for (i = [0 : 6])
                    translate([0.061, -1.29 + i * 0.43, sy * 0.452]) rotate([0, 90, 0])
                        cylinder(r = 0.014, h = 0.014, center = true, $fn = 6);
        }
    }
    // 车顶换热风扇、防护网及带压锁的圆形逃生舱口。
    translate([1.95, 0.55, 4.07])
    {
        we_m_metal([0.38, 0.4, 0.41])
        {
            for (a = [0 : 45 : 315])
                rotate([0, 0, a]) translate([0.15, 0, 0]) rotate([18, 0, 0]) we_boxc([0.24, 0.075, 0.014]);
            for (r = [0.10, 0.17, 0.24, 0.31])
                translate([0, 0, 0.025]) rotate_extrude($fn = 40) translate([r, 0]) circle(r = 0.009, $fn = 6);
            for (a = [0, 60, 120])
                rotate([0, 0, a]) translate([0, 0, 0.024]) we_boxc([0.67, 0.017, 0.021]);
            cylinder(r = 0.061, h = 0.041, $fn = 20);
        }
    }
    translate([3.25, 0, 3.79])
    {
        we_m_hose() cylinder(r = 0.487, h = 0.075, $fn = 48);
        we_m_paint(we_ARMOR()) translate([0, 0, 0.063]) cylinder(r = 0.45, h = 0.076, $fn = 48);
        we_m_metal()
            for (a = [0 : 60 : 300])
                rotate([0, 0, a]) translate([0.425, 0, 0.14]) we_boxc([0.122, 0.064, 0.048]);
        we_m_paint(we_HAZARD())
            gk_sweep([[0, -0.14, 0.13], [0, -0.14, 0.21], [0, 0.14, 0.21], [0, 0.14, 0.13]], 0.023, fn = 10, cap = "flat");
    }
}

// SF-11 驾驶室外壳与附件（车头 +X；局部坐标与 we_part_chassis 相同，在其 gk_flatten 内合并）
module we_cn_cab()
{
    // 楔形装甲驾驶室：圆角装甲块（倒角接住高光），极地土黄灰漆、局部掉漆与霜斑
    we_m_plate(we_ARMOR(), s = 2.4, rows = 2, cols = 2, chip = 0.06, frost = 0.07, seed = 1)
    {
        // 驾驶室主体下段（腰线以下装甲壳）
        difference()
            {
                translate([3.25, 0, 2.02]) gk_round_box([4.20, 3.36, 1.20], r = 0.07, segs = 2);
                translate([3.06,0,2.34]) we_boxc([2.77,3.08,0.74]);
                translate([3.62,0,2.34]) we_boxc([1.36,3.65,0.74]);
            }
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
    // 车顶：空调机组、行李护栏、两根鞭状天线、旋转警示灯底座
    we_m_plate([0.30, 0.29, 0.26], s = 1.0, rows = 2, cols = 2, chip = 0.05, frost = 0.2, seed = 51)
    {
        translate([1.95, 0.55, 3.92]) gk_round_box([0.90, 1.10, 0.28], r = 0.04, segs = 2);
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
    // 独立纵梁与铆接横梁，承载板随货台拆装
    we_m_plate(we_ARMORD(), s = 2.6, rows = 2, cols = 3, chip = 0.08, frost = 0.08, seed = 61)
    {
        translate([3.05, 0, 1.18]) we_boxc([4.8, 2.25, 0.56]);
        for (s = [-1, 1])
        {
            translate([-2.36,s*1.03,1.18]) we_boxc([6.10,0.19,0.49]);
            for (z = [0.94,1.42]) translate([-2.36,s*1.03,z]) we_boxc([6.10,0.36,0.08]);
        }
        for (x = [-5.0,-2.70,-0.15])
            translate([x,0,1.16]) we_boxc([0.24,1.93,0.38]);
    }
    we_m_chrome()
    {
        for (x = [-5.0,-2.70,-0.15], s = [-1,1], dx = [-0.08,0.08])
            translate([x+dx,s*0.96,1.46]) cylinder(r=0.045,h=0.035,$fn=6);
        translate([-2.30,0.18,0.85]) rotate([0,90,0]) cylinder(r=0.085,h=5.6,center=true,$fn=10);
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
}

// 前端防撞架、四滚轮导缆器和油箱护架。
module we_cn_recovery()
{
    for (sy = [-1, 1])
    {
        we_m_metal([0.14, 0.16, 0.17])
        {
            gk_sweep([[5.83, sy * 1.6, 1.34], [5.92, sy * 1.6, 1.72],
                      [5.86, sy * 1.52, 1.81], [5.86, sy * 0.75, 1.81],
                      [5.93, sy * 0.67, 1.72], [5.96, sy * 0.67, 0.85]], 0.049, fn = 12, cap = "flat");
            for (y = [0.78, 1.38])
                translate([6.047, sy * y, 1.42]) we_boxc([0.046, 0.033, 0.36]);
            for (z = [0.96, 1.28])
                translate([6.06, sy * 0.335, z]) we_boxc([0.30, 0.095, 0.078]);
            for (x = [-0.51, 0.51])
                gk_sweep([[x, sy * 0.91, 0.89], [x, sy * 1.22, 0.71], [x, sy * 1.61, 0.71],
                          [x, sy * 1.77, 0.86], [x, sy * 1.77, 1.37], [x, sy * 1.42, 1.51]], 0.044, fn = 12, cap = "flat");
            for (z = [0.87, 1.19])
                we_link([-0.58, sy * 1.77, z], [0.58, sy * 1.77, z], 0.034, 12);
        }
        we_m_chrome()
        {
            translate([6.175, sy * 0.335, 1.12]) cylinder(r = 0.046, h = 0.29, center = true, $fn = 16);
            translate([6.13, 0, 1.12 + sy * 0.153]) rotate([90, 0, 0]) cylinder(r = 0.045, h = 0.60, center = true, $fn = 16);
        }
        we_m_paint(we_HAZARD())
            translate([6.18, sy * 0.335, 1.31]) cylinder(r = 0.035, h = 0.03, $fn = 6);
        // 机盖两角的独立进风百叶与快拆压扣。
        translate([5.02, sy * 1.18, 1.98]) rotate([0, 24, 0])
        {
            we_m_hose() translate([0.22, 0, 0.50]) we_boxc([0.34, 0.405, 0.021]);
            we_m_metal()
                for (i = [0 : 4])
                    translate([0.08 + i * 0.068, 0, 0.525]) rotate([0, -25, 0]) we_boxc([0.038, 0.39, 0.029]);
        }
        we_m_metal([0.16, 0.18, 0.20])
            translate([5.371, sy * 1.48, 2.42]) gk_round_box([0.066, 0.11, 0.30], r = 0.024, segs = 2);
        we_m_chrome()
            translate([5.413, sy * 1.48, 2.43]) we_boxc([0.031, 0.086, 0.15]);
    }
    we_m_metal([0.16, 0.18, 0.20])
    {
        for (y = [-0.68, 0, 0.68])
            we_link([5.94, y, 1.52], [5.72, y, 2.11], 0.046, 12);
        we_link([5.72, -0.72, 2.11], [5.72, 0.72, 2.11], 0.049, 12);
    }
    we_m_hose() translate([5.38, 0, 2.46]) we_boxc([0.068, 0.778, 0.246]);
    translate([5.413, 0, 2.46]) rotate([90, 0, 90]) _we_snowline_badge(0.199);
}

// 尾门表面以门板局部坐标排布，所有附属件随空斗保留。
module we_cn_tailgate(code = "SF-11")
{
    translate([-4.85, 0, 2.52]) rotate([0, -14, 0])
    {
        we_m_plate(we_ARMORD(), s = 1.2, rows = 2, cols = 3, chip = 0.16, frost = 0.1, seed = 83)
        {
            for (z = [-0.72, 0.72])
                translate([-0.16, 0, z]) gk_round_box([0.17, 2.64, 0.15], r = 0.023, segs = 2);
            for (y = [-1.16, -0.74, 0.74, 1.16])
                translate([-0.162, y, 0]) gk_round_box([0.142, 0.126, 1.34], r = 0.018, segs = 2);
        }
        we_m_hose()
            translate([-0.119, 0, 0.12]) gk_round_box([0.063, 1.37, 0.69], r = 0.026, segs = 2);
        translate([-0.149, 0, 0.235]) rotate([90, 0, -90]) _we_snowline_badge(0.355);
        we_m_paint([1,0.35,0.06]) translate([-0.149, 0, -0.085]) rotate([90, 0, -90])
            linear_extrude(height=0.012) text(code,size=0.17,halign="center",valign="center",$fn=8);
        for (sy = [-1, 1])
        {
            we_m_hazard(0.45) translate([-0.125, sy * 0.95, 0]) we_boxc([0.047, 0.245, 1.15]);
            we_m_metal()
            {
                for (z = [-0.52, 0.52])
                    translate([-0.239, sy * 1.16, z]) rotate([0, 90, 0]) cylinder(r = 0.041, h = 0.046, center = true, $fn = 6);
                translate([-0.24, sy * 0.74, 0.72]) rotate([90, 0, 0]) cylinder(r = 0.09, h = 0.39, center = true, $fn = 20);
                translate([-0.233, sy * 0.74, -0.40]) cylinder(r = 0.049, h = 0.47, center = true, $fn = 12);
            }
            we_m_paint(we_HAZARD())
            {
                for (dy = [-0.11, 0.11])
                    translate([-0.24, sy * 0.74 + dy, 0.72]) rotate([90, 0, 0]) cylinder(r = 0.102, h = 0.06, center = true, $fn = 16);
                translate([-0.24, sy * 0.74, -0.55]) we_boxc([0.15, 0.17, 0.13]);
            }
            we_m_paint([0.85, 0.12, 0.02])
                translate([-0.249, sy * 0.43, -0.72]) we_boxc([0.016, 0.45, 0.077]);
        }
    }
    // 翻边、螺栓、分段反光条与斜向加强筋沿斗壁倾角布置。
    for (sy = [-1, 1])
        translate([-2.05, sy * 1.48, 2.52]) rotate([-sy * 16, 0, 0])
        {
            for (x = [-2.4, -1.2, 0, 1.2, 2.4])
            {
                we_m_metal([0.29, 0.3, 0.31])
                    translate([x, sy * 0.201, 0]) we_boxc([0.27, 0.028, 1.69]);
                we_m_chrome()
                    for (z = [-0.65, -0.31, 0.51, 0.72])
                        translate([x, sy * 0.22, z]) rotate([90, 0, 0]) cylinder(r = 0.027, h = 0.029, center = true, $fn = 6);
            }
            for (x = [-1.8, -0.6, 0.6, 1.8])
            {
                we_m_paint(we_ARMORD())
                    translate([x, sy * 0.118, 0.16]) rotate([0, x > 0 ? 52 : -52, 0]) we_boxc([0.095, 0.096, 1.28]);
                we_m_hose() translate([x, sy * 0.12, 0.684]) we_boxc([1.02, 0.10, 0.153]);
                for (k = [0 : 3])
                    we_m_paint(k % 2 == 0 ? [0.85, 0.18, 0.04] : [0.82, 0.81, 0.71])
                        translate([x - 0.354 + k * 0.236, sy * 0.176, 0.684]) we_boxc([0.222, 0.02, 0.086]);
            }
        }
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
        for (i = [0 : 21])
            translate([5.86, -0.483 + i * 0.046, 1.12]) rotate([90, 0, 0])
                rotate_extrude($fn = 32) translate([0.242, 0]) circle(r = 0.022, $fn = 8);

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
    // 尾灯防护笼、气路快接头及驻车时的防尘帽。
    for (sy = [-1, 1])
    {
        we_m_metal([0.19, 0.2, 0.21])
        {
            for (z = [1.195, 1.445])
                we_link([-5.74, sy * 0.91, z], [-5.74, sy * 1.65, z], 0.022, 10);
            for (y = [0.925, 1.14, 1.47, 1.64])
                translate([-5.729, sy * y, 1.32]) we_boxc([0.084, 0.024, 0.278]);
            translate([-5.68, sy * 0.58, 1.26]) rotate([0, -90, 0]) cylinder(r = 0.093, h = 0.10, center = true, $fn = 8);
        }
        we_m_paint(sy > 0 ? we_HAZARD() : [0.62, 0.046, 0.018])
            translate([-5.754, sy * 0.58, 1.26]) rotate([0, 90, 0]) cylinder(r = 0.068, h = 0.07, center = true, $fn = 16);
        we_m_hose()
            gk_sweep([[-5.76, sy * 0.58, 1.21], [-5.78, sy * 0.58, 1.05],
                      [-5.73, sy * 0.43, 0.99], [-5.63, sy * 0.4, 1.05]], 0.015, fn = 8, cap = "flat");
    }
    // 后拖挂销座
    we_m_grime([0.12, 0.12, 0.13], s = 0.6)
        translate([-5.72, 0, 0.98]) we_boxc([0.18, 0.40, 0.22]);
}

// 车厢内：座椅、操控台屏幕（C 键驾驶室第一人称视角）
// Dual-control polar cab, metres relative to the seat centre on the footwell floor.
module we_polar_interior(seat, dash, roof)
{
    we_m_metal([0.14,0.17,0.19])
    {
        translate([dash,0,0.57]) gk_round_box([0.33,seat*2+0.69,0.31],r=0.04,segs=2);
        translate([0.26,0,0.24]) gk_round_box([1.13,0.33,0.45],r=0.045,segs=2);
        translate([0.72,0,0.67]) rotate([0,-18,0]) we_boxc([0.22,0.39,0.48]);
        translate([0,0,roof-0.06]) we_boxc([0.52,0.31,0.075]);
    }
    we_m_emit([1,0.77,0.49],e=4) translate([0,0,roof-0.105]) we_boxc([0.38,0.19,0.024]);
    // Recessed navigation display, luminous scale and physical switches.
    translate([0.72,0,0.67]) rotate([0,-18,0])
    {
        we_m_hose() translate([-0.113,0,0.055]) we_boxc([0.028,0.35,0.27]);
        we_m_emit([0.08,0.46,0.59],e=2) translate([-0.13,0,0.055]) we_boxc([0.01,0.31,0.22]);
        we_m_emit([0.52,0.96,1],e=3)
            for (i=[-2:2]) translate([-0.14,i*0.049,0.043]) we_boxc([0.011,0.014,0.09+i*0.018]);
        for (i=[-2:2]) we_m_paint(i==0 ? we_HAZARD() : [0.32,0.34,0.35])
            translate([-0.136,i*0.065,-0.16]) we_boxc([0.059,0.04,0.076]);
    }
    we_m_chrome() we_link([0.22,0,0.46],[0.17,0,0.66],0.019,8);
    we_m_hose() translate([0.17,0,0.66]) sphere(r=0.05,$fn=12);
    for (s=[-1,1]) translate([0,s*seat,0])
    {
        we_m_metal([0.19,0.22,0.24])
        {
            for (y=[-0.19,0.19]) translate([0,y,0.14]) we_boxc([0.59,0.063,0.28]);
            for (y=[-0.10,0.10]) translate([-0.38,y,0.96]) cylinder(r=0.019,h=0.23,$fn=8);
            we_link([dash,0,0.55],[0.5,0,0.86],0.046,10);
            for (y=[-0.105,0.105]) translate([0.59,y,0.12]) rotate([0,-28,0]) we_boxc([0.035,0.11,0.16]);
        }
        gk_material([0.075,0.095,0.115],roughness=0.93,sheen=0.32)
        {
            translate([0,0,0.33]) gk_round_box([0.56,0.53,0.14],r=0.055,segs=2);
            translate([-0.34,0,0.69]) rotate([0,-9,0]) gk_round_box([0.14,0.56,0.76],r=0.06,segs=2);
            translate([-0.4,0,1.19]) gk_round_box([0.16,0.38,0.22],r=0.05,segs=2);
            for (y=[-0.26,0.26]) translate([-0.24,y,0.68]) rotate([0,-9,0])
                gk_round_box([0.19,0.093,0.57],r=0.035,segs=2);
        }
        we_m_paint([0.81,0.24,0.042])
        {
            for (y=[-0.16,0.16]) translate([-0.246,y,0.73]) rotate([0,-9,0]) we_boxc([0.03,0.05,0.67]);
            translate([0,-s*0.28,0.42]) we_boxc([0.09,0.07,0.10]);
        }
        // Instrument binnacle and three-spoke steering wheel.
        we_m_hose() translate([dash-0.08,0,0.76]) gk_round_box([0.26,0.55,0.22],r=0.045,segs=2);
        for (y=[-0.12,0.12])
        {
            we_m_emit([0.24,0.81,0.85],e=3) translate([dash-0.22,y,0.76]) rotate([0,90,0]) cylinder(r=0.081,h=0.018,$fn=18);
            we_m_hose() translate([dash-0.23,y,0.76]) rotate([0,90,0]) cylinder(r=0.069,h=0.015,$fn=18);
            we_m_emit(we_HAZARD(),e=3) translate([dash-0.234,y,0.78]) rotate([36,0,0]) we_boxc([0.009,0.009,0.068]);
        }
        translate([0.50,0,0.86]) rotate([0,-24,0])
        {
            we_m_hose()
            {
                for (a=[0:15:345]) we_link([0,0.216*cos(a),0.216*sin(a)],
                    [0,0.216*cos(a+15),0.216*sin(a+15)],0.023,8);
                rotate([0,90,0]) cylinder(r=0.079,h=0.092,center=true,$fn=12);
            }
            we_m_metal([0.37,0.40,0.43]) for (a=[0,180,270])
                rotate([a,0,0]) translate([0,0.135,0]) we_boxc([0.036,0.15,0.041]);
            we_m_paint(we_HAZARD()) translate([0,0,0.217]) we_boxc([0.047,0.045,0.047]);
        }
    }
}

// 灯：前大灯（加灯框与护网）、圆形雾灯、车顶灯排、警示灯、尾灯组合、侧示廓灯
module we_cn_lights(power = 56)
{
    // 双前大灯 + 车顶双远光探照灯
    we_m_emit(we_LAMP_COLD(), e = power)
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
    we_m_emit(we_LAMP_COLD(), e = 30.0 * power / 56)
        for (k = [0 : 5])
            translate([4.97, -1.05 + k * 0.42, 4.02]) we_boxc([0.03, 0.24, 0.10]);
    // 圆形琥珀雾灯：镀铬灯碗 + 镜片
    for (sy = [-1, 1])
    {
        we_m_chrome()
            translate([5.95, sy * 1.25, 0.98]) rotate([0, 90, 0]) cylinder(r = 0.12, h = 0.06, center = true, $fn = 14);
        we_m_emit([1.0, 0.70, 0.30], e = 24.0 * power / 56)
            translate([5.99, sy * 1.25, 0.98]) rotate([0, 90, 0]) cylinder(r = 0.095, h = 0.04, center = true, $fn = 14);
    }
    // 旋转警示灯：暖橙灯芯外罩一层透明罩
    we_m_emit(we_LAMP_WARM(), e = 24.0 * power / 56)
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

// Hinged assemblies use chassis coordinates. CabAccess rotates each around its front pins.
module we_cab_left(model, code, collision = "none") { gk_flatten() we_door_panel(model, code, 1); }
module we_cab_right(model, code, collision = "none") { gk_flatten() we_door_panel(model, code, -1); }
module we_door_panel(model, code, sy)
{
    // Padded door card, recessed pull and release lever on the inside.
    x = model == "scout" ? 0.27 : model == "light" ? 4.44 : 3.62;
    y = model == "scout" ? 0.95 : model == "light" ? 1.43 : 1.63;
    z = model == "scout" ? 1.28 : model == "light" ? 2.18 : 2.31;
    we_m_hose() translate([x,sy*y,z]) gk_round_box([1.18,0.064,0.47],r=0.025,segs=2);
    we_m_metal([0.29,0.31,0.33])
    {
        for (dx=[-0.28,0.06]) translate([x+dx,sy*(y-0.07),z]) we_boxc([0.042,0.14,0.04]);
        we_link([x-0.28,sy*(y-0.14),z],[x+0.06,sy*(y-0.14),z],0.023,8);
    }
    we_m_paint(we_HAZARD()) translate([x+0.30,sy*(y-0.04),z+0.13]) we_boxc([0.15,0.034,0.032]);
    if (model == "scout")
    {
        we_m_plate([0.8,0.32,0.08]) translate([0.27,sy*1.02,1.265]) we_boxc([1.32,0.12,0.65]);
        we_m_hose()
        {
            for (x=[-0.37,0.91]) translate([x,sy*1.02,2]) we_boxc([0.045,0.07,0.86]);
            for (z=[1.62,2.40]) translate([0.27,sy*1.02,z]) we_boxc([1.32,0.07,0.05]);
        }
        we_m_hose()
            translate([0.23,sy*1.091,1.175]) gk_round_box([1.06,0.056,0.32],r=0.024,segs=2);
        translate([0.23,sy*1.118,1.175]) rotate([90,0,sy>0 ? 180 : 0]) _we_fleet_number(code,0.265);
        we_m_hose() translate([-0.14,sy*1.09,1.41]) we_boxc([0.29,0.06,0.07]);
    }
    else if (model == "light")
    {
        scale([1.33,1.27,1.31])
        {
            we_m_plate(we_TANKER()) translate([3.35,sy*1.20,1.66]) we_boxc([1.14,0.10,0.58]);
            we_m_metal([0.11,0.115,0.12])
            translate([3.35, sy * 1.26, 2.3]) difference()
            {
                we_boxc([1.14, 0.06, 0.69]);
                we_boxc([1.0, 0.2, 0.55]);
            }
            we_m_hose() translate([2.95,sy*1.29,1.75]) we_boxc([0.21,0.065,0.055]);
        }
        we_m_paint([0.87,0.87,0.77]) translate([4.44,sy*1.62,2.37]) we_boxc([1.45,0.06,0.14]);
        we_m_hose() translate([4.54,sy*1.60,2.08]) we_boxc([1.11,0.04,0.37]);
        translate([4.54,sy*1.619,2.08]) rotate([90,0,sy>0 ? 180 : 0]) _we_fleet_number(code,0.275);
    }
    else
    {
        we_m_plate(we_ARMOR())
            // 车门外挂装甲板（腰线以上、轮眉以上，比车壳高出 4 cm）
            translate([3.62, sy * 1.70, 2.30]) gk_round_box([1.36, 0.06, 0.56], r = 0.02, segs = 1);
        we_m_hose()
        {
            for (z = [2.64, 3.56])
                translate([3.62, sy * 1.595, z]) we_boxc([1.55, 0.068, 0.062]);
            for (x = [2.94, 4.31])
                translate([x, sy * 1.597, 3.1]) we_boxc([0.056, 0.066, 0.94]);
            translate([3.7, sy * 1.735, 2.33]) gk_round_box([0.94, 0.035, 0.33], r = 0.015, segs = 2);
        }
        translate([3.7, sy * 1.751, 2.33]) rotate([90, 0, sy > 0 ? 180 : 0]) _we_fleet_number(code,0.24);
        we_m_paint([0.77,0.16,0.034])
            translate([3.62, sy * 1.733, 2.09]) we_boxc([1.29, 0.014, 0.082]);
        we_m_hose() translate([3.08,sy*1.76,2.45]) we_boxc([0.22,0.07,0.06]);
    }
}

// Rear parcel compartment. A sliding shutter clears the operator and the tow point.
module we_parcel_bay(x)
{
    gk_flatten() translate([x,0,0])
    {
        we_m_metal([0.14,0.18,0.20])
        {
            for (z=[0.91,1.62]) translate([0,0,z]) we_boxc([0.70,2.04,0.08]);
            for (y=[-0.98,0.98]) translate([0,y,1.26]) we_boxc([0.70,0.08,0.68]);
            translate([0.31,0,1.26]) we_boxc([0.08,1.92,0.68]);
        }
        we_m_hazard(0.21) translate([-0.36,0,0.91]) we_boxc([0.025,1.88,0.08]);
    }
    we_parcel_shutter(x);
}
module we_parcel_shutter(x, collision = "none")
{
    gk_flatten()
    {
        we_m_plate([0.28,0.33,0.34]) translate([x-0.33,0,1.26]) we_boxc([0.05,1.88,0.63]);
        we_m_metal([0.09,0.11,0.12])
            for (z=[1.02:0.12:1.51]) translate([x-0.36,0,z]) we_boxc([0.024,1.86,0.022]);
        we_m_paint(we_HAZARD()) translate([x-0.40,0,1.11]) we_boxc([0.08,0.39,0.06]);
    }
}

// Local origin at the clamp. Keep the rigid wheel arch in the chassis mesh.
module we_mudflap(w, h, collision = "none")
{
    gk_flatten()
    {
        we_m_tire(0.6) translate([0,0,-h/2]) we_boxc([0.035,w,h]);
        we_m_metal([0.21,0.23,0.24]) translate([-0.018,0,-0.028]) we_boxc([0.028,w,0.056]);
        we_m_hose() translate([-0.018,0,-h+0.045]) we_boxc([0.018,w*0.94,0.055]);
    }
}

module we_scout_whip(section, collision = "none")
{
    gk_flatten() we_m_hose()
        translate([0,0,-0.003]) cylinder(r1=0.021-section*0.002,r2=0.019-section*0.002,h=0.361,$fn=8);
}

module we_part_chassis(collision = "none", code = "SF-11", lamps = 56)
{
    for (s=[-1,1]) translate([-4.87,s*1.55,1.83]) we_mudflap(0.62,1.23);
    we_cab_left("heavy", code);
    we_cab_right("heavy", code);
    gk_flatten()
    {
        we_cn_frame();
        we_cn_cab();
        we_cn_polar_cab(code);
        we_cn_recovery();
        we_cn_ends();
        translate([3.04,0,1.97]) we_polar_interior(0.81,1.06,1.60);
        we_cn_lights(lamps);

        // 局部 +X 向外。双耳板夹住竖销，侧挂点支座回接车架。
        for (mount = [[5.98, 0, 1.12, 0], [-5.70, 0, 1.16, 180], [0.20, 1.72, 1.48, 90], [0.20, -1.72, 1.48, -90]])
            translate([mount[0], mount[1], mount[2]]) rotate([0, 0, mount[3]])
            {
                we_m_metal([0.15, 0.16, 0.17])
                {
                    translate([-0.092, 0, 0]) we_boxc([0.19, 0.39, 0.26]);
                    translate([0.184, 0, 0]) cylinder(r = 0.043, h = 0.26, center = true, $fn = 16);
                }
                we_m_paint(we_HAZARD())
                {
                    for (z = [-0.083, 0.083])
                        translate([0.103, 0, z]) gk_round_box([0.34, 0.22, 0.058], r = 0.026, segs = 2);
                    translate([0.184, 0, 0.119]) cylinder(r = 0.062, h = 0.036, $fn = 6);
                }
            }
        we_m_paint(we_HAZARD())
        {
            // 车头警示横梁
            translate([5.72, 0.0, 1.54]) we_boxc([0.14, 2.60, 0.14]);
        }
    }
}

// speed：长镜头里这台车沿车头方向匀速巡航的速度（m/s，0 = 停驻），游戏按 f(shotTime) 驱动
// Separate overlays so parked vehicles retain their individual road wear.
module we_weather_snow(model = "heavy", collision = "none")
{
    small = model == "scout";
    gk_flatten() we_m_snow(s = 0.48)
    {
        for (sy = [-1,1], i = [0:8])
            translate([(small ? -1.24 : 2.82) + i * (small ? 0.265 : 0.21),
                       sy * (small ? 0.94 : 1.36), small ? 2.63 : model == "light" ? 3.66 : 3.80])
                we_boxc([we_rndr(8+i,0.24,0.37),we_rndr(19+i,0.18,0.37),we_rndr(35+i,0.07,0.16)]);
        // A shallow, broken ridge on the rear cross-member, visible in chase view.
        for (i = [-7:7])
            translate([small ? -2.68 : model == "light" ? -5.74 : -5.55,
                       i * (small ? 0.14 : model == "light" ? 0.195 : 0.208),
                       small ? 0.953 : model == "light" ? 0.972 : 1.455])
                we_boxc([small ? 0.18 : 0.25,we_rndr(i+28,0.11,0.22),we_rndr(i+39,0.051,0.153)]);
        // Tyre snow follows the individual wheel meshes in FWheelTracks.
    }
}

module we_weather_dirt(model = "heavy", collision = "none")
{
    small = model == "scout";
    gk_flatten() we_m_grime([0.16,0.112,0.076],s = 0.38)
    {
        if (model != "light")
            for (sy = [-1,1], i = [0:8])
                translate([small ? -2.763 : -5.661, sy * (0.28+i*(small ? 0.1 : 0.155)),
                           (small ? 0.76 : 0.96) + we_rndr(i+33,-0.03,0.04)])
                    we_boxc([0.025,we_rndr(22+i,0.08,0.18),we_rndr(11+i,0.03,0.18)]);
        for (sy = [-1,1], i = [0:15])
            translate([(i-7.5) * (small ? 0.131 : 0.18) - (model == "light" ? 2.68 : 0),sy * (small ? 1.28 : model == "light" ? 1.91 : 1.49),
                       (small ? 0.68 : model == "light" ? 1.807 : 1.10) + we_rndr(i+3,-0.03,0.03)])
                we_boxc([we_rndr(i,0.09,0.24),0.16,we_rndr(i+11,0.04,0.17)]);
    }
}

module we_veh_transport(id = "cn171_373", slot = 0, speed = 6.2, fleet = true, collision = "none", equipment = false, model = "heavy", lamps = 56)
{
    if (equipment)
    {
        we_weather_snow(model = model);
        we_weather_dirt(model = model);
    }
    if (model == "scout")
    {
        we_scout_body();
        we_scout_box();
        we_scout_lamps();
        we_scout_guard();
        we_scout_rack();
        for (ax = [1.76,-1.76], sy = [-1,1])
            translate([ax,sy*1.04,0.58]) we_scout_wheel(side=sy);
    }
    else
    {
        code = model == "light" ? "LT-06" : (id == "cn171_stranded" || id == "s1_cn171_07") ? "SF-07" : str("SF-",11+slot);
        if (model == "light") we_light_body();
        else we_part_chassis(collision = "none", code = code, lamps = lamps);
        we_part_flint_core(collision = "none", code = code);
        if (equipment && (model == "light" || id == "cn171_stranded")) we_rescue_marker();
        if (equipment)
        {
            we_part_saddle(collision = "none");
            we_aux_lamps();
            we_aux_guard();
            we_aux_rack();
            we_service_tank();
            we_service_repair();
        }
        for (ax = [3.80, 1.55, -1.55, -3.80])
            if (ax != 1.55 || model != "light")
                for (sy = [-1, 1])
                    translate([ax, sy * 1.55, 0.85]) we_part_wheel(side = sy, collision = "none", equipment = equipment);
    }
}

module we_rescue_marker(collision = "none")
{
    gk_flatten()
    {
        for (s=[-1,1])
        {
            we_m_metal([0.12,0.13,0.15]) translate([0,s*2.42,0.65]) cylinder(r=0.048,h=1.3,center=true,$fn=8);
            we_m_hazard(0.28) translate([0,s*2.42,0.12]) we_boxc([0.62,0.62,0.24]);
            we_m_emit([1,0.18,0.02],12) translate([0,s*2.42,1.32]) cylinder(r=0.128,h=0.24,$fn=12);
            we_m_paint([0.78,0.12,0.035]) translate([0,s*2.42,0.92]) we_boxc([0.08,0.68,0.47]);
            we_m_emit([1,0.78,0.38],3) translate([0,s*2.42,0.92]) we_boxc([0.11,0.45,0.12]);
        }
    }
}

module we_light_body(collision = "none", winch = true)
{
    for (s=[-1,1]) translate([-4.87,s*1.55,1.81]) we_mudflap(0.71,1.35);
    we_cab_left("light", "LT-06");
    we_cab_right("light", "LT-06");
    gk_flatten()
    {
        translate([4.01,0,1.72]) we_polar_interior(0.81,1.07,1.74);
        for (s=[-1,1])
        {
            we_m_metal([0.13,0.16,0.18])
            {
                for (x=[3.18,3.62]) translate([x,s*1.88,1.1]) we_boxc([0.055,0.07,1.32]);
                for (z=[0.52,0.96,1.40,1.72]) translate([3.40,s*1.90,z-0.025]) we_boxc([0.47,0.32,0.05]);
            }
            we_m_paint(we_HAZARD())
            {
                for (z=[0.52,0.96,1.40,1.72]) translate([3.40,s*2.065,z-0.025]) we_boxc([0.42,0.018,0.045]);
                we_link([3.26,s*1.81,1.75],[3.26,s*1.81,3.04],0.029,8);
                for (z=[1.75,3.04]) we_link([3.26,s*1.81,z],[3.26,s*1.52,z],0.029,8);
            }
        }
        scale([1.33,1.27,1.31])
        {
            we_tk_chassis();
            we_tk_cab();
            we_tk_lights();
            if (winch) we_tk_winch();
        }
        we_m_metal([0.15,0.18,0.20])
            for (s=[-1,1]) translate([3.51,s*1.41,3.73]) we_boxc([2.1,0.12,0.16]);
        we_m_paint(we_HAZARD()) translate([5.52,0,1.08]) we_boxc([0.28,3.36,0.26]);
        for (s=[-1,1])
        {
            we_m_metal([0.26,0.28,0.31])
            {
                translate([5.53,s*1.16,1.94]) we_boxc([0.12,0.67,0.46]);
                for (z=[1.71:0.15:2.24]) translate([5.56,s*0.47,z]) we_boxc([0.08,0.88,0.055]);
                translate([5.56,s*0.63,2.68]) rotate([s*18,0,0]) we_boxc([0.06,0.93,0.046]);
            }
            we_m_emit([1,0.9,0.78],6) translate([5.6,s*1.16,1.94]) we_boxc([0.04,0.48,0.26]);
        }
    }
}

module we_service_tank(collision = "none")
{
    gk_flatten() translate([-0.48,0,0.25]) scale([1,1.26,1.18])
    {
        we_tk_tank();
        we_m_metal([0.11,0.12,0.13]) translate([-3.65,0,3.14]) cylinder(r=0.18,h=0.28,$fn=12);
        we_m_emit(we_LAMP_WARM(),8) translate([-3.65,0,3.42]) cylinder(r=0.16,h=0.22,$fn=8);
    }
}

module we_service_repair(collision = "none")
{
    gk_flatten()
    {
        we_m_plate([0.075,0.29,0.33],s=2,chip=0.13,frost=0.09,seed=95)
            translate([-1.94,0,2.53]) gk_round_box([6.52,3.18,2.32],r=0.11,segs=3);
        we_m_plate(we_ARMORD(),s=2.4)
            for (z=[1.45,3.69]) translate([-1.94,0,z]) we_boxc([6.69,3.34,0.17]);
        for (s=[-1,1],x=[-4.15,-2,0.15])
        {
            we_m_metal([0.32,0.39,0.41])
                translate([x,s*1.6,2.57]) we_boxc([1.91,0.08,1.72]);
            we_m_hose()
            {
                for (z=[1.86:0.15:3.35]) translate([x,s*1.65,z]) we_boxc([1.84,0.025,0.025]);
                translate([x,s*1.69,1.97]) we_boxc([0.48,0.08,0.11]);
            }
            we_m_paint(we_HAZARD()) translate([x,s*1.68,1.52]) we_boxc([1.83,0.12,0.12]);
            we_m_emit([0.71,0.91,1],4) translate([x,s*1.685,3.65]) we_boxc([1.18,0.05,0.07]);
        }
        we_m_paint([0.95,0.92,0.8])
        {
            translate([-5.23,0,2.6]) we_boxc([0.12,1.4,0.38]);
            translate([-5.24,0,2.6]) we_boxc([0.12,0.38,1.4]);
        }
        we_m_metal([0.12,0.15,0.19])
            for (y=[-0.82,0.82]) translate([-2.4,y,3.96]) we_boxc([3.85,0.9,0.38]);
        we_m_emit([1,0.38,0.02],5)
            for (s=[-1,1]) translate([-4.94,s*1.38,3.9]) cylinder(r=0.12,h=0.22,$fn=12);
    }
}

// SC-04 short-wheelbase polar patrol. Independent roof, bumper, spotlights and rear locker.
module we_scout_wheel(side = 1, collision = "none")
{
    gk_flatten()
    {
        we_truck_wheel(r=0.578,w=0.394,side=side,n=18,fn=24);
        we_m_paint([0.82,0.34,0.07]) translate([0,side*0.202,0]) rotate([90,0,0])
            rotate_extrude($fn=32) polygon([[0.29,-0.025],[0.34,-0.025],[0.34,0.025],[0.29,0.025]]);
        we_m_chrome() for(i=[0:7]) rotate([0,i*45,0]) translate([0,side*0.235,0.31]) rotate([90,0,0])
            cylinder(r=0.018,h=0.05,center=true,$fn=6);
    }
    scale([0.68,0.68,0.68]) we_part_ice_studs();
    scale([0.68,0.68,0.68]) we_part_snow_lugs();
}

// Rear screen guard, roof pressings and door hardware stay with the cab when the rack is removed.
module we_scout_cab_trim()
{
    we_m_plate([0.86,0.37,0.09],s=0.85,rows=1,cols=2,chip=0.09,frost=0.08,seed=41)
    {
        for (y=[-0.66:0.33:0.66])
            translate([-0.14,y,2.637]) gk_round_box([2.18,0.105,0.047],r=0.02,segs=2);
        for (s=[-1,1])
            translate([-1.39,s*0.91,2.05]) we_boxc([0.10,0.21,0.85]);
    }
    we_m_hose()
    {
        for (z=[2.015,2.425]) translate([-1.424,0,z]) we_boxc([0.058,1.76,0.065]);
        for (s=[-1,1])
        {
            for (z=[1.63,2.416]) translate([-0.89,s*1.039,z]) we_boxc([0.88,0.057,0.062]);
            translate([0.93,s*1.08,1.19]) we_boxc([0.03,0.035,0.72]);
        }
    }
    we_m_metal([0.25,0.29,0.30])
    {
        for (z=[2.135,2.29]) we_link([-1.461,-0.92,z],[-1.461,0.92,z],0.019,8);
        for (s=[-1,1])
        {
            for (y=[0.48,0.86]) translate([-1.454,s*y,2.225]) we_boxc([0.045,0.04,0.44]);
            for (z=[1.02,1.42])
            {
                translate([0.894,s*1.096,z]) we_boxc([0.21,0.064,0.08]);
                translate([0.93,s*1.134,z]) cylinder(r=0.033,h=0.135,center=true,$fn=10);
            }
            for (x=[-1.20,-0.92,-0.64])
                translate([x,s*1.064,2.02]) rotate([0,15,0]) we_boxc([0.042,0.054,0.84]);
            for (i=[-5:5]) translate([i*0.168,s*1.18,0.746]) we_boxc([0.071,0.21,0.023]);
        }
    }
    for (s=[-1,1])
    {
        we_m_hazard(0.24) translate([-0.70,s*1.08,1.21]) we_boxc([0.39,0.032,0.13]);
        we_m_chrome() for (z=[1.02,1.42],x=[0.824,0.972])
            translate([x,s*1.134,z]) rotate([90,0,0]) cylinder(r=0.017,h=0.026,center=true,$fn=6);
    }
    // Raised intake, with a capped pre-cleaner alongside the right pillar.
    we_m_hose()
    {
        we_link([1.43,-1.08,1.44],[1.13,-1.14,1.79],0.078,12);
        we_link([1.13,-1.14,1.75],[1.13,-1.14,2.58],0.078,12);
        translate([1.13,-1.14,2.59]) cylinder(r=0.129,h=0.13,$fn=16);
        translate([1.13,-1.14,2.71]) cylinder(r1=0.157,r2=0.094,h=0.053,$fn=16);
    }
    we_m_chrome() for (z=[1.91,2.42,2.57])
        translate([1.13,-1.14,z]) cylinder(r=0.088,h=0.038,$fn=12);
}

module we_scout_recovery()
{
    for (s=[-1,1])
    {
        we_m_hose()
        {
            for (x=[-1.76,1.76],d=[-1,1])
                translate([x+d*0.706,s*1.125,1.197]) rotate([0,-d*38,0]) we_boxc([0.145,0.39,0.48]);
            translate([2.646,s*0.81,1.26]) rotate([0,90,0]) cylinder(r=0.218,h=0.096,$fn=24);
            translate([-2.61,s*0.863,1.26]) gk_round_box([0.117,0.42,0.292],r=0.05,segs=2);
        }
        we_m_metal([0.29,0.32,0.35])
        {
            for (x=[-1.76,1.76],i=[-2:2])
                translate([x+i*0.285,s*1.34,1.36]) rotate([90,0,0]) cylinder(r=0.024,h=0.033,center=true,$fn=6);
            for (z=[1.075,1.445]) translate([-2.596,s*0.866,z]) we_boxc([0.17,0.44,0.047]);
            for (z=[1.19,1.33]) we_link([2.792,s*0.62,z],[2.792,s*1.01,z],0.015,8);
            for (y=[0.62,1.01]) translate([2.704,s*y,1.26]) we_boxc([0.186,0.036,0.27]);
        }
        we_m_emit([1,0.39,0.034],4) translate([-2.682,s*0.716,1.26]) we_boxc([0.052,0.071,0.169]);
        we_m_paint(we_HAZARD()) for (end=[-1,1])
            translate([end*2.806,s*0.49,0.755]) rotate([90,0,0])
                rotate_extrude($fn=16) translate([0.106,0]) circle(r=0.033,$fn=8);
        we_m_hazard(0.31) translate([-2.766,s*0.924,0.823]) we_boxc([0.026,0.43,0.154]);
    }
    we_m_metal([0.23,0.25,0.26]) for (z=[1.038,1.435])
        translate([2.688,0,z]) we_boxc([0.071,1.16,0.035]);
    we_m_hose() translate([-2.608,0,1.265]) gk_round_box([0.085,1.18,0.406],r=0.04,segs=2);
    translate([-2.65,0,1.27]) rotate([90,0,-90]) _we_snowline_badge(0.304);
}

module we_scout_body(collision = "none")
{
    for (s=[-1,1]) translate([-2.51,s*1.04,1.04]) we_mudflap(0.46,0.65);
    for (i=[0:3]) translate([-1.43,0.88,2.54+i*0.355]) we_scout_whip(section=i);
    we_cab_left("scout", "SC-04");
    we_cab_right("scout", "SC-04");
    gk_flatten()
    {
        we_scout_cab_trim();
        translate([-0.005,0,0.96]) we_polar_interior(0.55,0.86,1.49);
        we_scout_recovery();
        we_m_paint(we_HAZARD())
            for (s=[-1,1])
            {
                translate([-0.28,s*1.29,0.39]) we_boxc([0.49,0.19,0.06]);
                for (x=[-0.48,-0.08]) translate([x,s*1.26,0.55]) we_boxc([0.041,0.05,0.32]);
            }
        we_m_metal([0.095,0.12,0.15])
        {
            for (s=[-1,1])
            {
                translate([0,s*0.55,0.75]) we_boxc([5.32,0.22,0.36]);
                translate([0,s*1.12,0.68]) we_boxc([2.12,0.34,0.12]);
                translate([s*2.65,0,0.82]) we_boxc([0.23,2.38,0.26]);
                translate([s*1.76,0,0.58]) rotate([90,0,0]) cylinder(r=0.16,h=2.08,center=true,$fn=12);
            }
        }
        we_m_plate([0.8,0.32,0.08],s=1.5,chip=0.12,frost=0.12,seed=117)
        {
            difference()
            {
                translate([0,0,1.12]) gk_round_box([5.19,2.15,0.94],r=0.1,segs=3);
                translate([-0.14,0,1.32]) we_boxc([2.36,1.93,0.72]);
                translate([0.27,0,1.32]) we_boxc([1.32,2.35,0.72]);
                for (x=[-1.76,1.76],s=[-1,1]) translate([x,s*1.06,0.58]) rotate([90,0,0]) cylinder(r=0.73,h=0.8,center=true,$fn=20);
            }
            translate([-0.14,0,2.54]) gk_round_box([2.69,2.18,0.19],r=0.075,segs=3);
            for (s=[-1,1],x=[-1.36,-0.45,1.05]) translate([x,s*1.01,2]) we_boxc([0.1,0.12,0.97]);
        }
        we_m_metal([0.16,0.18,0.2])
        {
            translate([1.13,0,2.02]) we_boxc([0.07,0.07,0.91]);
            for (s=[-1,1])
            {
                translate([1.17,s*0.48,1.78]) rotate([s*15,0,0]) we_boxc([0.06,0.76,0.04]);
                translate([1.83,s*0.94,1.63]) we_boxc([1.13,0.055,0.065]);
                for (x=[1.25,2.35]) translate([x,s*0.92,1.54]) we_boxc([0.09,0.12,0.23]);
                for (x=[-0.87,0.83]) translate([x,s*1.1,1.09]) we_boxc([0.08,0.1,0.24]);
                for (i=[0:4]) translate([1.52+i*0.095,s*0.48,1.601]) we_boxc([0.05,0.42,0.038]);
                translate([2.8,s*0.84,0.78]) we_boxc([0.14,0.26,0.16]);
            }
        }
        we_m_hose()
        {
            translate([2.6,0,1.24]) we_boxc([0.09,1.96,0.52]);
            for (y=[-0.5:0.125:0.5]) translate([2.67,y,1.23]) we_boxc([0.08,0.07,0.47]);
            for (s=[-1,1])
            {
                translate([0.8,s*1.17,1.84]) we_boxc([0.16,0.38,0.23]);
                for (x=[-1.76,1.76]) translate([x,s*1.13,1.36]) we_boxc([1.5,0.41,0.13]);
                translate([-0.41,s*1.09,1.12]) we_boxc([0.035,0.04,0.84]);
            }
            translate([-1.43,0.88,2.50]) cylinder(r=0.049,h=0.09,$fn=10);
        }
        for (s=[-1,1])
        {
            we_m_emit([1,0.91,0.69],7) translate([2.69,s*0.81,1.26]) rotate([0,90,0]) cylinder(r=0.17,h=0.08,$fn=16);
            we_m_emit([1,0.09,0.02],3) translate([-2.683,s*0.916,1.26]) we_boxc([0.056,0.242,0.172]);
        }
    }
}
module we_scout_box(collision = "none")
{
    we_parcel_bay(-2.96);
    // Keep the load plane at 1.98 m (HaulWorld). Straps sit above the lid, clear of its ribs.
    gk_flatten()
    {
        we_m_plate([0.23,0.30,0.32],s=1.15,rows=1,cols=3,chip=0.16,frost=0.09,seed=48)
            translate([-2,0,1.73]) gk_round_box([1.10,2.04,0.33],r=0.046,segs=2);
        we_m_hose() translate([-2,0,1.894]) we_boxc([1.114,2.052,0.036]);
        we_m_metal([0.13,0.17,0.19])
        {
            translate([-2,0,1.929]) gk_round_box([1.164,2.104,0.054],r=0.023,segs=2);
            for (y=[-0.89,-0.44,-0.23,0,0.23,0.44,0.89])
                translate([-2,y,1.959]) we_boxc([0.86,0.066,0.028]);
            for (s=[-1,1])
            {
                translate([-2.569,s*0.36,1.782]) we_boxc([0.089,0.16,0.25]);
                for (x=[-2.46,-1.54]) translate([x,s*1.012,1.74]) we_boxc([0.105,0.084,0.30]);
            }
        }
        for (s=[-1,1])
        {
            we_m_paint(we_HAZARD())
            {
                translate([-2,s*0.671,1.965]) we_boxc([1.198,0.105,0.030]);
                for (x=[-2.585,-1.415]) translate([x,s*0.671,1.774]) we_boxc([0.038,0.102,0.376]);
            }
            we_m_chrome()
            {
                translate([-2.611,s*0.36,1.836]) rotate([90,0,0]) cylinder(r=0.033,h=0.18,center=true,$fn=12);
                translate([-2.618,s*0.36,1.757]) we_boxc([0.041,0.091,0.142]);
                for (z=[1.714,1.776]) translate([-2.609,s*0.671,z]) we_boxc([0.03,0.136,0.021]);
            }
        }
    }
}
module we_scout_lamps(collision = "none")
{
    gk_flatten()
    {
        we_m_hose() translate([0.93,0,2.71]) we_boxc([0.19,1.89,0.18]);
        we_m_emit([0.83,0.92,1],9) for (y=[-0.8:0.2:0.8]) translate([1.04,y,2.73]) we_boxc([0.05,0.16,0.12]);
    }
}
module we_scout_guard(collision = "none")
{
    gk_flatten() we_m_metal([0.18,0.21,0.23])
    {
        for (s=[-1,1]) translate([2.81,s*0.64,1.12]) we_boxc([0.14,0.12,0.81]);
        translate([2.84,0,1.47]) we_boxc([0.09,2.23,0.1]);
    }
}
module we_scout_rack(collision = "none")
{
    gk_flatten()
    {
        we_m_metal([0.12,0.14,0.16]) translate([-0.34,0,2.71]) we_boxc([1.9,1.96,0.13]);
        we_m_plate([0.17,0.33,0.34],s=1.5) for(s=[-1,1]) translate([-0.4,s*0.51,2.95]) gk_round_box([1.49,0.81,0.4],r=0.06,segs=3);
        we_m_paint(we_HAZARD()) for (x=[-0.87,0.12])
        {
            translate([x,0,3.156]) we_boxc([0.08,1.88,0.032]);
            for (s=[-1,1]) translate([x,s*0.929,2.955]) we_boxc([0.078,0.034,0.40]);
        }
        we_m_metal([0.24,0.28,0.31]) for (s=[-1,1])
        {
            for (x=[-1.24,-0.37,0.56]) translate([x,s*0.963,2.846]) we_boxc([0.048,0.045,0.19]);
            we_link([-1.28,s*0.963,2.936],[0.60,s*0.963,2.936],0.025,10);
        }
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
        we_light_body(winch=winch);
        we_service_tank();
        for (ax = [3.80, -1.55, -3.80], sy = [-1, 1])
            translate([ax, sy * 1.55, 0.85]) we_part_wheel(side = sy);
    }
}

// 油罐车底盘：主梁、警示斜纹前保险杠与后防撞梁、双桥挡泥板与挡泥皮、铝合金燃油箱、工具箱、踏步、排气管与进气管
module we_tk_chassis()
{
    we_m_plate(we_ARMORD(), s = 2.4, rows = 2, cols = 3, chip = 0.08, frost = 0.06, seed = 81)
    {
        for (s=[-1,1]) translate([0,s*0.59,0.9]) we_boxc([8.4,0.19,0.33]);
        for (x=[-3.9:1.2:3.9]) translate([x,0,0.92]) we_boxc([0.17,1.27,0.22]);
        for (sy = [-1, 1])
        {
            translate([-2.02, sy * 1.22, 1.38]) we_boxc([3.42, 0.58, 0.05]);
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
}

// 油罐车驾驶室：圆角橙色装甲壳（掏出轮拱、黑色轮眉），带框风挡与侧窗、雨刷、后视镜、格栅、车灯、遮阳檐、气喇叭
module we_tk_cab()
{
    we_m_plate(we_TANKER(), s = 2.0, rows = 2, cols = 2, chip = 0.06, frost = 0.035, seed = 41)
        difference()
        {
            translate([2.95, 0, 1.98]) gk_round_box([2.25, 2.48, 1.62], r = 0.08, segs = 2);
            translate([2.96,0,1.98]) we_boxc([2.02,2.26,1.334]);
            translate([3.35,0,1.98]) we_boxc([1.14,2.72,1.334]);
            translate([4.03,0,2.28]) we_boxc([0.42,2.02,0.66]);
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
            translate([3.92, sy * 1.27, 1.2]) cylinder(r = 0.022, h = 0.8, $fn = 6);
        }
    }
    // 车灯玻璃（停车时不亮：镀铬反光杯 + 清玻璃）
    gk_material([0.72, 0.76, 0.80], roughness = 0.05, metalness = 0.4)
        for (sy = [-1, 1])
            translate([4.1, sy * 0.92, 1.5]) we_boxc([0.04, 0.3, 0.2]);
}

// 油罐：橙漆罐身 + 两端碟形封头、白色反光带、深色加强箍、顶部格栅走台与鞍座、三个人孔、折叠护栏、后爬梯、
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
        // 主装甲钢门体（装甲板 + 磕碰露钢 + 极寒挂霜）
        we_m_plate(we_STEELD(), s = 2.4, rows = 4, cols = 3, chip = 0.08, frost = 0.10, seed = 101)
        {
            we_slab([14.2, 1.35, 10.6]);
            // 四道重型防爆工字加强肋 + 竖向加劲翼板
            for (gz = [1.8, 4.2, 6.6, 9.0])
                translate([0, 0.72, gz]) gk_round_box([13.8, 0.36, 0.44], r = 0.04, segs = 1);
            for (gx = [-5.2, -1.8, 1.8, 5.2])
                translate([gx, 0.68, 5.4]) we_boxc([0.32, 0.24, 9.4]);
        }
        // 门侧导向滑靴与液压锁栓槽（油污铁件 + 亮钢锁销）
        we_m_grime([0.14, 0.14, 0.15], s = 1.0)
        {
            for (sx = [-6.85, 6.85], gz = [2.6, 5.6, 8.4])
                translate([sx, 0.72, gz]) we_boxc([0.55, 0.45, 0.85]);
            for (gx = [-3.6, 3.6])
                translate([gx, 0.88, 5.4]) cylinder(r = 0.12, h = 8.4, center = true, $fn = 8);
        }
        we_m_chrome()
            for (sx = [-6.95, 6.95], gz = [2.6, 8.4])
                translate([sx, 0.78, gz]) rotate([0, 90, 0]) cylinder(r = 0.10, h = 0.4, center = true, $fn = 8);
        // 门底与门侧黄黑警示斜纹防撞带
        we_m_hazard(0.8)
            translate([0, 0.70, 0.56]) we_boxc([13.6, 0.16, 0.76]);
    }
}

module we_bldg_portal()
{
    gk_flatten()
    {
        // 主现浇混凝土防爆隧道侧墙 + 顶板 + 斜撑扶壁 + 挡风翼墙
        we_m_conc(we_CONC(), s = 4.2)
        {
            translate([-9.5, 0, 0]) we_slab([4.8, 28, 13.5]);
            translate([9.5, 0, 0]) we_slab([4.8, 28, 13.5]);
            translate([0, 0, 11.4]) we_slab([24.2, 28, 3.4]);
            // 侧墙重型抗压斜扶壁（每侧 4 道）
            for (sx = [-1, 1], ty = [-10, -2, 6, 12.6])
                translate([sx * 12.2, ty, 5.8]) rotate([0, sx * -10, 0]) we_boxc([2.2, 1.4, 12.0]);
            // 出口外侧倾斜防雪挡风翼墙 + 门眉挡雪檐
            translate([-13.2, 14.5, 0]) rotate([0, 0, 18]) we_slab([2.6, 12, 9.5]);
            translate([13.2, 14.5, 0]) rotate([0, 0, -18]) we_slab([2.6, 12, 9.5]);
            translate([0, 14.8, 14.3]) rotate([12, 0, 0]) we_boxc([24.6, 2.2, 0.6]);
        }
        // 隧道内拱钢框架、门框导向槽与顶部换气格栅
        we_m_plate(we_STEELD(), s = 2.6, rows = 2, cols = 2, chip = 0.08, frost = 0.12, seed = 103)
        {
            for (ty = [-10, -3, 4, 11])
            {
                for (sx = [-7.0, 7.0])
                    translate([sx, ty, 5.7]) we_boxc([0.55, 0.85, 11.4]);
                translate([0, ty, 11.2]) we_boxc([14.4, 0.85, 0.55]);
            }
            // 顶部两座重型防寒排风井
            for (sx = [-6.5, 6.5])
                translate([sx, 2.0, 14.8]) gk_round_box([4.2, 5.2, 2.6], r = 0.12, segs = 1);
            // 门眉铭牌装甲背板
            translate([0, 14.15, 13.0]) gk_round_box([13.8, 0.42, 2.0], r = 0.06, segs = 1);
        }
        // 排风井百叶与门侧液压升门油缸
        we_m_grime([0.11, 0.12, 0.13], s = 1.0)
        {
            for (sx = [-6.5, 6.5], k = [0 : 3])
                translate([sx, 4.65, 15.2 + k * 0.48]) rotate([30, 0, 0]) we_boxc([3.6, 0.08, 0.34]);
            for (sx = [-7.4, 7.4])
                translate([sx, 12.6, 7.6]) cylinder(r = 0.24, h = 6.2, $fn = 10);
        }
        we_m_chrome()
            for (sx = [-7.4, 7.4])
                translate([sx, 12.6, 1.8]) cylinder(r = 0.13, h = 6.0, $fn = 10);
        // 门侧黄黑警示防撞柱与门眉警示条
        we_m_hazard(0.7)
        {
            translate([0, 14.38, 12.05]) we_boxc([13.2, 0.12, 0.24]);
            for (sx = [-7.3, 7.3])
                translate([sx, 14.2, 1.8]) we_boxc([0.75, 0.75, 3.6]);
        }
        we_m_emit(we_LAMP_COLD(), e = 9.0)
            translate([0, 14.42, 12.75])
                rotate([90, 0, 180])
                    linear_extrude(height = 0.08)
                        text("CN-03 SURFACE GATE", size = 0.85, halign = "center", valign = "center");
        // 屋顶风积雪
        we_m_snow(we_SNOW(), s = 4.0)
        {
            translate([0, -2, 14.95]) we_boxc([23.6, 25.0, 0.45]);
            for (sx = [-13.2, 13.2])
                translate([sx, 14.5, 9.6]) rotate([0, 0, sx < 0 ? 18 : -18]) we_boxc([2.4, 11.4, 0.35]);
        }
        // Reverse approach: exhaust screens, vertical pipe galleries and lane-side access.
        for (s=[-1,1])
        {
            translate([s*9.5,-14.12,9.2]) we_air_intake(3.84,3.88,13);
            translate([s*9.5,-14.44,0]) we_heat_pair(6.8,[0.59,0.19,0.08]);
            translate([s*9.5,14.11,7.76]) rotate([0,0,180]) we_air_intake(3.5,4,14);
            translate([s*9.5,14.12,12.26]) rotate([0,0,180]) we_service_id("03",3.88,2.77,[0.58,0.19,0.08]);
            translate([s*6.5,-0.65,15.53]) we_air_intake(3.52,1.35);
            for (i=[-1,0,1]) translate([s*11.94,i*8+2,0]) rotate([0,0,s*90])
            {
                translate([0,-0.12,7.6]) we_air_intake(4.54,3.18,10);
                translate([0,-0.42,0]) we_heat_pair(5.24,[0.59,0.19,0.08]);
            }
        }
        translate([0,-14.09,13.02]) we_service_id("GATE 03",12.6,2.23,we_STEELD());
        // 隧道顶部带罩暖橙防寒灯与洞口双警示航标
        for (ty = [-10, -3, 4, 11], sx = [-1, 1])
            translate([sx * 6.72, ty, 9.8]) rotate([0, 0, sx > 0 ? 180 : 0])
                we_flood_lamp(w = 2.0, h = 0.24, depth = 0.22, c = we_LAMP_WARM(), e = 20.0);
        for (sx = [-7.4, 7.4])
            translate([sx, 14.3, 10.6]) rotate([-90, 0, 0]) we_beacon_lamp(r = 0.36, c = we_LAMP_WARM(), e = 22.0);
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
        // 等离子中继核心球与上方约束聚焦环（控制辉光强度，雾雪中保留钢制约束环与清晰光柱轮廓）
        we_m_emit(we_FLINT_GLW(), e = 18.0)
            translate([0, 0, 15.8]) sphere(r = 1.28, $fn = 14);
        we_m_metal([0.28, 0.32, 0.36], r = 0.35)
        {
            for (z = [14.6, 17.0])
                translate([0, 0, z]) rotate_extrude($fn = 18) translate([1.55, 0, 0]) square([0.24, 0.22], center = true);
            for (k = [0 : 3])
                rotate([0, 0, k * 90 + 45]) translate([1.55, 0, 15.8]) we_boxc([0.22, 0.22, 2.5]);
        }
        we_m_emit(we_PLUME_IN(), e = 16.0)
            translate([0, 0, 16.5]) cylinder(r1 = 0.34, r2 = 0.14, h = 13.5, $fn = 10);
    }
}

module we_bldg_relay_pad()
{
    gk_flatten()
    {
        // 八角形强化现浇混凝土坪台（中央停车卸货区保持完全平坦通畅）+ 外缘防滑斜坡裙边 + 伸缩缝
        we_m_conc(we_CONC(), s = 3.6)
        {
            cylinder(r1 = 17.8, r2 = 16.6, h = 0.48, $fn = 8);
            // 坪台下沿嵌入式加固基础，防坡地露边
            translate([0, 0, -0.6]) cylinder(r = 17.8, h = 0.62, $fn = 8);
        }
        // 中央停机坪交叉定位钢板缝与圆环标记（仅高出 2 cm，不碍行车）
        we_m_grime([0.16, 0.17, 0.19], s = 1.6)
        {
            translate([0, 0, 0.49]) we_boxc([24.0, 0.24, 0.04]);
            translate([0, 0, 0.49]) we_boxc([0.24, 24.0, 0.04]);
            translate([0, 0, 0.49]) rotate_extrude($fn = 24) translate([6.2, 0, 0]) square([0.28, 0.04], center = true);
        }
        // 内圈黄黑作业边界线（斜纹警示带）+ 边缘低矮防滑导向墩
        we_m_hazard(0.8)
            for (k = [0 : 7])
                rotate([0, 0, k * 45])
                    translate([0, -13.6, 0.48]) we_slab([8.8, 0.56, 0.06]);
        we_m_plate(we_STEELD(), s = 1.6, rows = 1, cols = 2, chip = 0.10, frost = 0.12, seed = 111)
            for (k = [1 : 3])
                rotate([0, 0, k * 45 + 22.5]) translate([0, 15.2, 0.48]) gk_round_box([3.2, 0.55, 0.42], r = 0.05, segs = 1);

        // 东北侧中继通信控制掩体舱（装甲外壳 + 斜面观察窗 + 防爆门 + 空调机组 + 屋顶通讯碟 + 检修梯）
        translate([10.5, 9.5, 0.45]) rotate([0, 0, -35])
        {
            we_m_conc(we_CONCD(), s = 2.4)
                we_slab([6.8, 5.2, 0.5]);
            we_m_plate(we_STEEL(), s = 2.0, rows = 2, cols = 3, chip = 0.07, frost = 0.12, seed = 113)
            {
                translate([0, 0, 2.35]) gk_round_box([6.2, 4.4, 3.7], r = 0.10, segs = 2);
                // 顶部装甲散热檐与设备罩
                translate([0, 0, 4.32]) gk_round_box([6.5, 4.7, 0.26], r = 0.05, segs = 1);
                translate([-1.6, 0.6, 4.75]) gk_round_box([2.0, 1.8, 0.72], r = 0.05, segs = 1);
                // 侧面高压逆变配电箱（两台）
                for (sy = [-0.95, 0.95])
                    translate([3.28, sy, 1.9]) gk_round_box([0.52, 1.35, 2.1], r = 0.04, segs = 1);
            }
            translate([0,-2.31,1.28]) we_service_id("R-03",3.6,1.03,[0.12,0.34,0.36]);
            translate([-1.6,-0.32,4.77]) we_air_intake(1.74,0.56,3);
            // 朝向坪台中心的斜置观察窗（带框 + 中挺 + 暖光控制室）
            we_m_metal([0.11, 0.12, 0.13], r = 0.48)
            {
                translate([0, -2.23, 2.75]) we_win_frame(w = 3.8, h = 1.25, depth = 0.18, bar = 0.14);
                for (x = [-1.15, 0, 1.15])
                    translate([x, -2.24, 2.75]) we_boxc([0.10, 0.16, 1.15]);
                // 窗上方防雪遮阳檐
                translate([0, -2.42, 3.45]) rotate([18, 0, 0]) we_boxc([4.0, 0.48, 0.08]);
                // 侧门框与防爆门
                translate([-3.12, -0.4, 1.65]) we_boxc([0.14, 1.25, 2.35]);
            }
            we_m_emit(we_LAMP_WARM(), e = 9.0)
                translate([0, -2.18, 2.75]) we_boxc([3.52, 0.06, 0.98]);
            we_m_glass()
                translate([0, -2.23, 2.75]) we_boxc([3.56, 0.03, 1.02]);
            // 逆变箱散热百叶 + 门把手 + 外置检修爬梯
            we_m_grime([0.10, 0.10, 0.11], s = 0.8)
                for (sy = [-0.95, 0.95], k = [0 : 4])
                    translate([3.55, sy, 1.25 + k * 0.32]) rotate([0, 28, 0]) we_boxc([0.04, 1.12, 0.14]);
            we_m_metal([0.42, 0.44, 0.46], r = 0.42)
            {
                // 背面爬梯
                for (x = [-0.25, 0.25])
                    translate([x, 2.34, 0.5]) cylinder(r = 0.03, h = 4.2, $fn = 6);
                for (z = [0.8 : 0.42 : 4.3])
                    translate([0, 2.34, z]) we_boxc([0.52, 0.06, 0.04]);
                // 屋顶定向中继碟与支撑杆
                translate([1.7, -0.4, 4.45]) cylinder(r = 0.10, h = 1.35, $fn = 8);
                translate([1.7, -0.4, 5.85]) rotate([25, 0, -20])
                {
                    cylinder(r1 = 0.95, r2 = 0.22, h = 0.34, $fn = 14);
                    translate([0, 0, 0.34]) cylinder(r = 0.06, h = 0.65, $fn = 6);
                }
            }
            we_m_paint(we_HAZARD())
            {
                translate([-3.18, -0.4, 1.65]) we_boxc([0.08, 1.32, 0.14]);
                translate([-3.20, 0.05, 1.65]) we_boxc([0.12, 0.06, 0.34]);
            }
            we_m_snow(we_SNOW(), s = 1.6)
                translate([0.4, 0.3, 4.48]) scale([2.5, 1.9, 0.14]) sphere(r = 1, $fn = 10);
            // 舱顶航空红灯 + 门顶工作灯
            translate([-2.5, 1.8, 4.45]) we_beacon_lamp(r = 0.22, c = we_LAMP_RED(), e = 24.0);
            translate([-3.16, -0.4, 3.05]) rotate([0, 0, 180]) we_flood_lamp(w = 0.75, h = 0.20, depth = 0.16, c = we_LAMP_COLD(), e = 18.0);
        }

        // 坪台电缆桥架（从控制舱连向北缘火石信标塔）
        we_m_grime([0.14, 0.15, 0.16], s = 1.4)
        {
            we_link([8.4, 10.6, 0.68], [1.6, 11.8, 0.68], 0.18, 6);
            we_link([8.4, 11.1, 0.68], [1.6, 12.3, 0.68], 0.14, 6);
        }

        // 北缘高能火石信标塔：装甲混凝土墩座 + 四腿格构钢塔 + 能量环散热鳍片 + 检修爬梯
        translate([0, 11.8, 0.45])
        {
            we_m_conc(we_CONCD(), s = 2.4)
                cylinder(r1 = 2.55, r2 = 2.15, h = 1.4, $fn = 8);
            we_m_hazard(0.7)
                translate([0, 0, 1.15]) cylinder(r = 2.22, h = 0.26, $fn = 8);
            // 中央高能导管柱 + 环形散热鳍片
            we_m_plate(we_STEEL(), s = 2.2, rows = 3, cols = 2, chip = 0.06, frost = 0.12, seed = 117)
            {
                translate([0, 0, 1.35]) cylinder(r1 = 1.05, r2 = 0.56, h = 13.4, $fn = 10);
                for (z = [3.8, 6.4, 9.0, 11.6, 13.8])
                {
                    rr = 1.55 - (z - 1.4) * 0.042;
                    translate([0, 0, z]) cylinder(r = rr, h = 0.34, $fn = 8);
                }
            }
            // 四根外斜承力腿 + 交叉斜撑
            we_m_grime([0.16, 0.17, 0.19], s = 1.8)
            {
                for (k = [0 : 3])
                {
                    a = k * 90 + 45;
                    a2 = (k + 1) * 90 + 45;
                    we_link([1.95 * cos(a), 1.95 * sin(a), 1.3], [1.05 * cos(a), 1.05 * sin(a), 14.4], 0.14, 6);
                    for (j = [0 : 3])
                    {
                        z0 = 1.6 + j * 3.1;
                        z1 = z0 + 3.1;
                        r0 = 1.95 - (z0 - 1.3) / 13.1 * 0.90;
                        r1 = 1.95 - (z1 - 1.3) / 13.1 * 0.90;
                        we_link([r0 * cos(a), r0 * sin(a), z0], [r1 * cos(a2), r1 * sin(a2), z1], 0.07, 4);
                    }
                }
                // 塔顶发射基盘与 4 根散热导流翼
                translate([0, 0, 14.3]) cylinder(r1 = 1.45, r2 = 1.65, h = 0.55, $fn = 12);
                for (k = [0 : 3])
                    rotate([0, 0, k * 90]) translate([1.15, 0, 13.2]) rotate([0, -18, 0]) we_boxc([0.18, 0.85, 2.6]);
            }
            // 侧面金属爬梯 + 护栏圈
            we_m_metal([0.44, 0.45, 0.48], r = 0.42)
            {
                for (sx = [-0.22, 0.22])
                    we_link([sx, -1.65, 1.4], [sx, -0.95, 14.3], 0.03, 5);
                for (j = [0 : 24])
                {
                    f = j / 24;
                    translate([0, -1.65 + f * 0.70, 1.6 + f * 12.5]) we_boxc([0.44, 0.05, 0.04]);
                }
            }
            // 塔身冰蓝能量刻度灯条
            we_m_emit(we_FLINT_GLW(), e = 18.0)
                for (z = [5.1, 7.7, 10.3, 12.7])
                    translate([0, -(1.25 - (z - 1.4) * 0.04), z]) we_boxc([0.55, 0.10, 0.22]);
        }

        // 四角装甲导引立柱灯（斜面墩座 + 钢护笼 + 冰蓝导引灯柱 + 警示环）
        for (sx = [-1, 1], sy = [-1, 1])
        {
            translate([sx * 11.2, sy * 11.2, 0.45])
            {
                we_m_conc(we_CONCD(), s = 1.6)
                    we_slab([1.35, 1.35, 0.42]);
                we_m_plate(we_STEELD(), s = 1.6, rows = 2, cols = 1, chip = 0.10, frost = 0.14, seed = 121)
                {
                    translate([0, 0, 1.55]) gk_round_box([0.92, 0.92, 2.3], r = 0.06, segs = 1);
                    translate([0, 0, 4.18]) gk_round_box([0.98, 0.98, 0.20], r = 0.04, segs = 1);
                }
                we_m_hazard(0.5)
                    translate([0, 0, 1.05]) we_boxc([0.98, 0.98, 0.34]);
                we_m_metal([0.24, 0.26, 0.28], r = 0.45)
                {
                    for (ax = [-0.36, 0.36], ay = [-0.36, 0.36])
                        translate([ax, ay, 3.42]) we_boxc([0.08, 0.08, 1.45]);
                    translate([0, 0, 3.42]) we_frame_rect(w = 0.80, d = 0.80, bar = 0.07, h = 0.07);
                }
                we_m_emit(we_FLINT_GLW(), e = 22.0)
                    translate([0, 0, 3.42]) cylinder(r = 0.24, h = 1.32, center = true, $fn = 10);
            }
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
    levels = max(3,floor(h / 3.95));
    dz = h/levels;
    gk_flatten() rotate([0,tilt,0])
    {
        // The old concrete core outlasted the curtain wall. Leave the last two
        // floors open on the leeward corner so the broken silhouette reads from below.
        we_m_conc(we_CONCD(),s=7)
        {
            translate([0,0,-10]) we_slab([w-1.4,d-1.4,h+10-2*dz]);
            translate([-w*0.11,d*0.09,h-2*dz]) we_slab([w*0.73,d*0.76,2*dz+2]);
            for (i = [0:levels-1]) translate([0,0,i*dz]) we_slab([w+0.24,d+0.24,0.36]);
            for (x = [-0.46,0,0.46],y = [-0.47,0.47])
                translate([x*w,y*d,h-2*dz]) we_slab([0.83,0.83,dz*(1.36+we_rndf(seed+x*100)*0.64)]);
        }
        for (a = [0:90:270]) rotate([0,0,a])
        {
            span = a%180 == 0 ? w : d;
            depth = a%180 == 0 ? d : w;
            n = ceil(span/3.3);
            pitch = span/n;
            translate([0,-depth/2,0])
            {
                we_m_frost([0.33,0.37,0.39], s=8)
                    for (k = [0:n])
                        translate([k*pitch-span/2,0,-3]) we_slab([k%3 == 0 ? 0.58 : 0.22,0.81,h+3-2*dz]);
                for (i = [0:levels-3])
                {
                    z = i*dz;
                    we_m_cladding([0.20,0.24,0.27],7)
                        translate([0,0,z+0.35]) we_slab([span,0.62,dz*0.22]);
                    for (k = [0:n-1])
                        translate([(k+0.5)*pitch-span/2,0,z+dz*0.62])
                        {
                            hit = we_rnd(seed*47+a+13*i+k,11);
                            if (hit < 2)
                            {
                                we_m_hose() translate([0,0.61,0]) we_boxc([pitch-0.12,0.21,dz*0.73]);
                                we_m_grime() rotate([0,hit == 0 ? 26 : -17,0]) we_boxc([0.13,0.24,dz*0.81]);
                            }
                            else if (hit < 5 || (a == 270 && k < 3))
                                we_m_ice(we_ICE(), s=6) we_boxc([pitch-0.15,0.46,dz*0.72]);
                            else
                                we_m_curtain([0.085,0.14,0.18]) we_boxc([pitch-0.16,0.25,dz*0.72]);
                        }
                    // Drifts catch on broken slab edges. Most of the ice is on the windward face.
                    m = we_rndf(seed+i*7+a);
                    translate([(m-0.5)*span*0.48,-0.36,z+0.39])
                    {
                        we_m_snow() we_boxc([span*(0.28+0.22*m),0.87,0.15+0.30*m]);
                        if (m > 0.45 || a == 270)
                            we_m_ice() for (j = [-3:3])
                            {
                                drop = 0.6+we_rndf(seed+i*19+j)*dz*(a == 270 ? 2.2 : 1.0);
                                translate([j*0.54,-0.28,-drop]) cylinder(r1=0.02,r2=0.18+0.12*m,h=drop,$fn=5);
                            }
                    }
                }
            }
        }
        we_m_snow() translate([-w*0.11,d*0.09,h+2]) we_slab([w*0.74,d*0.77,0.44]);
        we_m_cladding(we_STEELD()) translate([-w*0.18,0,h+2]) we_slab([w*0.41,d*0.39,4.4]);
        translate([-w*0.18,-d*0.195,h+4.2]) we_air_intake(w*0.32,2.8,10);
        we_m_grime()
        {
            translate([0,0,h+6.4]) cylinder(r1=0.46,r2=0.27,h=3.7,$fn=8);
            we_link([0,0,h+10],[10,-2,h+8],0.20,8);
            for (x = [3:2:9]) we_link([x,-3,h+10-x*0.2],[x,1,h+10-x*0.2],0.085,5);
            for (k = [0:6])
                translate([w*0.46,-d*0.46+k*0.35,h-dz]) rotate([0,18+7*k,0]) cylinder(r=0.065,h=4.7,$fn=5);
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

module we_prop_pylon(winch = true, footings = true)
{
    // 四腿内收极地高压桁架电塔（rx 与 py 同号，ry 与 px 反号 -> 严格上窄下宽！）
    //   含交叉斜腹杆、收分桁架横担、悬垂陶瓷绝缘子串（导线挂点 ±5.0 / z 16.3、±3.7 / z 20.7 保持契约）、
    //   底座地脚混凝土墩与地脚靴（footings = false 供倒塌电塔使用）、爬梯与警示绞盘锚环带。
    h = 24.0;
    tl = 6.2;
    r0 = 2.05;
    rb = r0 + (h * 0.5) * tan(tl);
    zs = [1.2, 5.2, 9.4, 13.6, 17.6, 21.8, 24.0];
    gk_flatten()
    {
        // 四腿现浇混凝土承台墩 + 防冰斜肩（倒塌电塔关闭 footings，由断墩单独落地）
        if (footings)
            we_m_conc(we_CONC(), s = 2.2)
                for (sx = [-1, 1], sy = [-1, 1])
                {
                    translate([sx * rb, sy * rb, -0.4]) we_slab([1.55, 1.55, 1.25]);
                    translate([sx * rb, sy * rb, 0.85]) we_slab([1.15, 1.15, 0.40]);
                }
        // 镀锌桁架塔身：角钢主腿 + 地脚靴 + 水平圈梁 + 四面交叉 X 斜腹杆 + 桁架双层横担 + 避雷针尖
        we_m_plate([0.19, 0.21, 0.24], s = 2.4, rows = 2, cols = 2, chip = 0.08, frost = 0.14, seed = 131)
        {
            for (sx = [-1, 1], sy = [-1, 1])
            {
                translate([sx * r0, sy * r0, h * 0.5])
                    rotate([sy * tl, sx * -tl, 0]) we_boxc([0.34, 0.34, h]);
                translate([sx * rb, sy * rb, 1.32]) we_boxc([0.72, 0.72, 0.16]);
            }
            // 分段圈梁与四面 X 斜撑（随塔身精确收分）
            for (i = [0 : len(zs) - 2])
            {
                za = zs[i];
                zb = zs[i + 1];
                ra = r0 + (h * 0.5 - za) * tan(tl);
                rb2 = r0 + (h * 0.5 - zb) * tan(tl);
                for (sy = [-1, 1])
                    translate([0, sy * rb2, zb]) we_boxc([rb2 * 2.05, 0.20, 0.20]);
                for (sx = [-1, 1])
                    translate([sx * rb2, 0, zb]) we_boxc([0.20, rb2 * 2.05, 0.20]);
                // 四面交叉斜撑
                for (sy = [-1, 1])
                {
                    we_link([-ra, sy * ra, za], [rb2, sy * rb2, zb], 0.075, 4);
                    we_link([ra, sy * ra, za], [-rb2, sy * rb2, zb], 0.075, 4);
                }
                for (sx = [-1, 1])
                {
                    we_link([sx * ra, -ra, za], [sx * rb2, rb2, zb], 0.075, 4);
                    we_link([sx * ra, ra, za], [sx * rb2, -rb2, zb], 0.075, 4);
                }
            }
            // 下层与上层收分格构横担（主弦 + 顶部斜拉弦 + 内部斜腹杆）
            for (arm = [[17.6, 5.2, 1.45, 1.35], [22.0, 3.9, 1.10, 1.15]])
            {
                az = arm[0];
                hw = arm[1];
                rt = arm[2];
                ah = arm[3];
                for (sy = [-0.36, 0.36])
                {
                    translate([0, sy, az]) we_boxc([hw * 2.04, 0.18, 0.22]);
                    we_link([-hw, sy, az], [-rt, sy, az + ah], 0.12, 4);
                    we_link([hw, sy, az], [rt, sy, az + ah], 0.12, 4);
                    we_link([-hw * 0.55, sy, az], [-rt, sy, az + ah * 0.55], 0.08, 4);
                    we_link([hw * 0.55, sy, az], [rt, sy, az + ah * 0.55], 0.08, 4);
                }
                for (sx = [-hw, -hw * 0.55, hw * 0.55, hw])
                    translate([sx, 0, az]) we_boxc([0.18, 0.84, 0.20]);
            }
            // 塔顶避雷尖塔架
            for (sx = [-1, 1], sy = [-1, 1])
                we_link([sx * 0.75, sy * 0.75, h], [0, 0, h + 2.2], 0.08, 4);
        }
        // 检修攀爬梯（沿北东侧腿内缘）+ 底部黄黑警示绞盘锚固横梁
        we_m_metal([0.38, 0.40, 0.42], r = 0.45)
        {
            for (sx = [-0.22, 0.22])
                we_link([sx, rb - 0.1, 1.2], [sx, 0.85, 22.0], 0.03, 4);
            for (j = [0 : 18])
            {
                z = 1.6 + j * 1.1;
                rz = r0 + (h * 0.5 - z) * tan(tl);
                translate([0, rz - 0.08, z]) we_boxc([0.44, 0.05, 0.04]);
            }
        }
        we_m_hazard(0.7)
        {
            for (sy = [-1, 1])
                translate([0, sy * (r0 + (h * 0.5 - 2.3) * tan(tl)), 2.3]) we_boxc([6.0, 0.30, 0.34]);
            for (sx = [-1, 1])
                translate([sx * (r0 + (h * 0.5 - 2.3) * tan(tl)), 0, 2.3]) we_boxc([0.30, 6.0, 0.34]);
        }
        // 横担两端悬垂陶瓷/玻璃绝缘子串（导线挂点严格维持 ±5.0 / z 16.3，±3.7 / z 20.7）
        gk_material([0.52, 0.68, 0.72], roughness = 0.16, metalness = 0.08)
        {
            for (sx = [-5.0, 5.0], k = [0 : 4])
                translate([sx, 0, 17.22 - k * 0.20]) cylinder(r1 = 0.23, r2 = 0.15, h = 0.10, $fn = 10);
            for (sx = [-3.7, 3.7], k = [0 : 4])
                translate([sx, 0, 21.62 - k * 0.20]) cylinder(r1 = 0.23, r2 = 0.15, h = 0.10, $fn = 10);
        }
        we_m_metal([0.46, 0.48, 0.50], r = 0.36)
        {
            for (sx = [-5.0, 5.0])
            {
                translate([sx, 0, 16.25]) cylinder(r = 0.055, h = 1.25, $fn = 6);
                translate([sx, 0, 16.30]) we_boxc([0.22, 0.36, 0.16]);
            }
            for (sx = [-3.7, 3.7])
            {
                translate([sx, 0, 20.65]) cylinder(r = 0.055, h = 1.25, $fn = 6);
                translate([sx, 0, 20.70]) we_boxc([0.22, 0.36, 0.16]);
            }
        }
        // 塔顶带护笼航空警示暖橙灯
        translate([0, 0, h + 2.1]) we_beacon_lamp(r = 0.36, c = we_LAMP_WARM(), e = 24.0);
    }
}

module we_prop_light_mast(winch = true)
{
    gk_flatten()
    {
        // 倒角混凝土基座 + 地脚钢法兰
        we_m_conc(we_CONC(), s = 2.0)
        {
            translate([0, 0, -0.3]) we_slab([1.55, 1.55, 1.15]);
            translate([0, 0, 0.85]) we_slab([1.22, 1.22, 0.30]);
        }
        we_m_grime([0.16, 0.17, 0.19], s = 1.2)
        {
            translate([0, 0, 1.15]) we_slab([0.84, 0.84, 0.14]);
            for (sx = [-0.30, 0.30], sy = [-0.30, 0.30])
                translate([sx, sy, 1.29]) cylinder(r = 0.045, h = 0.12, $fn = 6);
            // 杆侧电气检修配电箱 + 电缆管
            translate([0, -0.34, 2.65]) gk_round_box([0.46, 0.28, 0.72], r = 0.03, segs = 1);
            translate([0.20, -0.22, 1.15]) cylinder(r = 0.035, h = 1.4, $fn = 5);
        }
        // 收分镀锌灯杆 + 顶部横担与检修平台支架
        we_m_plate([0.30, 0.33, 0.37], s = 2.0, rows = 3, cols = 1, chip = 0.06, frost = 0.12, seed = 137)
        {
            translate([0, 0, 1.25]) cylinder(r1 = 0.27, r2 = 0.15, h = 11.0, $fn = 10);
            translate([0, 0, 12.25]) gk_round_box([2.8, 0.34, 0.30], r = 0.04, segs = 1);
            for (sx = [-1, 1])
                we_link([0, 0, 11.35], [sx * 0.95, 0, 12.18], 0.06, 5);
        }
        // 攀爬脚钉 + 绞盘警示锚环带
        we_m_metal([0.46, 0.48, 0.50], r = 0.4)
        {
            for (z = [3.6 : 0.9 : 11.2])
                translate([0.24, 0, z]) we_boxc([0.24, 0.04, 0.04]);
            // 绞盘 D 形挂环
            translate([0, 0.32, 2.05]) rotate([90, 0, 0]) cylinder(r = 0.12, h = 0.05, center = true, $fn = 8);
        }
        we_m_hazard(0.5)
            translate([0, 0, 2.05]) cylinder(r = 0.285, h = 0.42, center = true, $fn = 10);
        // 顶部双联带遮光罩极地 LED 投光灯（略微下倾照明地面）
        for (sx = [-0.95, 0.95])
            translate([sx, 0, 11.98]) rotate([0, 0, -90]) rotate([0, 24, 0])
                we_flood_lamp(w = 0.62, h = 0.34, depth = 0.24, c = we_LAMP_COLD(), e = 26.0);
    }
}

// 冻裂面沿三道错位的岩层收拢。相同角度的顶点共用径向扰动，保留贯穿岩层的棱线。
function we_rock_points(seed, n) = concat(
    [for (k = [0 : 3 * n - 1])
        let (j = floor(k / n), i = k % n, a = (i + j * 0.09) * 360 / n,
             r = [0.43, 0.54, 0.39][j] * we_rndr(seed + i * 13, 0.8, 1.09),
             z = [-0.44, 0.03, 0.36][j] + we_rndr(seed + k * 31, -0.09, 0.09))
        [r * cos(a) + z * 0.15, r * sin(a), z]],
    [[-0.06, 0, -0.53], [0.09, -0.06, 0.52]]);
function we_rock_faces(n) = concat(
    [for (k = [0 : 2 * n - 1]) let (b = (k + 1) % n == 0 ? k + 1 - n : k + 1)
        [k, k + n, b + n, b]],
    [for (i = [0 : n - 1]) [3 * n, i, (i + 1) % n]],
    [for (i = [0 : n - 1]) [3 * n + 1, 2 * n + (i + 1) % n, 2 * n + i]]);

module we_prop_boulder(seed = 1, winch = true)
{
    // 粗犷覆雪冻岩（多块错落叠加，可做天然绞盘锚点）；量化为 6 种原型供场景实例化复用 Mesh 与物理碰撞体。
    q = abs(round(seed)) % 6 + 1;
    sx = we_rndr(q + 1, 2.8, 4.4);
    sy = we_rndr(q + 2, 2.4, 3.8);
    sz = we_rndr(q + 3, 2.0, 3.2);
    gk_flatten()
    {
        we_m_frost(we_ROCK(), s = 2.4)
        {
            translate([0, 0, sz * 0.42]) rotate([8, -11, we_rnd(q + 4, 180)])
                scale([sx, sy, sz]) polyhedron(we_rock_points(q, 15), we_rock_faces(15));
            translate([sx * 0.32, -sy * 0.22, sz * 0.28]) rotate([-12, 16, 45])
                scale([sx * 0.65, sy * 0.65, sz * 0.65]) polyhedron(we_rock_points(q + 67, 11), we_rock_faces(11));
            for (i = [0 : 3])
                rotate([0, 0, i * 91 + q]) translate([sx * 0.46, 0, 0.12])
                    scale([0.86, 0.62, we_rndr(q + i, 0.48, 1.15)])
                        polyhedron(we_rock_points(q + i, 7), we_rock_faces(7));
        }
        // 岩顶风积雪帽
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, 0, sz * 0.81]) scale([sx * 0.72, sy * 0.68, sz * 0.33]) sphere(r = 0.52, $fn = 16);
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
        // 重型十字钢梁承台 + 四角混凝土压重块（底面 z = 0）
        we_m_conc(we_CONC(), s = 2.6)
        {
            we_slab([5.2, 5.2, 0.9]);
            for (sx = [-1.5, 1.5], sy = [-1.5, 1.5])
                translate([sx, sy, 0.9]) we_slab([1.75, 1.75, 1.45]);
        }
        // 底部十字钢锚座与黄黑防撞警示带
        we_m_grime([0.15, 0.16, 0.17], s = 1.6)
        {
            translate([0, 0, 2.55]) we_boxc([3.2, 3.2, 0.45]);
            for (sx = [-1, 1], sy = [-1, 1])
                we_link([sx * 2.2, sy * 2.2, 2.35], [sx * 1.15, sy * 1.15, 5.6], 0.18, 5);
        }
        we_m_hazard(0.7)
            translate([0, 0, 2.45]) we_frame_rect(w = 4.6, d = 4.6, bar = 0.24, h = 0.42);
        // 桁架主塔身（4 角主弦 + 节段横撑 + 四面交替斜腹杆 + 内部爬梯）
        we_m_plate([0.28, 0.31, 0.35], s = 3.2, rows = 3, cols = 1, chip = 0.08, frost = 0.12, seed = 161)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 1.15, sy * 1.15, h * 0.5 + 1.2]) we_boxc([0.30, 0.30, h]);
            for (z = [5.5 : 4.2 : h - 1])
            {
                translate([0, 0, z]) we_frame_rect(w = 2.46, d = 2.46, bar = 0.16, h = 0.16);
                if (z + 4.2 <= h)
                {
                    for (sy = [-1.15, 1.15])
                        we_link([-1.15, sy, z], [1.15, sy, z + 4.2], 0.08, 4);
                    for (sx = [-1.15, 1.15])
                        we_link([sx, -1.15, z], [sx, 1.15, z + 4.2], 0.08, 4);
                }
            }
            // 顶部回转支承环 + 检修环廊
            translate([0, 0, h - 2.2]) we_frame_rect(w = 3.6, d = 3.6, bar = 0.55, h = 0.16);
            translate([0, 0, h - 0.6]) cylinder(r = 1.45, h = 1.1, $fn = 14);
        }
        // 检修环廊护栏 + 塔内爬梯
        we_m_paint(we_HAZARD())
        {
            translate([0, 0, h - 1.2]) we_frame_rect(w = 3.6, d = 3.6, bar = 0.06, h = 0.06);
            for (sx = [-1.75, 1.75], sy = [-1.75, 1.75])
                translate([sx, sy, h - 1.7]) we_boxc([0.06, 0.06, 1.0]);
        }
        we_m_metal([0.40, 0.42, 0.44], r = 0.45)
        {
            for (sy = [-0.22, 0.22])
                translate([-0.85, sy, h * 0.5 + 1.0]) we_boxc([0.05, 0.05, h - 2.0]);
            for (z = [3.2 : 1.2 : h - 2.5])
                translate([-0.85, 0, z]) we_boxc([0.05, 0.46, 0.04]);
        }
    }
    rotate([0, 0, yaw])
        we_part_crane_top(h = h, jib = jib, anim_swing = swing, anim_period = swing_period, anim_phase = swing_phase,
                          collision = "none");
}

// 塔吊回转上塔：局部原点 = 塔身轴线底部，绕 SCAD Z 回转；吊臂沿 +X（真三弦三角形开放格构吊臂 + 玻璃司机室 + 滑车吊钩）
module we_part_crane_top(h = 46, jib = 34, anim_swing = 0, anim_period = 40, anim_phase = 0, anim_axis = "z",
                         collision = "none")
{
    ang = 14;
    tip_x = jib * cos(ang);
    tip_z = h + 1.2 + jib * sin(ang);
    // 滑车小车在 0.78 跨处
    tr_x = jib * 0.78 * cos(ang);
    tr_z = h + 1.2 + jib * 0.78 * sin(ang) - 0.95;
    hook_z = h * 0.22;
    gk_flatten()
    {
        // A 形塔帽桅杆 + 三弦开放三角形桁架前吊臂 + 桁架后平衡臂 + 滑车小车
        we_m_plate([0.36, 0.39, 0.43], s = 3.2, rows = 2, cols = 2, chip = 0.08, frost = 0.10, seed = 165)
        {
            // 回转底座转台与 A 形塔帽（4 根斜腿汇至塔尖滑轮座）
            translate([0, 0, h + 0.65]) we_boxc([3.4, 2.8, 0.9]);
            for (sx = [-1.1, 1.1], sy = [-1.0, 1.0])
                we_link([sx, sy, h + 1.0], [0, sy * 0.22, h + 8.6], 0.20, 5);
            translate([0, 0, h + 8.6]) we_boxc([1.2, 1.1, 0.75]);
            // 前吊臂：上单弦 + 下双弦组成三角形开放格构，配节间腹杆
            we_link([0.5, 0, h + 2.8], [tip_x, 0, tip_z + 1.4], 0.20, 5);
            for (sy = [-0.95, 0.95])
                we_link([0.5, sy, h + 0.9], [tip_x, sy, tip_z - 0.4], 0.18, 5);
            for (k = [0 : 9])
            {
                s0 = k / 10;
                s1 = (k + 1) / 10;
                x0 = 0.5 + (tip_x - 0.5) * s0;
                z0 = h + 0.9 + (tip_z - 0.4 - (h + 0.9)) * s0;
                x1 = 0.5 + (tip_x - 0.5) * s1;
                z1 = h + 0.9 + (tip_z - 0.4 - (h + 0.9)) * s1;
                xm = (x0 + x1) * 0.5;
                zm = (z0 + z1) * 0.5 + 1.85;
                we_link([x0, -0.95, z0], [x0, 0.95, z0], 0.11, 4);
                for (sy = [-0.95, 0.95])
                {
                    we_link([x0, sy, z0], [xm, 0, zm], 0.10, 4);
                    we_link([x1, sy, z1], [xm, 0, zm], 0.10, 4);
                }
            }
            // 后平衡臂双桁架 + 走台板 + 卷扬机房罩
            for (sy = [-0.95, 0.95])
            {
                translate([-9.5, sy, h + 0.7]) we_boxc([18.5, 0.24, 0.30]);
                translate([-9.5, sy, h + 1.8]) we_boxc([18.5, 0.18, 0.18]);
                for (x = [-18 : 3.0 : -1])
                    translate([x, sy, h + 1.25]) we_boxc([0.16, 0.16, 1.1]);
            }
            translate([-9.5, 0, h + 0.58]) we_boxc([18.2, 2.0, 0.16]);
            translate([-8.2, 0, h + 1.65]) gk_round_box([3.8, 1.85, 1.55], r = 0.08, segs = 1);
        }
        // 分块现浇混凝土配重块（5 块并列插在钢框架内）
        we_m_conc(we_CONC(), s = 2.2)
            for (i = [0 : 4])
                translate([-14.5 - i * 0.95, 0, h + 0.1]) we_boxc([0.78, 3.2, 2.9]);
        // 斜拉钢索（前双拉杆 + 后双拉杆）与双股垂吊起升钢丝绳
        we_m_grime([0.15, 0.16, 0.17], s = 1.2)
        {
            for (sy = [-0.45, 0.45])
            {
                we_link([0, sy, h + 8.6], [tip_x * 0.55, sy * 0.8, h + 2.8 + (tip_z - h - 1.4) * 0.55], 0.09, 5);
                we_link([0, sy, h + 8.6], [tip_x * 0.92, sy * 0.5, h + 2.8 + (tip_z - h - 1.4) * 0.92], 0.09, 5);
                we_link([0, sy, h + 8.6], [-17.5, sy * 1.4, h + 1.8], 0.11, 5);
            }
            // 双股垂吊钢丝绳 + 滑车小车体
            for (sy = [-0.26, 0.26])
                we_link([tr_x, sy, tr_z], [tr_x, sy, hook_z + 0.65], 0.06, 4);
            translate([tr_x, 0, tr_z]) we_boxc([1.85, 2.25, 0.65]);
            // 吊钩滑轮与弯钩
            translate([tr_x, 0, hook_z - 0.55]) cylinder(r = 0.16, h = 0.55, center = true, $fn = 8);
            translate([tr_x + 0.26, 0, hook_z - 0.90]) rotate([0, 40, 0]) we_boxc([0.75, 0.22, 0.22]);
        }
        // 警示黄斜纹吊钩滑车壳 + 圆角装甲司机操纵室（带框玻璃窗 + 暖光室内 + 空调外机）
        we_m_hazard(0.5)
            translate([tr_x, 0, hook_z + 0.25]) gk_round_box([0.95, 0.72, 1.15], r = 0.06, segs = 1);
        translate([2.0, 1.85, h - 0.65])
        {
            we_m_plate(we_HAZARD(), s = 1.8, rows = 2, cols = 2, chip = 0.08, frost = 0.04, seed = 167)
                gk_round_box([2.85, 1.85, 2.55], r = 0.08, segs = 2);
            we_m_metal([0.12, 0.13, 0.14], r = 0.45)
            {
                translate([1.44, 0, 0.20]) rotate([0, 0, 90]) we_win_frame(w = 1.56, h = 1.32, depth = 0.12, bar = 0.10);
                translate([0.25, 0.94, 0.20]) we_win_frame(w = 1.95, h = 1.22, depth = 0.12, bar = 0.10);
                translate([-0.85, 0, 1.44]) we_boxc([0.95, 1.15, 0.34]);
            }
            we_m_emit(we_LAMP_WARM(), e = 7.0)
                translate([1.38, 0, 0.20]) we_boxc([0.04, 1.36, 1.12]);
            we_m_glass()
            {
                translate([1.44, 0, 0.20]) we_boxc([0.03, 1.38, 1.14]);
                translate([0.25, 0.94, 0.20]) we_boxc([1.75, 0.03, 1.04]);
            }
        }
        // 顶部与臂尖带护笼航空红灯 + 吊臂下方两盏带罩作业探照灯
        translate([0, 0, h + 9.0]) we_beacon_lamp(r = 0.46, c = we_LAMP_RED(), e = 26.0);
        translate([tip_x * 0.96, 0, tip_z + 1.5]) we_beacon_lamp(r = 0.40, c = we_LAMP_RED(), e = 24.0);
        for (f = [0.22, 0.56])
            translate([tip_x * f, 0, h + 0.5 + (tip_z - h - 1.3) * f]) rotate([0, 72, 0])
                we_flood_lamp(w = 1.15, h = 0.42, depth = 0.26, c = we_LAMP_COLD(), e = 24.0);
    }
}

// Beat 3 (t=9-18s): 超巨型斗轮挖掘机（Bucket-Wheel Excavator，视频核心巨物！）
//   scale_k    : 整机缩放（矿坑主机 1.6 ≈ 履带高 10 m、拱门净空 15 m、斗轮直径 40 m）
//   boom_pitch : 斗轮长臂仰角（度），斗轮毂始终落在长臂 90% 处
//   slew       : 上部回转体（长臂 + 配重 + 主塔）相对履带底盘的回转角；履带隧道始终沿局部 +X，
//                镜头可贴地沿 +X 从两排履带之间穿过（严格保留 |y| < 9.5、z < 9.2 净空！）。
//   wheel_spin : 斗轮转速（度/秒）；三层节点：履带底盘（本节点）→ 回转体 → 斗轮。
module we_mega_bwe(scale_k = 1.0, boom_pitch = 26, slew = 0, wheel_spin = -10, slew_swing = 0, slew_period = 48,
                   collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            // 1. 双排超巨型门式履带底盘（严格保持中央 18 m 宽 × 9.2 m 高拱门通道净空）
            for (sy = [-12.5, 12.5])
            {
                // 履带主箱梁（锻钢与油污铁件，带斜切装甲裙边与张紧油缸）
                we_m_plate([0.14, 0.15, 0.17], s = 3.2, rows = 2, cols = 4, chip = 0.14, frost = 0.02, seed = sy > 0 ? 167 : 169)
                {
                    translate([0, sy, 3.3]) gk_round_box([31.6, 5.2, 6.2], r = 0.35, segs = 1);
                    for (sx = [-15.5, 15.5])
                        translate([sx, sy, 3.3]) rotate([90, 0, 0]) cylinder(r = 3.25, h = 5.4, center = true, $fn = 16);
                    // 履带板抓地刺齿（上下双排 + 前后半圆包裹）
                    for (tx = [-13.8 : 2.3 : 13.8])
                    {
                        translate([tx, sy, 0.16]) we_boxc([1.05, 5.8, 0.34]);
                        translate([tx, sy, 6.56]) we_boxc([1.05, 5.8, 0.34]);
                    }
                    for (sx = [-1, 1], a = [-60 : 30 : 60])
                        translate([sx * 15.5, sy, 3.3]) rotate([0, sx * a, 0]) translate([sx * 3.32, 0, 0])
                            we_boxc([0.36, 5.8, 1.05]);
                }
                // 履带侧装甲护裙 + 支腿承力箱柱 + 斜撑翼板（装甲板 PBR）
                we_m_plate(we_STEELD(), s = 4.5, rows = 2, cols = 4, chip = 0.08, frost = 0.02, seed = sy > 0 ? 171 : 173)
                {
                    translate([0, sy + (sy > 0 ? 2.65 : -2.65), 4.6]) we_boxc([28.0, 0.45, 2.2]);
                    for (tx = [-8.2, 8.2])
                    {
                        translate([tx, sy, 8.3]) gk_round_box([4.2, 4.4, 4.8], r = 0.18, segs = 1);
                        // 支腿前后斜加劲肋
                        for (dx = [-2.5, 2.5])
                            translate([tx + dx, sy, 7.6]) rotate([0, dx > 0 ? -24 : 24, 0]) we_boxc([0.9, 3.6, 3.2]);
                    }
                }
                // 履带内侧 / 外侧巨型负重轮（多台阶钢轮 + 警示黄毂盖 + 螺母圈，镜头穿越拱门时的视觉焦点！）
                in_y = sy > 0 ? 9.75 : -9.75;
                in_dir = sy > 0 ? -1 : 1;
                we_m_plate([0.28, 0.30, 0.33], s = 2.6, rows = 2, cols = 2, chip = 0.12, frost = 0.02, seed = 175)
                    for (tx = [-11.0 : 4.4 : 11.0])
                    {
                        translate([tx, in_y, 2.95]) rotate([90, 0, 0]) cylinder(r = 2.05, h = 0.85, center = true, $fn = 16);
                        translate([tx, in_y + in_dir * 0.44, 2.95]) rotate([90, 0, 0]) cylinder(r = 1.45, h = 0.24, center = true, $fn = 14);
                    }
                we_m_paint(we_HAZARD())
                    for (tx = [-11.0 : 4.4 : 11.0])
                        translate([tx, in_y + in_dir * 0.58, 2.95]) rotate([90, 0, 0]) cylinder(r = 0.72, h = 0.22, center = true, $fn = 12);
                we_m_chrome([0.62, 0.64, 0.66])
                    for (tx = [-11.0 : 4.4 : 11.0], k = [0 : 5])
                        translate([tx + cos(k * 60) * 1.05, in_y + in_dir * 0.58, 2.95 + sin(k * 60) * 1.05])
                            rotate([90, 0, 0]) cylinder(r = 0.12, h = 0.14, center = true, $fn = 6);
                // 履带前后主动链轮黄色端盖
                we_m_paint(we_HAZARD())
                    for (sx = [-15.5, 15.5])
                        translate([sx, in_y + in_dir * 0.1, 3.3]) rotate([90, 0, 0]) cylinder(r = 1.15, h = 0.3, center = true, $fn = 12);
            }

            // 2. 门式承重横桥（底面 z = 9.4 m，严守拱门净空；加装甲板缝、上下翼缘、侧检修廊、警示斜纹边）
            we_m_plate([0.19, 0.21, 0.24], s = 4.8, rows = 2, cols = 4, chip = 0.08, frost = 0.02, seed = 177)
            {
                translate([0, 0, 11.4]) gk_round_box([20.2, 31.2, 4.0], r = 0.22, segs = 1);
                // 横桥前后立面竖向加劲肋与上下翼缘凸条
                for (sx = [-10.25, 10.25])
                {
                    for (sz = [9.75, 13.05])
                        translate([sx, 0, sz]) we_boxc([0.45, 31.4, 0.52]);
                    for (ty = [-13.5 : 4.5 : 13.5])
                        translate([sx, ty, 11.4]) we_boxc([0.45, 0.55, 3.5]);
                }
                // 横桥顶面两侧液压站与电气房
                for (sy = [-11.8, 11.8])
                    translate([0, sy, 14.3]) gk_round_box([8.4, 4.6, 1.9], r = 0.12, segs = 1);
            }
            // 横桥底面机械检修舱口圈 + 纵横加强槽钢（仅突出 0.18 m，保证 z >= 9.22 m 净空）
            we_m_grime([0.11, 0.12, 0.13], s = 2.0)
            {
                for (hx = [-6.0, 0.0, 6.0], hy = [-6.5, 0.0, 6.5])
                    translate([hx, hy, 9.35]) cylinder(r = 1.55, h = 0.14, center = true, $fn = 12);
                for (tx = [-9.2, -3.2, 3.2, 9.2])
                    translate([tx, 0, 9.34]) we_boxc([0.45, 18.0, 0.16]);
            }
            // 横桥拱门前沿黄黑警示限高斜纹带 + 桥面安全黄栏杆
            we_m_hazard(1.4)
                for (sx = [-10.35, 10.35])
                    translate([sx, 0, 9.68]) we_boxc([0.16, 18.4, 0.55]);
            we_m_paint(we_HAZARD())
                for (sx = [-10.55, 10.55])
                {
                    translate([sx, 0, 14.35]) we_boxc([0.10, 30.8, 0.10]);
                    for (ty = [-15 : 3.0 : 15])
                        translate([sx, ty, 13.9]) we_boxc([0.10, 0.10, 1.0]);
                }
            // 拱门四角带框暖橙防雾作业照明灯（贴在门梁角部、带金属遮光罩）
            for (sx = [-10.2, 10.2], sy = [-8.6, 8.6])
                translate([sx, sy, 9.65]) rotate([0, 0, sx > 0 ? 0 : 180])
                    we_flood_lamp(w = 1.4, h = 0.55, depth = 0.35, c = we_LAMP_WARM(), e = 18.0);
        }
    }
    scale([scale_k, scale_k, scale_k]) rotate([0, 0, slew])
        we_part_bwe_upper(boom_pitch = boom_pitch, wheel_spin = wheel_spin, anim_swing = slew_swing,
                          anim_period = slew_period, collision = "none");
}

// 斗轮机上部回转体（局部原点 = 回转中心，未缩放整机坐标）：带齿圈回转支承、X 撑主塔、机房与玻璃操控室、
//   68 m 格构斗轮长臂（含走道、托辊、防雪罩与带框灯具）、钢笼配重块；斗轮另成子节点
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
        // 1. 回转大齿圈 + 中心回转承台 + 62 m X 撑主塔 + 顶部拉索天轮滑轮架
        we_m_plate([0.15, 0.16, 0.18], s = 3.8, rows = 2, cols = 4, chip = 0.14, frost = 0.09, seed = 179)
        {
            translate([0, 0, 13.4]) cylinder(r = 8.4, h = 5.0, $fn = 18);
            // 回转外齿圈（24 块齿筋）
            for (k = [0 : 23])
                rotate([0, 0, k * 15]) translate([8.55, 0, 14.3]) we_boxc([0.45, 0.55, 1.3]);
        }
        we_m_plate([0.19, 0.21, 0.25], s = 5.0, rows = 3, cols = 2, chip = 0.08, frost = 0.14, seed = 181)
        {
            translate([0, 0, 18.2]) cylinder(r = 9.0, h = 0.85, $fn = 18);
            // 主塔四立柱 + 横框 + 四面交叉 X 撑
            for (sx = [-3.8, 3.8], sy = [-3.8, 3.8])
                translate([sx, sy, 41.2]) we_boxc([1.32, 1.32, 46.5]);
            for (tz = [22, 32, 42, 52, 62])
            {
                translate([0, 0, tz]) we_frame_rect(w = 8.8, d = 8.8, bar = 0.85, h = 0.85);
                if (tz < 62)
                {
                    for (sy = [-3.8, 3.8])
                    {
                        we_link([-3.8, sy, tz], [3.8, sy, tz + 10], 0.34, 4);
                        we_link([3.8, sy, tz], [-3.8, sy, tz + 10], 0.34, 4);
                    }
                    for (sx = [-3.8, 3.8])
                    {
                        we_link([sx, -3.8, tz], [sx, 3.8, tz + 10], 0.34, 4);
                        we_link([sx, 3.8, tz], [sx, -3.8, tz + 10], 0.34, 4);
                    }
                }
            }
            // 主塔顶天轮滑轮梁架
            translate([0, 0, 64.2]) gk_round_box([5.6, 9.6, 2.2], r = 0.18, segs = 1);
            // 回转平台主动力机房 + 侧面冷却风机箱
            translate([-7.5, 0, 21.8]) gk_round_box([11.2, 12.2, 6.2], r = 0.22, segs = 2);
            translate([-7.5, 0, 25.4]) gk_round_box([7.8, 8.6, 1.4], r = 0.14, segs = 1);
        }
        // 机房侧散热百叶 + 双排烟筒 + 前置悬挑玻璃操控室（带暖光室内）
        we_m_heat(2.0, seed = 183)
            for (sy = [-3.6, 3.6])
                translate([-10.5, sy, 25.2]) cylinder(r = 0.55, h = 4.6, $fn = 10);
        we_m_plate(we_HAZARD(), s = 2.4, rows = 2, cols = 2, chip = 0.08, frost = 0.04, seed = 185)
            translate([4.6, 5.4, 21.2]) gk_round_box([4.8, 3.6, 3.6], r = 0.12, segs = 2);
        we_m_metal([0.12, 0.13, 0.14], r = 0.45)
        {
            translate([7.05, 5.4, 21.5]) rotate([0, 0, 90]) we_win_frame(w = 3.0, h = 1.85, depth = 0.18, bar = 0.16);
            for (sy = [-6.15, 6.15], k = [0 : 4])
                translate([-7.5, sy, 20.0 + k * 0.72]) rotate([sy > 0 ? 25 : -25, 0, 0]) we_boxc([7.5, 0.08, 0.34]);
        }
        we_m_emit(we_LAMP_WARM(), e = 8.0)
            translate([6.98, 5.4, 21.5]) we_boxc([0.08, 2.68, 1.54]);
        we_m_glass()
            translate([7.06, 5.4, 21.5]) we_boxc([0.04, 2.70, 1.56]);

        // 2. 68 m 桁架斗轮长臂（沿 +X，仰角 boom_pitch）
        we_m_plate([0.25, 0.29, 0.34], s = 5.5, rows = 2, cols = 4, chip = 0.07, frost = 0.14, seed = 187)
        {
            translate(bc) rotate([0, -p, 0])
            {
                for (sy = [-3.4, 3.4], sz = [-2.8, 2.8])
                    translate([0, sy, sz]) we_boxc([bl, 0.92, 0.92]);
                for (bx = [-30 : 6.0 : 30])
                {
                    translate([bx, 0, -2.8]) we_boxc([0.70, 7.2, 0.70]);
                    translate([bx, 0,  2.8]) we_boxc([0.70, 7.2, 0.70]);
                    for (sy = [-3.4, 3.4])
                    {
                        translate([bx, sy, 0]) we_boxc([0.70, 0.70, 5.8]);
                        translate([bx + 3.0, sy, 0]) rotate([0, 42, 0]) we_boxc([0.42, 0.42, 7.4]);
                    }
                }
                // 输送带槽架底板 + 两侧维修走道板
                translate([0, 0, -1.55]) we_boxc([bl - 2.0, 3.6, 0.62]);
                for (sy = [-2.55, 2.55])
                    translate([0, sy, -1.25]) we_boxc([bl - 3.0, 1.15, 0.18]);
            }
            // 后部双弦配重桁架臂（沿 -X）
            for (sy = [-2.6, 2.6], sz = [-1.8, 1.8])
                we_link([-3.5, sy, 23.0 + sz], [-44.5, sy, 23.5 + sz], 0.58, 6);
            for (k = [0 : 6])
            {
                bx = -6 - k * 6.0;
                translate([bx, 0, 23.2]) we_frame_rect(w = 0.55, d = 5.6, bar = 0.55, h = 4.0);
                for (sy = [-2.6, 2.6])
                    we_link([bx, sy, 21.4], [bx - 6.0, sy, 25.0], 0.28, 4);
            }
        }
        // 拉索滑轮 + 双排主承重斜拉钢索（前臂两档 + 后配重两档）
        we_m_grime([0.16, 0.17, 0.19], s = 1.6)
        {
            for (sy = [-2.8, 2.8])
            {
                translate([0, sy, 64.6]) rotate([90, 0, 0]) cylinder(r = 1.45, h = 0.65, center = true, $fn = 14);
                we_link([0, sy, 64.6], wc + [0, sy, 4.0], 0.34, 6);
                we_link([0, sy, 64.6], pv + dir * (bl * 0.52) + [0, sy, 3.2], 0.26, 6);
                we_link([0, sy, 64.6], [-44.0, sy, 26.5], 0.34, 6);
                we_link([0, sy, 64.6], [-26.0, sy, 25.5], 0.24, 6);
            }
        }
        // 钢笼分块混凝土巨型配重箱 + 尾部警示条
        we_m_conc(we_CONC(), s = 3.2)
            for (dx = [-3.2, 0, 3.2])
                translate([-45.0 + dx, 0, 21.5]) we_boxc([2.7, 9.4, 8.6]);
        we_m_hazard(1.2)
            translate([-50.1, 0, 21.5]) we_boxc([0.22, 9.6, 1.4]);
        // 长臂上的矿石输送带（带托辊架 + 深黑矿料带）
        we_m_grime([0.10, 0.11, 0.13], s = 2.0)
            translate(bc + [0, 0, 0.55]) rotate([0, -p, 0]) we_boxc([bl - 6.0, 2.6, 0.52]);
        // 巨兽作业带护笼警示红灯 + 长臂带罩暖橙工地照明灯
        translate([0, 0, 65.4]) we_beacon_lamp(r = 0.72, c = we_LAMP_RED(), e = 24.0);
        translate(wc + [0, 0, 14.0]) we_beacon_lamp(r = 0.62, c = we_LAMP_RED(), e = 24.0);
        translate([-45.0, 0, 26.2]) we_beacon_lamp(r = 0.58, c = we_LAMP_RED(), e = 24.0);
        for (s = [0.14 : 0.14 : 0.86])
            translate(pv + dir * (bl * s) + [0, 0, 3.35]) rotate([0, 75, 0])
                we_flood_lamp(w = 4.6, h = 0.50, depth = 0.38, c = we_LAMP_WARM(), e = 16.0);
    }
    translate(wc) we_part_bwe_wheel(anim_spin = wheel_spin, collision = "none");
}

// 16 斗旋转斗轮（直径 25 m，未缩放）：局部原点 = 轮毂，轮轴沿 SCAD Y
module we_part_bwe_wheel(anim_spin = -10, anim_axis = "y", collision = "none")
{
    gk_flatten()
    {
        // 主轮辋双环板 + 箱形辐条 + 轮毂大轴与螺栓法兰
        we_m_plate([0.24, 0.27, 0.31], s = 4.2, rows = 2, cols = 3, chip = 0.10, frost = 0.10, seed = 189)
        {
            difference()
            {
                rotate([90, 0, 0]) cylinder(r = 12.6, h = 3.0, center = true, $fn = 24);
                rotate([90, 0, 0]) cylinder(r = 8.6, h = 3.8, center = true, $fn = 24);
            }
            for (sy = [-1.58, 1.58])
                translate([0, sy, 0]) rotate([90, 0, 0]) difference()
                {
                    cylinder(r = 12.9, h = 0.24, center = true, $fn = 24);
                    cylinder(r = 11.7, h = 0.5, center = true, $fn = 24);
                }
            rotate([90, 0, 0]) cylinder(r = 2.9, h = 5.6, center = true, $fn = 16);
            for (k = [0 : 7])
                rotate([0, k * 22.5, 0])
                {
                    we_boxc([23.0, 1.15, 1.15]);
                    // 辐条侧翼加劲筋
                    for (sy = [-0.66, 0.66])
                        translate([0, sy, 0]) we_boxc([17.5, 0.18, 1.45]);
                }
        }
        we_m_paint(we_HAZARD())
            for (sy = [-2.9, 2.9])
                translate([0, sy, 0]) rotate([90, 0, 0]) cylinder(r = 1.65, h = 0.28, center = true, $fn = 14);
        // 16 只铲斗本体（油污磨亮黑钢）+ 警示黄耐磨唇板 + 4 颗锻钢斗齿
        we_m_grime([0.14, 0.15, 0.17], s = 2.4)
        {
            for (k = [0 : 15])
                rotate([0, k * (360 / 16), 0])
                    translate([13.4, 0, 0]) rotate([0, 24, 0])
                    {
                        gk_round_box([2.85, 3.65, 2.05], r = 0.14, segs = 1);
                        for (sy = [-1.72, 1.72])
                            translate([0.55, sy, 0.2]) we_boxc([2.2, 0.22, 1.65]);
                    }
        }
        we_m_plate(we_HAZARD(), s = 1.6, rows = 1, cols = 2, chip = 0.22, frost = 0.03, seed = 191)
            for (k = [0 : 15])
                rotate([0, k * (360 / 16), 0])
                    translate([14.55, 0, 0.45]) rotate([0, 24, 0]) we_boxc([0.85, 3.70, 0.62]);
        we_m_metal([0.56, 0.58, 0.60], r = 0.34)
            for (k = [0 : 15], ty = [-1.25, -0.42, 0.42, 1.25])
                rotate([0, k * (360 / 16), 0]) translate([15.1, ty, 0.92]) rotate([0, 24, 0]) we_boxc([1.05, 0.30, 0.34]);
        // 卸料溜槽圈（轮内侧环形挡板 + 加强肋）
        we_m_grime([0.16, 0.17, 0.19], s = 3.0)
            translate([0, 1.9, 0]) rotate([90, 0, 0]) difference()
            {
                cylinder(r = 9.0, h = 0.65, center = true, $fn = 24);
                cylinder(r = 7.5, h = 1.1, center = true, $fn = 24);
            }
    }
}

// Beat 4 (t=18-23s): 巨型矿石斜坡传送带通道（带醒目双排红/蓝导引灯带，沿 +Y 上坡直通行星发动机）
//   严格维持外形宽度 |x| <= 9.2 以保证长镜头 16-18.6 s 在双带间爬升的净空！
module we_bldg_conveyor(length = 240, slope = 12, pier = 14, winch = true, flow = 3.0, pier_pitch = 32)
{
    gk_flatten()
    {
        rotate([slope, 0, 0])
        {
            // 现浇预制混凝土双轨槽道 + 两侧抗风护栏墙 + 墙外竖向结构扶肋
            we_m_conc(we_CONC(), s = 6.5)
            {
                translate([0, length * 0.5, 5.4]) we_boxc([16.8, length, 2.4]);
                for (sx = [-8.2, 8.2])
                {
                    translate([sx, length * 0.5, 9.0]) we_boxc([1.55, length, 5.0]);
                    for (ly = [10 : 20 : length - 6])
                        translate([sx + (sx > 0 ? 0.85 : -0.85), ly, 8.2]) we_boxc([0.45, 1.1, 6.2]);
                }
            }
            // 顶部带斜加劲角撑的周期性龙门桁架框 + 中央检修走道脊 + 两侧外缘维修护栏
            we_m_plate(we_STEELD(), s = 4.5, rows = 2, cols = 3, chip = 0.08, frost = 0.02, seed = 195)
            {
                for (ly = [10 : 20 : length - 6])
                {
                    translate([0, ly, 12.2]) we_boxc([17.6, 1.2, 1.05]);
                    for (sx = [-8.2, 8.2])
                    {
                        translate([sx, ly, 11.4]) we_boxc([1.75, 1.2, 2.2]);
                        translate([sx * 0.82, ly, 11.45]) rotate([0, sx > 0 ? -42 : 42, 0]) we_boxc([0.45, 0.8, 2.3]);
                    }
                }
                // 中央分隔检修走台脊 + 横向托辊支承架
                translate([0, length * 0.5, 7.95]) we_boxc([1.45, length - 1.0, 0.95]);
                for (ly = [6 : 10 : length - 6])
                    translate([0, ly, 6.85]) we_boxc([14.0, 0.35, 0.35]);
            }
            // 廊道内部满载深黑矿石双股传输带
            we_m_grime([0.09, 0.10, 0.12], s = 4.5)
                translate([0, length * 0.5, 7.25]) we_boxc([13.2, length - 1.0, 1.1]);
            // 槽道内双排带金属护框红光导引灯带（保留标志性红光轨剪影，避免漂浮发光块）
            we_m_metal([0.12, 0.13, 0.14], r = 0.45)
                for (ly = [8 : 14 : length - 6], sx = [-3.8, 3.8])
                    translate([sx, ly, 7.92]) we_boxc([0.82, 6.85, 0.28]);
            we_m_emit(we_LAMP_RED(), e = 24.0)
                for (ly = [8 : 14 : length - 6], sx = [-3.8, 3.8])
                    translate([sx, ly, 8.08]) we_boxc([0.52, 6.45, 0.24]);
            // 两侧护栏外缘带装甲灯槽冷蓝工控示廓灯
            we_m_metal([0.14, 0.15, 0.17], r = 0.48)
                for (ly = [12 : 18 : length - 6], sx = [-8.85, 8.85])
                    translate([sx, ly, 11.6]) we_boxc([0.38, 4.15, 0.64]);
            we_m_emit(we_FLINT_GLW(), e = 16.0)
                for (ly = [12 : 18 : length - 6], sx = [-8.92, 8.92])
                    translate([sx, ly, 11.6]) we_boxc([0.32, 3.75, 0.38]);
            // 护栏顶部边缘积雪带
            we_m_snow(we_SNOW(), s = 4.0)
                for (sx = [-8.2, 8.2])
                    translate([sx, length * 0.5, 11.58]) we_boxc([1.35, length - 2, 0.22]);
        }
        // 下方重型门式混凝土桥墩 + 横系梁 + 底部承台（深入地下防悬空）
        we_m_conc(we_CONCD(), s = 5.5)
        {
            for (ly = [16 : pier_pitch : length - 10])
            {
                pz = ly * tan(slope) + 5.2;
                for (sx = [-6.2, 6.2])
                    translate([sx, ly, (pz - pier) * 0.5]) we_boxc([2.6, 2.6, pz + pier]);
                // 桥墩顶盖梁（托住槽道底面）
                translate([0, ly, pz - 1.2]) we_boxc([15.2, 2.4, 1.5]);
                // 中间抗震横系梁（高墩时增加层次）
                if (pz > 14)
                    translate([0, ly, pz - 10.0]) we_boxc([12.4, 1.4, 1.2]);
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
//   车身拆成 we_hl_* 几块（与运载车的 we_cn_* 同一套材质：装甲板、油污铁件、带框玻璃与灯、花纹胎），
//   都在本 module 的 gk_flatten 里合并成一个节点。
module we_veh_ore_hauler(seed = 1, loaded = true, anim_route = [], anim_speed = 6.0, anim_phase = 0, anim_base = 9.0,
                         anim_ground = "")
{
    q = abs(round(seed)) % 4 + 1;
    rolling = len(anim_route) >= 6;
    if (rolling)
        for (ax = [5.6, 2.9, -2.4, -4.4, -6.4])
            translate([ax, 0, 0.98]) we_part_hauler_axle(collision = "none");
    gk_flatten()
    {
        we_hl_frame();
        we_hl_bed();
        we_hl_cab(we_rnd(q, 2) == 0 ? we_ARMOR() : [0.24, 0.26, 0.29]);
        we_hl_lights();
        if (loaded)
            we_hl_load(q);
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

// 矿区交通信号灯（三灯头带深遮光罩 + 混凝土墩 + 控制箱，go = true 亮绿灯，否则亮红灯）
module we_prop_signal(go = true, winch = true)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 1.8)
        {
            translate([0, 0, -0.25]) we_slab([1.15, 1.15, 0.85]);
            translate([0, 0, 0.60]) we_slab([0.82, 0.82, 0.22]);
        }
        we_m_plate([0.18, 0.20, 0.23], s = 1.6, rows = 2, cols = 1, chip = 0.08, frost = 0.12, seed = 141)
        {
            translate([0, 0, 0.82]) cylinder(r1 = 0.18, r2 = 0.13, h = 6.5, $fn = 8);
            // 底部信号控制器箱 + 门铰链
            translate([0, 0.30, 1.85]) gk_round_box([0.52, 0.34, 0.82], r = 0.03, segs = 1);
            // 顶部圆角信号灯箱体与顶盖雪帽托板
            translate([0, 0, 7.65]) gk_round_box([0.78, 0.62, 2.32], r = 0.05, segs = 1);
        }
        we_m_hazard(0.5)
            translate([0, 0, 1.55]) cylinder(r = 0.20, h = 0.52, $fn = 8);
        // 三只深遮光防雪帽（上半筒突出遮雪）与背板边框
        we_m_metal([0.11, 0.115, 0.12], r = 0.5)
        {
            translate([0, -0.28, 7.65]) we_boxc([0.96, 0.06, 2.46]);
            for (lz = [6.95, 7.65, 8.35])
            {
                translate([0, -0.44, lz + 0.18]) we_boxc([0.54, 0.36, 0.05]);
                for (sx = [-0.26, 0.26])
                    translate([sx, -0.38, lz + 0.05]) we_boxc([0.04, 0.26, 0.28]);
            }
        }
        we_m_snow(we_SNOW(), s = 1.0)
            translate([0, 0, 8.85]) scale([0.42, 0.34, 0.08]) sphere(r = 1, $fn = 8);
        // 亮灯与熄灯光学镜片（带金属框座）
        we_m_emit(go ? [0.28, 1.0, 0.45] : we_LAMP_RED(), e = 34.0)
            translate([0, -0.33, go ? 6.95 : 8.35]) rotate([90, 0, 0]) cylinder(r = 0.22, h = 0.08, center = true, $fn = 12);
        we_m_glass()
        {
            translate([0, -0.33, go ? 8.35 : 6.95]) rotate([90, 0, 0]) cylinder(r = 0.22, h = 0.08, center = true, $fn = 12);
            translate([0, -0.33, 7.65]) rotate([90, 0, 0]) cylinder(r = 0.22, h = 0.08, center = true, $fn = 12);
        }
    }
}

// 斜拉索堆取料机：钢轨枕木 + 四台车轮走行部 + 门式装甲转台 + 玻璃操控室 + A 形格构桅塔 + 桁架长臂（带皮带托辊、
//   臂端卸料斗罩、检修走道、带框工作灯）+ 粗白斜拉管索 + 分块混凝土配重
//   （参考帧 t≈5-8 s 镜头上升时前景交叉划过的大斜杆就是这些斜拉索与长臂）
module we_prop_stacker(boom = 46, pitch = 18, h = 11, winch = true)
{
    tip = [boom * cos(pitch), 0, h + boom * sin(pitch)];
    mid = [boom * 0.55 * cos(pitch), 0, h + boom * 0.55 * sin(pitch)];
    gk_flatten()
    {
        // 钢轨枕木与双工字行走轨 + 轨端防撞车挡
        we_m_conc(we_CONCD(), s = 2.4)
            for (x = [-14.0 : 2.8 : 14.0])
                translate([x, 0, 0.10]) we_boxc([0.48, 9.6, 0.20]);
        we_m_grime([0.16, 0.17, 0.19], s = 2.2)
        {
            for (sy = [-4.2, 4.2])
            {
                translate([0, sy, 0.36]) we_boxc([30.0, 0.42, 0.34]);
                for (sx = [-14.6, 14.6])
                    translate([sx, sy, 0.65]) we_boxc([0.55, 0.72, 0.58]);
            }
            // 四台车走行转向架（带钢轮与平衡梁）
            for (sx = [-3.5, 3.5], sy = [-4.2, 4.2])
            {
                translate([sx, sy, 1.35]) gk_round_box([3.4, 1.45, 1.15], r = 0.08, segs = 1);
                for (wx = [-1.05, 1.05])
                    translate([sx + wx, sy, 0.72]) rotate([90, 0, 0]) cylinder(r = 0.48, h = 0.65, center = true, $fn = 12);
                translate([sx, sy, 2.45]) we_boxc([2.2, 1.35, 1.25]);
            }
            // 回转大齿圈
            translate([0, 0, 5.55]) cylinder(r = 4.25, h = 1.65, $fn = 16);
            for (k = [0 : 15])
                rotate([0, 0, k * 22.5]) translate([4.35, 0, 6.2]) we_boxc([0.28, 0.32, 0.7]);
        }
        we_m_hazard(0.6)
            for (sx = [-5.25, 5.25], sy = [-4.2, 4.2])
                translate([sx, sy, 1.15]) we_boxc([0.14, 1.45, 0.48]);
        // 门式装甲承台 + 回转机房 + A 形格构桅塔
        we_m_plate([0.19, 0.21, 0.25], s = 3.6, rows = 2, cols = 3, chip = 0.08, frost = 0.02, seed = 201)
        {
            translate([0, 0, 4.25]) gk_round_box([9.4, 10.2, 2.65], r = 0.16, segs = 1);
            translate([0, 0, 7.25]) cylinder(r = 4.55, h = 0.55, $fn = 16);
            translate([-2.4, 0, 9.2]) gk_round_box([6.6, 5.4, 3.2], r = 0.14, segs = 1);
            // A 形桅塔双斜主腿 + 前支腿 + 三层横向联结撑 + 顶部滑轮头
            for (sy = [-2.6, 2.6])
                we_link([-1.5, sy, 7.2], [-0.5, sy * 0.38, h + 20.0], 0.52, 6);
            we_link([2.5, 0, 7.2], [-0.5, 0, h + 20.0], 0.46, 6);
            for (f = [0.25, 0.52, 0.78])
            {
                z = 7.2 + (h + 20.0 - 7.2) * f;
                x = -1.5 + 1.0 * f;
                yh = 2.6 * (1 - 0.62 * f);
                we_link([x, -yh, z], [x, yh, z], 0.26, 5);
            }
            translate([-0.5, 0, h + 20.0]) gk_round_box([1.8, 2.6, 1.4], r = 0.08, segs = 1);
        }
        // 前悬挑黄色玻璃司机控制室（暖光室内）+ 门座爬梯与安全栏杆
        translate([2.9, 2.65, 9.5])
        {
            we_m_plate(we_HAZARD(), s = 1.6, rows = 2, cols = 2, chip = 0.08, frost = 0.04, seed = 203)
                gk_round_box([3.2, 2.2, 2.45], r = 0.08, segs = 2);
            we_m_metal([0.12, 0.13, 0.14], r = 0.45)
                translate([1.62, 0, 0.18]) rotate([0, 0, 90]) we_win_frame(w = 1.85, h = 1.18, depth = 0.12, bar = 0.10);
            we_m_emit(we_LAMP_WARM(), e = 7.5)
                translate([1.56, 0, 0.18]) we_boxc([0.05, 1.64, 0.98]);
            we_m_glass()
                translate([1.62, 0, 0.18]) we_boxc([0.03, 1.66, 1.00]);
        }
        we_m_paint(we_HAZARD())
        {
            for (sy = [-5.0, 5.0])
            {
                translate([0, sy, 6.45]) we_boxc([9.2, 0.08, 0.08]);
                for (x = [-4.4 : 2.2 : 4.4])
                    translate([x, sy, 6.0]) we_boxc([0.08, 0.08, 0.95]);
            }
        }
        // 桁架长臂（4 弦杆 + 节间横撑、斜腹杆、检修侧走道 + 臂端导流卸料罩）
        we_m_plate([0.30, 0.33, 0.37], s = 3.4, rows = 2, cols = 3, chip = 0.08, frost = 0.02, seed = 205)
        {
            for (sy = [-1.5, 1.5], sz = [-1.2, 1.2])
                we_link([0, sy, h + sz], tip + [0, sy, sz], 0.30, 6);
            for (s = [0.06 : 0.09 : 0.97])
            {
                p = [s * boom * cos(pitch), 0, h + s * boom * sin(pitch)];
                translate(p) rotate([0, -pitch, 0])
                {
                    translate([0, 0, -1.2]) we_boxc([0.32, 3.2, 0.32]);
                    translate([0, 0,  1.2]) we_boxc([0.32, 3.2, 0.32]);
                    for (sy = [-1.5, 1.5])
                    {
                        translate([0, sy, 0]) we_boxc([0.32, 0.32, 2.55]);
                        translate([0, sy, 0]) rotate([0, 48, 0]) we_boxc([0.22, 0.22, 3.35]);
                    }
                }
            }
            // 臂端卸料导流漏斗罩 + 驱动滚筒箱
            translate(tip + [0.6, 0, 0.1]) gk_round_box([2.8, 3.4, 2.8], r = 0.12, segs = 1);
            translate(tip + [0.8, 0, -2.0]) cylinder(r1 = 0.75, r2 = 1.25, h = 1.8, $fn = 8);
            // 配重双弦尾臂
            for (sy = [-1.2, 1.2])
                we_link([-1.0, sy, h], [-17.0, sy, h + 2.8], 0.48, 6);
        }
        // 分块混凝土配重 + 钢制紧固箍带 + 尾部警示条
        we_m_conc(we_CONC(), s = 2.4)
            for (dx = [-1.4, 0, 1.4])
                translate([-17.0 + dx, 0, h + 2.0]) we_boxc([1.25, 4.7, 4.1]);
        we_m_metal([0.18, 0.20, 0.22], r = 0.48)
            for (sz = [0.85, 3.15])
                translate([-17.0, 0, h + sz]) we_frame_rect(w = 4.25, d = 4.86, bar = 0.14, h = 0.22);
        we_m_hazard(0.8)
            translate([-19.25, 0, h + 2.0]) we_boxc([0.14, 4.7, 0.75]);
        // 粗白斜拉管索（带两头套筒拉耳）
        we_m_plate([0.62, 0.64, 0.67], s = 2.4, rows = 2, cols = 1, chip = 0.04, frost = 0.02, seed = 207)
        {
            we_link([-0.5, 0, h + 20.0], tip + [0, 0, 1.2], 0.42, 8);
            we_link([-0.5, 0, h + 20.0], mid + [0, 0, 1.2], 0.36, 8);
            we_link([-0.5, 0, h + 20.0], [-17.0, 0, h + 4.0], 0.42, 8);
        }
        // 臂上输送带矿料槽
        we_m_grime([0.10, 0.11, 0.13], s = 1.5)
            we_link([2, 0, h + 1.35], tip + [-1, 0, 1.35], 0.72, 6);
        // 臂尖与桅顶带护笼航空红灯 + 臂侧带罩暖橙作业灯
        translate(tip + [0, 0, 1.6]) we_beacon_lamp(r = 0.44, c = we_LAMP_RED(), e = 26.0);
        translate([-0.5, 0, h + 20.7]) we_beacon_lamp(r = 0.44, c = we_LAMP_RED(), e = 26.0);
        for (s = [0.22 : 0.22 : 0.88])
            translate([s * boom * cos(pitch), 1.65, h + s * boom * sin(pitch) - 1.25]) rotate([0, 0, 90]) rotate([0, 35, 0])
                we_flood_lamp(w = 0.72, h = 0.28, depth = 0.20, c = we_LAMP_WARM(), e = 18.0);
    }
}

// 覆雪矿堆：深灰碎矿锥 + 棱角岩块 + 金属闪点 + 背风积雪斑
module we_prop_ore_heap(r = 12, h = 7, seed = 1)
{
    gk_flatten()
    {
        gk_material([0.13, 0.14, 0.16], roughness = 0.84, metalness = 0.0)
            gk_texture("rock", scale = 2.0)
        {
            rotate([0, 0, we_rnd(seed, 90)]) scale([1.0, we_rndr(seed + 1, 0.75, 1.0), 1.0])
                cylinder(r1 = r, r2 = r * 0.16, h = h, $fn = 11);
            for (k = [0 : 9])
            {
                a = k * 37 + seed * 13;
                d = r * we_rndr(seed * 7 + k, 0.28, 0.92);
                translate([cos(a) * d, sin(a) * d, h * (1 - d / r) * 0.88])
                    rotate([k * 31, k * 17, k * 43]) scale([1.0, 0.8, 0.58])
                        sphere(r = r * we_rndr(seed * 11 + k, 0.07, 0.14), $fn = 5);
            }
        }
        // 贴坡顺风覆雪（贴合矿堆锥体母线与坡脚，避免几何晶体突兀悬出）
        we_m_snow(we_SNOW(), s = 2.6)
        {
            rotate([0, 0, we_rnd(seed + 3, 360)])
            {
                translate([r * 0.08, 0, h * 0.12])
                    cylinder(r1 = r * 0.86, r2 = r * 0.18, h = h * 0.78, $fn = 12);
                translate([r * 0.36, 0, 0]) scale([r * 0.62, r * 0.56, h * 0.22]) sphere(r = 1.0, $fn = 12);
            }
        }
    }
}

// 下坑输送栈桥：方形格构钢廊道沿局部 +Y 以 pitch 度爬升，顶面皮带满载矿料 + 防风半拱罩段 + 侧检修护栏 + 带框红灯 + 交叉支撑门架腿
module we_bldg_belt_gallery(length = 120, pitch = 20, legs = 22, winch = true, flow = 2.5)
{
    gk_flatten()
    {
        rotate([pitch, 0, 0])
        {
            we_m_plate([0.29, 0.32, 0.36], s = 3.2, rows = 2, cols = 3, chip = 0.08, frost = 0.12, seed = 211)
            {
                for (sx = [-1.8, 1.8], sz = [0, 3.0])
                    translate([sx, length * 0.5, sz]) we_boxc([0.34, length, 0.34]);
                for (ly = [0 : 4 : length])
                {
                    translate([0, ly, 0]) we_boxc([3.9, 0.28, 0.28]);
                    translate([0, ly, 3.0]) we_boxc([3.9, 0.28, 0.28]);
                    for (sx = [-1.8, 1.8])
                    {
                        translate([sx, ly, 1.5]) we_boxc([0.28, 0.28, 3.0]);
                        if (ly + 4 <= length)
                            translate([sx, ly + 2, 1.5]) rotate([37, 0, 0]) we_boxc([0.20, 0.20, 4.9]);
                    }
                }
                // 侧护板（下半瓦楞挡风板）+ 托辊横撑 + 周期性顶防雪罩箍
                for (sx = [-1.96, 1.96])
                    translate([sx, length * 0.5, 0.80]) we_boxc([0.10, length, 1.3]);
                for (ly = [8 : 16 : length - 4])
                    translate([0, ly, 4.25]) we_boxc([3.6, 2.2, 0.20]);
            }
            // 侧检修安全黄扶手
            we_m_paint(we_HAZARD())
                translate([1.85, length * 0.5, 3.85]) we_boxc([0.08, length, 0.08]);
            we_m_grime([0.10, 0.11, 0.13], s = 1.5)
                translate([0, length * 0.5, 3.35]) we_boxc([2.4, length, 0.44]);
            for (ly = [6 : 16 : length], sx = [-2.05, 2.05])
                translate([sx, ly, 3.25]) we_beacon_lamp(r = 0.24, c = we_LAMP_RED(), e = 24.0);
        }
        // 门式交叉斜撑钢支腿：从廊道底伸到局部 z = -legs 以下（埋进坑壁/地面）
        we_m_plate([0.16, 0.18, 0.21], s = 2.6, rows = 3, cols = 1, chip = 0.12, frost = 0.10, seed = 213)
        {
            for (ly = [14 : 26 : length - 4])
            {
                y = ly * cos(pitch);
                z = ly * sin(pitch);
                for (sx = [-2.2, 2.2])
                    translate([sx, y, (z - legs) * 0.5]) we_boxc([0.58, 0.58, z + legs]);
                translate([0, y, z - 0.6]) we_boxc([5.1, 0.62, 0.62]);
                // 横向 X 支撑（顶部两节，增强大跨稳定性视觉）
                we_link([-2.2, y, z - 0.8], [2.2, y, z - 6.8], 0.16, 4);
                we_link([2.2, y, z - 0.8], [-2.2, y, z - 6.8], 0.16, 4);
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

// 坑内移动照明塔（重载极地发电机拖车 + 柴油机组百叶罩 + 四支撑脚 + 伸缩方桅杆 + 四联带罩探照灯），朝局部 +X 照
module we_prop_light_tower(h = 9.0, winch = true)
{
    gk_flatten()
    {
        // 拖车钢底盘、A 形牵引架、导向支撑轮、四角调平支腿与橡胶支垫
        we_m_grime([0.14, 0.14, 0.15], s = 1.2)
        {
            translate([0, 0, 0.52]) we_boxc([3.8, 1.68, 0.22]);
            for (sy = [-0.75, 0.75])
                we_link([1.8, sy, 0.52], [3.2, 0, 0.52], 0.06, 5);
            // 牵引环与前支撑顶脚
            translate([3.28, 0, 0.52]) cylinder(r = 0.10, h = 0.08, center = true, $fn = 8);
            translate([2.55, 0, 0.08]) cylinder(r = 0.05, h = 0.48, $fn = 6);
            translate([2.55, 0, 0.04]) we_boxc([0.24, 0.24, 0.08]);
            // 四角伸出式调平支腿
            for (sx = [-1.55, 1.55], sy = [-1, 1])
            {
                translate([sx, sy * 1.05, 0.52]) we_boxc([0.16, 0.60, 0.14]);
                translate([sx, sy * 1.28, 0.05]) we_boxc([0.30, 0.30, 0.08]);
                translate([sx, sy * 1.28, 0.35]) cylinder(r = 0.06, h = 0.62, center = true, $fn = 6);
            }
            // 轮轴与翼子板挡泥罩
            translate([-0.25, 0, 0.44]) rotate([90, 0, 0]) cylinder(r = 0.08, h = 2.0, center = true, $fn = 8);
            // 排气管
            translate([1.15, 0.55, 1.65]) cylinder(r = 0.055, h = 0.65, $fn = 8);
        }
        // 两只小号重载雪地胎（与载具同套花纹橡胶 + 黄毂盖）
        for (sy = [-1, 1])
            translate([-0.25, sy * 1.02, 0.44]) we_truck_wheel(r = 0.44, w = 0.28, side = sy, n = 10, fn = 12);
        // 柴油发电机装甲罩（警示黄错缝漆 + 圆角顶盖 + 轮眉罩）
        we_m_plate(we_HAZARD(), s = 1.6, rows = 2, cols = 2, chip = 0.10, frost = 0.035, seed = 145)
        {
            translate([0.1, 0, 1.18]) gk_round_box([3.3, 1.62, 1.15], r = 0.06, segs = 2);
            for (sy = [-1, 1])
                translate([-0.25, sy * 1.02, 0.94]) gk_round_box([1.05, 0.34, 0.08], r = 0.02, segs = 1);
        }
        we_m_hazard(0.4)
            translate([-1.92, 0, 0.56]) we_boxc([0.08, 1.68, 0.24]);
        // 侧面散热百叶窗 + 后控制面板 + 镀铬顶盖锁扣 + 消音器护罩
        we_m_metal([0.12, 0.125, 0.135], r = 0.48)
        {
            for (sy = [-1, 1])
            {
                translate([0.55, sy * 0.82, 1.22]) we_boxc([1.25, 0.04, 0.62]);
                for (k = [0 : 4])
                    translate([0.55, sy * 0.85, 0.98 + k * 0.12]) rotate([sy * 28, 0, 0]) we_boxc([1.18, 0.02, 0.07]);
            }
            translate([-1.56, 0, 1.22]) we_boxc([0.05, 0.82, 0.62]);
            translate([1.15, 0.55, 1.85]) cylinder(r = 0.085, h = 0.35, $fn = 8);
        }
        // 三节收分方形伸缩桅杆（带钢丝绞盘盒与绕线电缆）+ 顶部双层灯架
        we_m_metal([0.46, 0.48, 0.50], r = 0.38)
        {
            translate([-1.2, 0, 1.70]) we_slab([0.24, 0.24, (h - 1.5) * 0.40]);
            translate([-1.2, 0, 1.70 + (h - 1.5) * 0.38]) we_slab([0.18, 0.18, (h - 1.5) * 0.36]);
            translate([-1.2, 0, 1.70 + (h - 1.5) * 0.72]) we_slab([0.13, 0.13, (h - 1.5) * 0.32]);
            // 顶部 T 形双排灯框
            translate([-1.2, 0, h + 0.42]) we_boxc([0.18, 2.35, 0.14]);
            translate([-1.2, 0, h + 1.12]) we_boxc([0.18, 2.35, 0.14]);
            for (sy = [-1.1, 1.1])
                translate([-1.2, sy, h + 0.77]) we_boxc([0.16, 0.12, 0.82]);
        }
        we_m_hose()
            gk_sweep([[-1.35, 0.12, 1.75], [-1.42, -0.14, 3.6], [-1.34, 0.15, 5.6], [-1.40, -0.10, 7.6], [-1.28, 0.0, h + 0.3]],
                     0.032, fn = 5, cap = "flat");
        // 四联独立带遮光罩极地探照灯（略下倾照向坑底）+ 机罩顶暖橙警示灯
        for (sy = [-0.62, 0.62], sz = [0.68, 1.38])
            translate([-1.06, sy, h + sz]) rotate([0, 16, 0])
                we_flood_lamp(w = 0.52, h = 0.38, depth = 0.22, c = we_LAMP_COLD(), e = 30.0);
        translate([0.2, 0, 1.76]) we_beacon_lamp(r = 0.13, c = we_LAMP_WARM(), e = 18.0);
        // 机罩顶部薄雪
        we_m_snow(we_SNOW(), s = 1.2)
            translate([0.4, -0.2, 1.77]) scale([1.0, 0.55, 0.06]) sphere(r = 1, $fn = 8);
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

// 雪原散布件（W6-3）：标准 20ft 极地集装箱、撬装保温营房、带滚筋油桶托盘、带斜撑防雪栅、雪檐。全部底面 z = 0，局部 +X 为长边
module we_prop_container(seed = 1, stack = 1, winch = true)
{
    q = abs(round(seed)) % 6 + 1;
    cols = [[0.44, 0.19, 0.11], [0.16, 0.25, 0.38], [0.36, 0.39, 0.42], [0.54, 0.40, 0.10], [0.20, 0.29, 0.21]];
    gk_flatten()
    {
        for (k = [0 : stack - 1])
        {
            c = cols[we_rnd(q * 3 + k, len(cols))];
            dz = k * 2.6;
            yaw = k == 0 ? 0 : we_rndr(q * 5 + k, -9, 9);
            translate([0, 0, dz]) rotate([0, 0, yaw])
            {
                // 瓦楞侧板主体 + 顶部边框纵梁 + 压筋波纹
                we_m_plate(c, s = 2.0, rows = 2, cols = 4, chip = 0.08, frost = 0.06, seed = (q + k) % 4)
                {
                    translate([0, 0, 1.30]) we_boxc([6.02, 2.40, 2.54]);
                    // 侧面高频瓦楞立筋 + 顶面横向压筋
                    for (x = [-2.55 : 0.46 : 2.55], sy = [-1.23, 1.23])
                        translate([x, sy, 1.30]) we_boxc([0.14, 0.08, 2.24]);
                    // 门缝竖框与上/下底梁
                    for (sy = [-1.22, 1.22], sz = [0.10, 2.48])
                        translate([0, sy, sz]) we_boxc([6.06, 0.12, 0.16]);
                }
                // ISO 8 角件、叉车槽、双开门胶封中缝、4 根镀铬锁杆与门把手
                we_m_grime([0.14, 0.15, 0.16], s = 1.0)
                {
                    for (sx = [-2.94, 2.94], sy = [-1.14, 1.14], sz = [0.11, 2.48])
                        translate([sx, sy, sz]) we_boxc([0.24, 0.24, 0.22]);
                    for (sx = [-1.15, 1.15], sy = [-1.23, 1.23])
                        translate([sx, sy, 0.10]) we_boxc([0.36, 0.14, 0.14]);
                    translate([3.03, 0, 1.30]) we_boxc([0.05, 0.07, 2.34]);
                }
                we_m_chrome([0.64, 0.66, 0.68])
                    for (sy = [-0.88, -0.32, 0.32, 0.88])
                    {
                        translate([3.06, sy, 1.30]) cylinder(r = 0.032, h = 2.28, center = true, $fn = 6);
                        translate([3.09, sy + 0.08, 1.05]) we_boxc([0.04, 0.20, 0.05]);
                    }
                // 角落黄黑警示条与白色反光识别标牌
                we_m_hazard(0.45)
                    for (sy = [-1.24, 1.24])
                        translate([2.72, sy, 0.42]) we_boxc([0.46, 0.04, 0.24]);
                we_m_paint([0.76, 0.78, 0.80])
                    for (sy = [-1.24, 1.24])
                        translate([-2.2, sy, 2.02]) we_boxc([0.95, 0.03, 0.32]);
            }
        }
        we_m_snow(we_SNOW(), s = 1.5)
        {
            translate([0, 0, stack * 2.60 - 0.04]) scale([3.0, 1.20, 0.24]) sphere(r = 1.0, $fn = 10);
            translate([0, -1.5, 0]) scale([3.4, 1.1, 0.65]) sphere(r = 1.0, $fn = 10);
        }
    }
}

module we_prop_hut(seed = 1, winch = true)
{
    q = abs(round(seed)) % 4 + 1;
    lit = we_rnd(q * 7, 3) != 0;
    body_c = we_rnd(q, 2) == 0 ? [0.50, 0.27, 0.12] : [0.27, 0.32, 0.37];
    gk_flatten()
    {
        // 重载钢撬装雪橇底座（两根工字撬梁 + 翘头 + 牵引拖环 + 横梁）
        we_m_grime([0.14, 0.15, 0.16], s = 1.4)
        {
            for (sy = [-1.62, 1.62])
            {
                translate([0, sy, 0.14]) we_boxc([6.8, 0.28, 0.28]);
                for (sx = [-1, 1])
                    translate([sx * 3.55, sy, 0.26]) rotate([0, sx * -28, 0]) we_boxc([0.55, 0.28, 0.22]);
            }
            for (x = [-2.6, 0, 2.6])
                translate([x, 0, 0.22]) we_boxc([0.24, 3.5, 0.16]);
            // 侧挂卧式取暖柴油箱
            translate([-2.1, 2.22, 1.05]) rotate([0, 90, 0]) cylinder(r = 0.28, h = 1.35, center = true, $fn = 12);
            for (x = [-2.5, -1.7]) translate([x, 2.22, 0.65]) we_boxc([0.12, 0.56, 0.55]);
        }
        // 保温装甲营房壳体（圆角错缝板 + 竖向接缝压条 + 护角钢柱）
        we_m_plate(body_c, s = 2.0, rows = 2, cols = 3, chip = 0.06, frost = 0.05, seed = q % 3)
        {
            translate([0, 0, 1.66]) gk_round_box([6.2, 4.0, 2.74], r = 0.08, segs = 2);
            // 屋顶设备箱
            translate([-0.8, -0.7, 3.22]) gk_round_box([1.15, 0.95, 0.44], r = 0.04, segs = 1);
        }
        // 门框、防寒隔热气密门、入户格栅踏步 + 黄色扶手、双框防冻窗、烟囱防雨帽、鞭状天线
        we_m_metal([0.15, 0.16, 0.18], r = 0.48)
        {
            // 防寒入户门框 + 门扇 + 观察小窗框
            translate([3.12, 0.92, 1.40]) we_boxc([0.14, 1.06, 2.15]);
            translate([3.16, 0.92, 1.95]) rotate([0, 0, 90]) we_win_frame(w = 0.44, h = 0.52, depth = 0.08, bar = 0.05);
            // 两个外窗钢框 + 窗台防雪沿
            translate([3.13, -0.72, 1.78]) rotate([0, 0, 90]) we_win_frame(w = 1.14, h = 0.84, depth = 0.12, bar = 0.08);
            translate([3.18, -0.72, 2.24]) rotate([0, 20, 0]) we_boxc([0.24, 1.20, 0.05]);
            translate([-1.0, -2.03, 1.78]) we_win_frame(w = 1.34, h = 0.84, depth = 0.12, bar = 0.08);
            translate([-1.0, -2.10, 2.24]) rotate([20, 0, 0]) we_boxc([1.40, 0.24, 0.05]);
            // 入户格栅台阶
            translate([3.48, 0.92, 0.34]) we_boxc([0.62, 1.16, 0.08]);
            translate([3.72, 0.92, 0.16]) we_boxc([0.32, 1.16, 0.08]);
            // 天线桅杆
            translate([2.2, -1.4, 3.1]) cylinder(r = 0.035, h = 3.2, $fn = 5);
            translate([2.2, -1.4, 5.4]) we_boxc([0.06, 0.95, 0.05]);
        }
        // 取暖炉烟囱（回火钢 + 隔热箍 + 防雨伞帽）
        we_m_heat(1.0, seed = q % 2)
        {
            translate([-2.0, 1.0, 3.05]) cylinder(r = 0.14, h = 1.95, $fn = 10);
            translate([-2.0, 1.0, 5.05]) cylinder(r1 = 0.28, r2 = 0.06, h = 0.24, $fn = 10);
        }
        we_m_paint(we_HAZARD())
        {
            // 入户栏杆与扶手
            translate([3.68, 1.46, 0.34]) cylinder(r = 0.028, h = 0.96, $fn = 5);
            we_link([3.16, 1.46, 1.30], [3.68, 1.46, 1.30], 0.028, 5);
            translate([3.20, 0.54, 1.35]) we_boxc([0.08, 0.06, 0.24]);
        }
        // 双坡钢顶板 + 厚积雪帽 + 背风雪堆
        we_m_plate([0.22, 0.24, 0.27], s = 2.0, rows = 1, cols = 2, chip = 0.06, frost = 0.18, seed = q % 3)
            hull()
            {
                translate([0, 0, 3.02]) we_boxc([6.75, 4.55, 0.12]);
                translate([0, 0, 3.72]) we_boxc([6.75, 0.36, 0.10]);
            }
        we_m_snow(we_SNOW(), s = 1.5)
        {
            hull()
            {
                translate([0, 0, 3.12]) we_boxc([6.6, 4.4, 0.12]);
                translate([0, 0, 3.84]) we_boxc([6.6, 0.42, 0.12]);
            }
            translate([0, 2.55, 0]) scale([3.5, 1.2, 0.85]) sphere(r = 1.0, $fn = 10);
        }
        // 门顶带罩防寒壁灯 + 窗内暖光（或暗玻璃）
        translate([3.16, 0.92, 2.66]) we_flood_lamp(w = 0.56, h = 0.16, depth = 0.14, c = we_LAMP_WARM(), e = lit ? 14.0 : 4.0);
        if (lit)
            we_m_emit(we_LAMP_WARM(), e = 8.5)
            {
                translate([3.11, -0.72, 1.78]) we_boxc([0.05, 0.98, 0.68]);
                translate([-1.0, -2.01, 1.78]) we_boxc([1.18, 0.05, 0.68]);
            }
        we_m_glass()
        {
            translate([3.14, -0.72, 1.78]) we_boxc([0.02, 0.98, 0.68]);
            translate([-1.0, -2.04, 1.78]) we_boxc([1.18, 0.02, 0.68]);
        }
    }
}

module we_prop_barrels(seed = 1, collision = "none")
{
    q = abs(round(seed)) % 4 + 1;
    cols = [[0.48, 0.12, 0.10], [0.16, 0.28, 0.44], [0.54, 0.44, 0.09], [0.28, 0.31, 0.30]];
    gk_flatten()
    {
        // 条板木托盘（真实三纵梁 + 上下条板）
        we_m_wood([0.34, 0.25, 0.17], s = 0.9)
        {
            for (sy = [-1.05, 0, 1.05])
                translate([0, sy, 0.06]) we_boxc([2.4, 0.14, 0.12]);
            for (x = [-1.04 : 0.416 : 1.05])
                translate([x, 0, 0.135]) we_boxc([0.28, 2.4, 0.035]);
        }
        // 带双滚筋、顶卷边与注油口塞的 200L 极地油桶
        for (k = [0 : 4 + we_rnd(q, 3)])
        {
            down = we_rnd(q * 11 + k, 5) == 0;
            px = we_rndr(q * 13 + k, -1.35, 1.35);
            py = we_rndr(q * 17 + k, -1.35, 1.35);
            bc = cols[we_rnd(q * 19 + k, len(cols))];
            translate(down ? [px + 0.9, py, 0.31] : [px, py, 0.15])
                rotate(down ? [90, 0, we_rndr(q + k, 0, 180)] : [0, 0, 0])
                {
                    we_m_plate(bc, s = 0.9, rows = 1, cols = 2, chip = 0.12, frost = 0.04, seed = (q + k) % 3)
                    {
                        cylinder(r = 0.295, h = 0.88, center = down, $fn = 12);
                        for (rz = down ? [-0.18, 0.18] : [0.28, 0.60])
                            translate([0, 0, rz]) cylinder(r = 0.312, h = 0.045, center = true, $fn = 12);
                        for (rz = down ? [-0.43, 0.43] : [0.02, 0.86])
                            translate([0, 0, rz]) cylinder(r = 0.308, h = 0.03, center = true, $fn = 12);
                    }
                    we_m_chrome([0.62, 0.64, 0.66])
                        translate([0.14, 0.05, down ? 0.445 : 0.885]) cylinder(r = 0.035, h = 0.03, $fn = 6);
                }
        }
        we_m_snow(we_SNOW(), s = 1.0)
            translate([0, 0.4, 0]) scale([1.8, 1.3, 0.32]) sphere(r = 1.0, $fn = 8);
    }
}

// 防雪栅：钢靴混凝土墩 + 倾斜立柱 + 后斜支撑腿 + 四道带纹木栅板，背风侧堆雪
module we_prop_snow_fence(length = 18, seed = 1, collision = "none")
{
    q = abs(round(seed)) % 3 + 1;
    gk_flatten()
    {
        we_m_grime([0.16, 0.17, 0.18], s = 1.2)
            for (x = [-length / 2 : 2.5 : length / 2])
            {
                translate([x, 0, 0.12]) we_boxc([0.28, 0.36, 0.24]);
                we_link([x, 0, 1.85], [x, 1.25, 0.10], 0.05, 5);
                translate([x, 1.25, 0.08]) we_boxc([0.24, 0.28, 0.16]);
            }
        we_m_wood([0.34, 0.26, 0.18], s = 1.1)
        {
            for (x = [-length / 2 : 2.5 : length / 2])
                translate([x, 0, 0]) rotate([0, we_rndr(q + x, -5, 5), 0]) translate([0, 0, 1.15]) we_boxc([0.14, 0.14, 2.35]);
            for (z = [0.65, 1.10, 1.55, 2.00])
                translate([0, -0.09, z]) rotate([we_rndr(q * 3 + z * 10, -2, 2), 0, 0]) we_boxc([length, 0.06, 0.26]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, -1.6, 0]) scale([length * 0.55, 2.4, 1.05]) sphere(r = 1.0, $fn = 12);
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
// 冻土维修库。顶部采光槽分段封雪，保温卷帘外另设人员气闸。
module we_bldg_shed(seed = 1)
{
    q = abs(round(seed)) % 6 + 1;
    w = we_rndr(q + 1, 18, 24);
    d = we_rndr(q + 2, 11, 15);
    h = we_rndr(q + 3, 7, 10);
    n = 3 + we_rnd(q+5,3);
    bay = w/n;
    c = we_service_color(q);
    side = we_rnd(q+3,2) == 0 ? 1 : -1;
    gk_flatten()
    {
        we_m_conc(we_CONCD(), s=4) translate([0,0,-0.1]) we_slab([w+0.32,d+0.32,1.32]);
        we_m_cladding(side > 0 ? we_ARMOR() : [0.33,0.38,0.41],6.2)
            translate([0,0,1.2]) we_slab([w,d,h-1.2]);
        for (k = [0:n-1]) translate([-w/2+(k+0.5)*bay,0,h])
        {
            we_m_cladding(we_STEELD()) hull()
            {
                translate([-bay/2,0,0.08]) we_boxc([0.10,d+0.44,0.19]);
                translate([bay/2-0.1,0,0.87]) we_boxc([0.12,d+0.44,1.76]);
            }
            translate([bay/2-0.03,0,1.04]) rotate([0,0,90]) we_shift_windows(d*0.87,5,q+k,0.92);
            rotate([0,-atan(1.57/bay),0])
                translate([-0.33,0,1.05]) we_m_snow() we_boxc([bay*0.89,d+0.18,0.19]);
        }
        for (a = [0,180]) rotate([0,0,a]) translate([0,-d/2,0])
        {
            for (i = [0:n]) translate([-w/2+bay*i,-0.16,0])
            {
                we_m_cladding(we_STEELD()) we_slab([0.30,0.41,h+0.1]);
                we_m_cladding(c) we_slab([0.45,0.48,1.65]);
            }
            for (i = [0:n-1]) translate([-w/2+bay*(i+0.5),-0.06,0])
            {
                translate([0,0,h*0.70]) we_shift_windows(bay-0.78,2,q+i+a,1.24);
                if (i == 0) we_airlock(c);
                else if (i == n-1)
                {
                    translate([0,-0.08,2.1]) we_air_intake(bay*0.67,1.62);
                    translate([0,-0.08,h-0.63]) we_service_id(str("M-",10+we_rnd(q,86)),3,0.91,c);
                }
                else if (i == 1 || side > 0)
                    we_m_metal(we_STEELD(),r=0.58)
                        for (s = [-1,1]) we_link([-bay*0.46,-0.19,2.7+s*1.44],[bay*0.46,-0.19,2.7-s*1.44],0.11,4);
            }
            we_m_cladding(c) translate([0,-0.15,h-0.11]) we_boxc([w+0.5,0.42,0.29]);
        }
        translate([w/2,0,0]) rotate([0,0,90])
        {
            we_m_grime() translate([0,-0.18,h*0.36]) we_boxc([d*0.57,0.40,h*0.72]);
            for (j = [0:9])
                translate([0,-0.40,(j+0.5)*h*0.069])
                    if (j == 6) we_shift_windows(d*0.49,4,q,0.36);
                    else we_m_cladding(j == 1 ? c : [0.26,0.29,0.31]) we_boxc([d*0.52,0.14,h*0.065]);
            we_m_cladding(c) translate([0,-0.58,h*0.76]) we_boxc([d*0.63,1.34,0.48]);
            we_m_snow() translate([0,-0.58,h*0.76+0.32]) we_boxc([d*0.60,1.29,0.20]);
            for (s = [-1,1])
            {
                we_m_hazard() translate([s*d*0.29,-0.52,1.08]) we_boxc([0.32,0.37,2.16]);
                we_m_emit(we_LAMP_COLD(),e=3) translate([s*d*0.18,-0.86,h*0.76-0.32]) we_boxc([1.45,0.32,0.12]);
            }
            translate([-side*d*0.38,-0.47,0]) we_heat_pair(h-0.6,c);
        }
        translate([-w/2,0,0]) rotate([0,0,-90])
        {
            translate([d*0.25,-0.47,0]) we_heat_pair(h-0.55,c);
            translate([-d*0.1,-0.11,h*0.46]) we_air_intake(d*0.42,h*0.49,12);
        }
    }
}

// 储罐组：现浇防火堤 + 2-4 座错缝板立式储罐（加强环梁、顶护栏、护笼直梯、法兰管汇与阀门、带笼航空灯）
module we_bldg_tank_cluster(seed = 1)
{
    q = abs(round(seed)) % 6 + 1;
    n = 2 + we_rnd(q, 3);
    gk_flatten()
    {
        // 现浇混凝土防火围堤（4 道墙拼框，替代 difference）
        we_m_conc(we_CONC(), s = 3.0)
        {
            we_slab([n * 6.4 + 3.0, 14.0, 0.25]);
            translate([0, 0, 0.62]) we_frame_rect(w = n * 6.4 + 3.0, d = 14.0, bar = 0.55, h = 1.05);
        }
        for (k = [0 : n - 1])
        {
            r = we_rndr(q * 5 + k, 2.4, 3.0);
            h = we_rndr(q * 7 + k, 8, 15);
            x = (k - (n - 1) / 2) * 6.4;
            y = (k % 2) * 1.6 - 0.8;
            tc = k % 2 == 0 ? [0.54, 0.57, 0.60] : [0.38, 0.42, 0.47];
            we_m_plate(tc, s = 2.8, rows = 3, cols = 4, chip = 0.06, frost = 0.02, seed = (q + k) % 4)
            {
                translate([x, y, 0.2]) cylinder(r = r, h = h, $fn = 16);
                translate([x, y, h + 0.2]) cylinder(r1 = r + 0.08, r2 = 0.55, h = 1.05, $fn = 16);
            }
            translate([x,y,0.2]) we_tank_service(r,h,we_service_color(q),str("T",10+we_rnd(q,70)+k));
            // 抗风加强环梁 + 顶部防坠护栏环 + 护笼与竖立柱
            we_m_grime([0.17, 0.18, 0.20], s = 1.4)
            {
                for (z = [h * 0.34, h * 0.68, h])
                    translate([x, y, z + 0.2]) cylinder(r = r + 0.14, h = 0.24, $fn = 16);
                // 底部罐间分支管与法兰
                we_link([x, y - r, 1.4], [x, -5.6, 3.2], 0.24, 6);
            }
            we_m_paint(we_HAZARD())
            {
                translate([x, y, h + 0.9]) rotate_extrude($fn = 16) translate([r - 0.08, 0, 0]) square([0.07, 0.07], center = true);
                for (a = [0 : 60 : 300])
                    translate([x + (r - 0.08) * cos(a), y + (r - 0.08) * sin(a), h + 0.55]) cylinder(r = 0.035, h = 0.72, center = true, $fn = 4);
            }
            we_m_snow(we_SNOW(), s = 1.4)
                translate([x, y, h + 0.52]) cylinder(r1 = r * 0.88, r2 = 0.4, h = 0.72, $fn = 14);
            translate([x, y, h + 1.25]) we_beacon_lamp(r = 0.18, c = we_LAMP_RED(), e = 18.0);
        }
        // 前排主管线（保温管箍 + 支架）
        we_m_plate([0.34, 0.37, 0.41], s = 2.0, rows = 1, cols = 4, chip = 0.06, frost = 0.02, seed = q % 3)
            translate([0, -5.6, 3.2]) rotate([0, 90, 0]) cylinder(r = 0.45, h = n * 6.4 + 2.0, center = true, $fn = 10);
        we_m_grime([0.15, 0.16, 0.18], s = 1.2)
            for (x = [-n * 3.2 : 6.4 : n * 3.2])
            {
                translate([x, -5.6, 1.4]) we_boxc([0.32, 0.32, 2.8]);
                translate([x, -5.6, 3.2]) rotate([0, 90, 0]) cylinder(r = 0.54, h = 0.18, center = true, $fn = 10);
            }
    }
}

// 双曲冷却塔（现浇混凝土模板线 + 斜 V 形进风支柱环 + 集水池围栏 + 外挂检修爬梯 + 塔口带笼航空红灯）
module we_bldg_cooling_tower(h = 24, r = 9.5)
{
    z1 = h * 0.72;
    gk_flatten()
    {
        // 底部集水池混凝土环壁
        we_m_conc(we_CONCD(), s = 4.0)
            cylinder(r = r + 0.8, h = 1.2, $fn = 24);
        // 双曲混凝土壳体（带模板线与顶部抗风环梁）
        we_m_conc([0.46, 0.49, 0.53], s = 5.5)
        {
            difference()
            {
                union()
                {
                    translate([0, 0, 2.5]) cylinder(r1 = r, r2 = r * 0.62, h = z1 - 2.5, $fn = 24);
                    translate([0, 0, z1]) cylinder(r1 = r * 0.62, r2 = r * 0.70, h = h - z1, $fn = 24);
                }
                translate([0, 0, 2.4]) cylinder(r1 = r - 0.8, r2 = r * 0.62 - 0.6, h = z1 - 2.4 + 0.01, $fn = 24);
                translate([0, 0, z1]) cylinder(r1 = r * 0.62 - 0.6, r2 = r * 0.70 - 0.6, h = h - z1 + 0.15, $fn = 24);
            }
            // 底部环梁与塔口加强冠环
            translate([0, 0, 2.4]) rotate_extrude($fn = 24) translate([r, 0, 0]) square([0.55, 0.55], center = true);
            translate([0, 0, h - 0.25]) rotate_extrude($fn = 24) translate([r * 0.70, 0, 0]) square([0.55, 0.55], center = true);
        }
        // 底部进风口人字形 V 支柱环（典型工业双曲冷却塔标志结构！）
        we_m_grime([0.17, 0.18, 0.20], s = 2.0)
            for (k = [0 : 13])
            {
                a0 = k * 360 / 14;
                a1 = (k + 0.5) * 360 / 14;
                a2 = (k + 1.0) * 360 / 14;
                we_link([r * cos(a0), r * sin(a0), 1.1], [r * cos(a1), r * sin(a1), 2.65], 0.24, 5);
                we_link([r * cos(a2), r * sin(a2), 1.1], [r * cos(a1), r * sin(a1), 2.65], 0.24, 5);
            }
        // Two inclined ladders meet at the throat service deck.
        for (seg = [[r,1.2,r*0.62,z1],[r*0.62,z1,r*0.70,h]])
            translate([0,-seg[0]-0.50,seg[1]])
                rotate([atan((seg[2]-seg[0])/(seg[3]-seg[1])),0,0])
                    we_access_ladder(norm([seg[2]-seg[0],seg[3]-seg[1]]));
        we_m_grime()
            translate([0,0,z1]) rotate_extrude($fn=24)
                translate([r*0.62+0.64,0,0]) square([1.45,0.22],center=true);
        we_m_paint(we_HAZARD())
        {
            for (a=[15:15:345]) rotate([0,0,a]) translate([0,-r*0.62-1.26,z1]) we_slab([0.07,0.08,1.21]);
            for (z=[z1+0.58,z1+1.15])
                translate([0,0,z]) rotate_extrude($fn=24)
                    translate([r*0.62+1.26,0,0]) square([0.076,0.08],center=true);
        }
        for (i=[0:1])
        {
            t = 0.11+i*0.06;
            we_m_cladding([0.48,0.17,0.09])
                translate([0,0,2.5+t*(z1-2.5)]) cylinder(r1=r*(1-0.38*t)+0.04,r2=r*(1-0.38*(t+0.04))+0.04,h=0.04*(z1-2.5),$fn=24);
        }
        we_m_snow(we_SNOW(), s = 2.2)
            translate([0, 0, h + 0.08]) rotate_extrude($fn = 24) translate([r * 0.70 - 0.15, 0, 0]) square([0.75, 0.24], center = true);
        for (k = [0 : 3])
            rotate([0, 0, k * 90 + 20]) translate([r * 0.70, 0, h + 0.1]) we_beacon_lamp(r = 0.30, c = we_LAMP_RED(), e = 22.0);
    }
}

// 变电站：混凝土平台 + 格构门型构架 + 散热片主变压器（带顶油枕与高压套管）+ 围栏与带罩入口灯
module we_bldg_substation(seed = 1)
{
    q = abs(round(seed)) % 4 + 1;
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 3.0)
            translate([0, 0, 0.15]) we_boxc([22, 15, 0.34]);
        // 三排门型钢构架（带横梁斜撑）+ 四周钢护栏网柱
        we_m_plate([0.19, 0.21, 0.24], s = 2.4, rows = 2, cols = 2, chip = 0.08, frost = 0.12, seed = q % 3)
        {
            for (x = [-8, 0, 8])
            {
                for (sy = [-5, 5])
                {
                    translate([x, sy, 5.5]) we_boxc([0.42, 0.42, 11.0]);
                    translate([x, sy, 0.45]) we_boxc([0.9, 0.9, 0.6]);
                    we_link([x, sy, 9.2], [x, sy * 0.72, 11.0], 0.12, 4);
                }
                translate([x, 0, 11.0]) we_boxc([0.48, 10.6, 0.52]);
            }
            // 三相高空架空母线
            for (sy = [-3, 0, 3])
                translate([0, sy, 9.55]) rotate([0, 90, 0]) cylinder(r = 0.06, h = 16.4, center = true, $fn = 5);
        }
        // 围栏立柱与横杆（比实心薄板更通透）
        we_m_grime([0.16, 0.17, 0.19], s = 1.6)
        {
            for (z = [0.6, 1.3, 2.0])
                translate([0, 0, z]) we_frame_rect(w = 21.6, d = 14.8, bar = 0.08, h = 0.08);
            for (x = [-10.8 : 2.7 : 10.8], y = [-7.4, 7.4])
                translate([x, y, 1.05]) we_boxc([0.12, 0.12, 2.15]);
            for (y = [-5.0 : 2.5 : 5.0], x = [-10.8, 10.8])
                translate([x, y, 1.05]) we_boxc([0.12, 0.12, 2.15]);
        }
        // 两台大型主变压器（圆角油箱 + 密集散热翅片组 + 顶部圆柱储油枕 + 高压瓷套管）
        for (x = [-4, 4])
        {
            we_m_plate([0.24, 0.30, 0.25], s = 1.8, rows = 2, cols = 2, chip = 0.07, frost = 0.08, seed = (q + abs(x)) % 3)
            {
                translate([x, 0, 1.75]) gk_round_box([3.2, 4.4, 3.1], r = 0.08, segs = 1);
                // 顶部横向储油枕（带两端封头）
                translate([x, -1.2, 3.85]) rotate([0, 90, 0]) cylinder(r = 0.45, h = 2.8, center = true, $fn = 12);
                // 两侧散热片组（每侧 5 组薄翅片）
                for (sy = [-2.48, 2.48], dx = [-1.1, -0.55, 0, 0.55, 1.1])
                    translate([x + dx, sy, 1.75]) we_boxc([0.18, 0.58, 2.55]);
            }
            for (i = [-1,0,1])
            {
                translate([x+i*0.9,0.95,3.35]) we_porcelain(1.65);
                we_m_hose()
                {
                    we_link([x+i*0.9,0.95,5],[x+i,3*i,7.4],0.058,6);
                    we_link([x+i,3*i,7.4],[x+i,3*i,9.55],0.058,6);
                }
            }
            translate([x,-2.86,1.91]) we_service_id(x<0 ? "A" : "B",1.2,1.1,we_service_color(q));
            we_m_snow(we_SNOW(), s = 1.2)
                translate([x, 0, 3.35]) we_boxc([2.9, 4.0, 0.16]);
        }
        for (x = [-8,0,8], y = [-3,0,3])
            translate([x,y,9.55]) we_porcelain(1.26);
        // 入口警示条与两盏带罩冷白照明灯
        we_m_hazard(0.5)
            translate([0, 7.42, 0.35]) we_boxc([4.2, 0.12, 0.28]);
        for (x = [-10.5, 10.5])
            translate([x, 7.3, 2.45]) rotate([0, 0, 90]) we_flood_lamp(w = 0.45, h = 0.22, depth = 0.18, c = we_LAMP_COLD(), e = 18.0);
    }
}

// 多层工房：独立供热楼梯间、夜班值守层、冬封窗与设备平台。
module we_bldg_workshop(seed = 1)
{
    q = abs(round(seed)) % 6 + 1;
    w = we_rndr(q + 1, 12, 18);
    d = we_rndr(q + 2, 9, 13);
    fl = 3 + we_rnd(q, 4);
    h = fl * 3.6;
    c = we_service_color(q);
    wing = we_rnd(q + 8, 2) == 0 ? -1 : 1;
    role = q % 3; // radio watch, exchanger plant, crew quarters
    gk_flatten()
    {
        we_m_conc(we_CONCD(), s = 5.6) translate([0,0,-0.3]) we_slab([w+0.25,d+0.25,3.8]);
        we_m_cladding(wing > 0 ? [0.43,0.44,0.42] : [0.30,0.35,0.39], 7.2)
            translate([0,0,3.5]) we_slab([w,d,h-3.5]);
        // Concrete slab noses, projecting thermal spine and ribbed end walls.
        we_m_conc(we_CONC(), s = 4.8)
        {
            for (z = [3.6:3.6:h+0.1]) translate([0,0,z]) we_boxc([w+0.47,d+0.47,0.31]);
            for (x = [-1,1], y = [-1,1])
                translate([x * (w/2-0.19), y * (d/2-0.14), 0]) we_slab([0.83,0.84,h+0.5]);
            translate([0,0,h+0.37]) we_frame_rect(w=w+0.3,d=d+0.3,bar=0.35,h=0.74);
        }
        for (side = [0,180]) rotate([0,0,side]) translate([0,-d/2,0])
        {
            for (f = [1:fl-1])
                translate([-wing*w*0.095,-0.07,2.02+f*3.6])
                    if (role == 1 && f%2 == 1)
                    {
                        we_m_cladding(we_STEELD()) we_boxc([w*0.63,1.26,3.24]);
                        for (k=[-1:1]) translate([w*0.20*k,-0.68,0]) we_air_intake(w*0.175,2.53,9);
                    }
                    else if (role == 0 && f == fl-1)
                    {
                        // Cantilevered control room with a broad observation visor.
                        we_m_cladding(c) we_boxc([w*0.71,2.5,3.45]);
                        translate([0,-1.30,0]) we_shift_windows(w*0.67,6,q+f,1.92);
                        we_m_snow() translate([0,-0.68,1.83]) we_boxc([w*0.73,2.25,0.26]);
                        we_m_grime() for (i=[-1,0,1])
                            we_link([i*w*0.28,0,-3.21],[i*w*0.28,-1.16,-1.68],0.146,4);
                    }
                    else we_shift_windows(w*0.63, floor(w/2.6), q+f+side, occupied = f == 1 || (f+q)%3 != 0);
            if (role == 1)
            {
                for (i=[-1,1]) translate([wing*w*0.34+i*0.50,-0.69,0]) we_heat_pair(h+0.28,c);
                for (f=[1:2:fl-1])
                    translate([-wing*w*0.095,-0.84,3.6*f])
                    {
                        we_m_grime() we_boxc([w*0.65,1.64,0.22]);
                        we_m_paint(we_HAZARD())
                        {
                            for (z=[0.61,1.16]) translate([0,-0.78,z]) we_boxc([w*0.65,0.08,0.07]);
                            for (j=[-3:3]) translate([j*w*0.106,-0.78,0]) we_slab([0.07,0.07,1.21]);
                        }
                    }
            }
            else
            {
                we_m_cladding(c) translate([wing*w*0.34,-0.20,3.6]) we_slab([w*0.16,0.55,h-3.1]);
                translate([wing*w*0.34,-0.78,0]) we_heat_pair(h-1.4,c);
            }
            translate([-wing*w*0.295,0,0]) we_airlock(c);
            translate([0.09*wing*w,-0.20,1.9]) we_air_intake(w*0.30,1.48);
            if (side == 0)
                translate([role==1 ? wing*w*0.09 : -wing*w*0.29,-0.31,role==1 ? 3.08 : 4.13]) we_service_id(str(role==0 ? "R-" : role==1 ? "X-" : "H-", 10+we_rnd(q,86)),3.8,1.0,c);
        }
        if (role == 0) translate([-w*0.19,0,h+2.4])
        {
            we_m_metal(r=0.48)
            {
                cylinder(r1=0.34,r2=0.12,h=6.2,$fn=8);
                for (i=[-1,1])
                {
                    we_link([0,0,3.42],[i*1.43,0,3.42],0.08,5);
                    translate([i*1.43,0,2.42]) cylinder(r=0.11,h=2.05,$fn=6);
                    we_link([0,0,4.2],[i*1.93,1.32,0],0.036,4);
                }
            }
            translate([0,0,6.2]) we_beacon_lamp(r=0.19,c=we_LAMP_RED(),e=8);
        }
        translate([w/2+1.42,d*(role==0 ? -0.23 : 0.18),0])
        {
            we_m_cladding(we_STEELD()) we_slab([3.15,4.2,h+2.5]);
            for (f = [0:fl-1])
            {
                translate([0,-2.16,f*3.6+2.4]) we_shift_windows(2.32,2,q+f,0.81);
                translate([1.58,0,f*3.6+1.8]) rotate([0,0,90]) we_shift_windows(3,2,q+f+31,1.75);
            }
            we_m_cladding(c) translate([0,0,h+1.35]) we_boxc([3.31,4.36,2.30]);
            translate([0,-2.22,h+1.36]) we_air_intake(2.55,1.38);
            we_m_snow() translate([0,0,h+2.5]) we_slab([3.35,4.4,0.24]);
        }
        translate([-w/2,0,0]) rotate([0,0,-90])
        {
            translate([-d*0.25,-0.48,0]) we_heat_pair(h-0.62,c);
            for (f = [0:fl-1])
                translate([d*0.18,-0.10,1.9+f*3.6]) we_air_intake(d*0.36,1.55);
        }
        we_m_snow() translate([0,0,h+0.15]) we_slab([w-0.44,d-0.44,0.22]);
        translate([-w*0.19,0,h+0.25])
        {
            we_m_cladding(we_ARMOR()) we_slab([4.8,3.4,2.1]);
            translate([0,-1.71,1.1]) we_air_intake(4.3,1.45);
            we_m_snow() translate([0,0,2.1]) we_slab([4.9,3.5,0.18]);
        }
        for (i = [0:we_rnd(q,2)+1])
            translate([w*0.22,i*2-2,h])
            {
                we_m_metal(r=0.45) cylinder(r=0.67,h=2.1,$fn=12);
                we_m_grime() translate([0,0,2.08]) cylinder(r1=0.9,r2=0.53,h=0.36,$fn=12);
            }
    }
}

// 厂区围墙：预制混凝土板墙 + 肋柱压顶 + 墙头防翻越斜架 + 带罩墙头灯，沿局部 +X 长 length
module we_prop_wall(length = 40)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 3.0)
        {
            translate([length * 0.5, 0, 1.5]) we_boxc([length, 0.38, 3.0]);
            translate([length * 0.5, 0, 0.25]) we_boxc([length, 0.58, 0.50]);
            for (x = [0 : 6 : length])
            {
                translate([x, 0, 1.6]) we_boxc([0.72, 0.74, 3.2]);
                translate([x, 0, 3.26]) we_boxc([0.86, 0.86, 0.14]);
            }
        }
        we_m_grime([0.16, 0.17, 0.19], s = 1.2)
        {
            for (x = [0 : 6 : length])
                translate([x, 0.12, 3.55]) rotate([-28, 0, 0]) we_boxc([0.08, 0.08, 0.65]);
            translate([length * 0.5, 0.26, 3.80]) we_boxc([length, 0.04, 0.04]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([length * 0.5, 0, 3.08]) we_boxc([length, 0.48, 0.16]);
        for (x = [3 : 18 : length])
            translate([x, 0.25, 2.8]) rotate([0, 0, 90]) we_flood_lamp(w = 0.34, h = 0.18, depth = 0.16, c = we_LAMP_WARM(), e = 14.0);
    }
}

// 铁路专用线：木枕 + 工字钢轨 + 带警示沿混凝土装车站台与斜撑雨棚 + 细化矿石漏斗车（侧加强肋、双转向架、缓冲器、爬梯）
module we_rail_siding(length = 120, wagons = 4)
{
    gk_flatten()
    {
        // 道碴垫层 + 浸油木枕 + 亮磨钢轨
        we_m_wood([0.24, 0.19, 0.15], s = 1.0)
            for (x = [0 : 1.6 : length]) translate([x, 0, 0.08]) we_boxc([0.28, 2.6, 0.16]);
        we_m_metal([0.46, 0.48, 0.50], r = 0.36)
            for (sy = [-0.72, 0.72]) translate([length * 0.5, sy, 0.24]) we_boxc([length, 0.12, 0.16]);
        // 站台 + 警示安全沿 + 斜撑钢雨棚
        we_m_conc(we_CONC(), s = 3.2)
            translate([length * 0.55, 4.4, 0.6]) we_boxc([length * 0.5, 4.6, 1.2]);
        we_m_hazard(0.7)
            translate([length * 0.55, 2.22, 1.21]) we_boxc([length * 0.5, 0.36, 0.04]);
        we_m_plate(we_STEELD(), s = 2.6, rows = 2, cols = 2, chip = 0.08, frost = 0.12, seed = 221)
        {
            for (x = [length * 0.32 : 8 : length * 0.78])
            {
                translate([x, 5.6, 3.35]) we_boxc([0.34, 0.34, 4.3]);
                we_link([x, 5.6, 4.2], [x, 3.0, 5.45], 0.14, 5);
                we_link([x, 5.6, 4.2], [x, 6.8, 5.45], 0.14, 5);
            }
            translate([length * 0.55, 4.6, 5.52]) we_boxc([length * 0.48, 5.3, 0.26]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([length * 0.55, 4.6, 5.72]) we_boxc([length * 0.47, 5.1, 0.18]);
        for (x = [length * 0.34 : 12 : length * 0.76])
            translate([x, 4.0, 5.32]) rotate([0, 90, 0]) we_flood_lamp(w = 0.32, h = 1.1, depth = 0.16, c = we_LAMP_COLD(), e = 16.0);
        // 细化铁路漏斗矿车（梯形装甲料斗 + 侧竖肋 + 转向架与车轮 + 车钩缓冲器 + 端梯 + 矿石堆）
        for (k = [0 : wagons - 1])
        {
            x = length * 0.18 + k * 13.5;
            wc = k % 2 == 0 ? [0.36, 0.19, 0.12] : [0.27, 0.29, 0.32];
            we_m_plate(wc, s = 2.2, rows = 2, cols = 3, chip = 0.12, frost = 0.08, seed = 225 + k)
            {
                hull()
                {
                    translate([x, 0, 2.95]) we_boxc([12.0, 3.0, 2.5]);
                    translate([x, 0, 1.25]) we_boxc([7.2, 1.65, 0.6]);
                }
                for (rx = [-5.4 : 1.8 : 5.4], sy = [-1.55, 1.55])
                    translate([x + rx, sy, 2.95]) we_boxc([0.20, 0.18, 2.45]);
                for (sy = [-1.54, 1.54])
                    translate([x, sy, 4.22]) we_boxc([12.1, 0.20, 0.18]);
            }
            we_m_grime([0.14, 0.14, 0.15], s = 1.2)
            {
                translate([x, 0, 1.05]) we_boxc([12.6, 2.2, 0.26]);
                for (bx = [-4.2, 4.2])
                {
                    translate([x + bx, 0, 0.68]) we_boxc([2.4, 1.85, 0.32]);
                    for (dx = [-0.75, 0.75], sy = [-0.72, 0.72])
                        translate([x + bx + dx, sy, 0.64]) rotate([90, 0, 0]) cylinder(r = 0.44, h = 0.18, center = true, $fn = 10);
                }
                // 车钩缓冲器
                for (sx = [-6.5, 6.5])
                    translate([x + sx, 0, 1.05]) we_boxc([0.55, 0.45, 0.34]);
            }
            we_m_hazard(0.5)
                for (sx = [-6.05, 6.05])
                    translate([x + sx, 0, 1.85]) we_boxc([0.08, 2.6, 0.24]);
            gk_material([0.10, 0.11, 0.13], roughness = 0.80, metalness = 0.0)
                gk_texture("rock", scale = 1.0)
                    translate([x, 0, 4.18]) scale([5.4, 1.32, 0.52]) sphere(r = 1.0, $fn = 10);
            we_m_snow(we_SNOW(), s = 1.2)
                translate([x, 0, 4.48]) scale([4.5, 1.0, 0.28]) sphere(r = 1.0, $fn = 8);
        }
    }
}

// 极地加压穹顶生活舱（矿坑底 / 冰湖营地 / 冰川观测站共用）：
//   扶壁现浇混凝土基环 + 气密前室门斗 + 带框观景窗 + 内部暖光多层居住模块 + 测地线网格骨穹顶 +
//   半透明防冻保温穹壳 + 顶通风圆顶与航空红灯 + 外置维生热交换罐
module we_bldg_dome_habitat(r = 14)
{
    gk_flatten()
    {
        // 混凝土环墙底座（12 道抗风压扶壁肋 + 顶部压环圈梁 + 嵌入地下防坡地悬空）
        we_m_conc(we_CONC(), s = 3.2)
        {
            difference()
            {
                translate([0, 0, -0.8]) cylinder(r = r, h = 5.3, $fn = 24);
                translate([0, 0, 0.6]) cylinder(r = r - 1.15, h = 5.0, $fn = 24);
            }
            for (k = [0 : 11])
                rotate([0, 0, k * 30 + 15]) translate([r + 0.18, 0, 2.0]) rotate([0, -8, 0]) we_boxc([0.75, 0.68, 4.4]);
        }
        // 环墙顶部装甲压环与底部抗冻裙边
        we_m_cladding([0.24,0.27,0.31],4.2)
        {
            translate([0, 0, 4.45]) difference()
            {
                cylinder(r = r + 0.35, h = 0.45, $fn = 24);
                cylinder(r = r - 1.10, h = 1.0, center = true, $fn = 24);
            }
            // -Y 方向气密入口前室门斗（圆角装甲舱 + 防雪顶檐）
            translate([0, -r - 1.35, 1.95]) gk_round_box([3.8, 3.2, 3.8], r = 0.12, segs = 2);
            translate([0, -r - 2.95, 3.72]) rotate([14, 0, 0]) we_boxc([4.0, 0.65, 0.14]);
            // +X 侧维生热交换储罐与管路
            translate([r + 1.1, 0, 1.65]) rotate([90, 0, 0]) cylinder(r = 0.72, h = 3.8, center = true, $fn = 14);
            for (sy = [-1.1, 1.1])
                translate([r + 1.1, sy, 0.55]) we_boxc([1.2, 0.25, 1.1]);
            for (sy = [-0.6, 0.6])
                we_link([r - 0.3, sy, 2.3], [r + 1.1, sy, 2.3], 0.16, 6);
        }
        translate([0,-r-2.93,0]) we_airlock([0.20,0.39,0.38]);
        translate([0,-r-3.39,3.42]) we_service_id("HAB",2.61,0.62,[0.20,0.39,0.38]);
        for (a=[-29,29]) rotate([0,0,a])
        {
            translate([0,-r-0.39,0]) we_heat_pair(2.05,[0.57,0.20,0.08]);
            we_m_cladding([0.20,0.39,0.38]) translate([0,-r,1.08]) we_boxc([2.3,0.28,1.73]);
        }
        // 环墙带钢框观景窗（避开门斗与储罐扇区，内暖外框不糊成一块光带）
        for (k = [0 : 11])
            if (k != 0 && k != 9)
                rotate([0,0,k*30]) translate([r+0.02,0,2.68]) rotate([0,0,90])
                    we_shift_windows(r*0.32,3,43+k,0.93);
        // 内部温暖多层生活舱（透过半透明保温穹顶看到温暖灯光与生活模块）
        we_m_plate([0.46, 0.42, 0.36], s = 2.0, rows = 2, cols = 2, chip = 0.03, frost = 0.02, seed = 153)
        {
            translate([0, 0, 0.6]) cylinder(r = r * 0.24, h = r * 0.56, $fn = 10);
            for (k = [0 : 5])
                rotate([0, 0, k * 60 + 18]) translate([r * we_rndr(k + 1, 0.28, 0.52), 0, 0.6])
                    we_slab([r * 0.26, r * 0.22, r * we_rndr(k + 4, 0.24, 0.46)]);
        }
        we_m_emit([1.0, 0.72, 0.42], e = 6.5)
        {
            for (k = [0 : 5])
                rotate([0, 0, k * 60 + 18]) translate([r * we_rndr(k + 1, 0.28, 0.52), 0, r * we_rndr(k + 9, 0.16, 0.34)])
                    we_boxc([r * 0.28, r * 0.24, 0.42]);
            translate([0, 0, r * 0.45]) cylinder(r = r * 0.255, h = 0.45, $fn = 10);
        }
        // 测地线网格骨穹顶（12 经肋 + 4 纬环 + 交替对角斜拉肋）
        we_m_plate([0.52, 0.56, 0.61], s = 2.0, rows = 1, cols = 2, chip = 0.05, frost = 0.14, seed = 155)
        {
            for (k = [0 : 11])
                rotate([0, 0, k * 30])
                    for (j = [0 : 4])
                    {
                        a0 = j * 18;
                        a1 = (j + 1) * 18;
                        we_link([r * cos(a0), 0, 4.6 + r * 0.78 * sin(a0)],
                                [r * cos(a1), 0, 4.6 + r * 0.78 * sin(a1)], 0.20, 6);
                        if (j < 4)
                            we_link([r * cos(a0), 0, 4.6 + r * 0.78 * sin(a0)],
                                    [r * cos(a1) * cos(30), r * cos(a1) * sin(30), 4.6 + r * 0.78 * sin(a1)], 0.10, 4);
                    }
            for (j = [1 : 4])
                translate([0, 0, 4.6 + r * 0.78 * sin(j * 18)])
                    rotate_extrude($fn = 24) translate([r * cos(j * 18), 0, 0]) square([0.36, 0.30], center = true);
            // 穹顶顶部通气圆顶环与环境传感器柱
            translate([0, 0, 4.45 + r * 0.78]) cylinder(r1 = r * 0.18, r2 = r * 0.13, h = 0.95, $fn = 12);
        }
        // 半透明保温防冻穹壳（shadow = false：让内部暖光与外部天光穿透，不再是漏风铁笼子！）
        we_m_cabglass()
            translate([0, 0, 4.6]) scale([1.0, 1.0, 0.78])
                difference()
                {
                    sphere(r = r - 0.12, $fn = 24);
                    translate([0, 0, -r]) we_boxc([r * 2.4, r * 2.4, r * 2.0]);
                }
        // 穹顶顶部航空红灯（带护笼）+ 门斗积雪
        translate([0, 0, 5.40 + r * 0.78]) we_beacon_lamp(r = 0.42, c = we_LAMP_RED(), e = 24.0);
        we_m_snow(we_SNOW(), s = 2.0)
        {
            translate([0, -r - 1.35, 3.88]) scale([1.8, 1.5, 0.18]) sphere(r = 1, $fn = 10);
            translate([0, r + 1.2, 0]) scale([r * 0.65, 2.2, 1.1]) sphere(r = 1, $fn = 10);
        }
    }
}

// 北侧工业区厂房单元（坑北缘到发动机基座之间）：现浇混凝土基座 + 瓦楞/错缝钢主厂房 + 壁柱 + 带环储罐 + 回火烟囱 + 管廊
module we_bldg_plant(seed = 1)
{
    q = abs(round(seed)) % 4 + 1;
    w = we_rndr(q + 1, 26, 44);
    d = we_rndr(q + 2, 18, 30);
    h = we_rndr(q + 3, 12, 26);
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 4.2)
        {
            we_slab([w, d, h * 0.35]);
            for (x = [-w * 0.45 : w * 0.225 : w * 0.46], sy = [-1, 1])
                translate([x, sy * (d * 0.5 + 0.22), 0]) we_slab([0.9, 0.5, h]);
        }
        we_m_cladding([0.27,0.30,0.34],8.6)
        {
            translate([0, 0, h * 0.35]) we_slab([w - 0.1, d - 0.1, h * 0.65]);
            for (k = [0 : 3])
                translate([-w * 0.375 + k * w * 0.25, 0, h]) we_slab([w * 0.23, d, 2.6]);
        }
        we_m_cladding([0.41,0.44,0.47],6.7)
        {
            // 双立式加强环储罐 + 罐顶联络走桥
            for (k = [0 : 1])
            {
                tx = w * 0.5 + 9 + k * 13;
                translate([tx, d * 0.1, 0]) cylinder(r = 5.5, h = h * 0.9, $fn = 16);
                for (z = [h * 0.3, h * 0.6, h * 0.88])
                    translate([tx, d * 0.1, z]) cylinder(r = 5.68, h = 0.36, $fn = 16);
            }
            translate([w * 0.5 + 15.5, d * 0.1, h * 0.92]) we_boxc([13.0, 1.4, 0.24]);
            // 前方架空管廊（双大管 + H 门架）
            for (sy = [-0.55, 0.55])
                translate([0, -d * 0.5 - 4 + sy, h * 0.55 + 0.6]) rotate([0, 90, 0]) cylinder(r = 0.46, h = w + 24, center = true, $fn = 8);
            for (px = [-w * 0.5 : 8 : w * 0.5 + 12])
            {
                translate([px, -d * 0.5 - 4, h * 0.55]) we_boxc([0.55, 2.4, 0.55]);
                for (sy = [-1.0, 1.0])
                    translate([px, -d * 0.5 - 4 + sy, 0]) we_slab([0.55, 0.55, h * 0.55]);
            }
        }
        // 高温排烟囱（回火耐热钢 + 警示箍环 + 顶带笼红灯）
        we_m_heat(4.0, seed = q % 3)
            translate([-w * 0.32, d * 0.25, h]) cylinder(r1 = 1.85, r2 = 1.32, h = h * 1.1, $fn = 12);
        we_m_paint([0.55, 0.18, 0.10])
            translate([-w * 0.32, d * 0.25, h * 1.85]) cylinder(r = 1.52, h = 1.6, $fn = 12);
        we_m_snow(we_SNOW(), s = 3.2)
        {
            translate([0, 0, h + 2.62]) we_boxc([w * 0.98, d * 0.96, 0.4]);
            for (k = [0 : 1])
                translate([w * 0.5 + 9 + k * 13, d * 0.1, h * 0.9]) cylinder(r = 5.55, h = 0.48, $fn = 14);
        }
        c = we_service_color(q);
        for (a=[0,180]) rotate([0,0,a]) translate([0,-d/2,0])
        {
            for (i=[0:3])
            {
                x = (i-1.5)*w*0.225;
                translate([x,-0.08,h+1.21]) we_air_intake(w*0.18,1.95,7);
                for (z=[h-2.35:-5.2:5.6])
                    translate([x,-0.09,z]) we_shift_windows(w*0.225-1.47,3,q+i*7+round(z)+a,2.05);
                if (i==1) translate([x,0,0]) we_airlock(c);
                else translate([x,-0.13,2.34]) we_air_intake(w*0.16,2.7,9);
            }
            translate([0,-0.73,0]) we_heat_pair(h+1.52,c);
            we_m_cladding(c) translate([0,-0.31,h]) we_boxc([w+0.3,0.65,0.55]);
        }
        for (i=[-1,1]) translate([i*w/2,0,0]) rotate([0,0,i*90])
        {
            translate([d*0.23,-0.41,0]) we_access_ladder(h+2.52);
            translate([-d*0.12,-0.21,h-2.8]) we_service_id(str("P-",10+we_rnd(q,85)),6.42,3.32,c);
            for (k=[-1,0,1]) translate([k*d*0.16-d*0.12,-0.12,h*0.41]) we_air_intake(d*0.14,h*0.41,13);
        }
        for (k=[0,1])
            translate([w/2+9+k*13,d*0.1,0]) we_tank_service(5.5,h*0.9,c,str("S",k+1));
        we_m_paint(we_HAZARD())
            for (i=[-1,1]) translate([w/2+15.5,d*0.1+i*0.68,h*0.92])
            {
                for (x=[-6:2:6]) translate([x,0,0]) we_slab([0.08,0.08,1.26]);
                for (z=[0.64,1.22]) translate([0,0,z]) we_boxc([13,0.07,0.07]);
            }
        we_m_grime()
            for (x=[-w/2:8:w/2+12], i=[-1,1])
            {
                translate([x,-d/2-4+i*0.55,h*0.55+0.6]) rotate([0,90,0]) cylinder(r=0.55,h=0.22,$fn=10);
                we_link([x,-d/2-4+i,h*0.55-2.6],[x+(x>w/2+9 ? -2.6 : 2.6),-d/2-4+i*0.55,h*0.55+0.6],0.13,4);
            }
        translate([-w * 0.32, d * 0.25, h * 2.10]) we_beacon_lamp(r = 0.45, c = we_LAMP_RED(), e = 24.0);
    }
}

// 发动机基座巨构城（一个扇区；局部原点 = 发动机中心）：环带上层层叠叠的工业巨块，
//   越靠塔身越高，朝外立面带成排冷白/暖橙窗光与红色航空灯（参考帧 t≈21-24 s 的"钢铁城市"）。
//   按 3 档高度 × 4 套变体 = 12 套原型实例化，避免 4 片扇区各自打平出巨型独立网格。
module we_mega_city_block_proto(tier = 0, var = 0, collision = "none")
{
    bw = 30;
    bd = 26;
    hh = tier == 0 ? 24 : tier == 1 ? 64 : 130;
    sd = tier * 97 + var * 31 + 11;
    ox = we_rndr(sd + 4, -4.5, 4.5);
    oy = we_rndr(sd + 5, -2.5, 2.5);
    hu = hh * we_rndr(sd + 6, 0.16, 0.36);
    gk_flatten()
    {
        // 立面印花：楼板带 + 窗格（深色光滑玻璃），色调逐变体略有不同
        we_m_facade(var % 3 == 0 ? [0.25, 0.26, 0.27] : [0.19, 0.21, 0.24], s = 12,
                    floors = 3, bays = 4, seed = var)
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
        we_m_plate([0.24, 0.25, 0.27], s = 4, rows = 2, cols = 2, chip = 0.05, frost = 0.3, seed = var)
            for (c = [0 : 2])
            {
                cx = (we_rnd(sd + 20 + c, 2) * 2 - 1) * bw * 0.33;
                cy = (c % 2 == 0 ? -1 : 1) * bd * 0.30;
                translate([cx, cy, hh]) we_slab([we_rndr(sd + 23 + c, 3, 6.5), we_rndr(sd + 26 + c, 2.5, 5), we_rndr(sd + 29 + c, 1.4, 3.2)]);
            }
        if (var != 2)
            we_m_heat(6, seed = var % 3)
                translate([-ox * 0.4 + bw * 0.12, -bd * 0.12, hh]) cylinder(r = we_rndr(sd + 16, 0.8, 1.6), h = we_rndr(sd + 17, 5, 12), $fn = 10);
        if (var % 2 == 0)
            we_m_plate([0.30, 0.31, 0.32], s = 5, rows = 1, cols = 2, chip = 0.04, frost = 0.3, seed = 7)
                translate([bw * 0.25, bd * 0.08, hh + 2.4]) rotate([0, 90, 0]) cylinder(r = 2.0, h = bw * 0.3, center = true, $fn = 12);
        if (var < 2)
            we_m_grime([0.13, 0.14, 0.15], s = 6.0)
                translate([0, -bd * 0.5 - 3, hh * 0.6]) rotate([0, 90, 0])
                    cylinder(r = 2.2, h = bw + 18, center = true, $fn = 8);
        we_m_emit(var == 3 ? we_LAMP_WARM() : [0.80, 0.90, 1.0], e = 8.0)
        {
            for (z = [6 : 9 : hh - 4])
                if (we_rnd(sd + z, 100) < 70)
                    translate([0, bd * 0.5 + 0.1, z]) we_boxc([bw * we_rndr(sd + z + 1, 0.35, 0.85), 0.25, 1.1]);
        }
        if (tier >= 1)
            we_m_emit(we_LAMP_RED(), e = 28.0)
                translate([ox, oy, hh + hu + 1.2]) sphere(r = 1.2, $fn = 6);
    }
}

module we_mega_engine_city(a0 = -150, a1 = -30, r0 = 470, r1 = 760, seed = 1, collision = "none")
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
            tier = hh < 42 ? 0 : hh < 95 ? 1 : 2;
            base_h = tier == 0 ? 24 : tier == 1 ? 64 : 130;
            rotate([0, 0, a]) translate([rr, 0, -6]) rotate([0, 0, 90])
                scale([bw / 30, bd / 26, hh / base_h])
                    we_mega_city_block_proto(tier = tier, var = we_rnd(sd + 12, 4), collision = collision);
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

// Polar service buildings. Local +Z is up, -Y faces the street.
// Share finishes across the district. Vary assemblies, not the texture seed per instance.
function we_service_color(seed) = [[0.63,0.22,0.075], [0.13,0.34,0.38], [0.72,0.44,0.10], [0.38,0.17,0.12]][we_rnd(seed + 61, 4)];

// Baked enamel: exposed zinc on the cut edges, dark runoff under seams.
// Keep drift snow on ledges as geometry rather than stamping it onto vertical walls.
module we_m_cladding(c = we_ARMOR(), scale_m = 5.4)
{
    edge = tx_course(3, 2, 0, 41, "edge");
    seam = tx_step(tx_invert(edge), 0.984);
    grain = tx_fbm(28, 22, 3, 13);
    drip = tx_smoothstep(tx_fbm(32, 3, 3, 17), 0.48, 0.79);
    wear = tx_mul(tx_step(tx_invert(edge), 0.94), tx_step(grain, 0.57));
    paint = tx_mul(tx_palette(0, we_ARMOR()), tx_add(0.80, tx_mul(tx_course(3, 2, 0, 41, "rand"), 0.16),
                   tx_mul(grain, 0.15)), tx_invert(tx_mul(drip, 0.23)));
    coat = tx_surface(tx_select(seam, tx_mul(paint, 0.34), tx_select(wear, tx_palette(1, [0.47,0.47,0.45]), paint)),
                      height = tx_select(seam, 0.10, tx_add(0.62, tx_mul(grain, 0.07))),
                      rough = tx_select(wear, 0.39, tx_add(0.62, tx_mul(drip, 0.28))),
                      metal = tx_select(wear, 0.91, 0.08), tilt = 9, blur = 1);
    gk_material([1,1,1], roughness = 1, metalness = 1)
        gk_texture(coat, palette = [c, [0.47,0.47,0.45]], scale = scale_m) children();
}

// Stencilled service number on a replaceable enamel fascia.
module we_service_id(code = "H-03", w = 3.8, h = 1.1, c = we_ARMOR())
{
    we_m_cladding(c) we_boxc([w, 0.14, h]);
    we_m_paint([0.86,0.84,0.73])
        translate([0,-0.081,0]) rotate([90,0,0]) linear_extrude(height = 0.018)
            text(code, size = min(h * 0.55, w / (len(code) * 1.15)), halign = "center", valign = "center");
    we_m_metal(r = 0.42)
        for (x = [-1,1], z = [-1,1])
            translate([x * (w / 2 - 0.10), -0.085, z * (h / 2 - 0.09)])
                rotate([90,0,0]) cylinder(r = 0.036, h = 0.035, $fn = 6);
}

module we_air_intake(w = 2.6, h = 1.6, n = 6)
{
    we_m_hose() we_boxc([w,0.18,h]);
    we_m_metal([0.32,0.35,0.36], r = 0.51)
        for (i = [0:n-1])
            translate([0,-0.15,((i + 0.5) / n - 0.5) * h])
                rotate([28,0,0]) we_boxc([w - 0.12,0.20,h * 0.52 / n]);
}

// Deep framed windows. Some panes are insulated for the winter, others are on the night shift.
module we_shift_windows(w = 6, n = 3, seed = 1, h = 1.5, occupied = true)
{
    pitch = w / n;
    we_m_grime(we_STEELD(), s = 2.8) we_boxc([w + 0.14,0.28,h + 0.20]);
    for (i = [0:n-1])
        translate([(i + 0.5) * pitch - w / 2, -0.155, 0])
        {
            state = we_rnd(seed * 137 + i * 17, 10);
            if (state < 2)
                we_m_cladding(state == 0 ? we_ARMOR() : we_STEELD())
                    we_boxc([pitch - 0.12,0.14,h]);
            else
            {
                we_m_curtain([0.056,0.095,0.122]) we_boxc([pitch - 0.12,0.05,h]);
                if (occupied && state >= 6)
                    we_m_emit(state == 9 ? [0.53,0.74,0.85] : [1,0.57,0.26], e = state == 7 ? 1.6 : 0.72)
                        translate([0,-0.04,0.08]) we_boxc([pitch - 0.20,0.05,h * 0.73]);
                we_m_metal(we_STEELD(), r = 0.46)
                    translate([0,-0.09,0]) we_boxc([0.066,0.13,h]);
            }
        }
    we_m_metal(we_STEELD(), r = 0.50)
    {
        translate([0,-0.25,h * 0.22]) we_boxc([w,0.12,0.065]);
        translate([0,-0.16,h / 2 + 0.14]) we_boxc([w + 0.38,0.59,0.11]);
    }
    we_m_snow() translate([-w * 0.08,-0.18,h / 2 + 0.22]) we_boxc([w * 0.82,0.46,0.10]);
}

// Insulated hot-water supply & return. Steel bands and wall penetrations.
module we_heat_pair(h = 6, c = we_HAZARD())
{
    for (i = [-1,1])
    {
        x = i * 0.245;
        we_m_metal([0.46,0.49,0.51], r = 0.35)
        {
            we_link([x,0,0.24], [x,0,h], 0.155, 10);
            we_link([x,0,h-0.10], [x,0.72,h-0.10], 0.16, 10);
        }
        we_m_grime()
            for (z = [0.52:2.4:h-0.3])
            {
                translate([x,0,z]) cylinder(r = 0.19, h = 0.11, $fn = 10);
                translate([x,0.25,z]) we_boxc([0.13,0.54,0.10]);
            }
        we_m_paint(i < 0 ? c : [0.17,0.38,0.47])
            for (z = [1.5, h - 0.52]) translate([x,0,z]) cylinder(r = 0.163, h = 0.27, $fn = 10);
    }
}

module we_airlock(c = we_ARMOR())
{
    we_m_cladding(c) translate([0,-0.42,1.54]) gk_round_box([2.85,1.05,3.08], r = 0.14, segs = 1);
    we_m_hose() translate([0,-0.965,1.39]) we_boxc([1.92,0.12,2.50]);
    we_m_cladding(we_STEELD())
    {
        for (s = [-1,1]) translate([s * 0.436,-1.05,1.39]) we_boxc([0.835,0.11,2.34]);
        translate([0,-0.77,3.05]) we_boxc([3.20,1.78,0.17]);
        translate([0,-1.27,0.09]) we_boxc([2.75,0.74,0.18]);
    }
    we_m_snow() translate([-0.17,-0.82,3.19]) we_boxc([2.78,1.50,0.16]);
    we_m_metal(r = 0.32)
        for (s = [-1,1])
        {
            translate([s * 0.15,-1.15,1.22]) we_boxc([0.06,0.10,0.45]);
            for (z = [0.48,2.25]) translate([s * 0.88,-1.11,z]) we_boxc([0.26,0.13,0.12]);
        }
    we_m_hazard(0.58) translate([0,-1.115,0.51]) we_boxc([1.62,0.04,0.18]);
    we_m_emit(we_LAMP_WARM(), e = 3.2)
    {
        for (s = [-1,1]) translate([s * 0.43,-1.12,1.91]) we_boxc([0.49,0.04,0.31]);
        translate([0,-1.10,2.81]) we_boxc([1.26,0.14,0.11]);
    }
}

// Access ladder with bolted stand-offs and a partial safety cage. Local Y is wall normal.
module we_access_ladder(h = 9)
{
    n = ceil(h / 0.35);
    we_m_metal([0.36,0.38,0.39], r=0.43)
    {
        for (x=[-0.32,0.32]) translate([x,0,0]) we_slab([0.08,0.10,h+0.94]);
        for (i=[1:n]) translate([0,0,i*h/n]) we_boxc([0.65,0.074,0.065]);
        for (z=[0.65:2.2:h], x=[-0.32,0.32]) translate([x,0.20,z]) we_boxc([0.09,0.48,0.11]);
    }
    we_m_paint(we_HAZARD())
    {
        for (z=[2.45:1.65:h+0.82])
            for (i=[0:5])
                we_link([0.48*cos(i*30),-0.72*sin(i*30),z],[0.48*cos(i*30+30),-0.72*sin(i*30+30),z],0.043,4);
        for (a=[60,120]) translate([0.48*cos(a),-0.72*sin(a),2.45]) we_slab([0.05,0.05,h-1.6]);
    }
}

module we_tank_service(r = 3, h = 10, color = we_HAZARD(), code = "T01")
{
    we_m_cladding(color, 4.4) translate([0,0,h*0.69]) cylinder(r=r+0.04,h=0.64,$fn=16);
    translate([0,-r-0.09,h*0.53]) we_service_id(code, min(3.6,r),1.26,color);
    rotate([0,0,-34]) translate([0,-r-0.37,0]) we_access_ladder(h+0.36);
    // External sight glass, float and two isolating flanges.
    rotate([0,0,34]) translate([0,-r-0.26,0])
    {
        we_m_grime() translate([0,0,1]) we_slab([0.42,0.30,h-1.8]);
        we_m_paint([0.77,0.75,0.63]) translate([0,-0.17,1.15]) we_slab([0.23,0.06,h-2.12]);
        we_m_paint(color) translate([0,-0.22,h*0.47]) we_boxc([0.34,0.08,0.43]);
        we_m_metal(r=0.33)
            for (z=[1,h-0.80]) translate([0,-0.28,z]) rotate([-90,0,0]) cylinder(r=0.29,h=0.61,$fn=10);
    }
}

// Ribbed ceramic bushing and crimped metal top.
module we_porcelain(h = 1.4)
{
    gk_material([0.41,0.57,0.57],roughness=0.17,metalness=0)
    {
        cylinder(r=0.12,h=h,$fn=8);
        for (i=[1:5]) translate([0,0,i*h/6]) cylinder(r1=0.245,r2=0.14,h=0.10,$fn=8);
    }
    we_m_metal([0.52,0.39,0.23],r=0.34)
        translate([0,0,h-0.11]) cylinder(r=0.15,h=0.22,$fn=8);
}

// Static wind shear. Shared puff normals soften intersections on opaque render paths.
module we_boiler_vent(seed = 1)
{
    gk_crease(70) gk_puff_normals(strength=0.92,upBias=0.45)
        gk_material([0.62,0.67,0.73],roughness=1,emission=1.08,shadow=false)
            for (k=[0:18], j=[-1,1])
            {
                t = k/18;
                a = we_rnd(seed+k*13+j,360);
                radius = (0.52+1.38*t)*(1-0.88*pow(t,4))*(0.64+0.48*we_rndf(seed+k+j));
                translate([t*t*8+cos(a)*radius*0.62,t*4+sin(a)*radius*0.79,0.39+5*t+sin(470*t)*0.28])
                    rotate([0,10+58*t,0]) scale([radius,radius*0.80,radius+0.52]) sphere(r=1,$fn=10);
            }
}

// 第五轮鞍座，局部中心 x = -3.45，承载面 z = 1.84。
module we_part_saddle(collision = "none")
{
    gk_flatten()
    {
        we_m_paint([0.13,0.16,0.19])
        {
            for (s = [-1,1]) translate([-2.23,s*0.73,1.53]) we_boxc([4.60,0.20,0.26]);
            translate([-3.45,0,1.68]) we_boxc([1.52,1.78,0.12]);
        }
        we_m_chrome()
            translate([-3.45,0,1.75]) linear_extrude(height=0.09)
                polygon([[-0.98,-0.86],[0.30,-0.86],[0.84,-0.42],[0.84,0.42],[0.30,0.86],[-0.98,0.86],[-0.10,0.13],[0.10,0],[ -0.10,-0.13]]);
        we_m_paint(we_HAZARD())
            for (s = [-1,1], x = [-3.94,-3.51,-3.08])
                translate([x,s*0.90,1.68]) we_boxc([0.22,0.05,0.13]);
    }
}

// Optional bolt-on kits. Mounting origins match we_part_chassis.
module we_aux_lamps(collision = "none")
{
    gk_flatten()
    {
        we_m_metal([0.12,0.14,0.17],r=0.35)
        {
            translate([4.34,0,4.11]) we_boxc([0.16,3.02,0.11]);
            for (s=[-1,1]) translate([4.34,s*1.33,3.94]) we_boxc([0.15,0.13,0.4]);
        }
        for (y=[-1.19,-0.72,-0.25,0.25,0.72,1.19])
        {
            we_m_metal([0.2,0.22,0.23],r=0.3)
                translate([4.22,y,4.33]) rotate([0,90,0]) cylinder(r=0.226,h=0.3,$fn=16);
            we_m_emit([1,0.39,0.055],e=15)
                translate([4.52,y,4.33]) rotate([0,90,0]) cylinder(r=0.182,h=0.02,$fn=16);
        }
    }
}

module we_aux_guard(collision = "none")
{
    gk_flatten()
    {
        we_m_plate([0.12,0.15,0.17],s=1.4,chip=0.14,frost=0.03)
        {
            for (s=[-1,1])
            {
                translate([6.03,s*0.65,1.02]) we_boxc([0.64,0.22,0.27]);
                translate([6.28,s*0.65,1.66]) rotate([0,-9,0]) we_boxc([0.23,0.18,1.68]);
                translate([6.26,s*1.76,1.52]) we_boxc([0.17,0.16,0.95]);
            }
            for (z=[1.04,1.93,2.35])
                translate([6.26,0,z]) rotate([90,0,0]) cylinder(r=0.084,h=z>2?1.42:3.64,center=true,$fn=10);
        }
        we_m_paint(we_HAZARD())
            for (s=[-1,1],z=[1.2,1.52,1.84]) translate([6.26,s*1.76,z]) we_boxc([0.19,0.18,0.13]);
    }
}

module we_aux_rack(collision = "none")
{
    gk_flatten()
    {
        we_m_metal([0.13,0.16,0.17],r=0.42)
        {
            for (x=[2.65,3.8]) translate([x,0,3.99]) we_boxc([0.12,3.05,0.12]);
            translate([3.22,0,4.08]) we_boxc([1.42,3.11,0.09]);
            for (s=[-1,1]) translate([3.22,s*1.51,4.21]) we_boxc([1.42,0.10,0.23]);
        }
        for (s=[-1,1])
        {
            we_m_plate([0.73,0.18,0.04],s=0.8,chip=0.06,frost=0.06)
                translate([3.22,s*0.69,4.39]) gk_round_box([1.27,1.28,0.52],r=0.08,segs=2);
            we_m_paint([0.11,0.12,0.12])
                for (x=[2.84,3.59]) translate([x,s*0.69,4.39]) we_boxc([0.09,1.33,0.56]);
            we_m_paint([0.89,0.91,0.88])
                for (a=[0,90]) translate([3.22,s*0.69,4.66]) rotate([0,0,a]) we_boxc([0.13,0.5,0.02]);
        }
    }
}
