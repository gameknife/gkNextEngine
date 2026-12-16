// N-017 shift dressing. Keep the central lane clear of geometry and collision.
module nw_snow_lip(length, width, height, collision="none")
{
    gk_flatten() we_m_snow(we_SNOW(), s=2.2)
        hull()
        {
            translate([0,0,-height*0.4]) scale([length/2, width/2, height*1.08]) sphere(r=1, $fn=12);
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
        // Jacketed coolant pipes terminate in a supported return manifold.
        for (z=[1,1.8])
        {
            translate([8,0,z]) rotate([0,90,0]) we_m_paint() cylinder(h=8,r=0.28,center=true,$fn=12);
            for (x=[4.8,7.4,11.3]) translate([x,0,z]) rotate([0,90,0])
                we_m_steel() cylinder(h=0.18,r=0.36,center=true,$fn=12);
        }
        for (x=[7.4,12])
        {
            we_m_conc() translate([x,0,-0.27]) we_boxc([1.2,1.6,1.4]);
            we_m_steel() translate([x,0,0.6]) we_boxc([0.42,0.46,0.86]);
        }
        we_m_plate() translate([12,0,1.56]) we_boxc([0.91,1.1,1.98]);
        we_m_hazard() translate([12,0,2.36]) we_boxc([0.94,1.13,0.16]);
    }
    for (x=[-2,2]) translate([x,-1.36,2.3])
    {
        nw_state(contract="first_flint",when="pending") nw_shift_fan();
        nw_state(contract="first_flint",when="done") nw_shift_fan(anim_spin=x*44);
    }
    nw_state(contract="first_flint",when="done")
        for (x=[-4:2:4]) translate([x,0,4.6]) we_beacon_lamp(r=0.2,c=[0.08,0.85,0.58],e=12);
}

// Insulated suits. +X faces forward. The glove swings about the elbow, visor about the collar.
module nw_visor(c,anim_swing=16,anim_period=5,anim_axis="z",collision="none")
{
    gk_flatten()
    {
        we_m_paint(c) scale([0.195,0.186,0.205]) sphere(1,$fn=14);
        we_m_rubber() translate([0.092,0,0]) scale([0.126,0.179,0.134]) sphere(1,$fn=14);
        we_m_chrome([0.16,0.29,0.34]) translate([0.187,0,0.025]) gk_round_box([0.08,0.26,0.095],r=0.036,segs=2);
        we_m_emit(we_LAMP_WARM(),e=3) translate([0.154,0,0.126]) we_boxc([0.055,0.12,0.04]);
    }
}
module nw_glove(c,anim_swing=24,anim_period=1.7,anim_axis="x",collision="none")
{
    gk_flatten()
    {
        we_m_paint(c) cylinder(h=0.32,r=0.096,$fn=10);
        we_m_paint([0.86,0.89,0.82]) translate([0,0,0.21]) cylinder(r=0.101,h=0.055,$fn=10);
        we_m_rubber() translate([0,0,0.37]) scale([0.092,0.076,0.13]) sphere(1,$fn=10);
    }
}
module nw_worker(c=[0.96,0.31,0.035],wave=false,helmet=[0.86,0.87,0.8],collision="none")
{
    gk_flatten()
    {
        for (s=[-1,1]) translate([s*0.064,s*0.15,0])
        {
            we_m_rubber() translate([0.045,0,0.104]) gk_round_box([0.39,0.22,0.23],r=0.06,segs=2);
            we_m_plate([0.095,0.13,0.16]) translate([0,0,0.52]) gk_round_box([0.27,0.24,0.84],r=0.09,segs=2);
            we_m_paint(c) translate([0,0,0.35]) we_boxc([0.28,0.244,0.065]);
        }
        we_m_paint(c) translate([0,0,1.18]) gk_round_box([0.42,0.57,0.78],r=0.14,segs=3);
        we_m_armor() translate([-0.25,0,1.22]) gk_round_box([0.21,0.4,0.54],r=0.05,segs=2);
        for (z=[1.09,1.36]) we_m_paint([0.82,0.87,0.81]) translate([0,0,z]) gk_round_box([0.44,0.59,0.063],r=0.028,segs=2);
        we_m_rubber() translate([0,0,1.52]) cylinder(r=0.23,h=0.095,$fn=12);
        for (s=[-1,1])
        {
            tip=wave && s==1 ? [0.08,0.56,1.53] : [0.14,s*0.34,1.12];
            we_m_paint(c) we_link([0,s*0.22,1.43],tip,0.124,10);
            if (!wave || s==-1)
            {
                we_m_paint(c) we_link(tip,[0.34,s*0.21,1.08],0.095,10);
                we_m_rubber() translate([0.36,s*0.2,1.08]) sphere(r=0.1,$fn=10);
            }
        }
    }
    translate([0,0,1.73]) nw_visor(c=helmet,anim_period=wave?3.6:6.2);
    if (wave) translate([0.08,0.56,1.53]) nw_glove(c=c,anim_swing=26);
}

