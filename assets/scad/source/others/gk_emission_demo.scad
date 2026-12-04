// ============================================================================
// gk_emission_demo.scad - Verifies gk_material(..., emission = ...) in SCAD.
//
// Shows a cool blue plasma column, a warm amber warning strip, and a dark
// concrete enclosure with matte + glossy metallic blocks so both direct HDR
// radiance and PathTracing diffuse/specular GI bounce are easy to inspect.
// ============================================================================
use <../../lib/gk_camera.scad>

$fn = 24;

module demo_bay()
{
    // Matte dark concrete floor and back/side enclosure.
    gk_material([0.22, 0.24, 0.27], roughness = 1.0, metalness = 0.0)
        gk_texture("concrete", scale = 2.0)
    {
        translate([0, 0, -0.25]) cube([16, 16, 0.5], center = true);
        translate([0, 7.5, 4.0]) cube([16, 0.6, 8.0], center = true);
        translate([-7.7, 0, 4.0]) cube([0.6, 16, 8.0], center = true);
        translate([7.7, 0, 4.0]) cube([0.6, 16, 8.0], center = true);
        translate([0, 0, 8.0]) cube([16, 16, 0.5], center = true);
    }

    // Matte snow/plaster pedestals to catch colored GI bounce clearly.
    gk_material([0.42, 0.44, 0.48], roughness = 1.0, metalness = 0.0)
    {
        translate([-2.8, 1.5, 0.6]) cube([2.0, 2.0, 1.2], center = true);
        translate([2.8, 1.5, 0.6]) cube([2.0, 2.0, 1.2], center = true);
    }

    // Glossy steel cylinder between emitters to catch specular highlights.
    gk_material([0.48, 0.50, 0.55], roughness = 0.18, metalness = 0.85)
        translate([0, 1.8, 0]) cylinder(r = 0.7, h = 2.6);

    // Cool blue plasma column (high emission, simulating planetary engine plume).
    translate([-2.8, 1.5, 1.2])
    {
        gk_material([0.35, 0.72, 1.0], emission = 18.0)
            cylinder(r1 = 0.42, r2 = 0.28, h = 4.6);
        gk_material([0.85, 0.96, 1.0], emission = 45.0)
            cylinder(r1 = 0.18, r2 = 0.12, h = 4.7);
    }

    // Warm orange industrial beacon strip (underground portal contrast).
    translate([2.8, 1.5, 1.2])
    {
        gk_material([0.15, 0.16, 0.18], roughness = 0.55, metalness = 0.7)
            translate([0, 0, 1.4]) cube([0.7, 0.7, 2.8], center = true);
        for (z = [0.6, 1.4, 2.2])
            gk_material([1.0, 0.42, 0.12], emission = 14.0)
                translate([0, -0.37, z]) cube([0.55, 0.06, 0.22], center = true);
    }
}

demo_bay();

gk_camera_lookat(eye = [1.8, -8.5, 3.2], target = [0.0, 1.8, 2.2], name = "emission_overview", fov = 48);
