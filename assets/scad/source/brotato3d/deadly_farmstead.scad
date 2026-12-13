use <surface_city.scad>
use <../../lib/kit_wandering.scad>
use <../../lib/gk_camera.scad>

we_m_snow() translate([0,0,-0.24]) we_boxc([112,84,0.41]);
frozen_lane(112,11,-0.01);
for(i=[-2:2]) translate([i*17, i%2*3,0]) rotate([0,0,13*i]) dd_veh_derelict(i);

// Frozen district heating plant
for(x=[-22,0,22], y=[-17,17]) translate([x,y,0]) dd_bldg_cell();
for(side=[-1,1]) translate([side*32,0,0]) rotate([0,0,90]) dd_bldg_shell(37,17,10,6);

gk_camera_lookat([48, -52, 34], [0, 0, 0], "farmstead-overview", 50);
gk_camera_lookat([-2, -13, 2.4], [-5, 6, 1.2], "harvester-ambush", 58);
