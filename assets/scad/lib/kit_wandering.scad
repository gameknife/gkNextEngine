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

module we_mega_engine(scale_k = 1.0, collision = "none")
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
    translate([0, 0, 694 * scale_k]) we_part_plume(scale_k = scale_k);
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
        // 货厢两侧与尾部暖橙示廓警示灯
        we_m_emit(we_LAMP_WARM(), e = 16.0)
        {
            translate([-4.92, -1.48, 3.32]) we_boxc([0.12, 0.22, 0.16]);
            translate([-4.92, 1.48, 3.32]) we_boxc([0.12, 0.22, 0.16]);
            translate([0.65, 0, 3.54]) cylinder(r = 0.12, h = 0.16, $fn = 8);
        }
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

module we_veh_transport(id = "cn171_373", slot = 0, collision = "none")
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

// Beat 3 (t=11-19s): 超巨型斗轮挖掘机（Bucket-Wheel Excavator，视频核心巨物！）
module we_mega_bwe(collision = "none")
{
    gk_flatten()
    {
        // 1. 双排超巨型门式履带底盘（中间留出 18 m 宽 × 9.2 m 高大拱门，镜头和 8x8 重卡可从底盘下方穿行！）
        we_m_steel(we_STEELD(), s = 6.0)
        {
            for (sy = [-12.5, 12.5])
            {
                // 主履带盒 + 前后主动滚轮
                translate([0, sy, 3.3]) we_boxc([32.0, 5.4, 6.4]);
                translate([15.5, sy, 3.3]) rotate([90, 0, 0]) cylinder(r = 3.3, h = 5.6, center = true, $fn = 12);
                translate([-15.5, sy, 3.3]) rotate([90, 0, 0]) cylinder(r = 3.3, h = 5.6, center = true, $fn = 12);
                // 履带外侧巨型护板与齿纹肋板（镜头 Beat 5 仰拍巨型履带细节）
                for (tx = [-13.5 : 3.0 : 13.5])
                {
                    translate([tx, sy, 0.15]) we_boxc([1.15, 5.8, 0.35]);
                    translate([tx, sy, 6.55]) we_boxc([1.15, 5.8, 0.35]);
                }
                // 门腿立柱（把承重横桥架高至 z = 11.2 m，留出 9.2 m 通透净空！）
                for (tx = [-8.0, 8.0])
                    translate([tx, sy, 8.5]) we_boxc([3.8, 4.4, 5.2]);
            }
            // 门式承重横桥（底面 z = 9.4 m）
            translate([0, 0, 11.4]) we_boxc([20.0, 31.0, 4.0]);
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
        }
        // 2. 68 m 向上探出的巨型桁架斗轮长臂（沿 +X，仰角 26°）
        we_m_steel([0.26, 0.30, 0.35], s = 6.5)
        {
            // 上下主弦杆 + 斜腹杆框架
            translate([32.0, 0, 35.0]) rotate([0, -26, 0])
            {
                for (sy = [-3.4, 3.4], sz = [-2.8, 2.8])
                    translate([0, sy, sz]) we_boxc([68.0, 0.95, 0.95]);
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
                // 臂内矿石输送槽
                translate([0, 0, -1.6]) we_boxc([66.0, 3.6, 0.65]);
            }
            // 主塔顶到斗轮端头的双股张拉钢缆
            for (sy = [-2.8, 2.8])
                translate([31.0, sy, 56.5]) rotate([0, 12, 0]) we_boxc([64.0, 0.50, 0.50]);
            // 后部配重桁架与混凝土巨型配重块（沿 -X）
            translate([-25.0, 0, 27.0]) rotate([0, 14, 0]) we_boxc([46.0, 5.4, 4.4]);
            translate([-45.0, 0, 21.5]) we_boxc([10.0, 9.5, 8.8]);
        }
        // 3. 顶端超巨型 16 齿旋转斗轮（直径 25 m，位于 [+62, 0, 50]）
        translate([62.0, 0, 50.0])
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
            // 16 个外圈深钢+警示黄挖掘铲斗齿（逆雪景剪影极具压迫感）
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
        // 巨兽作业警示红灯 + 履带底盘/长臂暖橙工地照明灯带（还原视频 Beat 4 & Beat 5 橙色灯点）
        we_m_emit(we_LAMP_RED(), e = 24.0)
        {
            translate([0, 0, 64.5]) sphere(r = 0.85, $fn = 8);
            translate([62.0, 0, 63.8]) sphere(r = 0.75, $fn = 8);
        }
        we_m_emit(we_LAMP_WARM(), e = 18.0)
        {
            for (sy = [-8.5, 8.5])
            {
                translate([10.5, sy, 9.2]) we_boxc([1.4, 1.2, 0.7]);
                translate([-10.5, sy, 9.2]) we_boxc([1.4, 1.2, 0.7]);
            }
            for (bx = [8 : 10 : 48])
                translate([bx, 0, 17.0 + bx * 0.48]) we_boxc([1.6, 5.2, 0.55]);
        }
    }
}

