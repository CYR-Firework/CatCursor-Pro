// Shared by the offline preview and the Windows frame baker.
(() => {
    'use strict';
    const {clips, tools} = CatClips;
    const {ss, bump, mix} = tools;
    const cream = '#fff4db', ink = '#38323b', ginger = '#e88937';

    // Sample the visible surface in rig coordinates. Markings stay on the same
    // body part as the cat turns, even when a paw passes in front of its face.
    // This runs at bake time only; the desktop app just decodes cropped PNGs.
    function paint(ctx, cat, pose, rig) {
        const {project, depthAt, dot, sub, V, SKULL, BODY, TAIL, EARL, EARR} = rig;
        const axes = cat.headAxes;
        const side = rig.dir(cat,V(1,0,0));
        const back = rig.back(cat);
        const spine = rig.nrm(sub(cat.chest,cat.pelvis));
        const colors = [cream, ink, ginger, '#ef9a86'];
        const ears = [cat.earL,cat.earR].map(ear=>[project(ear.base),project(ear.tip)]);
        const tail = cat.tail.map(project);
        function earColor(x,y,index) {
            const [a,b] = ears[index];
            const dx=b.x-a.x, dy=b.y-a.y, len=Math.hypot(dx,dy)||1;
            const along=((x-a.x)*dx+(y-a.y)*dy)/(len*len);
            const across=Math.abs((x-a.x)*dy-(y-a.y)*dx)/len;
            if (along<-.12 || along>1.15 || across>11) return 0;
            if (axes.z.z>.22 && along>.3 && across<4.3*(.86-along)) return 3;
            return index===0 ? 2 : 1;
        }
        function tailColor(i) {
            return i>=11 ? 0 : i>=7 || i<3 ? 1 : 2;
        }
        // The rig blends the silhouette between its depth samples, especially
        // at the ear tips and tail. Fill those gaps inside the silhouette clip.
        function gap(x,y,parts) {
            if (parts.has(EARL) || parts.has(EARR)) {
                const ear=earColor(x,y,0)||earColor(x,y,1);
                if (ear) return ear;
            }
            if (!parts.has(TAIL)) return 0;
            let best=25, mark=0;
            for (let i=0;i<tail.length;i++) {
                const d=(tail[i].x-x)**2+(tail[i].y-y)**2;
                if (d<best) { best=d; mark=tailColor(i); }
            }
            return mark;
        }
        function color(part, point) {
            if (part === EARL || part === EARR) {
                const p=project(point);
                return earColor(p.x,p.y,part===EARL?0:1) || (part===EARL?2:1);
            }
            if (part === SKULL) {
                const local = sub(point,cat.head);
                const x = dot(local,axes.x), y = dot(local,axes.y), z = dot(local,axes.z);
                // A white blaze between asymmetric ears, with a cream muzzle.
                const seam = 1.4 + .14*y + Math.sin(y*.48);
                if (z > 0 && Math.abs(x-seam) < Math.max(0, 3.6-.42*y)) return 0;
                if (y < (x < seam ? -2.2 : -4.6) + .36*z - .28*Math.abs(x)) return 0;
                return x < seam ? 1 : 2;
            }
            if (part === BODY) {
                const local = sub(point,cat.pelvis);
                const x = dot(local,side), y = dot(local,back), z = dot(local,spine);
                if (y < -3 + .18*x) return 0;
                if ((z-4)**2 + .5*(x+6)**2 < 132) return 2;
                if ((z-21)**2 + .45*(x-6)**2 < 103) return 1;
                if ((z-1)**2 + (x-11)**2 < 46) return 1;
                return 0;
            }
            let nearest = 0, distance = Infinity;
            cat.tail.forEach((joint,index) => {
                const d = sub(point,joint);
                const squared = dot(d,d);
                if (squared < distance) { nearest=index; distance=squared; }
            });
            return tailColor(nearest);
        }

        // Batch horizontal runs at the baker's 2x resolution. Skip empty space
        // using conservative bounds around the projected bones.
        const rows = new Map();
        function cover(joint,radius,part) {
            const p = project(joint);
            for (let y=Math.floor(2*(p.y-radius)); y<2*(p.y+radius); y++) {
                if (!rows.has(y)) rows.set(y,{left:Infinity,right:-Infinity,parts:new Set()});
                const row = rows.get(y);
                row.left = Math.min(row.left,Math.floor(2*(p.x-radius)));
                row.right = Math.max(row.right,Math.ceil(2*(p.x+radius)));
                row.parts.add(part);
            }
        }
        cover(cat.head,26,SKULL);
        for (const [ear,id] of [[cat.earL,EARL],[cat.earR,EARR]]) {
            cover(ear.base,14,id);
            cover(ear.tip,12,id);
        }
        for (const joint of [cat.pelvis,cat.spine,cat.chest]) cover(joint,24,BODY);
        for (const joint of cat.tail) cover(joint,6,TAIL);
        const runs = colors.map(()=>[]);
        for (const [row,{left,right,parts}] of rows) {
            const y = (row+.5)/2;
            let start = left, last = 0;
            for (let col=left; col<=right; col++) {
                const x = (col+.5)/2;
                const depth = depthAt(x,y,0);
                let next = 0;
                if (col < right && depth < -1e8) {
                    next = gap(x,y,parts);
                } else if (col < right) {
                    for (const part of parts) {
                        if (depthAt(x,y,~(1<<part)) !== depth) continue;
                        next = color(part,V(x,depth*rig.SE-y*rig.CE,depth*rig.CE+y*rig.SE));
                        break;
                    }
                }
                if (next === last) continue;
                if (last) runs[last].push([start/2,row/2,(col-start)/2]);
                start = col;
                last = next;
            }
        }
        for (const i of [1,2,3]) {
            ctx.fillStyle = colors[i];
            ctx.beginPath();
            for (const [x,y,w] of runs[i]) ctx.rect(x,y,w,.5);
            ctx.fill();
        }
    }

    function nose(ctx,cat,pose,rig) {
        const point = rig.decal(cat,0,-.16);
        const tip = point(0,0);
        if (!tip.ok) return;
        ctx.fillStyle = '#e98783';
        ctx.beginPath();
        ctx.ellipse(tip.u,tip.v,1.9*tip.f,1.25,0,0,2*Math.PI);
        ctx.fill();
    }
    CatRig.addAnimal('calico',{
        coats:{calico:{...CatRig.COATS.orange, label:'Calico', fur:cream, stripe:null,
            rim:'#926748', eye:'#efa722', pupil:'#33232a', lid:'#90522e'}},
        paint, face:nose
    });

    function groom(t) {
        const p = clips.sit.pose(.2+.5*t);
        const lift = ss(0,.21,t)*(1-ss(.82,1,t));
        const lick = bump(t,.26,.09)+bump(t,.44,.09);
        const wipe = bump(t,.68,.19);
        p.head.pitch += .32*lift + .13*lick - .22*wipe;
        p.head.roll += .21*wipe - .12*lift;
        p.head.y -= 8*lift + 2*lick;
        p.head.x += 2*lift;
        p.eyes.open *= 1-.95*lift;
        p.mouth.open = .72*lick;
        p.legFL.x += 4*lift + 7*wipe;
        p.legFL.y += 30*lift + 13*wipe;
        p.legFL.z += 10*lift - 4*wipe;
        p.legFL.curl = .82*lift;
        p.earL.splay += .26*wipe;
        return p;
    }

    function wakeStretch(t) {
        // Keep the first 0.9 s of the wake-up. Ease each joint back to
        // idle instead of squeezing the rig's fast stand and shake into a few frames.
        const reach = ss(.13,.30,t);
        const phase = t<.2 ? t*2.25 : mix(.45,.6,ss(.2,.45,t));
        const p = clips.wake.pose(phase);
        p.legFL.z += 6*reach;
        p.legFR.z += 3*reach;
        p.chest.y -= 2*reach;
        p.pelvis.y += 2*reach;
        p.tail.side += .32*reach;
        p.tail.curlUp += .3*reach;
        p.head.roll += .13*reach;
        if(t<=.45)return p;
        const idle = clips.idle.pose(0);
        const standing = CatPose.lerp(p,idle,ss(.45,.94,t));
        standing.legFR = CatPose.lerp(p,idle,ss(.45,.81,t)).legFR;
        standing.legFL = CatPose.lerp(p,idle,ss(.51,.87,t)).legFL;
        const settle = CatPose.lerp(p,idle,ss(.51,1,t));
        standing.head = settle.head;
        standing.tail = settle.tail;
        return standing;
    }
    clips.groom = {loop:false,pose:groom};
    clips.wakeStretch = {loop:false,pose:wakeStretch,frames:60,duration:2};

    // Ambient motions start and end on poses already in the desktop atlas.
    const turn=Math.PI*2;
    const hold=(t,a,b)=>ss(0,a,t)*(1-ss(b,1,t));
    function ambient(id,label,frames,duration,pose) {
        clips[id]={label,frames,duration,pose,loop:false,ambient:true};
    }
    ambient('yawn','打哈欠',28,2,t=>{
        const p=clips.sit.pose(.7), open=bump(t,.51,.44);
        p.head.pitch-=.53*open;
        p.head.y+=3*open;
        p.mouth.open=open;
        p.eyes.open*=1-hold(t,.3,.67);
        p.earL.splay+=.26*open;
        p.earR.splay+=.26*open;
        return p;
    });
    ambient('scratch','挠耳朵',42,2.5,t=>{
        const p=clips.sit.pose(.2+.5*t);
        const lift=hold(t,.24,.76), rub=lift*Math.sin(turn*5*t);
        p.head.roll-=.54*lift;
        p.head.x+=5*lift;
        p.head.y-=12*lift-1.2*rub;
        p.eyes.open*=1-.96*lift;
        p.earL.splay+=.28*lift+.23*rub;
        p.legFL.x+=15*lift;
        p.legFL.y+=42*lift+4*rub;
        p.legFL.z-=3*lift;
        p.legFL.curl=lift;
        return p;
    });
    ambient('tilt','歪头观察',24,1.5,t=>{
        const p=clips.idle.pose(0), a=hold(t,.35,.62);
        p.head.roll+=.56*a;
        p.head.yaw+=.28*a;
        p.head.x-=4*a;
        p.eyes.open+=.2*a;
        p.eyes.lookY=-a;
        p.earR.splay+=.35*bump(t,.52,.16);
        return p;
    });
    ambient('chase','追尾巴',54,3,t=>{
        const a=hold(t,.2,.78), spin=ss(.1,.92,t);
        const p=CatPose.lerp(clips.idle.pose(0),clips.run.pose(4*spin%1,0),a);
        p.root.yaw+=turn*2*spin;
        p.head.yaw+=1.08*a;
        p.head.x+=9*a;
        p.tail.lift*=1-.78*a;
        p.tail.side+=1.28*a;
        p.tail.curlSide+=1.6*a;
        p.tail.curlUp*=1-.72*a;
        return p;
    });
    ambient('pounce','向前扑击',24,1,t=>{
        const p=clips.idle.pose(0), crouch=bump(t,.18,.18)+bump(t,.74,.19);
        const leap=bump(t,.46,.24), reach=bump(t,.59,.37);
        p.chest.y-=10*crouch;
        p.head.y-=13*crouch;
        p.root.y+=18*leap;
        p.root.x-=15*reach;
        p.root.z+=15*reach;
        for(const leg of [p.legFL,p.legFR]){leg.z+=20*reach;leg.y+=9*leap;}
        for(const leg of [p.legBL,p.legBR])leg.z-=11*leap;
        p.tail.lift+=.45*crouch;
        p.fx.impactL=p.fx.impactR=bump(t,.73,.12);
        return p;
    });
    ambient('twitch','睡梦抖耳朵',14,.8,t=>{
        const p=clips.sleep.pose(0);
        const a=bump(t,.26,.21), b=bump(t,.64,.19);
        p.earL.splay+=.61*a+.32*b;
        p.earR.pitch+=.51*b;
        p.head.roll+=.05*a;
        p.tail.curlSide+=.17*b;
        return p;
    });
    ambient('look','东张西望',32,2,t=>{
        const p=clips.idle.pose(0), a=bump(t,.28,.28)-bump(t,.74,.26);
        p.head.yaw+=.94*a;
        p.head.x+=3*a;
        p.eyes.lookX=a;
        p.earL.splay+=.3*Math.abs(a);
        p.tail.side-=.2*a;
        return p;
    });
    ambient('belly','翻肚皮',48,3,t=>{
        const a=hold(t,.31,.69), wiggle=a*Math.sin(turn*4*t);
        const p=clips.idle.pose(0);
        p.root.pivotY=20;
        p.root.roll=-2.93*a+.12*wiggle;
        p.head.y-=29*a;
        p.head.z+=10*a;
        p.head.pitch+=.64*a;
        p.head.yaw-=.55*a;
        p.chest.y-=3*a;
        p.pelvis.y-=2*a;
        p.legFL.y-=4*wiggle;
        p.legFR.y+=4*wiggle;
        p.legBL.y-=2*wiggle;
        p.legBR.y+=2*wiggle;
        p.legBL.x+=7*a;
        p.legBR.x-=7*a;
        p.eyes.happy=a;
        p.tail.lift*=1-a;
        p.tail.curlUp*=1-a;
        p.tail.side+=1.2*a;
        p.tail.ground=1-a;
        p.fx.zzz=0;
        return p;
    });
})();
