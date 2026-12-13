// N-017 surface districts. SCAD +Y is north. The runtime extracts footprints
// from dd_bldg_* and dd_veh_* subtrees. Keep road markings below the feet.
use <../../lib/kit_wandering.scad>
use <../../lib/gk_texgraph.scad>

module frozen_lane(length, width, z)
{
    translate([0,0,z])
    {
        we_m_ice() translate([0,0,-0.055]) we_boxc([length,width,0.11]);
        for(side=[-1,1])
        {
            color(we_SNOWD()) translate([0,side*(width/2-0.42),0.001]) we_boxc([length,0.117,0.002]);
            for(off=[-0.76,0.76])
                color([0.126,0.174,0.22]) translate([0,side*width*0.247+off,0.001])
                    we_boxc([length,0.24,0.002]);
        }
        for(i=[-floor(length/14):floor(length/14)])
            color(we_HAZARD()) translate([i*7,0,0.002]) we_boxc([3.4,0.15,0.003]);
    }
}

// Ruined concrete cores and open upper floors, exposed uprights on the broken corner.
module dd_bldg_shell(seed=7, w=16, d=13, h=6)
{
    gk_flatten()
    {
        we_m_facade(we_CONCD(),s=9,seed=seed%5) we_slab([w,d,h]);
        we_m_conc() translate([0,0,h]) we_slab([w+0.52,d+0.52,0.36]);
        we_m_snow() translate([0,0,h+0.36]) we_slab([w+0.56,d+0.56,0.16]);
        we_m_frost() translate([-w*0.22,d*0.15,h+0.51]) we_slab([w*0.52,d*0.61,2.22]);
        for(x=[-0.46,-0.19,0.19,0.46])
        {
            we_m_steel() translate([x*w,-d/2,0]) we_slab([0.42,0.48,h+0.8+we_rnd(seed+floor(x*97),3)]);
        }
        we_m_steel(we_STEELD()) translate([0,-d/2-0.23,h*0.43]) we_boxc([w,0.22,0.57]);
        we_m_snow() translate([0,-d/2-0.26,h*0.43+0.34]) we_boxc([w,0.63,0.13]);
        we_m_corrugated() translate([0,-d/2-0.21,1.6]) we_boxc([4,0.55,3.2]);
        we_m_armor(we_TANKER()) translate([0,-d/2-0.45,3.19]) we_boxc([5.3,0.84,0.51]);
        for(i=[-1,1]) we_m_emit([1,0.26,0.04],2) translate([i*2.26,-d/2-0.51,2.56]) we_boxc([0.14,0.16,0.81]);
        translate([w*0.27,0,h+0.84]) rotate([7,9,17]) we_m_frost() we_boxc([w*0.33,d*0.69,0.44]);
    }
}

module dd_veh_derelict(seed=1)
{
    gk_flatten()
    {
        we_m_steel(we_STEELD()) translate([0,0,0.61]) we_boxc([5.24,2.28,0.77]);
        we_m_glass() translate([0.18,0,1.19]) we_boxc([3.1,2.04,0.72]);
        we_m_snow() translate([0.15,0,1.63]) we_boxc([3.26,2.15,0.21]);
        we_m_snow() translate([-2,0,1.05]) we_boxc([1.24,2.33,0.18]);
        for(side=[-1,1],x=[-1.7,1.7])
            we_m_rubber() translate([x,side*1.06,0.45]) rotate([90,0,0]) cylinder(r=0.46,h=0.32,center=true,$fn=8);
        we_m_armor(seed%2==0?we_TANKER():we_ARMOR()) translate([1.95,0,1.03]) we_boxc([1.29,2.36,0.24]);
    }
}

module dd_bldg_lift()
{
    we_m_conc() we_slab([14,11,4.7]);
    we_m_snow() translate([0,0,4.7]) we_slab([14.3,11.3,0.23]);
    we_m_corrugated(we_STEELD()) translate([0,-5.56,2]) we_boxc([8.4,0.32,4]);
    for(side=[-1,1])
    {
        we_m_armor(we_TANKER()) translate([side*5.49,-5.53,0]) we_slab([2.13,1.18,6.34]);
        we_m_hazard() translate([side*5.49,-6.15,0.78]) we_boxc([2.16,0.11,0.81]);
        we_m_emit([0.09,0.72,1],3) translate([side*4.28,-5.76,2]) we_boxc([0.17,0.24,4]);
        for(z=[1.34,2.18,3.02])
            color(we_TANKERW()) translate([side*0.8,-5.75,z]) rotate([0,-side*29,0]) we_boxc([1.83,0.09,0.32]);
    }
    we_m_steel() translate([0,-5.95,4.52]) we_boxc([10.2,1.72,0.67]);
    we_m_emit([1,0.41,0.09],2) translate([0,-6.83,4.52]) we_boxc([7.83,0.08,0.16]);
    for(i=[0:2]) we_m_steel() translate([0,i*1.44,5.24]) we_boxc([8,0.97,0.72]);
}

module dd_bldg_viaduct()
{
    we_m_conc(we_CONCD()) we_slab([3.9,5.2,5.5]);
    we_m_frost() translate([0,0,5.3]) we_boxc([5.8,9.2,1.3]);
    translate([0,0,6.43]) rotate([0,6,0])
    {
        we_m_steel() we_boxc([14,9.39,0.9]);
        we_m_snow() translate([0,0,0.51]) we_boxc([14.2,9.45,0.17]);
        for(y=[-4.5,4.5]) we_m_armor(we_TANKER()) translate([0,y,0.78]) we_boxc([13.7,0.32,0.68]);
        for(y=[-4:2:4]) we_m_steel() translate([7.48,y,0]) we_boxc([1.8,0.17,0.21]);
    }
    we_m_hazard() translate([0,0,1]) we_boxc([4,5.31,0.93]);
}

