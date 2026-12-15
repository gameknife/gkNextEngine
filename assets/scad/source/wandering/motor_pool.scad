// The display copy shares the site's open-front shed, workstations and apron.
// Its local origin is the centre of the parking row, matching Garage.cpp.
module nw_motor_pool(collision = "none")
{
    gk_flatten()
    {
        translate([0,4.5,0])
        {
            nw_service_shed();
            nw_parking_lines(dy=4.5);
        }
        we_m_plate([0.17,0.205,0.225],s=4.2,rows=2,cols=2,chip=0.08,frost=0,seed=94)
            translate([0,0,-0.26]) we_boxc([90,86,0.50]);
        // Beyond the open apron: snow berm, perimeter lights and the service road.
        we_m_snow(we_SNOW(),s=4.2)
        {
            translate([0,52,-0.75]) we_boxc([230,76,1.4]);
            for (s=[-1,1]) translate([s*63,0,-0.75]) we_boxc([70,150,1.4]);
        }
        we_m_conc(we_CONCD(),s=2.6)
            for (x=[-42:6:42]) if (abs(x)>6) translate([x,38,0.61]) we_boxc([5.94,0.82,1.22]);
        for (x=[-36:12:36]) if (x!=0)
        {
            we_m_metal([0.19,0.22,0.24],r=0.49)
            {
                translate([x,38,5]) cylinder(r=0.19,h=10,center=true,$fn=8);
                translate([x,37.5,10]) we_boxc([1.82,1.5,0.32]);
            }
            we_m_emit([1,0.62,0.22],e=10) translate([x,36.74,10]) we_boxc([1.61,0.05,0.24]);
        }
    }
}
translate([0,0,-350]) nw_motor_pool();
