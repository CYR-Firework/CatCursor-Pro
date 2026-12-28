// The rig clips this paint layer to the silhouette and draws its own eyes,
// mouth, strokes and effects afterwards. Work in bone coordinates, so a
// marking rotates with its surface and disappears behind nearer body parts.
(() => {
    'use strict';
    const rgb = hex => parseInt(hex.slice(1),16);
    const clamp = x => Math.max(0,Math.min(1,x));
    function blend(a,b,t) {
        t=clamp(t);
        const channel = shift => Math.round(((a>>shift)&255)*(1-t)+((b>>shift)&255)*t);
        return (channel(16)<<16)|(channel(8)<<8)|channel(0);
    }
    function flower(x,y,size) {
        const r=x*x+y*y;
        if (r>size*size) return 0;
        if (r<.05*size*size) return 0xffc553;
        const petal=.73+.27*Math.sin(5*Math.atan2(y,x));
        return r<petal*petal*size*size ? 0xfff7f6 : 0;
    }
    function star(x,y,size) {
        return Math.sqrt(Math.abs(x))+Math.sqrt(Math.abs(y))<Math.sqrt(size);
    }
    function palette(cat,phase) {
        const fur=rgb(cat.fur), mark=rgb(cat.mark), accent=rgb(cat.accent);
        const tabby=cat.id==='tabby', tiger=cat.id==='tiger';
        const sky=cat.id==='galaxy', pink=cat.id==='sakura';
        const twinkle=.5+.5*Math.sin(phase*2*Math.PI);
        const ramp=Array.from({length:64},(_,i)=>blend(fur,mark,i/63));
        const shade=t=>ramp[Math.round(clamp(t)*63)];
        const cosmic=(x,y)=>shade(.47+.32*Math.sin(.13*x+.16*y)+.18*Math.cos(y*.28-x*.11));
        function head(x,y,z) {
            const a=Math.abs(x), front=z>0;
            switch(cat.id) {
                case 'cow':
                    if (!front) return mark;
                    if (x<-3 && (x+13)**2+(y-7)**2<160) return mark;
                    if (x>3 && y>15-.5*x) return mark;
                    if ((x-16)**2+(y+5)**2<10) return mark;
                    return fur;
                case 'ragdoll':
                    if (front && (a<Math.max(0,8-y*.74) || y<-6)) return fur;
                    return shade(.55+.025*y+.014*a);
                case 'siamese':
                    return shade((z-7)/13+.28-y*.018);
                case 'blue':
                    return shade(.1+.16*y/20+.17*a/26);
                case 'golden':
                    return y<-3 && front ? blend(fur,accent,(-y-3)/8) : shade((y-2)*.045);
                case 'tabby': case 'tiger':
                    if (front && y<-3 && a<18) return accent;
                    if (front && y>7 && y<18) {
                        if (tiger && ((a<1.05 && y<16) ||
                            (a<6 && Math.abs(y-8)<.85) || (a<4 && Math.abs(y-12)<.9) ||
                            (a<5.5 && Math.abs(y-16)<.9))) return mark;
                        if (tabby && a<7.5 && Math.abs(y-14+Math.abs(a-3.7)*1.6)<1.7) return mark;
                    }
                    if (a>16 && Math.abs(y+.24*(a-17))<9 &&
                        Math.cos(y*.92+.32*a)>.77-.04*(a-16)) return mark;
                    if (!front && Math.cos(x*.55)>.5 && y>3+.4*z) return mark;
                    return fur;
                case 'galaxy':
                    if (front && x*x+(y-12)**2<26 && (x-2.5)**2+(y-13.3)**2>19) return accent;
                    if (star(a-15,y-10,2+twinkle) || star(x-17,y+6,2) ||
                        star(x+19,y+3,3-twinkle) || (!front && star(x-3,y+5,3))) return 0xfff9d7;
                    return cosmic(x,y);
                case 'sakura':
                    return flower(x-15,y-10,5.8) || flower(x+19,y-6,3.8) ||
                        shade(.54+.037*y+.016*a-.021*z);
                case 'ghost':
                    return shade(.25-.022*y);
                default: return fur;
            }
        }
        function torso(x,y,z) {
            if (tabby || tiger) {
                if (y<-.46 || (z>.87 && y<.2)) return accent;
                const wave=z*22+Math.sin(x*.25)+1.8*y;
                return Math.cos(wave)>.69-.42*y && y>-.3 ? mark : fur;
            }
            switch(cat.id) {
                case 'cow':
                    return ((x+6)**2+(23*z-3)**2<175 || (x-7)**2+(23*z-20)**2<104) && y>-.36 ? mark : fur;
                case 'ragdoll': return shade(.22+.34*y-.35*z);
                case 'blue': return shade(.16+.19*y);
                case 'golden': return y<0 ? blend(fur,accent,-y*1.5) : shade(.67*y);
                case 'siamese': return shade(.28*y-.18*z+.08);
                case 'galaxy':
                    if (star(z*27-5,y*14-3,3.5+twinkle) || star(z*27-16,y*14+4,3-twinkle) ||
                        (y>.55 && star(z*27-14,x-2,4))) return accent;
                    if (Math.sin(x*1.3+z*9)*Math.sin(z*32-y*5)>.958) return 0xffffff;
                    return cosmic(28*z,x+y*11);
                case 'sakura':
                    return flower(z*27-7,y*14-4,6.2) || flower(z*27-18,y*14+3,4.2) ||
                        (y>.5 && flower(z*27-12,x,5)) || shade(.58+.39*y-.26*z);
                case 'ghost': return shade(.46-.43*y);
                default: return fur;
            }
        }
        function leg(t) {
            if (cat.id==='siamese') return shade(1.5-2*t);
            if (cat.id==='cow') return t>.52 ? mark : fur;
            if (tabby || tiger) return t<.24 ? accent : Math.abs(t-.58)<.075 ? mark : fur;
            if (sky) return shade(.86-.61*t);
            if (pink || cat.id==='ghost') return shade(.6-t);
            if (cat.id==='golden') return blend(fur,accent,1-t);
            return fur;
        }
        function tail(t) {
            if (tabby || tiger) return t>.89 || Math.cos(t*26)>.33 ? mark : fur;
            if (cat.id==='ragdoll') return shade(.4+.7*t);
            if (cat.id==='cow' || cat.id==='siamese') return mark;
            if (sky) return t>.92 ? accent : cosmic(35*t,8*t);
            if (cat.id==='white') return fur;
            return shade(.12+.84*t);
        }
        const ear=tabby || tiger || cat.id==='cow' ? mark : cat.id==='white' ? fur : shade(.85);
        return {head,torso,leg,tail,ear,fur,inner:sky?0xcdb0ff:tiger?accent:0xffadae};
    }

    // Reuse one bounded texture for all pets. The line art remains vector at
    // every zoom; only the fur texture is sampled at a capped resolution.
    let surface;
    function paint(ctx,cat,pose,r,style,shape) {
        const colors=palette(style,pose.fx.cycle);
        const {project,depthAt,sub,dot,dir,V}=r;
        const {head,headAxes:axes,pelvis,chest,tail}=cat;
        const side=dir(cat,V(1,0,0)), back=r.back(cat), spine=sub(chest,pelvis);
        const spine2=Math.max(1,dot(spine,spine));
        const legs=[cat.legFL,cat.legFR,cat.legBL,cat.legBR];
        const ears=[cat.earL,cat.earR].map(e=>[project(e.base),project(e.tip)]);
        const path=tail.map(project);
        const dims=[axes.x,axes.y,axes.z].map(v=>dot(v,v));
        const point=V(0,0,0);
        const parts = [r.SKULL,r.BODY,r.TAIL,1,2,3,4,r.EARL,r.EARR];
        function colorAt(x,y) {
            const depth=depthAt(x,y,0);
            let part=-1;
            if (depth>-1e8) {
                for(const id of parts) {
                    if(depthAt(x,y,~(1<<id))===depth){part=id;break;}
                }
            }
            point.x=x;
            point.y=depth*r.SE-y*r.CE;
            point.z=depth*r.CE+y*r.SE;
            if (part===r.SKULL) {
                const local=sub(point,head);
                return colors.head(dot(local,axes.x)/dims[0],dot(local,axes.y)/dims[1],dot(local,axes.z)/dims[2]);
            }
            if (part===r.BODY) {
                const local=sub(point,pelvis);
                return colors.torso(dot(local,side)/shape.width,dot(local,back)/(15*shape.width),dot(local,spine)/spine2);
            }
            if (part>=1 && part<=4) {
                const {paw,hip}=legs[part-1], axis=sub(hip,paw);
                return colors.leg(clamp(dot(sub(point,paw),axis)/Math.max(1,dot(axis,axis))));
            }
            // Smooth silhouette bridges can have no depth sample between
            // adjacent ellipsoids. Continue the ear and tail pattern there.
            if (part!==r.TAIL) {
                for (let i=0;i<ears.length;i++) {
                    if (part!==-1 && part!==r.EARL+i) continue;
                    const [a,b]=ears[i], dx=b.x-a.x,dy=b.y-a.y;
                    const len=Math.hypot(dx,dy)||1;
                    const u=((x-a.x)*dx+(y-a.y)*dy)/(len*len);
                    const v=Math.abs((x-a.x)*dy-(y-a.y)*dx)/len;
                    if (part===-1 && (u<-.13 || u>1.36 || v>11*shape.head)) continue;
                    const inside=style.id==='tiger' ? ((u-.6)*10)**2+(v/shape.head)**2<15 :
                        u>.21 && v<5*(.88-u)*shape.head;
                    if (axes.z.z>.22 && inside) return colors.inner;
                    return colors.ear;
                }
            }
            let best=part===r.TAIL?Infinity:(6*shape.thickness)**2, nearest=-1;
            for (let i=0;i<path.length;i++) {
                const dist=(path[i].x-x)**2+(path[i].y-y)**2+(part<0?0:(path[i].depth-depth)**2);
                if (dist<best) {best=dist; nearest=i;}
            }
            if (nearest<0) return colors.fur;
            const a=path[Math.max(0,nearest-1)], b=path[Math.min(path.length-1,nearest+1)];
            const dx=b.x-a.x,dy=b.y-a.y;
            const along=((x-path[nearest].x)*dx+(y-path[nearest].y)*dy)/(dx*dx+dy*dy||1);
            const weight=nearest===0 || nearest===path.length-1?1:2;
            return colors.tail(clamp((nearest+Math.max(-.5,Math.min(.5,along*weight)))/(path.length-1)));
        }

        const density=Math.min(2.4,Math.max(1,ctx.getTransform().a));
        const joints=[head,pelvis,chest,cat.neck,cat.earL.tip,cat.earR.tip,
            ...legs.flatMap(l=>[l.paw,l.knee,l.foot]),...tail].map(project);
        const bounds=joints.map((p,i)=>[p.x*density,p.y*density,
            density*(i===0?32*shape.head:i<4?28:i<6?16:i<18?14:10)]);
        const left=Math.floor(Math.min(...bounds.map(([x,,d])=>x-d)));
        const top=Math.floor(Math.min(...bounds.map(([,y,d])=>y-d)));
        const width=Math.ceil(Math.max(...bounds.map(([x,,d])=>x+d)))-left;
        const height=Math.ceil(Math.max(...bounds.map(([,y,d])=>y+d)))-top;
        if (!surface) {
            const canvas=document.createElement('canvas');
            canvas.width=canvas.height=512;
            const g=canvas.getContext('2d');
            surface={g,image:g.createImageData(512,512)};
        }
        const {g,image}=surface;
        if (width>image.width || height>image.height) throw Error('Fur texture bounds exceeded');
        const pixels=image.data;
        for (let row=0;row<height;row++) {
            const y=top+row+.5;
            let start=width, end=0;
            for(const [cx,cy,d] of bounds) {
                if (Math.abs(cy-y)>d) continue;
                start=Math.min(start,Math.floor(cx-d)-left);
                end=Math.max(end,Math.ceil(cx+d)-left);
            }
            const pos=row*image.width*4;
            pixels.fill(0,pos,pos+width*4);
            for (let col=start;col<end;col++) {
                const c=colorAt((col+left+.5)/density,y/density), i=pos+col*4;
                pixels[i]=c>>16;
                pixels[i+1]=(c>>8)&255;
                pixels[i+2]=c&255;
                pixels[i+3]=255;
            }
        }
        g.putImageData(image,0,0,0,0,width,height);
        ctx.drawImage(g.canvas,0,0,width,height,left/density,top/density,width/density,height/density);
    }

    function face(ctx,cat,p,r,style) {
        ctx.lineCap='round';
        const {eyes}=p;
        for(const side of [-1,1]) {
            const eye=r.decal(cat,side*r.DIM.eyeAz+eyes.lookX*.09,r.DIM.eyeEl+eyes.lookY*.09);
            if(eyes.open>.6 && !eyes.happy && !eyes.dizzy) {
                if (style.id==='white' && side===1) {
                    const outline=Array.from({length:32},(_,i)=>{
                        const a=i*Math.PI/16;
                        return eye(Math.cos(a)*r.DIM.eyeR,Math.sin(a)*r.DIM.eyeR*eyes.open);
                    });
                    ctx.strokeStyle=style.accent;
                    r.strokeDecal(ctx,outline,true,r.DIM.eyeW*1.4,.5);
                }
                const glint=eye(-1.3,1.6);
                if(glint.ok) {
                    ctx.fillStyle='#fffdf4';
                    ctx.beginPath();
                    ctx.arc(glint.u,glint.v,1.15*glint.f,0,2*Math.PI);
                    ctx.fill();
                }
            }
            if (style.id==='sakura' || style.id==='white' || style.id==='ghost') {
                const cheek=r.decal(cat,side*.67,-.2);
                ctx.strokeStyle=style.id==='ghost'?'#86cefc':'#ff98ae';
                r.strokeDecal(ctx,[-2,0,2].map(x=>cheek(x,0)),false,2.2,.5);
            }
        }
        const nose=r.decal(cat,0,-.16);
        const center=nose(0,0);
        if (!center.ok) return;
        ctx.fillStyle=['siamese','tiger','tabby'].includes(style.id)?'#512e36':'#eb8992';
        ctx.beginPath();
        ctx.ellipse(center.u,center.v,1.9*center.f,1.3,0,0,2*Math.PI);
        ctx.fill();
        if (p.mouth.open<.03) {
            ctx.strokeStyle=style.id==='galaxy'?'#fff0d4':'#9c6060';
            for(const side of [-1,1]) r.strokeDecal(ctx,[nose(0,-1),nose(side,-2.6),
                nose(side*2.2,-3),nose(side*3.4,-2.3)],false,.92,.4);
        }
    }
    globalThis.CatMarkings={paint,face};
})();
