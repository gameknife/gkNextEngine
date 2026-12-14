// Isolated service hall. The stage origin is also used by Garage.cpp.
module nw_repair_bay(lane)
{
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
    }
    for (s=[-1,1]) we_m_emit([0.54,0.84,1],e=9)
            for (x=[-6:3:6]) translate([x,s*1.04,0.014]) we_boxc([2.67,0.06,0.025]);

    // Rolling drawer cabinet and a mobile task lamp, kept below the orbit sightline.
    translate([-5.9,4.55,0])
    {
        we_m_plate([0.58,0.09,0.035],s=0.72,chip=0.09,frost=0)
            translate([0,0,0.79]) gk_round_box([1.8,0.84,1.13],r=0.045,segs=1);
        we_m_metal([0.09,0.105,0.12],r=0.36)
        {
            translate([0,0,1.4]) we_boxc([1.96,0.95,0.11]);
            for (x=[-0.72,0.72], y=[-0.31,0.31])
                translate([x,y,0.14]) rotate([90,0,0]) cylinder(r=0.14,h=0.13,center=true,$fn=10);
            for (z=[0.45:0.21:1.29]) translate([0,-0.43,z]) we_boxc([1.64,0.05,0.06]);
            translate([-0.72,0.25,2.02]) cylinder(r=0.048,h=1.25,center=true,$fn=8);
            translate([-0.34,0.25,2.67]) we_boxc([0.9,0.23,0.22]);
        }
        we_m_chrome() for (z=[0.47:0.21:1.31]) translate([0,-0.47,z]) we_boxc([1.23,0.046,0.036]);
        we_m_emit([1,0.72,0.39],e=14) translate([-0.34,0.12,2.66]) we_boxc([0.82,0.04,0.14]);
    }
    // Bottle trolley and coiled air hose.
    translate([5.6,5.3,0])
    {
        we_m_metal([0.12,0.17,0.21],r=0.32)
        {
            translate([0,0,0.14]) we_boxc([1.42,0.85,0.2]);
            translate([0,0.32,1.12]) we_boxc([1.36,0.09,1.92]);
            translate([0,0,1.28]) we_boxc([1.4,0.73,0.12]);
        }
        for (s=[-1,1]) translate([s*0.31,0,0])
        {
            we_m_paint(s<0?[0.08,0.39,0.52]:[0.73,0.26,0.045])
            {
                translate([0,0,0.19]) cylinder(r=0.265,h=1.49,$fn=12);
                translate([0,0,1.68]) cylinder(r1=0.265,r2=0.1,h=0.17,$fn=12);
            }
            we_m_chrome() translate([0,0,1.84]) cylinder(r=0.087,h=0.2,$fn=8);
        }
        we_m_hose() for (y=[-0.43,-0.53,-0.63])
            translate([0,y,1.22]) rotate([90,0,0]) rotate_extrude($fn=20) translate([0.44,0]) circle(r=0.051,$fn=6);
    }
    we_m_paint(we_HAZARD())
        for (n=[0:lane]) translate([-7.48+n*0.34,-2.13,0.03]) we_boxc([0.18,1.05,0.03]);
}

