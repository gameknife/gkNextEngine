// ============================================================================
// brotato_weapons.scad - Brotato3D held weapons (a ScadRig used as a catalog of
// static models, the same trick as nextdayz_weapons.scad).
//
// Each bone_wpn_<weaponId> is one weapon; weaponId matches weapons.json. Model
// space is the survivor weapon frame: origin = firing-hand grip, muzzle -Y,
// top +Z, so Brotato3D hangs it on bone_weapon_socket unchanged.
// ============================================================================

use <../lib/rig_forms.scad>

// Six sealed power tools share the convoy's ceramic housings and luminous charge strips.
module field_tool(length, width, accent, bands, forks = 1, pod = false)
{
    dark = [0.045,0.068,0.093];
    white = [0.62,0.7,0.77];
    color(dark) translate([0,0.065,0.036]) rf_box([0.094,0.41,0.134],0.021);
    color(white) translate([0,0.202,0.053]) rf_box([0.106,0.136,0.16],0.02);
    color(dark) translate([0,-length/2,0.068]) rf_box([width,length,0.119],0.02);
    for(side=[-1,1])
        color(white) translate([side*width*0.5,-length*0.37,0.071])
            rf_box([0.032,length*0.69,0.146],0.012);
    for(i=[0:bands-1])
        color(accent) translate([0,-0.08-i*length*0.52/bands,0.126])
            rf_box([width+0.048,0.035,0.05],0.007);
    for(i=[0:forks-1])
        translate([(i-(forks-1)/2)*width/forks,-length,0.066])
        {
            color(white) rf_box([width*0.74/forks,0.17,0.102],0.009);
            color(accent) translate([0,-0.087,0]) cube([width*0.56/forks,0.012,0.074],center=true);
        }
    if(pod) color(accent) translate([0,-length*0.47,-0.061])
        rotate([90,0,0]) cylinder(h=length*0.68,r=width*0.53,center=true,$fn=8);
}
module bone_wpn_smg() { field_tool(0.395,0.106,[0.03,0.87,1],2); }
module bone_wpn_shotgun() { field_tool(0.51,0.208,[1,0.47,0.03],3,3); }
module bone_wpn_sniper()
{
    field_tool(0.935,0.095,[0.3,0.74,1],5);
    color([0.12,0.19,0.23]) translate([0,-0.15,0.19]) rf_box([0.085,0.31,0.106],0.02);
}
module bone_wpn_rocket() { field_tool(0.63,0.254,[1,0.28,0.03],2,1,true); }
module bone_wpn_flamethrower() { field_tool(0.52,0.146,[1,0.12,0.018],4,2,true); }
module bone_wpn_laser() { field_tool(0.655,0.14,[0.02,1,0.7],7,2); }

module bone_root()
{
    bone_wpn_smg(); bone_wpn_shotgun(); bone_wpn_sniper(); bone_wpn_rocket();
    bone_wpn_flamethrower(); bone_wpn_laser();
}

bone_root();