// Staff stay behind the line of the workshop equipment.
ter_place(TERR,-193.7,-314) rotate([0,0,176]) nw_worker();
ter_place(TERR,-165.35,-319) nw_worker(c=[0.86,0.56,0.05]);
ter_place(TERR,-195,-311.4) rotate([0,0,-36]) nw_worker(c=[0.16,0.42,0.63],wave=true);

// Side-window silhouette on the LT's opaque cab. The CN has a glazed interior.
module nw_cab_people(collision="none") { children(); }
ter_place(TERR,-45,-281) nw_state(contract="recover_light",when="occupied") nw_cab_people()
    translate([4.43,-1.63,3.0]) rotate([0,0,-90]) scale([0.18,1,1])
    {
        we_m_paint([0.85,0.15,0.035]) translate([0,0,-0.19]) we_boxc([0.36,0.54,0.25]);
        translate([0,0,0.105]) nw_visor(c=[0.86,0.88,0.9],anim_swing=9);
    }
for (p=N017_PROPS) if (p[0]=="stranded")
    translate([p[1],p[2],p[3]]) rotate([0,0,p[4]]) nw_state(contract="recover_heavy",when="occupied") nw_cab_people()
        for (s=[-1,1]) translate([3.67,0.8*s,3.21])
        {
            we_m_paint([0.92,0.43,0.045]) translate([0,0,-0.39]) gk_round_box([0.42,0.52,0.5],r=0.1,segs=2);
            nw_visor(c=s==1?[0.96,0.6,0.04]:[0.77,0.8,0.85],anim_period=5+s);
        }

ter_place(TERR,-43,-276) nw_state(contract="recover_light",when="relieved")
    rotate([0,0,-100]) nw_worker(c=[0.9,0.13,0.035],wave=true);
ter_place(TERR,448,-151) nw_state(contract="recover_heavy",when="relieved")
    rotate([0,0,163]) nw_worker(c=[0.94,0.66,0.055],wave=true,helmet=[0.94,0.61,0.06]);

// The pedestal belongs to the tower. Only the dish above its bearing slews after power-up.
module nw_tracking_dish(anim_swing=0,anim_axis="z",anim_period=17,collision="none")
{
    gk_flatten()
        // 凹面极地雷达抛物面碟（双层错阶 + 背筋 + 三脚架中心馈源）
        rotate([0, 38, 0])
        {
            we_m_plate([0.74, 0.77, 0.80], s = 1.6, rows = 1, cols = 2, chip = 0.04, frost = 0.06, seed = 409)
            {
                cylinder(r1 = 0.35, r2 = 2.45, h = 0.72, $fn = 18);
                translate([0, 0, 0.65]) rotate_extrude($fn = 18) translate([2.42, 0, 0]) square([0.14, 0.18], center = true);
            }
            we_m_metal([0.32, 0.34, 0.37], r = 0.4)
            {
                for (k = [0 : 2])
                    rotate([0, 0, k * 120]) we_link([2.1, 0, 0.65], [0, 0, 2.05], 0.045, 5);
                translate([0, 0, 2.05]) cylinder(r = 0.22, h = 0.32, center = true, $fn = 10);
            }
        }
}

// Projected silhouette sits between the light strip and the mullions of the opaque cabin.
module nw_observer(anim_swing=4,anim_axis="y",anim_period=7,collision="none")
{
    gk_flatten() we_m_rubber()
    {
        translate([0,0,0.22]) scale([0.31,0.009,0.32]) sphere(1,$fn=14);
        translate([0,0,0.64]) scale([0.153,0.009,0.185]) sphere(1,$fn=14);
        translate([0.14,0,0.63]) scale([0.065,0.008,0.055]) sphere(1,$fn=8);
    }
}

module nw_bridge_signal(c,collision="none")
{
    gk_flatten()
    {
        we_m_hazard() translate([0,0,0.32]) we_boxc([0.82,0.82,0.74]);
        we_m_steel() cylinder(h=3.1,r=0.085,$fn=8);
        we_m_rubber() translate([0,0,3]) we_boxc([0.62,0.5,0.86]);
        translate([0,0,3.45]) we_beacon_lamp(r=0.29,c=c,e=16);
        for (s=[-1,1]) translate([0,0.26*s,3]) we_m_emit(c,e=8)
            rotate([90,0,0]) cylinder(h=0.06,r=0.23,center=true,$fn=12);
    }
}
for (x=[-307,-294]) ter_place(TERR,x,56)
{
    nw_state(contract="west_bridge",when="pending") nw_bridge_signal(c=we_LAMP_RED());
    nw_state(contract="west_bridge",when="done") nw_bridge_signal(c=[0.04,0.94,0.44]);
}
ter_place(TERR,-311,59) nw_state(contract="west_bridge",when="crew")
{
    rotate([0,0,-90]) nw_service_bench();
    translate([1.1,0,0]) rotate([0,0,180]) nw_worker();
}
ter_place(TERR,-294,59)
{
    nw_state(contract="west_bridge",when="half") rotate([0,0,-120]) nw_worker(c=[0.96,0.63,0.05]);
    nw_state(contract="west_bridge",when="done") rotate([0,0,132]) nw_worker(wave=true);
}