// Beat 4 (t=18-23s): 巨型矿石斜坡传送带通道（带醒目双排红/蓝导引灯带，沿 +Y 上坡直通行星发动机）
module we_bldg_conveyor(length = 240, slope = 12, winch = true)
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
                    translate([sx, ly, (pz - 14.0) * 0.5]) we_boxc([2.6, 2.6, pz + 14.0]);
            }
        }
    }
}

// Beat 5 (t=24-27s): 穿过高空云海雾层时的立体低模云团环
module we_sky_cloud_ring(collision = "none")
{
    gk_flatten()
    {
        we_m_snow([0.54, 0.59, 0.68], s = 85.0)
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
        // 1. 外围重型深钢环形喷口壁（直径 540 m）
        we_m_steel(we_STEELD(), s = 48.0)
        {
            difference()
            {
                cylinder(r = 274, h = 98, center = true, $fn = 36);
                cylinder(r = 232, h = 114, center = true, $fn = 36);
            }
            // 内壁 36 条竖向深钢散热导流隔板（与炽橙壁面形成清晰明暗条纹！）
            for (k = [0 : 35])
                rotate([0, 0, k * 10])
                    translate([228, 0, 4]) we_boxc([10, 6.5, 86]);
        }
        // 2. 内部深红熔融炉膛底盘（压低亮度避免过曝，突出 12 道辐射桁架剪影！）
        we_m_emit([0.92, 0.28, 0.08], e = 1.6)
            translate([0, 0, -34]) cylinder(r = 232, h = 14, $fn = 32);
        // 3. 喷口内壁炙热橙红热辐射内衬（温和自发光，保留橙金饱和度）
        we_m_emit([0.96, 0.44, 0.16], e = 2.8)
        {
            difference()
            {
                cylinder(r = 231, h = 76, center = true, $fn = 36);
                cylinder(r = 226, h = 84, center = true, $fn = 36);
            }
        }
        // 4. 12 根标志性炽橙金辐射承力桁架 + 双层同心导流环 + 深钢顶部结构翼缘
        we_m_emit([1.0, 0.58, 0.22], e = 4.2)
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
        // 5. 翻滚环抱喷口外缘的浓密冷灰云团环（保持内径 > 265 m，完整露出整个炽橙圆形大坑！）
        we_m_snow([0.48, 0.54, 0.64], s = 90.0)
        {
            for (k = [0 : 19])
            {
                ang = k * 18;
                rad = 330 + (k % 3) * 48;
                rotate([0, 0, ang])
                    translate([rad, 0, 26 + (k % 3) * 18])
                        scale([1.25, 1.15, 0.68]) sphere(r = 88 + (k % 2) * 24, $fn = 12);
            }
        }
        // 6. 喷口正中央纤细锐利的炽白蓝等离子主光柱（自 z = +24 升起，不遮挡下方 12 辐炉膛！）
        we_m_emit([0.42, 0.78, 1.0], e = 10.5)
            translate([0, 0, 20]) cylinder(r1 = 22, r2 = 13, h = 2500, $fn = 16);
        we_m_emit(we_PLUME_IN(), e = 24.0)
            translate([0, 0, 24]) cylinder(r1 = 10, r2 = 5.5, h = 2600, $fn = 12);
    }
}

// Beat 7-8 (t=31-40s): 轨道视角暖褐大陆云海地球弧面 + 80 道纤细锐利蓝色光针 + 柔和蓝光大气弧
module we_sky_earth_arc(collision = "none")
{
    R = 4600;
    gk_flatten()
    {
        // 巨大弧形地球球冠（顶面落在局部 z = 0，向下自然弯成平滑地平线，无硬边蓝圈！）
        translate([0, 0, -R])
        {
            // 深蓝冰海与大陆云系基底（用 snow/frost 纹理呈现细腻云团与陆地纹理，避免龟裂块状！）
            gk_material([0.18, 0.28, 0.42], emission = 0.62)
                gk_texture("snow", scale = 280.0, relief = 0.08)
                    sphere(r = R, $fn = 56);
            // 暖沙褐欧亚大陆高原云雾质感（复刻视频 Beat 9 俯视暖褐云海大陆！）
            gk_material([0.56, 0.48, 0.39], emission = 0.86)
                gk_texture("snow", scale = 190.0, relief = 0.10)
                    translate([160, 140, 12]) sphere(r = R - 4, $fn = 52);
            // 极地冰盖与高空层积云系斑块
            gk_material([0.66, 0.72, 0.80], emission = 0.90)
                gk_texture("frost", scale = 220.0, relief = 0.08)
                    translate([-280, 260, 6]) sphere(r = R - 10, $fn = 44);
            // 远地平线处的柔和湛蓝大气散射弧（位于 r = 2900 极远地平线边缘，只在平视 Beat 8 形成柔和蓝边）
            we_m_emit([0.20, 0.58, 1.0], e = 2.8)
                translate([0, 0, R - 860])
                    difference()
                    {
                        cylinder(r = 2880, h = 18, center = true, $fn = 64);
                        cylinder(r = 2740, h = 28, center = true, $fn = 64);
                    }
        }
        // 80 座行星发动机齐射太空的纤细锐利蓝色等离子光针（底座微光点 + 极细光针，铺满整片大陆！）
        for (ring = [1 : 5])
        {
            n = ring * 12 + 4;
            rad = 185 + ring * 265;
            for (k = [0 : n - 1])
            {
                ang = k * (360 / n) + ring * 19;
                seed = ring * 100 + k;
                rr = rad + we_rndr(seed, -85, 85);
                px = rr * cos(ang);
                py = rr * sin(ang);
                pz = sqrt(max(1.0, R * R - rr * rr)) - R;
                tiltDeg = asin(min(0.65, rr / R));
                translate([px, py, pz])
                    rotate([0, 0, ang])
                        rotate([0, tiltDeg, 0])
                        {
                            // 地表发动机喷口微光底点
                            we_m_emit([0.48, 0.84, 1.0], e = 13.0)
                                cylinder(r1 = 6.2, r2 = 2.8, h = 8, $fn = 6);
                            // 纤细蓝光外束
                            we_m_emit([0.24, 0.64, 1.0], e = 7.8)
                                cylinder(r1 = 3.2, r2 = 0.65, h = 225, $fn = 6);
                            // 炽白细针核心
                            we_m_emit(we_PLUME_IN(), e = 19.0)
                                cylinder(r1 = 1.25, r2 = 0.25, h = 245, $fn = 6);
                        }
            }
        }
        // 中心主光柱衔接段（Beat 8 居中一根锐利垂直主光柱，周围留空衬托远方细针！）
        we_m_emit([0.28, 0.68, 1.0], e = 11.5)
            cylinder(r1 = 10.5, r2 = 6.0, h = 1150, $fn = 14);
        we_m_emit(we_PLUME_IN(), e = 28.0)
            cylinder(r1 = 4.4, r2 = 2.4, h = 1200, $fn = 10);
    }
}

