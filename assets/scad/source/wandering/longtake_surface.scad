// ============================================================================
// longtake_surface.scad — NextWandering 54 秒太空拉远长镜头 × 极地露天矿场
//
// 对照参考片 wandering_clone.mp4 00:02..00:56（片内时间 = 视频时间 - 2.75 s）逐秒排布，单场景一镜到底：
// 地面段（0-25 s）是"后退拉高"：除开场迎着车队，镜头始终面朝来路（朝南）往北倒飞、一边升高，结构从画面下沿
// 冒出再退远，roll 随转弯带正负倾角：
//   0-5 s   暴雪堆场低机位：CN171 重卡迎面驶来、从右侧擦过，镜头转向贴着车侧跟拍，3.5 s 起朝来路倒飞拉高
//   5-9 s   倒飞越过堆场：堆取料机长臂、桅塔林斜拉管与碎矿料场从画面下沿掠过，矿卡车阵与车辙在下方后退
//   9-14 s  倒退越过南坑口、沿南坑壁下坑：斗轮机 B 的斗轮从右侧摆进画面，长臂斜贯画面，坑底满地碎石
//   14-17 s 坑底倒退穿过斗轮机 A 的履带拱门，穹顶生活舱在画面中退远
//   17-21 s 夹在两条斜坡传送带之间贴北坑壁倒退爬升，越过坑口头部厂房，退到管线走廊上空
//   21-26 s 倒退拉高越过发动机基座巨构城，沿南支撑臂外侧上升，冲入灰蓝云层
//   26-30 s 云海之上以约 37° 俯角绕深井式 12 辐炽橙喷口环绕后退，冲进主光柱（白屏中切换到地球层）
//   30-41 s 地球顶冠：平流层地平线 → 俯瞰云海大陆与成片发动机光针 → 拉远成整颗地球、转入背阳面
//   41-48 s 深空：地球缩成小圆盘、太阳在其边缘；急刹进入领航员空间站，贴着中轴与核心环之间穿过
//   48-54 s 从背面正对空间站环面，再侧移后拉成空间站居右、太阳居左的定格构图
//
// 地球（球心 EARTH_C）、太阳、星空与空间站都沿同一条拉远轴 PULL_DIR 排布，镜头全程不跳切。
// 地面部分就是北线玩法关卡 n017_level.scad；这里只加宇宙层和机位轨道，只有浏览长镜头时才加载。
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_wandering.scad>
include <n017_level.scad>

// ---- 拉远轴与宇宙层坐标（地球顶冠正对发动机主光柱） ----
EARTH_R = 4600;
EARTH_C = [0, 1120, 1450 - EARTH_R];
PULL_DIR = [0, -0.55, 0.835];
PULL_UP = [0, 0.835, 0.551];
// 太阳藏在地球背后偏右上：镜头拉远到 ~28 km 时恰好从地球边缘露出（参考 t≈40 s），之后贴着地球圆盘
SUN_C = EARTH_C - PULL_DIR * 14000 + [3900, 0, 0] + PULL_UP * 6755;
STATION_C = EARTH_C + PULL_DIR * 144000;

// ============================================================================
// Layer 2-3: 地球、太阳、星海、领航员空间站（Beat 7-10，白屏中与地面层切换）
// ============================================================================

translate(EARTH_C) we_sky_earth_arc(R = EARTH_R, cap_deg = 58, plasma_meshes = false);
translate(EARTH_C) we_sky_earth_limb(R = EARTH_R, view_dir = PULL_DIR);
translate(SUN_C) we_sky_sun(r = 460);
// 银河法线与拉远轴垂直：回望地球时银河从左下斜穿到右上。星壳半径 420 km = 局部 52.5 km × 8
//   （顶点是半精度浮点，局部坐标须 < 65504，远处的星壳只能靠节点缩放放大）
translate(STATION_C) scale([8, 8, 8]) we_sky_stars(star_r = 52500, band_normal = [-0.574, 0.684, 0.451]);
// 空间站中轴对准拉远轴：rotate x 让局部 -Y（环轴）指向 PULL_DIR
// 轮盘 5°/s 自转（辐条每 45° 重复）；相位让 45 s 镜头穿越辐条平面时轮盘停在 90°，穿越的空档与静态版一致
translate(STATION_C) rotate([-acos(0.55), 0, 0]) scale([3, 3, 3]) we_sky_station_hero(spin = 5, spin_phase = 90 - 45 * 5);

