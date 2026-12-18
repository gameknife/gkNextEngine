// N-017 shift dressing. Keep the central lane clear of geometry and collision.
module nw_snow_lip_proto(collision="none")
{
    gk_flatten() we_m_snow(we_SNOW(), s=2.2)
        hull()
        {
            translate([0,0,-0.4]) scale([0.5, 0.5, 1.08]) sphere(r=1, $fn=12);
            translate([0.09, -0.16, 0.62])
                scale([0.34, 0.16, 0.38]) sphere(r=1, $fn=10);
        }
}
module nw_snow_lip(length, width, height, collision="none")
{
    scale([length, width, height]) nw_snow_lip_proto(collision=collision);
}

module nw_snow_picket_proto(collision="none")
{
    gk_flatten()
    {
        we_m_steel() translate([0,0,0.65]) cylinder(h=2.5,r=0.07,center=true,$fn=8);
        for (i=[0:2]) translate([0,0,1.32+i*0.26])
            we_m_paint([0.95,0.14,0.025]) we_boxc([0.19,0.19,0.14]);
        we_m_emit(we_LAMP_WARM(),e=3) translate([0,0,2]) we_boxc([0.14,0.14,0.15]);
    }
}
module nw_snow_picket(lean, collision="none")
{
    rotate([lean,0,0]) nw_snow_picket_proto(collision=collision);
}

// The old drivers backed out and tried a different line. These ruts never
// enter the lane grip map. Endpoints mark the last position of the front axle.
module nw_dig_line(xy,age,wheel=0.62,gauge=3.1,collision="none") {}
nw_dig_line(xy=[331,-185, 339,-181, 345,-179, 351,-177, 357,-175.5],age=0.58);
nw_dig_line(xy=[341,-180, 346,-179.6, 351,-180.5, 355,-181.9, 359,-182.2],age=0.31,wheel=0.69);
nw_dig_line(xy=[348,-180, 353,-180.8, 358,-181, 362,-179.6, 366,-179.2],age=0.47);
nw_dig_line(xy=[407,-163, 414,-161, 420,-161, 426,-160.6, 432,-159.2],age=0.54);
nw_dig_line(xy=[420,-160.4, 424,-160, 428,-159, 433,-157, 437,-155],age=0.29,wheel=0.71);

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

// The player rig faces -Y. Keep role and action on the anchor, under the same
// nw_state parent as the equipment so a dispatch hides the whole performer.
// These children have bone-local transforms. BindCrew attaches them before the first pose.
module nw_shoulder_mic(collision="none")
{
    gk_flatten()
    {
        we_m_rubber() gk_round_box([0.086,0.049,0.118],r=0.012,segs=2);
        for (z=[-0.03:0.014:0.02]) we_m_steel() translate([0,-0.026,z]) we_boxc([0.058,0.006,0.006]);
        we_m_emit([0.08,0.84,0.45],e=3) translate([0,-0.026,0.038]) we_boxc([0.026,0.006,0.009]);
        we_m_paint() translate([-0.044,0,0]) we_boxc([0.012,0.024,0.051]);
    }
}
module nw_wrist_display(collision="none")
{
    gk_flatten()
    {
        we_m_rubber() cylinder(h=0.11,r=0.091,center=true,$fn=14);
        we_m_plate() translate([0,-0.089,0]) gk_round_box([0.117,0.038,0.104],r=0.009,segs=2);
        we_m_emit([0.07,0.65,0.85],e=2) translate([0,-0.109,0]) we_boxc([0.089,0.006,0.066]);
        for (z=[-0.013,0.013]) we_m_rubber() translate([0,-0.113,z]) we_boxc([0.062,0.003,0.006]);
    }
}
module nw_worker(action="radio",role=0,collision="none")
{
    if (action=="radio") translate([-0.158,-0.156,0.036]) nw_shoulder_mic();
    if (action=="inspect") translate([0,0,-0.21]) nw_wrist_display();
}

module nw_console(collision="none")
{
    gk_flatten()
    {
        we_m_rubber() translate([0,0,1.29]) we_boxc([0.58,0.12,0.43]);
        we_m_emit([0.11,0.63,0.74],e=2) translate([0,0.064,1.38]) we_boxc([0.44,0.014,0.12]);
        for (x=[-0.18,-0.06,0.06,0.18])
            we_m_paint() translate([x,0.078,1.2]) we_boxc([0.072,0.04,0.062]);
        we_m_steel() translate([0,0,0.74]) cylinder(h=1,r=0.056,center=true,$fn=8);
    }
}
module nw_operator(role=0,collision="none")
{
    translate([0,-0.63,0]) nw_console();
    nw_worker(action="panel",role=role);
}
ter_place(TERR,-193.72,-314) rotate([0,0,-90]) nw_operator();
ter_place(TERR,-165.28,-320) rotate([0,0,90]) nw_operator(role=1);
ter_place(TERR,-195,-311.4) rotate([0,0,54]) nw_worker(action="radio",role=2);

