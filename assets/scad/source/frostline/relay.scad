// FR-08 / Wind Ridge. Coordinates in metres, travel along +X.
use <carrier.scad>
use <station.scad>
$fn = 12;
terrain = ["gkterr1", [760,760], [190,190], 478,
           [0,0,0,80], undef, "polar",
           [["road",[[-210,0],[210,0]],10.5],
            ["pad",[-140,0],[64,52],0,7,"snow"],
            ["pad",[140,0],[72,65],0,7,"snow"]]];
gk_terrain(terrain, detail=true);
translate([-140,0,0]) fr_carrier(id="r8_04",slot=0,speed=0,fleet=true,collision="none");
translate([-140,0,0]) nw_site(id="yard",kind="load",r=17,collision="none");
translate([140,0,0]) nw_site(id="mast",kind="deliver",r=20,collision="none");
translate([140,0,0]) fr_station();
fr_landscape();
