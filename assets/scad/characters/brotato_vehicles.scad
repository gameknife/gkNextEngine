// N-017 eight-wheel polar shuttle. Front -Y, boarding hatch on -X.
module shuttle_panel(c,p,s) { color(c) translate(p) cube(s,center=true); }
module bone_veh_bus()
{
    rubber=[0.046,0.059,0.073];
    steel=[0.19,0.24,0.29];
    paint=[0.84,0.228,0.036];
    ice=[0.63,0.73,0.8];
    light=[0.05,0.92,1];
    shuttle_panel(rubber,[0,0,0.92],[2.35,10.6,0.7]);
    shuttle_panel(paint,[0,1.31,2],[2.64,7.92,2.1]);
    shuttle_panel(steel,[0,-4,1.58],[2.8,2.85,1.2]);
    shuttle_panel(paint,[0,-3.91,2.56],[2.69,2.54,1.22]);
    shuttle_panel(rubber,[0,-4.29,2.61],[2.74,1.94,0.76]);
    shuttle_panel(ice,[0,-3.97,3.16],[2.84,2.77,0.19]);
    shuttle_panel(steel,[0,-5.4,0.81],[3,0.34,0.43]);
    shuttle_panel(rubber,[0,1.31,3.09],[2.7,7.94,0.19]);
    for(i=[0:5])
    {
        shuttle_panel(ice,[0,-1.94+i*1.28,3.197],[2.59,1.16,0.105]);
        shuttle_panel(steel,[0,-1.94+i*1.28,3.26],[1.66,0.18,0.061]);
    }
    for(side=[-1,1])
    {
        for(y=[-4.21,-2.43,2.35,4.13])
            translate([1.23*side,y,0.79]) rotate([0,90,0])
            {
                color(rubber) cylinder(r=0.79,h=0.62,center=true,$fn=16);
                color(steel) cylinder(r=0.48,h=0.65,center=true,$fn=12);
                color(paint) cylinder(r=0.26,h=0.69,center=true,$fn=8);
            }
        shuttle_panel(ice,[side*1.326,1.32,1.86],[0.04,7.86,0.22]);
        for(y=[-1.96:1.3:4.65]) shuttle_panel(rubber,[side*1.33,y,2.5],[0.08,1.01,0.56]);
        shuttle_panel(light,[side*1.047,-5.44,1.74],[0.56,0.07,0.238]);
        shuttle_panel(light,[side*1.24,-3.7,3.31],[0.19,1.23,0.14]);
        shuttle_panel(paint,[side*1.29,1.28,3.3],[0.1,7.8,0.22]);
    }
    shuttle_panel(steel,[-1.38,-1.08,1.87],[0.16,1.37,2.09]);
    shuttle_panel(light,[-1.47,-1.08,2.75],[0.06,1.25,0.16]);
    shuttle_panel(light,[0,1.14,3.31],[1.61,0.5,0.06]);
    shuttle_panel(light,[0,1.14,3.31],[0.5,1.61,0.07]);
}
module bone_root() { bone_veh_bus(); }
bone_root();
