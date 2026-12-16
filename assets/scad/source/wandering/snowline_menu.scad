// Standalone title set, in metres. No campaign terrain, road network or simulation.
use <../../lib/kit_wandering.scad>
use <../../lib/kit_wandering_haul.scad>

$fn = 10;
menu_radius = 178;
truck_count = 2;
menu_cells = 180;

// The pass sits behind the engine beam. Stagger the summits on both sides.
summits = [29,35,33,37,34,34,26,35,36,30,35,25];
slopes = [for (i=[0:len(summits)-1])
    let (a=129+5*i, r=menu_radius*0.87+6*sin(94*i))
    ["mountain", [r*cos(a),r*sin(a)], 40+6*cos(i*73), summits[i], 1]];
crests = [for (i=[0:len(summits)-2], k=[0:2])
    let (a=129+5*i+1.6*k, r=menu_radius*0.87+6*sin(94*i)+4*cos(63*i+70*k))
    ["mountain", [r*cos(a),r*sin(a)], 18+3*sin(i*51+31*k),
        summits[i]+2+4*cos(79*i+123*k), 0.45]];
peaks = concat(slopes,crests);
gk_terrain(["gkterr1", [2*menu_radius,2*menu_radius], [menu_cells,menu_cells],
            2075, [0.13,0,0.48,28], undef, "polar", peaks], detail=true, snow_cover=true);

for (i=[0:truck_count-1])
    translate([-1.2-15*i,-1.25,0]) we_veh_transport(slot=i, speed=0, fleet=false, lamps=7);

// Fresh CN171 tracks stop at the lead axle. An older lane bends past the convoy.
nw_trail([[-46,-6],[-27,-6.4],[-13,-6.2],[-4,-6.7],[5,-8.4],[14,-12]], age=0.42);
nw_trail([[-49,4],[-35,0],[-23,-1.25],[-12,-1.25],[-5,-1.25],[2.6,-1.25]], age=0.04);

// Wind-packed pockets outside the ruts, leaving the cab step clear.
for (p=[[-3.4,-3.9,0.30],[-7.8,-4.1,0.38],[-14,-4,0.35],[-21,-4.2,0.52],
        [0,1.2,0.28],[-8,1.4,0.45],[-17,1.6,0.5]])
    translate([p[0],p[1],0.02]) scale([0.44,0.29,p[2]]) we_prop_drift(seed=abs(p[0])*10+1);

// Fold-down boarding step and courtesy light on the near side of the lead cab.
translate([-1.2,-1.25,0]) gk_flatten()
{
    we_m_grime()
    {
        translate([3.12,-2.20,0.50]) we_boxc([1.22,0.86,0.12]);
        for (x=[2.62,3.62])
            translate([x,-1.96,1.20]) we_boxc([0.07,0.09,1.34]);
    }
    we_m_hazard(0.24) translate([3.12,-2.64,0.50]) we_boxc([1.21,0.022,0.10]);
    we_m_metal() translate([3.75,-1.96,3.67]) we_boxc([0.46,0.78,0.12]);
    we_m_emit(we_LAMP_WARM(),e=5) translate([3.75,-2.22,3.60]) we_boxc([0.37,0.22,0.04]);
}

translate([-217,76,-4]) scale([0.074,0.074,0.089])
{
    we_m_steel(we_STEELD(), s=26)
    {
        cylinder(r1=590,r2=235,h=280);
        translate([0,0,270]) cylinder(r1=250,r2=140,h=390);
        for (i=[0:11]) rotate([0,0,i*30])
            translate([0,-280,300]) rotate([-22,0,0]) we_boxc([50,95,690]);
    }
    we_m_emit([0.015,0.45,1],e=11)
    {
        translate([0,0,660]) cylinder(r1=20,r2=9,h=2700);
        translate([0,0,644]) cylinder(r=148,h=20);
    }
    for (i=[0:19]) rotate([0,0,18*i])
        we_m_emit([1,0.42,0.12],e=5) translate([0,-311,244]) we_boxc([18,18,9]);
}

for (i=[0:6]) for (s=[-1,1])
    translate([6-11*i, s*(9+2*sin(47*i)), -0.4]) we_prop_drift(seed=i+6);

gk_flatten()
{
    for (i=[0:10])
    {
        translate([-8-7*i,-6.8,0])
        {
            we_m_steel(we_STEELD()) cylinder(r=0.065,h=1.12);
            we_m_emit([1,0.32,0.04],e=22) translate([0,0,1.1]) cylinder(r=0.078,h=0.22);
        }
    }
}
