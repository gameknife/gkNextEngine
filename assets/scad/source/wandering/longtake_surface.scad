// ============================================================================
// longtake_surface.scad - NextWandering 54s "Surface Exit" whitebox + 9-beat
// camera rail (W2). Will be upgraded to kit_wandering.scad formal assets in W3.
//
// Spatial layout (SCAD Z-up, 1 unit = 1 m):
//   - Underground elevator portal exit: [0, -240, 0] facing +Y
//   - Convoy starting strip:            y = -225 .. -195 along +Y
//   - North Route (Black Ice Broken Overpass): x ~ -28, y = -150 .. +210
//   - South Route (Deep Snow Riverbed Valley): x ~ +75, y = -120 .. +240
//   - Forward Flint Relay Pad #3:       [0, +320, 0]
//   - Primary Planetary Engine (L2):    [0, 1400, -15]  (h = 680 m, plume 3.8 km)
//   - Distant Engines + Jupiter + Navigator Station (L2/L3, inside zFar = 10 km)
// ============================================================================
use <../../lib/gk_camera.scad>

$fn = 20;

// ---- Temporary W2 whitebox modules (exact W3 kit_wandering names & contracts) ----

module we_part_portal_gate(collision = "none")
{
    gk_flatten()
    {
        gk_material([0.14, 0.16, 0.19], roughness = 0.72, metalness = 0.45)
            translate([0, 0, 4.5]) cube([16.0, 1.2, 9.0], center = true);
        gk_material([0.85, 0.55, 0.08], roughness = 0.65, metalness = 0.2)
            translate([0, 0.65, 1.2]) cube([15.2, 0.15, 1.2], center = true);
    }
}

module we_bldg_portal()
{
    gk_flatten()
    {
        // Underground tunnel apron & blast arch.
        gk_material([0.17, 0.19, 0.22], roughness = 0.9, metalness = 0.2)
        {
            for (sx = [-1, 1])
                translate([sx * 11.5, 0, 7.0]) cube([5.0, 28.0, 14.0], center = true);
            translate([0, 0, 15.0]) cube([28.0, 28.0, 3.0], center = true);
            translate([0, -16, 7.0]) cube([28.0, 4.0, 14.0], center = true);
        }
        // Warm amber tunnel hazard beacons (strong contrast with frozen surface).
        for (sx = [-1, 1], y = [-10, -2, 6, 12])
            gk_material([1.0, 0.44, 0.10], emission = 20.0)
                translate([sx * 8.9, y, 10.2]) cube([0.35, 2.2, 0.55], center = true);
    }
    translate([0, 13.0, 0]) we_part_portal_gate();
}

// 8x8 CN171-11 transporter: local +X forward, base z = 0, visual subtree collision="none".
module we_part_chassis(collision = "none")
{
    gk_flatten()
    {
        gk_material([0.30, 0.15, 0.12], roughness = 0.68, metalness = 0.32)
        {
            translate([0.0, 0.0, 2.25]) cube([11.8, 3.5, 2.1], center = true);
            translate([4.0, 0.0, 3.35]) cube([3.6, 3.3, 1.4], center = true);
        }
        gk_material([0.06, 0.09, 0.13], roughness = 0.08, metalness = 0.1)
            translate([5.82, 0.0, 3.45]) cube([0.15, 2.9, 0.85], center = true);
        // Forward twin headlamps + roof arctic searchlights.
        for (sy = [-1, 1])
        {
            gk_material([1.0, 0.92, 0.78], emission = 30.0)
                translate([5.95, sy * 1.25, 1.95]) cube([0.16, 0.65, 0.35], center = true);
            gk_material([0.85, 0.94, 1.0], emission = 24.0)
                translate([5.2, sy * 0.95, 4.22]) cube([0.25, 0.55, 0.28], center = true);
        }
    }
}

module we_part_flint_core(collision = "none")
{
    gk_flatten()
    {
        gk_material([0.16, 0.18, 0.21], roughness = 0.6, metalness = 0.5)
            translate([-2.0, 0.0, 3.55]) cube([5.6, 2.6, 1.3], center = true);
        gk_material([0.28, 0.82, 1.0], emission = 16.0)
            translate([-2.0, 0.0, 3.65]) cube([4.4, 2.72, 0.55], center = true);
    }
}