// Beat 8-10 (t=40-54s): 深空完整暗面地球（带湛蓝大气环）+ 右上方耀眼太阳与深空星海
module we_sky_earth_sun(collision = "none")
{
    gk_flatten()
    {
        // 暗面冰封地球球体（深蓝微弱地照，保持星球剪影）
        gk_material([0.07, 0.11, 0.18], emission = 0.22)
            sphere(r = 165, $fn = 36);
        // 地球外缘湛蓝大气晨昏光环（面向镜头 -Y 轴，正圆亮蓝细环）
        we_m_emit([0.24, 0.64, 1.0], e = 13.5)
            rotate([90, 0, 0])
                difference()
                {
                    cylinder(r = 176, h = 7, center = true, $fn = 44);
                    cylinder(r = 164, h = 16, center = true, $fn = 44);
                }
        // 地球向阳边缘亮白弯月高光
        we_m_emit([0.80, 0.92, 1.0], e = 16.0)
            translate([72, -14, 134]) rotate([0, -28, 0]) scale([1.15, 0.35, 0.32]) sphere(r = 52, $fn = 14);
        // 地球右上方耀眼太阳核心 + 电影感细长水平星芒
        translate([220, -35, 190])
        {
            we_m_emit([1.0, 0.96, 0.88], e = 96.0)
                sphere(r = 22, $fn = 16);
            we_m_emit([0.92, 0.96, 1.0], e = 28.0)
            {
                we_boxc([210, 2.8, 2.8]);
                we_boxc([2.8, 2.8, 115]);
            }
        }
        // 深空远景微星点缀（72 颗精细星点，避免死黑且不喧宾夺主）
        we_m_emit([0.84, 0.91, 1.0], e = 11.0)
        {
            for (k = [0 : 71])
            {
                sx = we_rndr(k * 11 + 1, -2800, 2800);
                sy = we_rndr(k * 11 + 2, -900, 700);
                sz = we_rndr(k * 11 + 3, -1800, 1900);
                if (sqrt(sx * sx + sz * sz) > 390)
                    translate([sx, sy, sz]) sphere(r = we_rndr(k * 11 + 4, 2.2, 5.4), $fn = 6);
            }
        }
    }
}

// Beat 9-10 (t=44-54s): 超精细巨型领航员国际空间站（4 层同心机械巨环 + 8 辐桁架 + 微尺度舷窗光缝）
// 局部约定：中轴沿 SCAD -Y 轴（指向相机/地球），旋转圆环位于 XZ 平面！
module we_sky_station_hero(collision = "none")
{
    gk_flatten()
    {
        rotate([90, 0, 0])
        {
            // 1. 四层宏伟同心旋转居住与工业环（带柔和地照钛钢反射 + 正面强日光，呈现电影级硬表面金属细节！）
            gk_material([0.56, 0.61, 0.68], roughness = 0.42, metalness = 0.58, emission = 0.30)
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
            gk_material([0.26, 0.30, 0.37], roughness = 0.52, metalness = 0.55, emission = 0.11)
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
            we_m_emit(we_LAMP_RED(), e = 24.0)
            {
                translate([0, 0, 244]) sphere(r = 4.2, $fn = 10);
                translate([0, 0, -244]) sphere(r = 4.2, $fn = 10);
            }
        }
    }
}