// LT-06 has painted glass. Use a shallow relief against it, below the window seal.
module nw_cab_relief(collision="none")
{
    gk_flatten()
    {
        we_m_armor([0.35,0.078,0.032]) translate([0,0,-0.23]) scale([0.31,0.022,0.19]) sphere(r=1,$fn=16);
        we_m_rubber() scale([0.18,0.032,0.202]) sphere(r=1,$fn=16);
        we_m_plate([0.6,0.63,0.67]) translate([0,0,0.06]) scale([0.19,0.036,0.16]) sphere(r=1,$fn=16);
        we_m_chrome([0.12,0.18,0.22]) translate([0.045,-0.024,0.012]) scale([0.16,0.023,0.103]) sphere(r=1,$fn=16);
        we_m_emit(we_LAMP_WARM(),e=2) translate([0.05,-0.042,0.13]) we_boxc([0.079,0.02,0.027]);
    }
}
ter_place(TERR,-45,-281) nw_state(contract="recover_light",when="occupied")
    translate([4.43,-1.635,3.07]) nw_cab_relief();
for (p=N017_PROPS) if (p[0]=="stranded")
    translate([p[1],p[2],p[3]]) rotate([0,0,p[4]]) nw_state(contract="recover_heavy",when="occupied")
        for (s=[-1,1]) translate([3.67,0.8*s,1.62]) rotate([0,0,90])
            nw_worker(action="cab",role=s==1?1:0);

ter_place(TERR,-43,-276) nw_state(contract="recover_light",when="relieved")
    rotate([0,0,-10]) nw_worker(action="radio",role=3);
ter_place(TERR,448,-151) nw_state(contract="recover_heavy",when="relieved")
    rotate([0,0,253]) nw_worker(action="wave",role=1);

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
    translate([1.28,1,0]) rotate([0,0,-90]) nw_operator();
}
ter_place(TERR,-294,59)
{
    nw_state(contract="west_bridge",when="half") rotate([0,0,-30]) nw_worker(action="inspect",role=1);
    nw_state(contract="west_bridge",when="done") rotate([0,0,222]) nw_worker(action="guide",role=1);
}

// Non-colliding work props. HaulWorld positions these from the live cargo pose.
module nw_lifting_block(collision="none")
{
    gk_flatten()
    {
        for (x=[-1.2,1.2], y=[-0.98,0.98])
        {
            we_m_steel() we_link([x,y,1.48],[0,0,3.36],0.036,8);
            we_m_hazard() translate([x,y,1.5]) we_boxc([0.23,0.16,0.2]);
        }
        we_m_hazard() translate([0,0,3.55]) we_boxc([0.54,0.36,0.46]);
        for (y=[-0.12,0.12]) we_m_steel() we_link([0,y,3.75],[0,y,14],0.036,8);
    }
}
module nw_falling_ore(collision="none")
{
    gk_flatten() for (i=[0:4]) we_m_plate([0.16,0.11,0.09])
        translate([0.29*sin(i*140),0.23*cos(i*140),i*0.18])
        rotate([33*i,72*i,0]) we_boxc([0.21,0.17,0.16]);
}
module nw_field_case(collision="none")
{
    gk_flatten()
    {
        we_m_paint([0.89,0.29,0.035]) translate([0,0,0.31]) gk_round_box([0.94,1.54,0.59],r=0.06,segs=3);
        we_m_steel() translate([0,0,0.53]) we_boxc([0.96,1.56,0.05]);
        for (y=[-0.52,0.52]) we_m_hose() translate([0,y,0.32]) we_boxc([0.98,0.095,0.62]);
        for (x=[-0.47,0.47]) we_m_steel() translate([x,0,0.32]) we_boxc([0.07,0.44,0.12]);
    }
}
translate([0,0,-900]) nw_lifting_block();
translate([0,0,-920]) nw_field_case();
for (i=[0:7]) translate([i,0,-940]) nw_falling_ore();

module nw_case_straps(collision="none")
{
    gk_flatten()
    {
        for (y=[-0.52,0.52], x=[-0.43,0.43])
            we_m_paint([0.98,0.56,0.05]) we_link([x,y,0.61],[0,0,1.75],0.034,8);
        we_m_steel() we_link([0,0,1.75],[0,0,8],0.028,8);
        we_m_hazard() translate([0,0,1.84]) we_boxc([0.24,0.23,0.24]);
    }
}
translate([0,0,-930]) nw_case_straps();

// Freight road markers stand outside the swept path of a loaded CN171.
module nw_branch_post(ice=false, collision="none")
{
    c=ice ? [0.05,0.57,1] : [1,0.54,0.025];
    gk_flatten()
    {
        we_m_steel() translate([0,0,0.88]) we_boxc([0.16,0.16,2.3]);
        we_m_paint(c) translate([0,0,1.68]) we_boxc([0.37,0.37,0.9]);
        for(z=[1.5,1.95]) we_m_emit(c,e=3) translate([0,0,z]) we_boxc([0.39,0.39,0.1]);
    }
}
for(p=[[278,-274],[302,-276],[326,-276],[353,-274],[381,-268],[405,-258],[423,-243],
       [429,-220],[427,-202],[419,-182],[-514,149],[-535,148],[-557,150],[-580,160]])
    ter_place(TERR,p[0],p[1]) nw_branch_post();
for(p=[[328,-252],[346,-241],[363,-226],[380,-210],[397,-192]])
    ter_place(TERR,p[0],p[1]) nw_branch_post(ice=true);