module we_part_wheel(collision = "none")
{
    gk_flatten()
    {
        gk_material([0.08, 0.08, 0.09], roughness = 0.92, metalness = 0.0)
            rotate([90, 0, 0]) cylinder(r = 0.80, h = 0.62, center = true, $fn = 16);
        gk_material([0.24, 0.26, 0.29], roughness = 0.45, metalness = 0.65)
            rotate([90, 0, 0]) cylinder(r = 0.38, h = 0.66, center = true, $fn = 12);
    }
}

module we_veh_transport(id = "cn171_373", slot = 0, collision = "none")
{
    we_part_chassis();
    we_part_flint_core();
    for (ax = [4.25, 1.85, -1.85, -4.25], sy = [-1, 1])
        translate([ax, sy * 1.82, 0.80]) we_part_wheel();
}

module we_road_ice_bridge()
{
    gk_flatten()
    {
        // Glossy dark black-ice bridge deck.
        gk_material([0.15, 0.21, 0.28], roughness = 0.14, metalness = 0.08)
            translate([0, 0, 7.6]) cube([13.0, 48.0, 0.8], center = true);
        // Piers & low guardrail.
        gk_material([0.22, 0.24, 0.28], roughness = 0.9, metalness = 0.05)
        {
            for (sy = [-16, 16])
                translate([0, sy, 3.6]) cube([10.0, 2.4, 7.2], center = true);
            translate([-6.2, 0, 8.4]) cube([0.5, 48.0, 0.9], center = true);
        }
    }
}

module we_prop_pylon(winch = true)
{
    gk_flatten()
    {
        gk_material([0.20, 0.23, 0.27], roughness = 0.72, metalness = 0.55)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 1.2, sy * 1.2, 9.0]) rotate([sy * 5.0, sx * -5.0, 0]) cube([0.35, 0.35, 18.0], center = true);
            translate([0, 0, 15.0]) cube([11.0, 0.8, 0.8], center = true);
        }
        gk_material([1.0, 0.25, 0.12], emission = 16.0)
            translate([0, 0, 18.2]) sphere(r = 0.32, $fn = 10);
    }
}

module we_veh_fuel_tanker(winch = true)
{
    gk_flatten()
    {
        gk_material([0.38, 0.22, 0.10], roughness = 0.78, metalness = 0.25)
            translate([0, 0, 2.0]) rotate([0, 90, 0]) cylinder(r = 1.35, h = 8.5, center = true, $fn = 16);
        gk_material([0.18, 0.20, 0.22], roughness = 0.85, metalness = 0.3)
            translate([5.2, 0, 1.7]) cube([2.6, 2.6, 2.4], center = true);
        gk_material([1.0, 0.55, 0.12], emission = 12.0)
            translate([5.2, 0, 3.15]) cube([0.6, 1.2, 0.3], center = true);
    }
}

module we_bldg_relay_pad()
{
    gk_flatten()
    {
        gk_material([0.20, 0.23, 0.27], roughness = 0.85, metalness = 0.25)
            translate([0, 0, 0.4]) cube([28.0, 28.0, 0.8], center = true);
        for (sx = [-1, 1], sy = [-1, 1])
            gk_material([0.25, 0.78, 1.0], emission = 14.0)
                translate([sx * 12.5, sy * 12.5, 2.5]) cube([0.6, 0.6, 4.2], center = true);
    }
    translate([0, 12.0, 0.8]) we_part_relay_beacon();
}

module we_part_relay_beacon()
{
    gk_flatten()
    {
        gk_material([0.22, 0.25, 0.30], roughness = 0.6, metalness = 0.6)
            cylinder(r1 = 1.6, r2 = 0.7, h = 14.0, $fn = 12);
        gk_material([0.35, 0.88, 1.0], emission = 32.0)
            translate([0, 0, 14.5]) sphere(r = 1.2, $fn = 14);
    }
}