module dd_bldg_cell()
{
    for(i=[0:7]) rotate([0,0,i*45])
        translate([4.2,0,0]) we_m_armor(we_TANKER()) we_slab([1.36,1.3,5.4]);
    we_m_steel() cylinder(r=4.33,h=6.18,$fn=16);
    for(z=[1.2,4.9,6.2]) we_m_emit([0.09,0.69,1],2) translate([0,0,z]) cylinder(r=4.47,h=0.26,$fn=16);
    we_m_snow() translate([0,0,6.46]) cylinder(r=4.6,h=0.21,$fn=16);
    we_m_steel(we_STEELD()) translate([0,0,6.67]) cylinder(r=3.2,h=0.51,$fn=16);
    for(y=[-2:0.5:2]) color(we_STEEL()) translate([0,y,7.18]) we_boxc([4.7,0.25,0.19]);
}

module surface_city(rx,ry,sector)
{
    we_m_snow() translate([0,0,-0.26]) we_boxc([2*rx+100,2*ry+100,0.45]);
    for(i=[-floor(rx/64):floor(rx/64)])
        translate([64*i,0,0]) rotate([0,0,90]) frozen_lane(2*ry+45,10,-0.022);
    for(i=[-floor(ry/52):floor(ry/52)])
        translate([0,52*i,0]) frozen_lane(2*rx+45,sector==1?15:11,-0.01);

    // Interleaved city blocks, with alleys between the cores and wrecks.
    for(ix=[-floor(rx/64):floor(rx/64)-1],iy=[-floor(ry/52):floor(ry/52)-1])
    {
        seed=(ix+13)*571+(iy+11)*37+sector*191;
        translate([ix*64+32,iy*52+26,0])
        {
            for(side=[-1,1])
            {
                translate([side*13,side*6,0]) rotate([0,0,side==1?180:0])
                    dd_bldg_shell(seed+side,14+we_rnd(seed+side,7),13+we_rnd(seed+side*6,5),4+we_rnd(seed+side*13,7));
                translate([side*22,-side*11,0]) rotate([0,0,we_rnd(seed+side,87)]) dd_veh_derelict(seed);
            }
            if(sector==2 && ix%2==0) translate([0,-17,0]) dd_bldg_cell();
            if(sector==1 && ix%2==0) translate([0,19,0]) dd_bldg_viaduct();
        }
    }
    // Salvage lanes. Each district has a distinct road code and edge treatment.
    for(side=[-1,1])
    {
        for(i=[-floor(rx/32):floor(rx/32)])
        {
            translate([32*i,side*(sector==1?5.82:4.22),-0.004])
            {
                for(k=[-3:3]) translate([k*0.64,0,0]) rotate([0,0,26])
                    color(sector==0?we_HAZARD():sector==1?we_TANKER():we_SNOWD()) we_boxc([0.27,0.92,0.004]);
                for(k=[0:sector]) translate([3.45+k*0.34,0,0])
                    color(we_SNOW()) we_boxc([0.17,1.02,0.004]);
            }
            // Windblown concrete fragments on the verges.
            for(k=[0:14])
            {
                m=i*201+side*79+k;
                translate([32*i+we_rndf(m)*30,side*(6.2+we_rndf(m+33)*3.5),0])
                    rotate([5,11,we_rnd(m,179)]) color(k%3==0?we_CONCD():we_CONC())
                        we_boxc([0.13+we_rndf(m+11)*0.66,0.24,0.08+we_rndf(m+19)*0.23]);
            }
            if(sector==2) translate([32*i,side*5.15,0])
                we_m_emit([0.06,0.54,0.91],1.25) we_boxc([26,0.085,0.023]);
        }
        if(sector==1)
            for(i=[-3:3]) translate([i*41+side*14,side*8.7,0]) rotate([0,0,side*9])
            {
                we_m_conc() we_slab([6.9,0.52,0.72]);
                we_m_hazard() translate([0,0,0.66]) we_boxc([6.95,0.59,0.33]);
            }
    }
    // The landmark sits across the spawn junction. Leave the southern lane open.
    if(sector==0) translate([-2,16,0]) dd_bldg_lift();
    if(sector==1) translate([-1,15,0]) dd_bldg_viaduct();
    if(sector==2) translate([0,14,0]) dd_bldg_cell();
    for(side=[-1,1])
    {
        translate([side*14,side*3,0]) rotate([0,0,side*17]) dd_veh_derelict(side);
        for(i=[-floor(rx/32):floor(rx/32)])
        {
            seed=i+600+side*35;
            translate([i*32+7,side*7.9,0])
            {
                we_m_steel() cylinder(r=0.12,h=4.56,$fn=6);
                we_m_armor(we_TANKER()) translate([0,0,0.98]) cylinder(r=0.21,h=1.56,$fn=6);
                we_m_emit([1,0.28,0.04],3) translate([0,0,4.57]) cylinder(r=0.21,h=0.46,$fn=6);
            }
            for(k=[0:6])
                translate([i*32+we_rnd(seed+k,32),side*(5.8+we_rndf(seed+k*7)*2.3),-0.06])
                    scale([2+we_rndf(seed+k)*4,1.36,0.16+we_rndf(seed-k)*0.49]) we_m_snow() sphere(r=1,$fn=10);
        }
        for(i=[-3:3]) translate([side*7.26,i*1.13,-0.004]) color(we_SNOWD()) we_boxc([2.93,0.48,0.005]);
    }
    for(i=[-3:3]) translate([i*61,ry+38,0]) we_bldg_frozen_tower(47+we_rnd(i+57,42),i*3,i+54);
    translate([83,ry+396,0]) we_mega_engine_far(0.49);
}
