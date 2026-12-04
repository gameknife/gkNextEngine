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

// ---- 极寒工业调色板（PT 管线下 0.5 已读作纯白，整体压深、冷暖对比明确） ----
function we_SNOW()      = [0.43, 0.48, 0.54];   // 风蚀积雪
function we_SNOWD()     = [0.30, 0.36, 0.44];   // 阴影背风雪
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
    // 重型火石运输反应堆核心（装在后货厢中央龙门架内）
    gk_flatten()
    {
        // 下托座与装甲框架
        we_m_steel(we_STEELD(), s = 2.0)
        {
            translate([-2.05, 0, 1.56]) we_boxc([3.95, 2.25, 0.34]);
            for (dx = [-3.65, -2.05, -0.45])
            {
                translate([dx, 0, 2.52]) we_boxc([0.26, 2.38, 1.72]);
            }
            // 顶部护梁
            for (sy = [-0.92, 0.92])
                translate([-2.05, sy, 3.32]) we_boxc([3.70, 0.24, 0.22]);
        }
        // 中央恒温防震筒与两端金属端盖
        we_m_steel(we_STEEL(), s = 1.8)
        {
            translate([-3.45, 0, 2.48]) rotate([0, 90, 0]) cylinder(r = 0.72, h = 0.42, center = true, $fn = 12);
            translate([-0.65, 0, 2.48]) rotate([0, 90, 0]) cylinder(r = 0.72, h = 0.42, center = true, $fn = 12);
        }
        // 标志性火石核心冰蓝脉冲光柱（Bloom 焦点）
        we_m_emit(we_FLINT_GLW(), e = 18.0)
            translate([-2.05, 0, 2.48]) rotate([0, 90, 0]) cylinder(r = 0.50, h = 2.42, center = true, $fn = 12);
        // 顶部安全指示灯
        we_m_emit(we_LAMP_WARM(), e = 14.0)
            translate([-0.45, 0, 3.52]) cylinder(r = 0.10, h = 0.14, $fn = 8);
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
        we_m_emit(we_LAMP_COLD(), e = 36.0)
        {
            translate([5.84, -1.08, 1.38]) we_boxc([0.12, 0.46, 0.24]);
            translate([5.84, 1.08, 1.38]) we_boxc([0.12, 0.46, 0.24]);
            translate([4.52, -0.88, 3.84]) we_boxc([0.26, 0.36, 0.24]);
            translate([4.52, 0.88, 3.84]) we_boxc([0.26, 0.36, 0.24]);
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