module nw_service_wall(lane)
{
    // Roller shutter, overhead mezzanine with railings, illuminated header and gantry.
    we_m_plate([0.115,0.157,0.205],s=2.6,chip=0.06,frost=0)
    {
        translate([0,1,6.4]) we_boxc([17.96,0.6,12.8]);
        translate([0,-0.2,6.7]) we_boxc([18,2.46,0.4]);
        for (x=[-4,4]) translate([x,0.39,3.25]) we_boxc([0.53,0.64,6.5]);
    }
    we_m_metal([0.26,0.33,0.39],r=0.54)
        for (z=[0.18:0.36:6.12]) translate([0,0.59,z]) we_boxc([7.44,0.23,0.32]);
    we_m_paint(we_HAZARD())
    {
        for (z=[7.54,8.13]) translate([0,-1.36,z]) we_boxc([18,0.08,0.09]);
        for (x=[-9:2:9]) translate([x,-1.36,7.47]) we_boxc([0.09,0.09,1.29]);
        for (x=[-4,4], z=[0.46:0.6:2.4]) translate([x,0.03,z]) we_boxc([0.55,0.12,0.29]);
    }
    we_m_emit([0.61,0.85,1],e=16)
    {
        translate([0,-1.45,6.64]) we_boxc([6.9,0.12,0.17]);
        for (x=[-4,4]) translate([x,0,4.24]) we_boxc([0.15,0.16,2.8]);
    }
    // Backlit lane numbers 01 to 04, matching the vehicle picker.
    we_m_paint([0.042,0.063,0.082])
        translate([0,0.29,4.82]) we_boxc([3.7,0.24,2.8]);
    for (n=[0,1]) translate([n*1.55-0.775,0.15,4.82])
    {
        digit=n==0?0:lane+1;
        we_m_emit([1,0.52,0.08],e=6)
        {
            if (digit==0 || digit==2 || digit==3)
                for (z=[-1,1]) translate([0,0,z]) we_boxc([1.1,0.06,0.17]);
            if (digit>=2) we_boxc([1.1,0.06,0.17]);
            translate([0.55,0,0.51]) we_boxc([0.17,0.06,0.91]);
            if (digit!=2) translate([0.55,0,-0.51]) we_boxc([0.17,0.06,0.91]);
            if (digit==0 || digit==4) translate([-0.55,0,0.51]) we_boxc([0.17,0.06,0.91]);
            if (digit==0 || digit==2) translate([-0.55,0,-0.51]) we_boxc([0.17,0.06,0.91]);
        }
    }
    // Insulated utilities on the gallery and twin drop lines to each repair lane.
    for (h=[9,9.5,10])
        we_m_metal(h==9?[0.52,0.16,0.04]:[0.18,0.28,0.33],r=0.43)
            translate([0,0.3,h]) rotate([0,90,0]) cylinder(r=0.19,h=18,center=true,$fn=12);
    for (s=[-1,1])
    {
        we_m_paint([0.08,0.11,0.14])
            for (x=[1,5,8]) translate([s*x,0.3,9.5]) we_boxc([0.15,0.52,1.65]);
        we_m_paint([0.15,0.31,0.36])
            for (x=[8.62,8.88]) translate([s*x,0.24,4.48]) cylinder(r=0.093,h=8.96,center=true,$fn=8);
        we_m_emit([0.84,0.94,1],e=8)
            translate([s*6.45,-1.43,6.47]) we_boxc([3.8,0.14,0.12]);
    }
    // Different stock at each bay: strapped supply crates and horizontal spare tyres.
    for (s=[-1,1]) translate([s*6.66,-0.5,0])
    {
        we_m_paint([0.57,0.19,0.045])
        {
            for (x=[-1.86,1.86],y=[-0.88,0.88]) translate([x,y,2.68]) we_boxc([0.13,0.13,5.36]);
            for (z=[0.25,1.9,3.55,5.2]) translate([0,0,z]) we_boxc([3.91,1.94,0.15]);
        }
        for (k=[0:2]) translate([0,0,0.33+1.65*k])
        {
            if ((k+lane+s+1)%3==0)
                we_m_grime([0.046,0.052,0.057],s=0.64)
                    for (x=[-0.87,0.87],z=[0.32,0.97])
                        translate([x,0,z]) rotate_extrude($fn=16) translate([0.58,0]) square([0.42,0.61],center=true);
            else
                for (x=[-0.86,0.86])
                {
                    we_m_plate(k==1?[0.43,0.25,0.095]:[0.12,0.24,0.27],s=1.2,chip=0.08,frost=0)
                        translate([x,0,0.6]) gk_round_box([1.61,1.63,1.18],r=0.07,segs=1);
                    we_m_metal([0.09,0.1,0.13],r=0.42)
                        for (dx=[-0.5,0.5]) translate([x+dx,0,0.6]) we_boxc([0.092,1.67,1.22]);
                    we_m_paint([0.8,0.79,0.65]) translate([x,-0.83,0.69]) we_boxc([0.49,0.04,0.28]);
                }
        }
    }
}

