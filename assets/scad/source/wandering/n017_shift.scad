// N-017 shift dressing. Keep the central lane clear of geometry and collision.
module nw_snow_lip(length, width, height, collision="none")
{
    gk_flatten() we_m_snow(we_SNOW(), s=2.2)
        hull()
        {
            scale([length/2, width/2, height*0.65]) sphere(r=1, $fn=12);
            translate([length*0.09, -width*0.16, height*0.62])
                scale([length*0.34, width*0.16, height*0.38]) sphere(r=1, $fn=10);
        }
}

module nw_snow_picket(lean, collision="none")
{
    gk_flatten() rotate([lean,0,0])
    {
        we_m_steel() translate([0,0,0.65]) cylinder(h=2.5,r=0.07,center=true,$fn=8);
        for (i=[0:2]) translate([0,0,1.32+i*0.26])
            we_m_paint([0.95,0.14,0.025]) we_boxc([0.19,0.19,0.14]);
        we_m_emit(we_LAMP_WARM(),e=3) translate([0,0,2]) we_boxc([0.14,0.14,0.15]);
    }
}

// First buried cut, then the approach to CN171. Pairs thin out as the road disappears.
for (p=[[321,-190,44,0.35],[333,-175,15,0.52],[345,-172,5,0.96],[357,-185,7,0.79],
        [369,-171,12,0.6],[385,-181,23,0.34],[406,-155,18,0.5],[417,-165,21,0.78],
        [429,-148,22,1.12],[438,-158,16,0.85]])
    ter_place(TERR,p[0],p[1]) rotate([0,0,p[2]])
    {
        nw_snow_lip(10,4.8,p[3]);
        nw_snow_picket(p[3]*23);
    }
for (p=[[341,-186,7],[363,-172,11],[421,-163,22]])
    ter_place(TERR,p[0],p[1]) rotate([0,-5,p[2]]) gk_flatten()
    {
        we_m_steel() translate([0,0,0.65]) we_boxc([6,0.18,0.23]);
        for (x=[-2.6,0,2.6]) we_m_steel() translate([x,0,0.15]) we_boxc([0.18,0.18,1.2]);
        we_m_hazard() translate([2.6,0,0.8]) we_boxc([0.24,0.22,0.42]);
    }

// A service bench and tyre rack just outside the drive-through bays.
module nw_service_bench(collision="none")
{
    gk_flatten()
    {
        we_m_hazard() translate([0,0,0.17]) we_boxc([5.2,1.4,0.36]);
        we_m_plate([0.62,0.17,0.05]) translate([-1.24,0,0.85]) we_boxc([2.1,1.14,1.06]);
        for (z=[0.52:0.22:1.25]) we_m_steel() translate([-1.24,0.58,z]) we_boxc([1.62,0.06,0.05]);
        for (x=[0.52,1.15,1.78]) translate([x,0,1.09]) rotate([0,90,0])
            we_m_tire() rotate_extrude($fn=20) translate([0.54,0]) square([0.4,0.56],center=true);
        for (x=[-2.45,2.45])
        {
            we_m_paint() translate([x,0,1.62]) we_boxc([0.14,0.14,3.24]);
            translate([x,0,3.25]) rotate([0,0,180]) we_flood_lamp(w=0.8,h=0.24,depth=0.2,c=we_LAMP_WARM(),e=10);
        }
    }
}
ter_place(TERR,-195,-315) rotate([0,0,-90]) nw_service_bench();
ter_place(TERR,-164,-319) rotate([0,0,90]) nw_service_bench();
for (x=[-198,-192,-166,-160]) ter_place(TERR,x,-305) nw_snow_lip(5,1.6,0.31);

// LT-06 left the road here. Only a visual trace, no traction bonus.
nw_trail([[-89,-292],[-77,-291],[-67,-287],[-57,-282],[-46,-281]],gauge=2.84,age=0.42,firm=false);
for (p=[[-72,-274,-16],[-59,-270,9],[-28,-280,27]])
    ter_place(TERR,p[0],p[1]) rotate([0,0,p[2]])
    {
        translate([0,0,-1.2]) rotate([4,7,0]) we_prop_container(seed=33,winch=false);
        translate([0,-1.46,0]) nw_snow_lip(9,4.1,1.21);
        translate([4,-2,0]) nw_snow_picket(-39);
    }

// The relay heat exchanger comes to life with the first shipment.
module nw_shift_fan(anim_axis="y",anim_spin=0,collision="none")
{
    gk_flatten()
    {
        for (i=[0:5]) rotate([0,i*60,0]) translate([0,0,0.77])
            we_m_steel() rotate([0,0,23]) we_boxc([0.42,0.12,1.05]);
        we_m_paint() rotate([90,0,0]) cylinder(r=0.36,h=0.45,center=true,$fn=12);
    }
}
ter_place(TERR,202,356)
{
    gk_flatten()
    {
        we_m_plate() translate([0,0,2.1]) we_boxc([9,2,4.6]);
        for (x=[-2,2]) translate([x,-1.06,2.3]) rotate([90,0,0])
        {
            we_m_rubber() cylinder(r=1.5,h=0.1,$fn=24);
            we_m_hazard() rotate_extrude($fn=24) translate([1.6,0]) square([0.16,0.6],center=true);
        }
        for (z=[1,1.8]) translate([8,0,z]) rotate([0,90,0]) we_m_paint() cylinder(h=8,r=0.28,center=true,$fn=12);
    }
    for (x=[-2,2]) translate([x,-1.36,2.3])
    {
        nw_state(contract="first_flint",when="pending") nw_shift_fan();
        nw_state(contract="first_flint",when="done") nw_shift_fan(anim_spin=x*44);
    }
    nw_state(contract="first_flint",when="done")
        for (x=[-4:2:4]) translate([x,0,4.6]) we_beacon_lamp(r=0.2,c=[0.08,0.85,0.58],e=12);
}
