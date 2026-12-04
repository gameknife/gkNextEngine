// ============================================================================
// spike_scale.scad - W0-1 scale & emission probe for NextWandering.
//
// Validates Reverse-Z depth, PathTracing emission visibility, and visual scale
// ratio within default r.camera.farPlane = 10,000 m:
//   - L1 Playable 1:1 foreground (portal exit, 8x8 CN171-11 blockout, frozen
//     overpass & skyscraper ruins on 1 km snow basin)
//   - L2 Forced-perspective macro layer (680 m tall primary Planetary Engine at
//     y = 1400 m with 3800 m plasma plume + distant engine array at 3..4.5 km)
//   - L3 Celestial backdrop (Jupiter disc at 5.6 km + Navigator ring at 2.6 km)
// ============================================================================
use <../../lib/gk_camera.scad>

$fn = 24;

// 1 km frozen snow basin ground plane (proxy for gk_terrain).
module probe_snow_basin()
{
    gk_material([0.36, 0.41, 0.48], roughness = 1.0, metalness = 0.0)
        translate([0, 150, -0.5]) cube([1400, 1400, 1.0], center = true);

    // Packed dark ice highway leading north toward the Planetary Engine.
    gk_material([0.16, 0.20, 0.25], roughness = 0.28, metalness = 0.05)
        translate([0, 100, 0.05]) cube([18, 700, 0.12], center = true);
}

// Underground elevator portal exit (1:1 scale, warm industrial amber contrast).
module probe_portal()
{
    gk_material([0.18, 0.20, 0.23], roughness = 0.85, metalness = 0.25)
    {
        for (sx = [-1, 1])
            translate([sx * 11, 0, 7]) cube([4, 22, 14], center = true);
        translate([0, 0, 14.5]) cube([26, 22, 2.5], center = true);
    }
    // Warm portal exit beacons.
    for (sx = [-1, 1], y = [-8, 0, 8])
        gk_material([1.0, 0.45, 0.12], emission = 16.0)
            translate([sx * 8.8, y, 10.5]) cube([0.4, 2.2, 0.6], center = true);
}

// 1:1 8x8 CN171-11 heavy transporter blockout (12.2 m long, facing +Y).
module probe_transporter_8x8()
{
    // Armored body + high-CoM Flint Core cradle.
    gk_material([0.28, 0.14, 0.11], roughness = 0.65, metalness = 0.35)
        translate([0, 0, 2.5]) cube([3.6, 12.2, 2.6], center = true);
    // Glowing cyan Flint reactor core in rear cradle.
    gk_material([0.30, 0.85, 1.0], emission = 12.0)
        translate([0, -2.5, 4.1]) cube([2.2, 4.5, 1.2], center = true);
    // Twin forward headlamps.
    for (sx = [-1, 1])
        gk_material([1.0, 0.92, 0.75], emission = 28.0)
            translate([sx * 1.25, 6.18, 2.0]) cube([0.65, 0.15, 0.35], center = true);
    // 8 giant 1.6 m tires (4 axles).
    gk_material([0.08, 0.08, 0.09], roughness = 0.9, metalness = 0.0)
        for (sx = [-1, 1], ay = [4.2, 1.8, -1.8, -4.2])
            translate([sx * 1.85, ay, 0.8]) rotate([0, 90, 0]) cylinder(r = 0.8, h = 0.62, center = true);
}

// Frozen ruined skyscraper silhouettes framing the highway.
module probe_ruins()
{
    gk_material([0.22, 0.26, 0.32], roughness = 0.85, metalness = 0.15)
    {
        translate([-75, 180, 48]) rotate([6, -12, 15]) cube([28, 26, 110], center = true);
        translate([92, 240, 62]) rotate([-8, 10, -22]) cube([32, 30, 145], center = true);
        translate([-130, 420, 80]) rotate([4, 7, 5]) cube([40, 36, 180], center = true);
        translate([155, 510, 70]) rotate([-5, -9, 30]) cube([36, 36, 160], center = true);
    }
}

// Forced-perspective Planetary Engine (no collision).
module probe_planetary_engine(scale_k = 1.0, collision = "none")
{
    scale([scale_k, scale_k, scale_k])
    {
        // Base mount & 7 inward-leaning thrust buttresses.
        gk_material([0.16, 0.19, 0.24], roughness = 0.75, metalness = 0.45)
        {
            cylinder(r1 = 480, r2 = 240, h = 220, $fn = 14);
            translate([0, 0, 220]) cylinder(r1 = 230, r2 = 155, h = 460, $fn = 14);
            for (i = [0 : 6])
                rotate([0, 0, i * (360 / 7)])
                    translate([0, -280, 315]) rotate([-20, 0, 0]) cube([56, 95, 680], center = true);
        }
        // Nozzle glow ring.
        gk_material([0.45, 0.78, 1.0], emission = 30.0)
            translate([0, 0, 675]) cylinder(r1 = 150, r2 = 135, h = 35, $fn = 18);
        // Inner white-blue core plasma plume + outer cyan sheath.
        gk_material([0.38, 0.76, 1.0], emission = 28.0)
            translate([0, 0, 690]) cylinder(r1 = 105, r2 = 42, h = 3200, $fn = 16);
        gk_material([0.85, 0.96, 1.0], emission = 65.0)
            translate([0, 0, 690]) cylinder(r1 = 55, r2 = 18, h = 3400, $fn = 12);
    }
}

// Celestial Jupiter + Navigator Space Station silhouettes (within zFar = 10 km).
module probe_celestial(collision = "none")
{
    // Giant banded Jupiter silhouette on upper-right sky.
    translate([1050, 5600, 2650])
    {
        gk_material([0.52, 0.34, 0.22], emission = 1.4)
            sphere(r = 1480, $fn = 32);
        // Subtle equatorial storm band & Great Red Spot proxy.
        gk_material([0.66, 0.30, 0.18], emission = 1.8)
            translate([-220, -1420, -180]) scale([1.6, 0.25, 0.9]) sphere(r = 260, $fn = 20);
    }
    // Navigator Space Station ring silhouette.
    translate([-360, 2500, 1450]) rotate([68, 18, 12])
    {
        gk_material([0.55, 0.62, 0.70], emission = 2.5)
        {
            difference()
            {
                cylinder(r = 95, h = 14, center = true, $fn = 28);
                cylinder(r = 72, h = 18, center = true, $fn = 28);
            }
            cylinder(r = 12, h = 160, center = true, $fn = 12);
        }
    }
}

probe_snow_basin();
translate([0, -240, 0]) probe_portal();
translate([0, -165, 0]) probe_transporter_8x8();
translate([14, -120, 0]) probe_transporter_8x8();
probe_ruins();

// Primary Planetary Engine at 1.4 km + distant array at 3.2..4.4 km.
translate([0, 1400, -15]) probe_planetary_engine(scale_k = 1.0);
translate([-1550, 3200, -20]) probe_planetary_engine(scale_k = 0.72);
translate([1650, 3600, -20]) probe_planetary_engine(scale_k = 0.68);
translate([-2400, 4400, -20]) probe_planetary_engine(scale_k = 0.62);
probe_celestial();

// Camera 0 (default): low hero angle behind 8x8 transporter looking toward Planetary Engine & Jupiter.
gk_camera_lookat(eye = [-16, -195, 5.5], target = [25, 1400, 520], name = "surface_hero", fov = 45);
// Camera 1: elevated pull-out angle verifying far-plane depth & multi-engine composition.
gk_camera_lookat(eye = [-260, -480, 420], target = [100, 1800, 820], name = "pullout_wide", fov = 52);
