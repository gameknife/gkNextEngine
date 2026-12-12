// Wind Ridge relay. SCAD geometry only. No catalogue kit or imported meshes.
function ice() = [.71,.8,.84];
function slate() = [.055,.109,.145];
function ember() = [.99,.19,.024];
function zinc() = [.275,.366,.413];
module block(p,sz,c,lum=0) {
    translate(p) gk_material(c,roughness=.67,metalness=.13,emission=lum) cube(sz,center=true);
}
module post(p,r,h,c,n=10) {
    translate(p) gk_material(c,roughness=.64) cylinder(r=r,h=h,$fn=n);
}
module nw_state(contract="",when="done") { children(); }
module nw_site(id="yard",kind="load",r=17,collision="none") {
    gk_flatten() {
        for(i=[0:39]) rotate([0,0,i*9]) {
            block([r,0,.07],[.26,r*.105,.055],kind=="deliver"?[1,.45,.033]:[.12,.8,.98],.54);
        }
        for(s=[-1,1]) for(dx=[-1,1]) {
            block([dx*r*.7,s*r*.68,1.05],[.6,.6,2.1],slate());
            block([dx*r*.7,s*r*.68,1.76],[.65,.65,.31],kind=="deliver"?[1,.45,.05]:[.1,.71,.95],1.65);
            block([dx*r*.7,s*r*.68,2.12],[.68,.68,.14],ice());
        }
    }
}
module fr_mast() {
    // Tall tapering lattice meteorological tower with anemometer and two equipment decks.
    for(i=[0:5]) let(a=2.25-i*.22,h=4.4*i,c=(i%2==0)?ember():ice()) {
        for(s=[-1,1]) {
            for(t=[-1,1])
                block([s*a,t*a,h+2.2],[.28,.28,4.6],c);
            block([0,s*a,h],[a*2+.44,.4,.26],slate());
            block([s*a,0,h],[.4,a*2+.44,.26],slate());
            for(t=[-1,1]) {
                translate([0,s*a,h+2.2]) rotate([0,t*atan(a/2.2),0])
                    block([0,0,0],[.15,.18,2*sqrt(4.84+a*a)],c);
                translate([s*a,0,h+2.2]) rotate([t*atan(a/2.2),0,0])
                    block([0,0,0],[.18,.15,2*sqrt(4.84+a*a)],c);
            }
        }
    }
    for(h=[13.2,26.4]) {
        block([0,0,h],[5.7,5.7,.44],slate());
        for(s=[-1,1]) {
            block([0,s*2.7,h+1.1],[5.5,.12,.14],ember());
            block([s*2.7,0,h+1.1],[.12,5.5,.14],ember());
            for(t=[-2:2]) {
                block([t*1.3,s*2.7,h+.61],[.11,.11,1],zinc());
                block([s*2.7,t*1.3,h+.61],[.11,.11,1],zinc());
            }
        }
    }
    post([0,0,26],.22,6.9,slate());
    for(i=[0:2]) rotate([0,0,120*i+10]) {
        block([1,0,31],[2,.12,.12],slate());
        translate([2,0,31]) rotate([90,0,0]) gk_material(ember()) cylinder(h=.7,r1=.18,r2=.54,$fn=12);
    }
    for(i=[-1,1]) {
        block([0,i*2.8,21.4],[.27,5.6,.24],slate());
        block([0,i*5.4,21.4],[.19,.45,4.9],ice());
    }
    post([0,0,-.14],2.8,.8,zinc(),8);
}
module fr_hall(length=24) {
    block([0,0,2.7],[length,10,5.8],slate());
    block([0,0,5.66],[length+.96,10.8,.41],zinc());
    block([0,0,5.98],[length+1,10.84,.29],ice());
    for(s=[-1,1]) {
        block([0,5.11*s,4.2],[length+.1,.3,.65],ember());
        for(i=[-5:5]) {
            block([i*length/11,s*5.11,2.6],[.19,.4,5.42],zinc());
            block([i*length/11,s*5.18,3.1],[length/13,.16,1.04],[.043,.107,.144]);
        }
        block([s*(length/2+.1),0,2.32],[.32,6,4.6],zinc());
        for(i=[0:7]) block([s*(length/2+.28),0,.35+i*.52],[.06,5.96,.066],slate());
    }
    for(i=[-1:1]) {
        block([i*6,0,6.4],[3,2,.9],zinc());
        for(j=[-3:3]) block([i*6+j*.37,0,6.89],[.2,1.75,.12],slate());
    }
}
module fr_station() {
    gk_flatten() {
        translate([-5,24,0]) fr_hall();
        translate([14,20,0]) fr_mast();
        for(i=[0:2]) {
            post([-11+i*7,-22,0],2.65,7,slate(),20);
            for(h=[1,5.6]) post([-11+i*7,-22,h],2.72,.54,ember(),20);
            post([-11+i*7,-22,7],2.73,.2,ice(),20);
            post([-11+i*7,-22,7.2],.64,.9,zinc(),12);
        }
        // Boiler stacks and insulated overhead distribution line.
        for(i=[0:1]) {
            post([22+i*4,-18,0],1.28,14,zinc(),16);
            for(j=[0:2]) post([22+i*4,-18,8+j*2],1.31,1,ember(),16);
            post([22+i*4,-18,14],1.45,.49,slate(),16);
        }
        for(y=[-12,12]) block([23,y,4.4],[1,1,9],slate());
        block([23,0,9],[1,26,1.2],ember());
        block([23,0,9.7],[1.1,26.2,.21],ice());
        for(y=[-3:3]) block([23,y*3,8.4],[1.45,.32,1.83],zinc());
    }
    nw_state(contract="warm_link",when="done") {
        gk_flatten() {
            for(i=[-5:5]) block([-5+i*24/11,18.7,3.1],[1.81,.14,.98],[1,.49,.12],1.24);
            for(i=[0:2]) post([-11+i*7,-22,3.3],2.68,.66,[.18,.88,.71],10);
            for(h=[13.2,26.4]) block([14,20,h],[5.83,5.83,.23],[.02,1,.6],1.25);
            block([14,20,33.28],[.8,.8,.82],[1,.08,.02],3.2);
            for(y=[-3:3]) block([22.36,y*3+1.5,9],[.38,2.1,.42],[.08,.94,.56],1.75);
            for(i=[0:1]) block([22+i*4,-18,14.26],[2.94,2.94,.27],[1,.31,.017],2);
        }
    }
}
module fr_pylon() {
    for(s=[-1,1]) {
        translate([0,1.03*s,6]) rotate([s*6,0,0]) block([0,0,0],[.48,.52,12.3],slate());
        for(i=[0:3]) translate([0,0,1.5+3*i]) rotate([s*(41-7*i),0,0])
            block([0,0,0],[.27,.22,3.85-i*.26],zinc());
        post([0,1.65*s,-.3],.86,1.6,zinc());
        block([0,1.65*s,1.44],[1.08,1,.56],ember());
    }
    for(h=[10,12]) {
        block([0,0,h],[.62,7,.45],slate());
        for(s=[-1,1]) post([0,3*s,h],.19,.61,ember());
    }
}
module fr_landscape() {
    gk_flatten() {
        translate([-142,22,0]) fr_hall(36);
        translate([-170,-23,0]) rotate([0,0,90]) fr_hall(26);
        for(i=[-2:2]) {
            block([-128+i*6.6,-19,1.52],[6.4,3.4,3.28],i%2==0?ember():slate());
            block([-128+i*6.6,-19,3.21],[6.51,3.53,.19],ice());
            for(j=[-3:3]) block([-128+i*6.6+j*.82,-17.26,1.61],[.086,.15,3.16],zinc());
        }
        // A covered weigh gate, open down the centre.
        for(s=[-1,1]) {
            block([-111,9*s,4.95],[1.7,1.4,10],slate());
            block([-111,9*s,2],[1.84,1.57,1.4],ember());
            block([-111,9*s,6.5],[1.76,1.47,.47],[1,.62,.15],1.5);
        }
        block([-111,0,10.1],[2.1,20,1.47],ember());
        block([-111,0,10.92],[2.24,20.1,.24],ice());
        for(i=[-4:4]) block([-112.1,i*1.9,10.12],[.12,1.22,.31],slate());
        for(i=[0:5]) translate([-100+40*i,20,0]) fr_pylon();
        for(i=[0:4]) for(y=[17,23]) for(j=[0:7]) {
            let(t=j/8, a=12.6-1.8*sin(t*180), b=12.6-1.8*sin((t+.125)*180))
            translate([-100+i*40+j*5+2.5,y,(a+b)/2]) rotate([0,-atan((b-a)/5),0])
                block([0,0,0],[5.1,.085,.085],slate());
        }
        for(i=[-10:10]) for(s=[-1,1]) {
            block([i*10,11.5*s,1.22],[.18,.18,2.55],ember());
            block([i*10,11.5*s,1.96],[.23,.23,.3],[1,.73,.28],.63);
            block([i*10,11.5*s,.36],[.41,.41,.69],slate());
        }
        // Raked columns of basalt and wind slabs framing a level service road.
        for(s=[-1,1]) for(i=[-14:14]) {
            let(k=i*47+s*23, h=10+9*sin(k*4)+6*cos(k*7), y=46+14*sin(k))
            translate([i*17,s*y,-3]) rotate([0,0,k]) {
                gk_material([.22,.28,.34],roughness=1) cylinder(h=max(6,h),r1=16,r2=9,$fn=7);
                translate([0,0,max(6,h)-.4]) gk_material(ice()) cylinder(h=2.7,r1=9.7,r2=6.8,$fn=7);
            }
        }
        for(s=[-1,1]) for(i=[-12:12]) {
            let(k=i*37+s*9,h=75+33*cos(k*5)+25*sin(k*6))
            translate([i*32,s*(130+27*sin(k*2)),-6]) rotate([0,0,k]) {
                gk_material([.27,.35,.39],roughness=1) cylinder(h=h,r1=70,r2=14,$fn=6);
                translate([0,0,h*.60]) gk_material(ice()) cylinder(h=h*.46,r1=38,r2=10,$fn=6);
            }
        }
        for(s=[-1,1]) for(i=[0:8]) {
            translate([s*(265+13*sin(i*70)),(i-4)*43,-8])
                gk_material([.6,.72,.79]) cylinder(h=85+28*cos(i*54),r1=77,r2=9,$fn=7);
        }
        // Spruce clusters below the snow line.
        for(i=[0:155]) let(x=-96+(i*197%190), y=(i%2?1:-1)*(25+10*sin(53*i)+6*cos(79*i)), h=4.8+2.5*sin(i*34)) {
            translate([x,y,0]) {
                post([0,0,0],.15,h*.48,slate(),6);
                for(j=[0:2]) let(r=h*(.24-.045*j)) {
                    translate([0,0,h*(.14+j*.21)]) gk_material([.067,.149,.157]) cylinder(h=h*.49,r1=r,r2=0,$fn=7);
                    translate([0,0,h*(.23+j*.21)]) gk_material(ice()) cylinder(h=h*.43,r1=r*.86,r2=0,$fn=7);
                }
            }
        }
    }
}
