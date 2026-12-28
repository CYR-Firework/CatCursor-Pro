// Rig profiles are independent of the coat. Only instantiate combinations
// that have actually been requested, and share the original motion curves.
(() => {
    'use strict';
    const profiles = {};
    function profile(id, label, head, width, length, legs, tail, thickness, eyes) {
        profiles[id] = {label, head, width, length, legs, tail, thickness, eyes};
    }
    profile('standard', '标准', 1, 1, 1, 1, 1, 1, 1);
    profile('round', '圆润', 1.18, 1.25, .95, .90, .90, 1.35, 1.15);
    profile('fluffy', '长毛', 1.08, 1.15, 1.10, 1, 1.2, 1.8, 1.10);
    profile('short', '矮脚', 1.10, 1.10, 1.05, .60, .95, 1.10, 1.10);
    profile('kitten', '幼猫', 1.30, .90, .80, .75, .80, 1.2, 1.30);
    profile('slender', '修长', .95, .85, 1.20, 1.15, 1.20, .80, .95);

    const cats = [];
    function cat(id, name, group, body, description, fur, mark, iris, accent, rim) {
        cats.push({id, name, group, body, description, fur, mark, iris, accent, rim});
    }
    cat('black', '黑猫', '经典', 'standard', '墨黑短毛 · 琥珀眼', '#080808', '#393939', '#eab73c');
    cat('orange', '橘猫', '经典', 'standard', '暖橘条纹 · 奶油眼圈', '#ee8e35', '#c55f14', '#fff3d6');
    cat('calico', '三花猫', '经典', 'standard', '奶油底色 · 不对称花斑', '#fff4db', '#38323b', '#efa722', '#e88937');
    cat('cow', '奶牛猫', '品种', 'standard', '黑白拼色 · 白手套', '#fffaf0', '#303039', '#a8c956', '#f29c99', '#8b796d');
    cat('tabby', '狸花猫', '品种', 'standard', '棕灰虎斑 · 环纹尾巴', '#b18b69', '#523d36', '#bdd35b', '#ffedce', '#754c38');
    cat('blue', '英短蓝猫', '品种', 'round', '雾蓝短绒 · 铜色圆眼', '#8596ae', '#546680', '#ffae45', '#c1cdda', '#495b78');
    cat('ragdoll', '布偶猫', '品种', 'fluffy', '海蓝眼睛 · 八字面罩', '#fff7ea', '#796159', '#6cceff', '#c9afa0', '#997e74');
    cat('golden', '金渐层', '品种', 'round', '蜜金毛尖 · 翡翠眼', '#f6bb5d', '#b3642b', '#4cd7a6', '#fff1cf', '#ac643a');
    cat('siamese', '暹罗猫', '品种', 'slender', '深咖重点色 · 蓝眼睛', '#f6dfb9', '#493335', '#67c9ff', '#b18168', '#926855');
    cat('white', '异瞳白猫', '品种', 'standard', '雪白短毛 · 一蓝一金', '#fffefa', '#ffabb0', '#50b9ee', '#ffb534', '#aa979a');
    cat('galaxy', '星空猫', '幻想', 'standard', '星云渐变 · 月牙与星芒', '#302965', '#9171dc', '#92eaff', '#ffe498', '#9181e2');
    cat('sakura', '樱花猫', '幻想', 'fluffy', '薄粉花瓣 · 樱色蓬尾', '#fff6f3', '#ef82a3', '#94dfd7', '#ffb5c9', '#ce7895');
    cat('ghost', '幽灵猫', '幻想', 'kitten', '半透明光晕 · 轻盈漂浮', '#dffaff', '#75caed', '#43d5ff', '#a6c7ff', '#4a9bc6');
    cat('tiger', '小老虎', '幻想', 'round', '圆耳朵 · 王字纹', '#ffa735', '#402c2a', '#ffd262', '#fff1d8', '#94502d');

    const actions = [
        ['idle','站立'], ['walk','行走'], ['run','奔跑'], ['groom','舔爪洗脸',36,2],
        ['wakeStretch','伸懒腰'], ['sleep','睡觉'], ['sit','坐下',18,.8], ['lieDown','趴下',40],
        ['pawLeft','拍左爪'], ['pawRight','拍右爪'], ['pawBoth','双爪拍'],
        ['stretch','推毛线球'], ['roll','翻滚'], ['spinFall','转圈摔倒',74,2.2],
        ['purr360','撒娇转圈'], ['wake','原版睡醒'], ['meow','喵喵叫'], ['loading','等待']
    ].map(([id,label,frames,seconds]) => {
        const clip = CatClips.clips[id];
        return {id,label,frames:frames || clip.frames,seconds:seconds || clip.duration,loop:clip.loop && id!=='sit'};
    });
    for(const [id,c] of Object.entries(CatClips.clips)) {
        if(c.ambient)actions.push({id,label:c.label,frames:c.frames,seconds:c.duration,loop:false,ambient:true});
    }

    function motion(action, frame, yaw) {
        const {id,frames,loop} = action;
        const t = frame/(loop ? frames : frames-1);
        const clips = CatClips.clips;
        let p = id==='stretch' ? CatClips.stretchAt(t,24) : clips[id].pose(t,yaw);
        if (id==='sit') {
            p = CatPose.lerp(clips.idle.pose(0),clips.sit.pose(.2*t),CatClips.tools.ss(0,.55,t));
        }
        if (id==='lieDown' && t<.2) {
            p = CatPose.lerp(clips.groom.pose(1),p,CatClips.tools.ss(0,.2,t));
        }
        if (id==='sleep') p.fx.phase=t;
        p.root.yaw+=yaw;
        return p;
    }

    function fitPose(p, shape) {
        const {legs,width,length,head} = shape;
        // Lower the hips, not the entire rig. Grounded paws stay on the floor
        // and raised paws follow the muzzle when grooming.
        const shoulder = p.chest.y;
        for (const joint of [p.chest,p.pelvis]) {
            joint.y += Math.max(0,joint.y-9)*(legs-1);
            joint.z *= length;
        }
        const dy = p.chest.y-shoulder;
        p.head.y += dy + Math.max(0,p.head.y-shoulder)*(head-1)*.48;
        p.head.z += p.chest.z*(1-1/length);
        for (const paw of [p.legFL,p.legFR,p.legBL,p.legBR]) {
            const raised = CatClips.tools.ss(5,25,paw.y);
            paw.x *= 1+(width-1)*.52;
            paw.z += (paw.z>0 ? 16 : -16)*(length-1);
            paw.y = Math.max(0,paw.y+raised*dy);
        }
    }

    function ears(style) {
        return (side,ear) => {
            const tiger = style==='tiger';
            const height = tiger ? 11 : style==='round' ? 18 : 25;
            const tilt = ear.splay || 0, pitch = ear.pitch || 0;
            return Array.from({length:11},(_,i)=>{
                const t=1-i/10;
                const r=tiger ? 9.3*Math.sqrt(1-(.96*t)**2) : 10.5-8.8*t**1.5;
                return {x:side*((tiger?17:15)+height*t*Math.sin(tilt)),
                    y:14+height*t*Math.cos(tilt),z:-2-height*t*Math.sin(pitch),
                    hw:r,hh:tiger?4:2.4,th:r*.78,a:-pitch,b:-side*tilt};
            });
        };
    }

    function model(cat, body) {
        const key = body || cat.body;
        if (cat.group==='经典' && key==='standard') return cat.id;
        const name = `${cat.id}_${key}`;
        if (CatRig.COATS[name]) return name;
        const shape=profiles[key], base=CatRig.ANIMALS.cat;
        const {width,head,legs,eyes,tail,thickness} = shape;
        const fluffy = key==='fluffy', round = key==='round';
        const d=base.dim, b=base.body;
        const widen = pair=>pair.map(n=>n*width);
        const coat=CatRig.COATS[cat.id] || {
            ...CatRig.COATS.orange, stripe:null, fur:cat.fur, rim:cat.rim,
            eye:cat.iris, lid:cat.id==='galaxy'?'#ffe6ba':'#533641',
            pupil:cat.id==='ghost'?'#305387':'#262233'
        };
        const rig = {
            head:base.head*head,
            dim:{skull:[26,round?22:20,21.5], eyeR:d.eyeR*eyes/head,
                thigh:d.thigh*legs,shin:d.shin*legs,upper:d.upper*legs,fore:d.fore*legs,
                tailLen:d.tailLen*tail,tailR0:d.tailR0*thickness,
                tailR1:fluffy?5.6:d.tailR1*thickness},
            body:{pelvis:widen(b.pelvis),mid:widen(b.mid),chest:widen(b.chest),
                neck:widen(b.neck),front:widen(b.front),back:b.back.map(widen),paw:b.paw*Math.sqrt(width)},
            coats:{[name]:{...coat,animal:name,label:cat.name}},
            pose:p=>{fitPose(p,shape);return p;}
        };
        if (cat.id==='tiger' || round || cat.group!=='经典') {
            rig.ears=ears(cat.id==='tiger'?'tiger':key);
        }
        if (fluffy) {
            // Tufts along the cheeks, with a separate ruff following the chest.
            rig.skull=()=>[-1,1].map(s=>[
                {x:s*21,y:-5,z:2,r:[8,7,12]}, {x:s*19,y:-10,z:1,r:[7,6,10]}
            ]);
            rig.lumps=(cat,pose,r)=>[[-1,0,1].map(s=>({
                p:r.add(cat.neck,r.dir(cat,r.V(s*9,-6,2)),1),r:10
            }))];
        }
        if (cat.id==='calico') {
            rig.paint=CatRig.ANIMALS.calico.paint;
            rig.face=CatRig.ANIMALS.calico.face;
        } else if (cat.group!=='经典') {
            rig.paint=(ctx,bones,p,r)=>CatMarkings.paint(ctx,bones,p,r,cat,shape);
            rig.face=(ctx,bones,p,r)=>CatMarkings.face(ctx,bones,p,r,cat);
        }
        CatRig.addAnimal(name,rig);
        return name;
    }

    // Use an isolated layer so translucent fur doesn't show through the eyes.
    let ghostLayer;
    function draw(ctx,cat,body,action,frame,angle,x,y,scale,withYarn=true) {
        if ((body || cat.body)==='kitten') scale*=.84;
        const yaw=angle*Math.PI/180;
        const pose=motion(action,frame,yaw);
        const coat=model(cat,body);
        pose.fx.cycle=frame/(action.loop?action.frames:action.frames-1);
        const ghost=cat.id==='ghost';
        if (ghost) {
            ghostLayer ??= document.createElement('canvas');
            if (ghostLayer.width!==ctx.canvas.width || ghostLayer.height!==ctx.canvas.height) {
                ghostLayer.width=ctx.canvas.width;
                ghostLayer.height=ctx.canvas.height;
            }
            const g=ghostLayer.getContext('2d');
            g.clearRect(0,0,ghostLayer.width,ghostLayer.height);
            const float=8+3*Math.sin(pose.fx.cycle*Math.PI*2);
            CatRig.draw(g,pose,{coat,x,y:y-float*scale,scale,shadow:false});
            ctx.save();
            ctx.globalAlpha=.81;
            ctx.shadowColor='#64d9ff';
            ctx.shadowBlur=scale*7;
            ctx.drawImage(ghostLayer,0,0);
            ctx.restore();
        } else {
            CatRig.draw(ctx,pose,{coat,x,y,scale});
        }
        if (withYarn && action.id==='stretch') {
            const yarn=createYarn(), ball=yarn.b;
            yarn.bounds(-500,1000,-500,500,1,true);
            ball.x=ball.z=0;
            yarn.carry(ball.r*pose.fx.cycle*Math.PI*2,0,1/60);
            ball.x=0;
            ball.tail.forEach((p,i)=>{p.x=i*3.4;p.z=6*Math.sin(i*.62+pose.fx.cycle*6.28);});
            ctx.save();
            ctx.translate(x+scale*48*Math.sin(yaw),y+scale*19*Math.cos(yaw));
            ctx.scale(scale,scale);
            yarn.draw(ctx);
            ctx.restore();
        }
    }
    function view(width,height,action,zoom) {
        // Account for a long-haired tail at full stride, the yarn trail and
        // the speech bubble, which extends further up than the ear tips.
        const wide=['run','stretch','spinFall','meow'].includes(action.id);
        const extraHeight=action.id==='meow' ? 224 :
            ['sleep','purr360','spinFall','loading'].includes(action.id) ? 198 : 160;
        return {x:width/2, y:height*.755,
            scale:Math.min(width/(wide?224:184),height/extraHeight)*zoom/100};
    }
    globalThis.CatGallery={cats,profiles,actions,draw,view};
})();