// ============================================================================
// 54 秒一镜到底轨道（全部 linear：只在两端缓入缓出，中段速度连续，节奏对齐参考片）
// ============================================================================

gk_camera_lookat_key(eye = [14.0, -286.5, 1.4], target = [40.0, -293.0, 2.4], path = "longtake", t = 0.00, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [11.6, -285.6, 1.7], target = [21.0, -291.7, 2.6], path = "longtake", t = 1.40, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [8.4, -281.8, 2.9], target = [10.5, -291.5, 2.4], path = "longtake", t = 2.80, fov = 41, ease = "linear");
gk_camera_lookat_key(eye = [8.5, -278.0, 5.0], target = [3.5, -292.0, 2.2], path = "longtake", t = 3.50, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [2.5, -271.0, 9.5], target = [-1.5, -292.0, 1.8], path = "longtake", t = 4.25, fov = 43, roll = 2, ease = "linear");
gk_camera_lookat_key(eye = [-3.5, -263.0, 15.5], target = [-8.0, -292.0, 1.5], path = "longtake", t = 5.00, fov = 44, roll = 4.5, ease = "linear");
gk_camera_lookat_key(eye = [-7.0, -256.0, 23.0], target = [-16.6, -324.6, -17.0], path = "longtake", t = 5.75, fov = 45, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [-8.0, -248.0, 31.0], target = [-14.8, -313.2, -14.9], path = "longtake", t = 6.50, fov = 45, roll = 6, ease = "linear");
gk_camera_lookat_key(eye = [-6.0, -237.0, 39.0], target = [-10.5, -300.7, -9.1], path = "longtake", t = 7.50, fov = 46, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [-2.0, -224.0, 42.0], target = [-4.2, -287.0, -7.3], path = "longtake", t = 8.50, fov = 46, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [-2.0, -210.0, 40.0], target = [-4.4, -279.2, 0.0], path = "longtake", t = 9.20, fov = 46, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [4.0, -184.0, 32.0], target = [-3.8, -257.8, 2.0], path = "longtake", t = 10.00, fov = 46, roll = 6, ease = "linear");
gk_camera_lookat_key(eye = [10.0, -154.0, 22.0], target = [-6.3, -230.5, 5.4], path = "longtake", t = 10.70, fov = 47, roll = 7, ease = "linear");
gk_camera_lookat_key(eye = [14.0, -122.0, 8.0], target = [-13.3, -197.0, 2.4], path = "longtake", t = 11.40, fov = 47, roll = 7.5, ease = "linear");
gk_camera_lookat_key(eye = [16.0, -88.0, -14.0], target = [-30.9, -152.6, -8.4], path = "longtake", t = 12.20, fov = 48, roll = 8.5, ease = "linear");
gk_camera_lookat_key(eye = [17.0, -60.0, -30.0], target = [-34.3, -121.1, -24.4], path = "longtake", t = 13.00, fov = 48, roll = 9.5, ease = "linear");
gk_camera_lookat_key(eye = [18.0, -32.0, -39.0], target = [-26.6, -98.2, -33.4], path = "longtake", t = 13.70, fov = 49, roll = 10.5, ease = "linear");
gk_camera_lookat_key(eye = [19.0, -10.0, -42.5], target = [-14.8, -82.5, -42.5], path = "longtake", t = 14.40, fov = 50, roll = 10.5, ease = "linear");
gk_camera_lookat_key(eye = [19.0, 12.0, -43.0], target = [-1.7, -65.2, -45.8], path = "longtake", t = 15.20, fov = 50, roll = 8, ease = "linear");
gk_camera_lookat_key(eye = [19.0, 34.0, -38.5], target = [7.9, -44.8, -46.9], path = "longtake", t = 16.00, fov = 50, roll = 5, ease = "linear");
gk_camera_lookat_key(eye = [15.0, 62.0, -36.0], target = [9.5, -17.0, -47.1], path = "longtake", t = 16.83, fov = 50, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [13.0, 98.0, -22.0], target = [8.9, 19.9, -38.6], path = "longtake", t = 17.59, fov = 49, roll = 4.5, ease = "linear");
gk_camera_lookat_key(eye = [13.0, 144.0, 8.0], target = [9.0, 68.0, -16.7], path = "longtake", t = 18.42, fov = 48, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [4.0, 192.0, 44.0], target = [-2.3, 120.4, 8.9], path = "longtake", t = 19.15, fov = 48, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [-20.0, 236.0, 62.0], target = [-27.2, 167.1, 22.0], path = "longtake", t = 19.71, fov = 48, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [-32.0, 290.0, 70.0], target = [-40.4, 221.9, 28.8], path = "longtake", t = 20.23, fov = 48, roll = 3.5, ease = "linear");
gk_camera_lookat_key(eye = [-40.0, 350.0, 80.0], target = [-48.4, 281.9, 38.8], path = "longtake", t = 20.76, fov = 48, roll = 3, ease = "linear");
gk_camera_lookat_key(eye = [-45.0, 425.0, 94.0], target = [-52.3, 355.4, 55.2], path = "longtake", t = 21.35, fov = 48, roll = 2, ease = "linear");
gk_camera_lookat_key(eye = [-50.0, 510.0, 120.0], target = [-56.2, 439.0, 83.7], path = "longtake", t = 21.98, fov = 48, roll = 1.5, ease = "linear");
gk_camera_lookat_key(eye = [-54.0, 600.0, 160.0], target = [-59.1, 527.1, 127.5], path = "longtake", t = 22.62, fov = 48, roll = 0.5, ease = "linear");
gk_camera_lookat_key(eye = [-56.0, 700.0, 240.0], target = [-58.7, 624.0, 215.3], path = "longtake", t = 23.38, fov = 48, roll = -1.5, ease = "linear");
gk_camera_lookat_key(eye = [-62.0, 790.0, 350.0], target = [-62.0, 712.4, 330.6], path = "longtake", t = 24.16, fov = 48, roll = -1, ease = "linear");
gk_camera_lookat_key(eye = [-72.0, 830.0, 470.0], target = [-104.5, 760.3, 447.9], path = "longtake", t = 24.80, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [290.0, 610.0, 1040.0], target = [252.9, 663.0, 993.0], path = "longtake", t = 25.50, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [299.5, 601.3, 1144.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 26.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [111.0, 490.7, 1157.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 27.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-122.1, 427.7, 1206.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 28.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-303.1, 369.9, 1264.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 29.00, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-210.0, 590.0, 1300.0], target = [-120.0, 830.0, 1360.0], path = "longtake", t = 29.70, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-55.0, 1000.0, 1532.0], target = [0.0, 1120.0, 1490.0], path = "longtake", t = 30.45, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-100.0, 790.0, 1810.0], target = [0.0, 1240.0, 1680.0], path = "longtake", t = 31.80, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-140.0, 480.0, 2090.0], target = [0.0, 1600.0, 1550.0], path = "longtake", t = 33.20, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-170.0, 120.0, 2330.0], target = [-60.0, 870.0, 1350.0], path = "longtake", t = 34.30, fov = 47, ease = "linear");
gk_camera_lookat_key(eye = [-190.0, -280.0, 2500.0], target = [-90.0, 120.0, 1330.0], path = "longtake", t = 35.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [-200.0, -780.0, 2700.0], target = [-100.0, -380.0, 1150.0], path = "longtake", t = 36.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [-180.0, -1480.0, 2950.0], target = [-141.0, 642.0, 1628.0], path = "longtake", t = 37.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [-120.0, -2950.0, 3029.0], target = [0.0, 4460.0, -946.0], path = "longtake", t = 38.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-80.0, -4270.0, 5033.0], target = [0.0, 4393.2, -990.1], path = "longtake", t = 39.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [-40.0, -14555.0, 20647.5], target = [0.0, 2656.4, -2136.2], path = "longtake", t = 40.30, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [0.0, -35180.0, 51960.0], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 41.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [60.0, -55550.9, 82841.2], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 42.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [129.0, -77982.1, 116843.1], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 43.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [129.0, -78064.6, 116968.4], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 44.30, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [129.0, -78147.1, 117093.6], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 45.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [140.0, -78294.9, 117343.5], target = [2500.0, 1120.0, -3150.0], path = "longtake", t = 46.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [160.0, -78440.4, 117618.9], target = [0.0, -77860.0, 116756.0], path = "longtake", t = 47.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [0.0, -78712.5, 118050.2], target = [0.0, -78080.0, 117090.0], path = "longtake", t = 48.30, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [-1011.0, -79161.7, 118652.3], target = [-779.0, -78560.6, 117886.9], path = "longtake", t = 50.30, fov = 41, ease = "linear");
gk_camera_lookat_key(eye = [-1553.0, -79138.7, 119206.5], target = [-1232.0, -78632.9, 118405.9], path = "longtake", t = 52.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [-1946.0, -78828.7, 119650.7], target = [-1582.0, -78440.4, 118804.8], path = "longtake", t = 54.00, fov = 40, ease = "linear");
