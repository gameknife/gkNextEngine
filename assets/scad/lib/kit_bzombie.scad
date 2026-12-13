// N-017 robots. Legacy part signatures keep the shared rig and its clips compatible.
function bz_dark() = [0.037,0.05,0.066];
function bz_frame() = [0.14,0.18,0.21];
function bz_eye() = [1,0.018,0.008];
function bz_heavy(v) = v == "brute" || v == "warden" || v == "linebacker";
function bz_trim(v) = v == "spitter" ? [0.18,0.84,0.56] :
    v == "witch" ? [0.69,0.3,0.91] : v == "warden" ? [0.91,0.56,0.09] :
    v == "brute" ? [0.42,0.48,0.52] : v == "hurler" ? [0.88,0.34,0.05] : [1,0,1];

module bz_box(c,p,s)
{
    if (c == bz_eye()) gk_material(c, emission=1.4) translate(p) cube(s,center=true);
    else color(c) translate(p) cube(s,center=true);
}
module bz_axle(z,r,w)
{
    color(bz_dark()) translate([0,0,z]) rotate([0,90,0]) cylinder(r=r,h=w,center=true,$fn=8);
}
module bz_part_stump(r = 0.05, dir = [0, 0, -1])
{
    color(bz_frame()) cylinder(r=r,h=0.04,center=true,$fn=6);
}
module bz_part_pelvis(v)
{
    bz_axle(0.03,0.092,0.34);
    bz_box(bz_frame(),[0,0,0.055],[0.23,0.19,0.145]);
}
module bz_part_torso(v)
{
    w = bz_heavy(v) ? 0.55 : v == "runner" ? 0.26 : 0.37;
    bz_box(bz_dark(),[0,0,0.26],[0.13,0.144,0.56]);
    for(z=[0.05,0.14,0.23]) bz_box(bz_frame(),[0,0,z],[0.19,0.185,0.049]);
    bz_box(bz_trim(v),[0,0,0.385],[w,0.256,0.215]);
    bz_box(bz_dark(),[0,-0.129,0.38],[w*0.69,0.046,0.129]);
    bz_box(bz_eye(),[0,-0.158,0.385],[0.078,0.022,0.078]);
    bz_box(bz_frame(),[0,0.135,0.37],[0.23,0.129,0.315]);
    bz_box(bz_eye(),[0,0.205,0.46],[0.205,0.044,0.082]);
    if(v == "linebacker") bz_box(bz_trim(v),[0,-0.18,0.48],[0.76,0.13,0.16]);
    if(v == "bloater")
    {
        color(bz_trim(v)) translate([0,0,0.27]) scale([1,0.9,1.1]) sphere(r=0.32,$fn=10);
        color(bz_eye()) translate([0,0,0.26]) cylinder(r=0.33,h=0.07,$fn=10);
    }
    if(v == "hurler") translate([0.256,0.127,0.5]) rotate([22,0,0])
    {
        color(bz_frame()) cylinder(r=0.156,h=0.46,center=true,$fn=8);
        color(bz_trim(v)) translate([0,0,0.19]) cylinder(r=0.173,h=0.065,$fn=8);
    }
    for(side=[-1,1])
    {
        if(v=="witch" || v=="warden")
            translate([side*0.21,0.125,0.43]) rotate([0,side*(v=="witch"?32:12),0])
            {
                bz_box(bz_trim(v),[0,0,0.22],[0.085,0.132,0.545]);
                bz_box(bz_eye(),[0,0,0.49],[0.09,0.14,0.063]);
            }
        if(v=="spitter" || v=="runner")
            translate([side*0.139,0.174,0.424]) rotate([v=="runner"?-49:0,0,0])
                color(bz_trim(v)) cylinder(r=0.082,h=0.46,center=true,$fn=6);
    }
}
module bz_part_head(v)
{
    bz_box(bz_dark(),[0,-0.055,0.105],[0.265,0.29,0.174]);
    bz_box(bz_frame(),[0,0.016,0.188],[0.28,0.188,0.073]);
    bz_box(bz_eye(),[0,-0.159,0.169],[0.221,0.102,0.075]);
    bz_box(bz_eye(),[0,0.023,0.226],[0.173,0.163,0.026]);
}
module bz_part_jaw(v)
{
    bz_box(bz_frame(),[0,-0.15,-0.035],[0.143,0.13,0.071]);
}
module bz_part_upperarm(v, torn = false)
{
    w=bz_heavy(v)?0.267:0.145;
    bz_axle(0,0.099,w);
    bz_box(bz_frame(),[0,0,-0.17],[0.083,0.09,0.31]);
    bz_box(bz_trim(v),[0,0,-0.041],[w,w,0.179]);
    bz_box(bz_eye(),[0,0,0.061],[w*0.74,w*0.85,0.039]);
}
module bz_part_forearm(v, bitten = false)
{
    w=bz_heavy(v)?0.21:0.12;
    bz_axle(0,0.074,w);
    bz_box(bz_frame(),[0,0,-0.162],[w,w,0.26]);
    for(x=[-1,1]) bz_box(bz_dark(),[x*w*0.35,0,-0.36],[0.043,w,0.17]);
}
module bz_part_thigh(v, bloody = false)
{
    bz_box(bz_frame(),[0,0,-0.194],[0.109,0.127,0.405]);
    bz_box(bz_dark(),[0,0,-0.14],[0.151,0.166,0.187]);
}
module bz_part_calf(v, torn = false)
{
    bz_axle(0,0.085,0.167);
    bz_box(bz_frame(),[0,0,-0.216],[0.09,0.091,0.427]);
    bz_box(bz_dark(),[0,0,-0.152],[0.138,0.16,0.173]);
}
module bz_part_foot(v, bare = false)
{
    bz_box(bz_dark(),[0,-0.049,-0.027],[0.154,0.275,0.116]);
}
