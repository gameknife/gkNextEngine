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
        // 主胎体
        we_m_rubber()
        {
            rotate([90, 0, 0]) cylinder(r = 0.81, h = 0.56, center = true, $fn = 14);
            // 10 块深齿雪地防滑胎块（近景看胎清晰可读转动，外径恰好 0.85 m -> zMin = 0.00）
            for (k = [0 : 9])
            {
                rotate([0, k * 36, 0])
                    translate([0, 0, 0.81]) we_boxc([0.24, 0.58, 0.08]);
            }
        }
        // 重型钢圈与防滑冰链外环
        we_m_steel(we_STEEL(), s = 1.2)
            rotate([90, 0, 0]) cylinder(r = 0.48, h = 0.60, center = true, $fn = 12);
        // 外侧轮边减速器盖帽（朝外侧偏移）
        we_m_paint(we_HAZARD())
            translate([0, side * 0.29, 0])
                rotate([90, 0, 0]) cylinder(r = 0.22, h = 0.08, center = true, $fn = 8);
    }
}

module we_part_flint_core(collision = "none")
{
    // 梯形外扩重型矿斗（装满深黑高能矿石）+ 中央嵌入冰蓝火石核心（兼顾视频运矿巨卡剪影与火石任务）
    gk_flatten()
    {
        // 梯形外扩装甲料斗与斜肋加强筋
        we_m_steel(we_STEELD(), s = 2.0)
        {
            translate([-2.05, 0, 1.62]) we_boxc([5.60, 2.75, 0.34]);
            for (sy = [-1, 1])
            {
                translate([-2.05, sy * 1.48, 2.52]) rotate([sy * -16, 0, 0]) we_boxc([5.75, 0.18, 1.78]);
                for (dx = [-4.45, -3.25, -2.05, -0.85, 0.35])
                    translate([dx, sy * 1.56, 2.52]) rotate([sy * -16, 0, 0]) we_boxc([0.22, 0.24, 1.82]);
            }
            translate([-4.85, 0, 2.52]) rotate([0, -14, 0]) we_boxc([0.22, 3.30, 1.72]);
            translate([0.72, 0, 2.52]) we_boxc([0.22, 3.15, 1.72]);
        }
        // 货厢两侧与尾部暖橙示廓警示灯
        we_m_emit(we_LAMP_WARM(), e = 16.0)
        {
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
        // 堆满斗厢的深黑块状高能重元素矿石
        we_m_frost([0.11, 0.12, 0.14], s = 1.6)
        {
            translate([-2.05, 0, 2.68]) we_boxc([5.25, 2.75, 1.25]);
            for (k = [0 : 6])
                translate([-4.2 + k * 0.72, ((k % 3) - 1) * 0.55, 3.35 + (k % 2) * 0.18])
                    rotate([12 * k, 18 * k, 35 * k]) scale([0.95, 0.85, 0.55]) sphere(r = 0.65, $fn = 7);
        }
        // 嵌入料斗中央的标志性冰蓝火石核心反应堆（顶部透出冷蓝光芒）
        we_m_emit(we_FLINT_GLW(), e = 22.0)
            translate([-2.05, 0, 3.45]) rotate([0, 90, 0]) cylinder(r = 0.36, h = 2.35, center = true, $fn = 10);
    }
}

module we_part_chassis(collision = "none")
{
    gk_flatten()
    {
        // 主大梁纵梁 + 重型底盘装甲护板 + 轮拱护泥板
        we_m_steel(we_ARMORD(), s = 2.6)
        {
            translate([0.0, 0, 1.18]) we_boxc([10.9, 2.25, 0.56]);
            // 后部重型平板车架与侧边防撞裙梁
            translate([-1.95, 0, 1.48]) we_boxc([6.45, 3.30, 0.24]);
            // 两侧工具箱 / 油箱（轴2与轴3之间）
            for (sy = [-1.42, 1.42])
                translate([0.0, sy, 1.02]) we_boxc([1.75, 0.52, 0.62]);
            // 前重型破冰保险杠 + 绞盘滚筒壳
            translate([5.62, 0, 1.14]) we_boxc([0.62, 3.40, 0.72]);
            translate([5.86, 0, 1.12]) rotate([90, 0, 0]) cylinder(r = 0.24, h = 1.05, center = true, $fn = 10);
            // 后重型拖挂保险杠
            translate([-5.42, 0, 1.16]) we_boxc([0.48, 3.32, 0.58]);
            // 左右轮眉护板（避开8只巨轮）
            for (sy = [-1.58, 1.58])
            {
                translate([2.68, sy, 1.88]) we_boxc([4.75, 0.66, 0.14]);
                translate([-2.68, sy, 1.88]) we_boxc([4.75, 0.66, 0.14]);
            }
        }

        // 前置斜装甲重型驾驶室（《流浪地球》CN171-11 标志性楔形车头；上舱采用通透 A/B 柱框架，支持 C 键真实坐进驾驶室透视前方雪原与球形方向盘！）
        we_m_armor(we_ARMOR(), s = 2.4)
        {
            // 驾驶室主体下段（腰线以下装甲壳）
            translate([3.25, 0, 2.02]) we_boxc([4.20, 3.36, 1.20]);
            // 驾驶室后围墙 + 顶棚 + 防雪额檐
            translate([1.42, 0, 3.16]) we_boxc([0.46, 3.18, 1.12]);
            translate([2.98, 0, 3.68]) we_boxc([3.58, 3.20, 0.22]);
            translate([4.72, 0, 3.64]) we_boxc([0.48, 3.18, 0.16]);
            // 两侧 A 柱 / B 柱与窗台，留出宽阔通透的前风挡与侧窗视野
            for (sy = [-1.52, 1.52])
            {
                translate([4.48, sy, 3.12]) rotate([0, 12, 0]) we_boxc([0.22, 0.20, 1.06]);
                translate([2.82, sy, 3.12]) we_boxc([0.24, 0.20, 1.02]);
            }
            // 前机盖楔形斜坡装甲
            translate([5.02, 0, 1.98]) rotate([0, 24, 0]) we_boxc([1.15, 3.16, 0.80]);
            // 车后双侧防翻滚龙门架与竖向排气管
            for (sy = [-1.42, 1.42])
            {
                translate([0.85, sy, 2.68]) we_boxc([0.36, 0.36, 2.25]);
                translate([-4.95, sy, 2.35]) we_boxc([0.32, 0.32, 1.65]);
            }
            translate([0.85, 0, 3.74]) we_boxc([0.36, 3.18, 0.26]);
        }

        // 车厢内标志性球形方向盘 + 操控立柱 + 琥珀仪表台微光（C 键驾驶室第一人称视角核心构图）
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

        // 双前大灯 + 车顶双远光探照灯 + 顶部频闪警告灯 + 红色双尾灯
        we_m_emit(we_LAMP_COLD(), e = 56.0)
        {
            translate([5.86, -1.08, 1.42]) we_boxc([0.14, 0.64, 0.32]);
            translate([5.86, 1.08, 1.42]) we_boxc([0.14, 0.64, 0.32]);
            translate([4.52, -0.88, 3.84]) we_boxc([0.28, 0.44, 0.28]);
            translate([4.52, 0.88, 3.84]) we_boxc([0.28, 0.44, 0.28]);
        }
        we_m_emit(we_LAMP_WARM(), e = 24.0)
            translate([3.20, 0.0, 3.88]) cylinder(r = 0.14, h = 0.20, $fn = 8);
        we_m_emit(we_LAMP_RED(), e = 18.0)
        {
            translate([-5.66, -1.24, 1.32]) we_boxc([0.10, 0.42, 0.20]);
            translate([-5.66, 1.24, 1.32]) we_boxc([0.10, 0.42, 0.20]);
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
    gk_flatten()
    {
        // 底盘与车头
        we_m_steel(we_ARMORD(), s = 2.4)
            translate([0.0, 0, 0.96]) we_boxc([8.4, 2.35, 0.48]);
        we_m_paint(we_TANKER())
            translate([2.95, 0, 1.98]) we_boxc([2.25, 2.48, 1.62]);
        we_m_glass()
            translate([4.06, 0, 2.28]) we_boxc([0.12, 2.08, 0.68]);
        // 大型圆筒极地油罐（高可视橙 + 极地白带）
        we_m_paint(we_TANKER())
            translate([-1.35, 0, 2.15]) rotate([0, 90, 0]) cylinder(r = 1.05, h = 5.45, center = true, $fn = 14);
        we_m_paint(we_TANKERW())
        {
            translate([-1.35, 0, 2.15]) rotate([0, 90, 0]) cylinder(r = 1.07, h = 1.45, center = true, $fn = 14);
            translate([-1.35, 0, 3.24]) we_boxc([4.4, 0.95, 0.14]);
        }
        // 6 只重型车轮（底面 z = 0）
        we_m_rubber()
        {
            for (ax = [2.85, -0.95, -2.85], sy = [-1.22, 1.22])
                translate([ax, sy, 0.68]) rotate([90, 0, 0]) cylinder(r = 0.68, h = 0.46, center = true, $fn = 12);
        }
        // 暖橙色补给信标灯（远距离引导南线玩家）
        we_m_emit(we_LAMP_WARM(), e = 26.0)
        {
            translate([2.95, 0, 2.94]) cylinder(r = 0.18, h = 0.24, $fn = 8);
            translate([-3.65, 0, 3.42]) cylinder(r = 0.16, h = 0.22, $fn = 8);
        }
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
module we_prop_crane(h = 46, jib = 34, yaw = 0, winch = true)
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
        // 旋转上塔顶 + 斜仰吊臂 + 平衡配重 + 垂吊钢索
        rotate([0, 0, yaw])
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
                // 垂吊起吊钢索与吊钩
                translate([jib * 0.78, 0, h * 0.62]) we_boxc([0.16, 0.16, h * 0.82]);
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
        }
    }
}

// Beat 3 (t=9-18s): 超巨型斗轮挖掘机（Bucket-Wheel Excavator，视频核心巨物！）
//   scale_k    : 整机缩放（矿坑主机 1.6 ≈ 履带高 10 m、拱门净空 15 m、斗轮直径 40 m）
//   boom_pitch : 斗轮长臂仰角（度），斗轮毂始终落在长臂 90% 处
//   slew       : 上部回转体（长臂 + 配重 + 主塔）相对履带底盘的回转角；履带隧道始终沿局部 +X，
//                镜头可贴地沿 +X 从两排履带之间穿过，同时从侧面看到长臂剪影。
module we_mega_bwe(scale_k = 1.0, boom_pitch = 26, slew = 0, collision = "none")
{
    p = boom_pitch;
    bl = 68.0;
    pv = [1.4, 0, 20.1];
    dir = [cos(p), 0, sin(p)];
    bc = pv + dir * (bl * 0.5);
    wc = pv + dir * (bl * 0.905);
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
            rotate([0, 0, slew])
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
                // 3. 顶端超巨型 16 齿旋转斗轮（直径 25 m）
                translate(wc)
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
                }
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
}

// Beat 4 (t=18-23s): 巨型矿石斜坡传送带通道（带醒目双排红/蓝导引灯带，沿 +Y 上坡直通行星发动机）
//   pier：桥墩从局部原点向下伸出的深度（坑内斜坡段默认 14 m 即没入坑底；架空平段按离地高度加大）
module we_bldg_conveyor(length = 240, slope = 12, pier = 14, winch = true)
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
module we_mega_nozzle(collision = "none")
{
    gk_flatten()
    {
        // 1. 外围重型深钢环形喷口壁（直径 548 m）。井口高出炉膛约 155 m：参考片里斜俯视时远侧的橙色内壁
        //    与炉膛几乎一样高，喷口是一口深井而不是浅盘
        we_m_steel(we_STEELD(), s = 48.0)
        {
            translate([0, 0, 35]) difference()
            {
                cylinder(r = 274, h = 170, center = true, $fn = 36);
                cylinder(r = 232, h = 186, center = true, $fn = 36);
            }
            // 内壁 36 条竖向深钢散热导流隔板（与炽橙壁面形成清晰明暗条纹！）
            for (k = [0 : 35])
                rotate([0, 0, k * 10])
                    translate([228, 0, 40]) we_boxc([10, 6.5, 156]);
        }
        // 2. 内部深红熔融炉膛底盘（压低亮度避免过曝，突出 12 道辐射桁架剪影！）
        we_m_emit([0.92, 0.28, 0.08], e = 1.6)
            translate([0, 0, -34]) cylinder(r = 232, h = 14, $fn = 32);
        // 3. 喷口内壁炙热珊瑚橙热辐射内衬（参考片远侧内壁是偏红的橙，不是金黄）
        we_m_emit([0.95, 0.40, 0.22], e = 2.0)
        {
            translate([0, 0, 40]) difference()
            {
                cylinder(r = 231, h = 150, center = true, $fn = 36);
                cylinder(r = 226, h = 158, center = true, $fn = 36);
            }
        }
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
        // 5b. 炉膛各处向上喷出的成簇细等离子光丝（参考帧 t≈26-29 s：俯视喷口时一根根淡紫白光柱迎面射来）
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
        // 6. 喷口正中央的淡紫白等离子主光柱：俯视喷口时（参考 t≈26-29 s）只是细光丝中较亮的一束，
        //    真正的冲天白光柱由 28.8 s 起的等离子白场接管
        we_m_emit([0.80, 0.78, 1.0], e = 1.6)
            translate([0, 0, 20]) cylinder(r1 = 12, r2 = 6, h = 2500, $fn = 12);
        we_m_emit(we_PLUME_IN(), e = 2.5)
            translate([0, 0, 24]) cylinder(r1 = 10, r2 = 5.5, h = 2600, $fn = 12);
    }
    // 5. 翻滚环抱井口的云海（与喷口主体一起装进同一个 Model，合计约 61k 三角，守住 65535 上限）。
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
//   大陆/云系斑块单独成子节点以守住单 Model 65535 三角上限。
//   冠区细节（光针、光点、积云团）按最近的块中心分成 tile_n 个子节点，几何以块中心为原点：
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
                        collision = "none")
{
    gk_flatten()
    {
        // 冰封海洋基底：受太阳与天光照明（不能带 emission：gk_material 的 emission > 0 会变成不受光的纯发光面）
        gk_material([0.10, 0.15, 0.22], roughness = 0.9)
            gk_texture("snow", scale = 260.0, relief = 0.06)
                sphere(r = R, $fn = 96);
        // 球顶正中的主光柱（与地面阶段穿出的那根同轴）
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
    pt = [for (k = [0 : puffs - 1]) we_earth_tile_of(we_earth_puff_dir(k, puffs), tiles)];
    for (i = [0 : tile_n - 1])
        rotate([0, tiles[i][0], tiles[i][1]]) translate([0, 0, R])
            we_sky_earth_tile(R = R, tc = tiles[i], cap_deg = cap_deg, jets = jets, puffs = puffs,
                              jet_ids = [for (k = [1 : jets - 1]) if (jt[k] == i) k],
                              dot_ids = [for (k = [0 : dots - 1]) if (dt[k] == i) k],
                              puff_ids = [for (k = [0 : puffs - 1]) if (pt[k] == i) k]);
    we_sky_earth_clouds(R = R);
}

// 地球冠区的一块（局部原点 = 块中心 tc 的球面点，+Z = 球面法线）：块内的光针、光点与积云团。
module we_sky_earth_tile(R = 4600, tc = [0, 0], cap_deg = 58, jets = 300, puffs = 860,
                         jet_ids = [], dot_ids = [], puff_ids = [], collision = "none")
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
        // 积云团（参考 t≈33-37 s：一团团受光的暖白积云，云隙里露出暗色冰原与发动机光点）：
        //   主团 + 三个随机侧瓣（相邻云团互相搭接成片），gk_puff_normals 让整团像一个蓬松体受光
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

// 暖褐大陆、白色云系与极地冰盖斑块（偏心略小球体冒出基底形成自然边界）
module we_sky_earth_clouds(R = 4600, collision = "none")
{
    gk_flatten()
    {
        // [方向(倾角, 方位), 冒出角半径, 类型 0=大陆 1=云 2=冰]；球顶冠区以云为主（参考 t≈30-35 s 满眼云海）
        for (pt = [
            [6, 30, 20, 0], [16, 210, 15, 0], [24, 120, 13, 0], [36, 300, 22, 0], [52, 170, 26, 0],
            [70, 60, 24, 0], [96, 240, 30, 0], [120, 10, 26, 0],
            [44, 30, 18, 1], [60, 260, 20, 1],
            [84, 140, 24, 1], [110, 300, 22, 1],
            [150, 90, 28, 2], [160, 270, 30, 2]
        ])
        {
            th = pt[0];
            ph = pt[1];
            a = pt[2];
            // 偏心球：球心沿方向偏移 c、半径 R - dd，正中冒出 h 米、在角半径 a 处没入基底球。
            // h 要大于斑块球与基底球各自的分段弦高差（$fn 56 时约 7 m），斑块才不会被基底球穿出。
            h = (pt[3] == 1) ? 26.0 : ((pt[3] == 0) ? 16.0 : 20.0);
            c = h / (1 - cos(a));
            dd = c * cos(a);
            rotate([0, th, ph]) translate([0, 0, c])
            {
                if (pt[3] == 0)
                    gk_material([0.20, 0.20, 0.22], roughness = 0.92)
                        gk_texture("frost", scale = 150.0, relief = 0.10)
                            sphere(r = R - dd, $fn = 56);
                else if (pt[3] == 1)
                    gk_material([0.88, 0.90, 0.93], roughness = 0.95)
                        gk_texture("snow", scale = 120.0, relief = 0.12)
                            sphere(r = R - dd, $fn = 56);
                else
                    gk_material([0.90, 0.93, 0.97], roughness = 0.9)
                        sphere(r = R - dd, $fn = 48);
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

module we_sky_station_hero(collision = "none")
{
    gk_flatten()
    {
        rotate([90, 0, 0])
        {
            // 1. 四层宏伟同心旋转居住与工业环（带柔和地照钛钢反射 + 正面强日光，呈现电影级硬表面金属细节！）
            gk_material([0.62, 0.66, 0.72], roughness = 0.50, metalness = 0.25)
            {
                // 内核心环 (r=54..72)
                difference()
                {
                    cylinder(r = 72, h = 22, center = true, $fn = 36);
                    cylinder(r = 54, h = 28, center = true, $fn = 36);
                }
                // 第二层环 (r=114..140)
                difference()
                {
                    cylinder(r = 140, h = 26, center = true, $fn = 44);
                    cylinder(r = 114, h = 32, center = true, $fn = 44);
                }
                // 第三层主环 (r=182..212)
                difference()
                {
                    cylinder(r = 212, h = 30, center = true, $fn = 48);
                    cylinder(r = 182, h = 36, center = true, $fn = 48);
                }
                // 外主巨环 (r=246..278)
                difference()
                {
                    cylinder(r = 278, h = 36, center = true, $fn = 56);
                    cylinder(r = 246, h = 44, center = true, $fn = 56);
                }
                // 密集周向舱段强化肋骨与外挂工业模块（48 组外环 + 36 组三环 + 24 组二环！）
                for (k = [0 : 47])
                {
                    rotate([0, 0, k * 7.5])
                    {
                        translate([262, 0, 0]) we_boxc([38, 6.5, 44]);
                        if (k % 2 == 0)
                            translate([284, 0, 0]) we_boxc([14, 12, 22]);
                    }
                }
                for (k = [0 : 35])
                {
                    rotate([0, 0, k * 10])
                        translate([197, 0, 0]) we_boxc([34, 5.5, 36]);
                }
                for (k = [0 : 23])
                {
                    rotate([0, 0, k * 15])
                        translate([127, 0, 0]) we_boxc([28, 5.0, 32]);
                }
            }
            // 2. 深色硬表面内衬结构环、8 根辐射桁架辐条与超长中央对接中轴（强明暗轮廓）
            gk_material([0.38, 0.42, 0.48], roughness = 0.55, metalness = 0.20)
            {
                // 夹层暗钢环带（增加金属分层质感）
                difference()
                {
                    cylinder(r = 266, h = 42, center = true, $fn = 56);
                    cylinder(r = 258, h = 48, center = true, $fn = 56);
                }
                difference()
                {
                    cylinder(r = 200, h = 36, center = true, $fn = 48);
                    cylinder(r = 194, h = 42, center = true, $fn = 48);
                }
                // 4 根重型主对接桁架辐条 + 4 根斜向辅助辐条
                for (k = [0 : 3])
                {
                    rotate([0, 0, k * 90])
                    {
                        we_boxc([544, 14, 22]);
                        translate([0, 0, 14]) we_boxc([520, 6, 6]);
                        translate([0, 0, -14]) we_boxc([520, 6, 6]);
                    }
                }
                for (k = [0 : 3])
                    rotate([0, 0, k * 90 + 45]) we_boxc([520, 8, 12]);
                // 中央对接核心塔（沿局部 +Z/-Z 伸出，即 Beat 11 左侧伸向地球的圆柱对接塔！）
                cylinder(r = 26, h = 480, center = true, $fn = 20);
                // 中轴外壳纵向加强肋与分段舱壁（镜头贴着中轴飞过时的硬表面层次）
                for (k = [0 : 11])
                    rotate([0, 0, k * 30]) translate([26.5, 0, 0]) we_boxc([2.2, 3.0, 470]);
                for (z = [-230 : 23 : 230])
                    translate([0, 0, z]) cylinder(r = 27.6, h = 2.2, center = true, $fn = 20);
                for (az = [-180, -120, -65, 65, 125, 185])
                    translate([0, 0, az]) cylinder(r = 38, h = 24, center = true, $fn = 18);
                // 中轴前端散热与通信翼板
                for (k = [0 : 3])
                    rotate([0, 0, k * 90 + 22])
                        translate([52, 0, 155]) we_boxc([64, 3.0, 26]);
            }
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
                // 4 根主辐条细长通道光丝
                for (k = [0 : 3])
                    rotate([0, 0, k * 90])
                        for (rr = [85, 162, 228])
                            translate([rr, 0, 11.5]) we_boxc([14.0, 1.3, 1.0]);
            }
            // 4. 少量暖琥珀工程舱灯 + 中轴 MOSS 红光导航信标
            we_m_emit(we_LAMP_WARM(), e = 6.5)
            {
                for (k = [0 : 11])
                    rotate([0, 0, k * 30 + 12])
                        translate([268, 0, 19.0]) we_boxc([3.2, 1.4, 1.2]);
            }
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
        }
    }
}

// ============================================================================
// 9. 长镜头元素补全（对照参考片 00:02..00:56 逐秒拆出的缺失元素）
//    露天矿场：矿用重卡车阵、信号灯、斜拉索堆取料机、矿堆、矿坑台阶、下坑输送栈桥、
//    穹顶生活舱；北侧工业区厂房；发动机基座巨构城；远山。全部是纯装饰静态件（整件压平）。
// ============================================================================

// 矿用重卡（静态装饰件；车头 +X、轮底 z = 0）：楔形驾驶室 + 5 轴 + 拱板侧壁矿斗 + 满载矿石 + 一圈暖橙示廓灯
module we_veh_ore_hauler(seed = 1, loaded = true)
{
    gk_flatten()
    {
        we_m_steel(we_ARMORD(), s = 2.6)
        {
            translate([0, 0, 1.55]) we_boxc([14.6, 2.5, 0.7]);
            translate([7.2, 0, 1.35]) we_boxc([0.6, 3.5, 0.8]);
            // 拱板侧壁矿斗
            translate([-1.6, 0, 2.05]) we_boxc([11.6, 3.7, 0.3]);
            for (sy = [-1, 1])
            {
                translate([-1.6, sy * 1.86, 3.45]) we_boxc([11.6, 0.18, 2.8]);
                for (rx = [-6.8 : 2.3 : 3.8])
                    translate([rx, sy * 1.98, 3.45]) we_boxc([0.26, 0.24, 2.9]);
            }
            translate([-7.35, 0, 3.45]) we_boxc([0.2, 3.7, 2.8]);
            translate([4.15, 0, 3.6]) we_boxc([0.2, 3.7, 3.1]);
        }
        we_m_armor(we_rnd(seed, 2) == 0 ? we_ARMOR() : [0.24, 0.26, 0.29], s = 2.2)
        {
            translate([5.85, 0, 2.95]) we_boxc([2.6, 3.3, 2.1]);
            translate([6.9, 0, 4.2]) rotate([0, -22, 0]) we_boxc([1.2, 3.2, 0.9]);
            translate([5.6, 0, 4.25]) we_boxc([2.0, 3.2, 0.5]);
        }
        we_m_glass()
            translate([7.18, 0, 3.55]) rotate([0, -14, 0]) we_boxc([0.1, 2.9, 0.9]);
        if (loaded)
        {
            we_m_frost([0.12, 0.13, 0.15], s = 1.4)
            {
                translate([-1.6, 0, 4.4]) we_boxc([11.2, 3.4, 1.2]);
                for (k = [0 : 7])
                    translate([-6.6 + k * 1.45, we_rndr(seed * 13 + k, -1.0, 1.0), 5.0 + (k % 3) * 0.25])
                        rotate([k * 23, k * 41, k * 17]) scale([1.1, 0.95, 0.6]) sphere(r = 0.8, $fn = 6);
            }
            we_m_snow(we_SNOW(), s = 1.6)
                translate([-1.6, 0, 5.15]) scale([5.2, 1.4, 0.35]) sphere(r = 1.0, $fn = 8);
        }
        we_m_rubber()
        {
            for (ax = [5.6, 2.9, -2.4, -4.4, -6.4], sy = [-1.5, 1.5])
                translate([ax, sy, 0.98]) rotate([90, 0, 0]) cylinder(r = 0.98, h = 0.72, center = true, $fn = 12);
        }
        we_m_emit(we_LAMP_COLD(), e = 46.0)
        {
            translate([7.55, -1.2, 1.75]) we_boxc([0.12, 0.6, 0.3]);
            translate([7.55, 1.2, 1.75]) we_boxc([0.12, 0.6, 0.3]);
        }
        we_m_emit(we_LAMP_WARM(), e = 20.0)
        {
            for (rx = [-7.0 : 1.9 : 4.0], sy = [-1, 1])
                translate([rx, sy * 1.99, 4.92]) we_boxc([0.3, 0.12, 0.16]);
            translate([5.6, 0, 4.62]) cylinder(r = 0.16, h = 0.22, $fn = 8);
        }
        we_m_emit(we_LAMP_RED(), e = 16.0)
        {
            translate([-7.48, -1.5, 2.2]) we_boxc([0.1, 0.4, 0.2]);
            translate([-7.48, 1.5, 2.2]) we_boxc([0.1, 0.4, 0.2]);
        }
    }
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
module we_bldg_belt_gallery(length = 120, pitch = 20, legs = 22, winch = true)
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
            we_m_snow(we_SNOW(), s = 1.5)
                translate([0, length * 0.5, 3.62]) we_boxc([1.6, length, 0.12]);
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
                rotate([0, 0, a]) translate([rr, 0, -6]) rotate([0, 0, 90])
                {
                    we_m_steel([0.20, 0.22, 0.25], s = 18.0)
                    {
                        we_slab([bw, bd, hh]);
                        translate([we_rndr(sd + 4, -5, 5), we_rndr(sd + 5, -3, 3), hh])
                            we_slab([bw * 0.55, bd * 0.6, hh * we_rndr(sd + 6, 0.15, 0.4)]);
                    }
                    we_m_snow(we_SNOW(), s = 10.0)
                        translate([0, 0, hh]) we_boxc([bw * 0.98, bd * 0.98, 0.8]);
                    if (we_rnd(sd + 7, 100) < 55)
                        we_m_steel(we_STEELD(), s = 10.0)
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
                            translate([0, 0, hh * 1.2 + 1]) sphere(r = 1.2, $fn = 6);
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
