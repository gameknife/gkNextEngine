// Field tool silhouettes, in weapons.json order.
use <../../characters/brotato_weapons.scad>
use <../../lib/gk_camera.scad>
for(i=[0:5]) translate([(i-2.5)*0.51,0,0])
{
    color([0.055,0.085,0.11]) translate([0,-0.33,-0.27]) cube([0.49,1.56,0.06],center=true);
    color([0.88,0.29,0.025]) translate([0,0.39,-0.23]) cube([0.35,0.037,0.02],center=true);
    if(i==0) bone_wpn_smg();
    if(i==1) bone_wpn_shotgun();
    if(i==2) bone_wpn_sniper();
    if(i==3) bone_wpn_flamethrower();
    if(i==4) bone_wpn_rocket();
    if(i==5) bone_wpn_laser();
}
gk_camera_lookat([0.45,-1.47,2.37],[0,-0.32,0],"tools",48);