module we_bldg_frozen_tower(h = 120, tilt = 10)
{
    gk_flatten()
    {
        rotate([tilt * 0.5, -tilt, 0])
            gk_material([0.20, 0.24, 0.30], roughness = 0.88, metalness = 0.12)
                translate([0, 0, h * 0.5 - 6.0]) cube([28.0, 26.0, h], center = true);
    }
}

module we_part_plume(scale_k = 1.0, collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            gk_material([0.35, 0.74, 1.0], emission = 32.0)
                cylinder(r1 = 105, r2 = 40, h = 3200, $fn = 16);
            gk_material([0.85, 0.96, 1.0], emission = 72.0)
                cylinder(r1 = 52, r2 = 16, h = 3400, $fn = 12);
        }
    }
}

module we_mega_engine(scale_k = 1.0, collision = "none")
{
    gk_flatten()
    {
        scale([scale_k, scale_k, scale_k])
        {
            gk_material([0.15, 0.18, 0.23], roughness = 0.78, metalness = 0.45)
            {
                cylinder(r1 = 480, r2 = 240, h = 220, $fn = 14);
                translate([0, 0, 220]) cylinder(r1 = 230, r2 = 155, h = 460, $fn = 14);
                for (i = [0 : 6])
                    rotate([0, 0, i * (360 / 7)])
                        translate([0, -280, 315]) rotate([-20, 0, 0]) cube([56, 95, 680], center = true);
            }
            gk_material([0.45, 0.80, 1.0], emission = 36.0)
                translate([0, 0, 675]) cylinder(r1 = 150, r2 = 135, h = 36, $fn = 18);
        }
    }
    translate([0, 0, 690 * scale_k]) we_part_plume(scale_k = scale_k);
}

module we_sky_jupiter(collision = "none")
{
    gk_flatten()
    {
        gk_material([0.52, 0.34, 0.22], emission = 1.2)
            sphere(r = 1480, $fn = 32);
        gk_material([0.66, 0.30, 0.18], emission = 1.6)
            translate([-220, -1420, -180]) scale([1.6, 0.25, 0.9]) sphere(r = 260, $fn = 20);
    }
}

module we_sky_station(collision = "none")
{
    gk_flatten()
    {
        gk_material([0.55, 0.62, 0.72], emission = 2.4)
        {
            difference()
            {
                cylinder(r = 95, h = 14, center = true, $fn = 28);
                cylinder(r = 72, h = 18, center = true, $fn = 28);
            }
            cylinder(r = 12, h = 160, center = true, $fn = 12);
        }
        gk_material([1.0, 0.22, 0.14], emission = 22.0)
            translate([0, 0, 82]) sphere(r = 5.5, $fn = 10);
    }
}

// ---- Scene Assembly ----

// 1 km snow basin + packed road + south deep-snow drift zone.
gk_material([0.36, 0.42, 0.50], roughness = 1.0, metalness = 0.0)
    translate([0, 50, -0.5]) cube([1100, 1100, 1.0], center = true);
gk_material([0.16, 0.20, 0.26], roughness = 0.32, metalness = 0.05)
    translate([0, 40, 0.04]) cube([18, 620, 0.10], center = true);

// Underground elevator portal exit.
translate([0, -240, 0]) we_bldg_portal();

// Convoy: 2 CN171-11 8x8 transporters heading north (+Y => rotate Z +90 since vehicle +X is forward).
translate([0, -218, 0]) rotate([0, 0, 90]) we_veh_transport(id = "cn171_373", slot = 0);
translate([11, -238, 0]) rotate([0, 0, 90]) we_veh_transport(id = "cn171_374", slot = 1);

// North Route: elevated black-ice broken overpass (x = -34).
translate([-34, -60, 0]) we_road_ice_bridge();
translate([-34, -10, 0]) rotate([0, 6, 0]) we_road_ice_bridge();
translate([-34, 42, 0]) we_road_ice_bridge();

// South Route: frozen riverbed deep-snow valley + winch pylons + fuel tanker.
translate([52, -70, 0]) we_prop_pylon();
translate([78, 10, 0]) we_prop_pylon();
translate([82, 72, 0]) rotate([0, 0, 125]) we_veh_fuel_tanker();
translate([64, 150, 0]) we_prop_pylon();
translate([28, 235, 0]) we_prop_pylon();

