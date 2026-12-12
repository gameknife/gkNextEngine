// R8-04. Short orange cab, twin snorkels, exposed power pack and a low split-tail skip.
// Local coordinates: metres, +X forward, Z up. No external meshes, fonts or textures.
function fr_ink() = [0.045,0.084,0.11];
function fr_steel() = [0.21,0.30,0.34];
function fr_paint() = [0.96,0.205,0.035];
function fr_bone() = [0.83,0.85,0.78];
module fr_box(p, s, c, glow=0) {
    translate(p) gk_material(c,roughness=0.58,metalness=0.18,emission=glow) cube(s,center=true);
}
module fr_tyre(collision="none") {
    gk_flatten() {
        rotate([90,0,0]) {
            gk_material([0.022,0.031,0.037],roughness=0.96) cylinder(r=0.8,h=0.61,center=true,$fn=24);
            for(i=[0:19]) rotate([0,0,i*18])
                for(s=[-1,1]) translate([0.80,0,s*0.145]) rotate([s*22,0,0])
                    fr_box([0,0,0],[0.105,0.16,0.32],[0.037,0.044,0.05]);
            for(s=[-1,1]) {
                translate([0,0,s*0.32]) gk_material(fr_steel(),metalness=0.5) cylinder(r=.51,h=.05,center=true,$fn=20);
                translate([0,0,s*.35]) gk_material(fr_ink()) cylinder(r=.39,h=.08,center=true,$fn=20);
                translate([0,0,s*.42]) gk_material(fr_paint()) cylinder(r=.22,h=.11,center=true,$fn=8);
                for(i=[0:7]) rotate([0,0,i*45]) fr_box([.307,0,s*.404],[.06,.06,.047],fr_bone());
            }
        }
    }
}
module fr_payload(collision="none") {
    gk_flatten() {
        fr_box([-2.25,0,2.59],[5.58,3.12,.92],[.17,.112,.088]);
        for(i=[0:9]) for(j=[0:4])
            let(seed=i*13+j*27, lift=0.36-abs(j-2)*.125, shade=0.12+.08*sin(seed*47))
            translate([-4.77+i*.56,-1.17+j*.58,3.03+lift+.07*cos(seed*41)])
                rotate([15*sin(seed),20*cos(seed),seed*7])
                    gk_material([shade+.09,shade+.012,shade],roughness=.96)
                        cube([.68,.69,.47],center=true);
    }
}
module fr_body(collision="none") {
    gk_flatten() {
        // Frame, skid plates and transverse bumpers.
        fr_box([0,0,1.17],[11.52,2.58,.65],fr_ink());
        fr_box([0,0,1.69],[11.6,3.76,.27],fr_steel());
        for(s=[-1,1]) {
            fr_box([s*5.76,0,1.04],[.35,3.8,.39],fr_ink());
            fr_box([s*5.95,0,1.05],[.04,1.28,.18],fr_steel());
            for(y=[-1,1]) {
                fr_box([s*5.98,y*1.04,.95],[.12,.32,.29],fr_paint());
                fr_box([s*5.98,y*1.04,.95],[.14,.18,.14],fr_ink());
            }
        }
        // Single forward cab with sloped windscreen and cantilevered roof.
        fr_box([4.04,0,2.41],[3.29,3.36,1.32],fr_paint());
        fr_box([3.83,0,3.49],[2.58,3.21,1.03],fr_ink());
        translate([5.17,0,3.49]) rotate([0,-18,0])
            fr_box([0,0,0],[.14,3.10,1.08],[.034,.145,.204]);
        fr_box([3.86,0,4.073],[3.26,3.58,.23],fr_paint());
        fr_box([3.92,0,4.207],[2.83,3.15,.06],fr_bone());
        fr_box([5.71,0,2.34],[.12,2.16,.85],fr_ink());
        for(i=[0:4]) fr_box([5.79,0,2.06+i*.143],[.08,2.10,.043],fr_steel());
        // Ribbed thermal exchange unit between cab and hopper.
        fr_box([1.58,0,2.6],[1.29,3.25,1.57],fr_ink());
        for(i=[0:7]) fr_box([1.57,i*.4-1.4,3.44],[1.28,.09,.14],fr_steel());
        for(s=[-1,1]) {
            fr_box([3.87,s*1.65,3.48],[2.37,.08,.88],[.034,.145,.204]);
            fr_box([3.63,s*1.71,3.48],[.12,.09,1.01],fr_ink());
            fr_box([3.92,s*1.699,2.63],[3.25,.07,.23],fr_bone());
            fr_box([5.23,s*1.96,3.56],[.12,.69,.09],fr_ink());
            fr_box([5.23,s*2.23,3.40],[.23,.13,.44],fr_steel());
            fr_box([5.72,s*1.42,2.28],[.13,.48,.32],fr_ink());
            fr_box([5.81,s*1.42,2.28],[.06,.36,.17],[1,.84,.49],1.3);
            fr_box([2.75,s*1.45,4.38],[.34,.29,.25],[1,.34,.025],1.0);
            for(i=[0:5]) fr_box([1.57,s*1.66,2.06+i*.214],[1.12,.13,.08],fr_steel());
            translate([1.07,s*1.65,3.26]) gk_material(fr_ink()) cylinder(r=.135,h=2.34,center=true);
            fr_box([1.07,s*1.65,4.37],[.42,.36,.13],fr_steel());
            // Orange rails and external hydraulic bracing.
            fr_box([-2.23,s*1.71,2.52],[6.35,.18,1.34],fr_ink());
            fr_box([-2.23,s*1.78,3.21],[6.53,.29,.18],fr_paint());
            for(i=[0:5]) translate([-4.86+i*1.08,s*1.885,2.53])
                rotate([0,14,0]) fr_box([0,0,0],[.13,.14,1.33],fr_steel());
            for(i=[0:5]) fr_box([-4.8+i*1.05,s*1.934,1.73],[.34,.05,.087],[1,.47,.05],.3);
            for(i=[0:2]) fr_box([3.16,s*1.93,1.94+i*.21],[1.1,.22,.064],fr_ink());
            fr_box([-5.45,s*1.59,.99],[.10,.62,1.26],fr_ink());
        }
        fr_box([-2.27,0,1.97],[6.17,3.39,.27],fr_steel());
        fr_box([.8,0,2.84],[.22,3.65,1.88],fr_ink());
        fr_box([-5.42,0,2.53],[.21,3.61,1.40],fr_steel());
        fr_box([-5.55,0,3.23],[.24,3.78,.18],fr_paint());
        for(s=[-1,1]) {
            fr_box([-5.56,s*.88,2.55],[.10,1.52,.93],fr_ink());
            // Rear reflective chevrons, hinge pins and segmented stop lamps.
            for(i=[0:2]) translate([-5.63,s*(.39+i*.43),2.54]) rotate([-s*26,0,0])
                fr_box([0,0,0],[.065,.205,.76],i==1?fr_bone():fr_paint());
            fr_box([-5.69,s*1.66,2.49],[.28,.18,1.21],fr_paint());
            fr_box([-5.80,s*1.49,1.53],[.29,.72,.34],fr_ink());
            for(i=[0:2]) fr_box([-5.96,s*(1.27+i*.2),1.55],[.05,.14,.18],[1,.036,.005],.64);
            fr_box([-5.64,s*.75,1.95],[.25,.31,.22],fr_bone());
        }
    }
    fr_payload(collision="none");
}
module fr_carrier(id="r8_04",slot=0,speed=0,fleet=true,collision="none") {
    fr_body(collision="none");
    for(x=[3.8,1.55,-1.55,-3.8]) for(y=[-1,1])
        translate([x,y*1.55,.85]) fr_tyre(collision="none");
}