module nw_motor_pool(collision = "none")
{
    gk_flatten()
    {
        we_m_plate([0.17,0.205,0.225], s=4.2, rows=2, cols=2, chip=0.08, frost=0, seed=94)
            translate([0,0,-0.26]) we_boxc([126,76,0.50]);
        we_m_metal([0.055,0.076,0.102],r=0.72)
        {
            translate([0,0,34]) we_boxc([126,76,0.4]);
            for (s=[-1,1])
            {
                translate([0,s*36,17]) we_boxc([124,0.5,34]);
                translate([s*61,0,17]) we_boxc([0.5,74,34]);
            }
        }
        // Fixed hull-number lanes, matching FRuntimeLights::garageBays.
        for (lane=[0:3]) translate([-33+22*lane,0,0])
        {
            rotate([0,0,-90]) nw_repair_bay(lane);
            translate([0,13,0]) scale([1.22,1,1]) nw_service_wall(lane);
        }
        // Shared workbenches between lanes: lipped steel top, vice, pegboard, test screen, lamp and parts bins.
        for (x=[-44:22:44]) translate([x,1,0]) rotate([0,0,52])
        {
            we_m_plate([0.14,0.22,0.27],s=1.2,chip=0.13,frost=0)
            {
                for (s=[-1,1]) translate([s*1.72,0,0.68]) we_boxc([1.14,1.4,1.36]);
                translate([0,0.66,2.14]) we_boxc([4.76,0.12,1.74]);
                translate([0,0.34,3.05]) we_boxc([4.92,0.82,0.18]);
            }
            we_m_metal([0.4,0.45,0.48],r=0.32)
            {
                translate([0,0,1.41]) we_boxc([4.94,1.65,0.14]);
                for (s=[-1,1],z=[0.28:0.3:1.2]) translate([s*1.72,-0.74,z]) we_boxc([0.96,0.1,0.06]);
                for (i=[0:6]) translate([-1.85+i*0.27,0.52,2.26]) we_boxc([0.09,0.09,0.54+i*0.06]);
            }
            we_m_paint([0.67,0.21,0.045])
            {
                for (i=[0:3]) translate([-0.87+i*0.52,-0.12,0.24]) we_boxc([0.47,1.16,0.48]);
                for (dx=[-0.16,0.16]) translate([-1.82+dx,-0.53,1.69]) we_boxc([0.18,0.51,0.44]);
            }
            we_m_grime([0.045,0.07,0.08],s=0.7) translate([1.12,0.25,2.07]) we_boxc([1.45,0.3,1.17]);
            we_m_emit([0.26,0.71,1],e=4) translate([1.12,0.09,2.13]) we_boxc([1.24,0.04,0.81]);
            we_m_emit([0.92,0.82,0.54],e=13) translate([0,0,2.94]) we_boxc([4.5,0.12,0.1]);
        }
        // High-bay overhead crane and suspended linear task lights.
        we_m_plate([0.64,0.28,0.048],s=2.3,chip=0.11,frost=0)
            for (y=[-10,20]) translate([0,y,22]) we_boxc([120,0.8,1.35]);
        for (s=[-1,1])
        {
            we_m_metal([0.12,0.15,0.19],r=0.42)
            {
                for (x=[-44:11:44]) translate([x,s*4,19.7]) we_boxc([0.07,0.07,5]);
                translate([0,s*4,17.32]) we_boxc([90,0.66,0.24]);
                translate([0,s*4,22.25]) we_boxc([120,0.48,0.58]);
            }
            we_m_emit([0.72,0.88,1],e=9)
                for (x=[-42:3:42]) translate([x,s*4,17.17]) we_boxc([2.76,0.49,0.09]);
        }
        for (a=[0,180]) rotate([0,0,a])
        {
            for (x=[-55:10:55])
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
                for (h=[3,3.46]) translate([0,35,h]) rotate([0,90,0]) cylinder(r=0.17,h=118,center=true,$fn=8);
        }
        // Tool banks, gantry posts and amber hazard bands beside the working lane.
        for (x=[-44,-22,0,22,44]) translate([0,10,0])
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
