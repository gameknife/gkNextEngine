use <surface_city.scad>
use <../../lib/kit_wandering.scad>
use <../../lib/gk_camera.scad>

we_m_snow() translate([0,0,-0.24]) we_boxc([112,84,0.41]);
frozen_lane(112,11,-0.01);
for(i=[-2:2]) translate([i*17, i%2*3,0]) rotate([0,0,13*i]) dd_veh_derelict(i);

// Polar shuttle terminal
for(x=[-18,0,18]) translate([x,17,0]) dd_bldg_lift();
for(side=[-1,1]) translate([side*23,-16,0]) dd_bldg_shell(27,18,12,5);

gk_camera_lookat([56, -56, 38], [0, 3, 0], "depot-overview", 50);
gk_camera_lookat([4, -12, 2.1], [6, 11, 1], "triage-lane", 58);
gk_camera_lookat([-42, -17, 4], [-15, -22, 1], "evacuation-convoy", 52);
