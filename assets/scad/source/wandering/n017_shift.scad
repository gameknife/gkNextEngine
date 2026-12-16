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
