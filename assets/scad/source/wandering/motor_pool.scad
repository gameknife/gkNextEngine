// Isolated service hall. The stage origin is also used by Garage.cpp.
module nw_motor_pool(collision = "none")
{
    gk_flatten()
    {
        we_m_plate([0.17,0.205,0.225], s=4.2, rows=2, cols=2, chip=0.08, frost=0, seed=94)
            translate([0,0,-0.26]) we_boxc([76,76,0.50]);
        we_m_metal([0.055,0.076,0.102],r=0.72)
        {
            translate([0,0,34]) we_boxc([76,76,0.4]);
            for (s=[-1,1])
            {
                translate([0,s*36,17]) we_boxc([74,0.5,34]);
                translate([s*36,0,17]) we_boxc([0.5,74,34]);
            }
        }
        // Recessed inspection trench, flush grating and wheel stops.
        we_m_grime([0.052,0.068,0.081],s=1.3)
        {
            translate([0,0,0]) we_boxc([15,1.98,0.04]);
            for (s=[-1,1]) translate([0,s*2.55,0]) we_boxc([15,0.42,0.06]);
        }
        we_m_metal([0.27,0.31,0.35],r=0.32)
            for (x=[-7.4:0.24:7.4]) translate([x,0,0.022]) we_boxc([0.12,1.9,0.04]);
        we_m_paint(we_HAZARD())
        {
            for (s=[-1,1])
            {
                translate([0,s*2.94,0]) we_boxc([16.4,0.12,0.04]);
                for (x=[-8,8]) translate([x,s*2.31,0]) we_boxc([0.2,1.28,0.05]);
                for (x=[-7.2:0.66:7.2]) translate([x,s*2.55,0.036]) rotate([0,0,32]) we_boxc([0.24,0.41,0.012]);
            }
            for (x=[-30:15:30]) translate([x,15,0]) we_boxc([0.14,8,0.042]);
        }
        // High-bay overhead crane and suspended linear task lights.
        we_m_plate([0.64,0.28,0.048],s=2.3,chip=0.11,frost=0)
            for (y=[-10,20]) translate([0,y,22]) we_boxc([62,0.8,1.35]);
        for (s=[-1,1])
        {
            we_m_metal([0.12,0.15,0.19],r=0.42)
            {
                for (x=[-7,7]) translate([x,s*4,19.7]) we_boxc([0.07,0.07,5]);
                translate([0,s*4,17.32]) we_boxc([15,0.66,0.24]);
                translate([0,s*4,22.25]) we_boxc([62,0.48,0.58]);
            }
            we_m_emit([0.72,0.88,1],e=9)
                for (x=[-6:3:6]) translate([x,s*4,17.17]) we_boxc([2.76,0.49,0.09]);
            we_m_emit([0.54,0.84,1],e=9)
                for (x=[-6:3:6]) translate([x,s*1.04,0.014]) we_boxc([2.67,0.06,0.025]);
        }
        for (a=[0:90:270]) rotate([0,0,a])
        {
            for (x=[-30:10:30])
            {
                we_m_plate([0.17,0.22,0.26],s=3.2,frost=0)
                {
                    translate([x,35,7]) we_boxc([0.85,1.2,14]);
                    translate([x,34,1.5]) we_boxc([1.3,1.34,3]);
                }
                we_m_emit([0.6,0.82,1],e=13)
                    translate([x,34.3,5.7]) we_boxc([0.21,0.21,4.5]);
            }
            we_m_paint([0.55,0.21,0.045])
                for (h=[3,3.46]) translate([0,35,h]) rotate([0,90,0]) cylinder(r=0.17,h=70,center=true,$fn=8);
        }
        // Tool banks, gantry posts and amber hazard bands beside the working lane.
        for (x=[-28,-16,0,16,28]) translate([0,10,0])
        {
            we_m_plate([0.15,0.22,0.25],s=1.2,frost=0,chip=0.12)
            {
                translate([x,10,11]) we_boxc([0.62,0.82,22]);
                translate([x,10,0.95]) we_boxc([1.12,1.14,1.9]);
                translate([x+1.62,10,0.8]) we_boxc([1.82,1.02,1.6]);
            }
            we_m_metal([0.38,0.42,0.48],r=0.32)
                for (z=[0.3:0.28:1.5]) translate([x+1.62,9.47,z]) we_boxc([1.53,0.12,0.06]);
            we_m_paint(we_HAZARD())
                for (z=[0.48:0.48:1.8]) translate([x,10,z]) we_boxc([1.15,1.16,0.24]);
            we_m_emit([1,0.38,0.08],e=12)
                translate([x,9.54,3.9]) we_boxc([0.19,0.1,2.9]);
        }
    }
}
translate([0,0,-350]) nw_motor_pool();
