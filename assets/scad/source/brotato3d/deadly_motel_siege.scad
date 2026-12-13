use <surface_city.scad>
use <../../lib/kit_wandering.scad>
use <../../lib/gk_camera.scad>

we_m_snow() translate([0,0,-0.24]) we_boxc([112,84,0.41]);
frozen_lane(112,11,-0.01);
for(i=[-2:2]) translate([i*17, i%2*3,0]) rotate([0,0,13*i]) dd_veh_derelict(i);

// Broken viaduct and abandoned service station
for(x=[-31,-15,19,35]) translate([x,11,0]) dd_bldg_viaduct();
for(x=[-32,-6,21]) translate([x,-19,0]) rotate([0,0,180]) dd_bldg_shell(x+50,19,11,7);

gk_camera_lookat([54, -54, 36], [0, 1, 0], "motel-overview", 50);
gk_camera_lookat([-4, 11, 2.2], [-10, 0, 1], "siege-line", 58);
gk_camera_lookat([41, -10, 7], [30, -21, 1], "fuel-stop", 52);