// Frozen skyscraper ruins framing the highway.
translate([-95, 110, 0]) rotate([0, 0, 15]) we_bldg_frozen_tower(h = 115, tilt = 11);
translate([118, 175, 0]) rotate([0, 0, -22]) we_bldg_frozen_tower(h = 148, tilt = -9);
translate([-145, 360, 0]) rotate([0, 0, 8]) we_bldg_frozen_tower(h = 185, tilt = 7);
translate([170, 440, 0]) rotate([0, 0, 28]) we_bldg_frozen_tower(h = 165, tilt = -12);

// Forward Flint Relay Pad #3.
translate([0, 320, 0]) we_bldg_relay_pad();

// L2 Forced-perspective Planetary Engines.
translate([0, 1400, -15]) we_mega_engine(scale_k = 1.0);
translate([-1550, 3200, -20]) we_mega_engine(scale_k = 0.72);
translate([1650, 3600, -20]) we_mega_engine(scale_k = 0.68);
translate([-2400, 4400, -20]) we_mega_engine(scale_k = 0.62);

// L3 Celestial backdrop.
translate([1050, 5600, 2650]) we_sky_jupiter();
translate([-360, 2500, 1450]) rotate([68, 18, 12]) we_sky_station();

// ---- 54 s 9-Beat Camera Rail (gk_camera_lookat_key) ----
// Beat 1 (0.0s): low inside portal exit as blast gate rises and #373 rolls out.
gk_camera_lookat_key(eye = [-3.6, -242.0, 2.2], target = [0.5, -175.0, 4.5], path = "longtake", t = 0.0, fov = 42, ease = "linear");
// Beat 2 (5.5s): tight low-angle track past the 8x8 tires onto frozen basin.
gk_camera_lookat_key(eye = [-11.5, -188.0, 2.6], target = [2.0, -110.0, 6.0], path = "longtake", t = 5.5, fov = 40, ease = "inout");
// Beat 3 (11.5s): glide past the North Route black-ice broken overpass piers.
gk_camera_lookat_key(eye = [-20.0, -118.0, 7.5], target = [4.0, 60.0, 16.0], path = "longtake", t = 11.5, fov = 42, ease = "inout");
// Beat 4 (18.0s): crane rise showing convoy + South deep-snow pylons & fuel tanker.
gk_camera_lookat_key(eye = [-26.0, -52.0, 24.0], target = [22.0, 260.0, 55.0], path = "longtake", t = 18.0, fov = 43, ease = "inout");
// Beat 5 (24.5s): sweep over Forward Relay Pad #3 tilting up at the Planetary Engine.
gk_camera_lookat_key(eye = [-18.0, 65.0, 42.0], target = [0.0, 1400.0, 430.0], path = "longtake", t = 24.5, fov = 46, ease = "inout");
// Beat 6 (31.0s): rapid climb alongside the glowing plasma plume.
gk_camera_lookat_key(eye = [-140.0, 120.0, 220.0], target = [15.0, 1400.0, 720.0], path = "longtake", t = 31.0, fov = 48, ease = "inout");
// Beat 7 (38.0s): wide pull-back revealing the flanking distant engine array.
gk_camera_lookat_key(eye = [-320.0, -180.0, 520.0], target = [60.0, 2200.0, 960.0], path = "longtake", t = 38.0, fov = 50, ease = "inout");
// Beat 8 (45.0s): climb past Navigator Space Station silhouette.
gk_camera_lookat_key(eye = [-480.0, 1550.0, 1280.0], target = [280.0, 4200.0, 2050.0], path = "longtake", t = 45.0, fov = 50, ease = "inout");
// Beat 9 (54.0s): wide cosmic settle framing plumes, station, and Jupiter Great Red Spot.
gk_camera_lookat_key(eye = [-620.0, 780.0, 1480.0], target = [420.0, 5200.0, 2350.0], path = "longtake", t = 54.0, fov = 52, ease = "out");
