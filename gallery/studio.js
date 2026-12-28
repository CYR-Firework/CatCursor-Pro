(() => {
    'use strict';
    const {cats,profiles,actions,draw,view}=CatGallery;
    const $=id=>document.getElementById(id);
    const viewer=$('viewer'), ctx=viewer.getContext('2d');
    const thumbColors=['#e4e9ec','#fce8cf','#f7e9d8','#e4eddf','#efe4d7','#e0ebf5',
        '#ebe6ed','#faebc9','#f5e3cf','#e0eff1','#dedff6','#fae0e7','#d8ebf2','#fbe1c8'];
    const state={cat:cats.find(c=>c.id==='galaxy'),body:'',action:actions[0],frame:0,
        angle:-30,zoom:100,playing:!matchMedia('(prefers-reduced-motion: reduce)').matches};
    let timer, paintRequest, startTime, baseFrame;
    function paint() {
        paintRequest=0;
        const {width:w,height:h}=viewer;
        const {cat,body,action,frame,angle,zoom}=state;
        const {x,y,scale}=view(w,h,action,zoom);
        ctx.clearRect(0,0,w,h);
        draw(ctx,cat,body,action,frame,angle,x,y,scale);
        $('seek').value=frame+1;
        $('counter').textContent=`${frame+1} / ${action.frames}`;
    }
    function requestPaint() {
        if(!paintRequest) paintRequest=requestAnimationFrame(paint);
    }
    new ResizeObserver(()=>{
        const density=Math.min(devicePixelRatio,1.75);
        viewer.width=Math.round(viewer.clientWidth*density);
        viewer.height=Math.round(viewer.clientHeight*density);
        requestPaint();
    }).observe(viewer);

    // Keep just the current drawing, not a full canvas per animation frame.
    // Use elapsed time so a slow frame never creates a queue of pending draws.
    function play() {
        clearTimeout(timer);
        const active=state.playing && !document.hidden;
        $('toggle').querySelector('use').setAttribute('href',state.playing?'#pause':'#play');
        $('toggle').title=state.playing?'暂停':'播放';
        $('toggle').setAttribute('aria-label',$('toggle').title);
        requestPaint();
        if(!active)return;
        startTime=performance.now();
        baseFrame=state.frame;
        const {loop,seconds,frames}=state.action;
        const ms=1000*seconds/frames/Number($('speed').value);
        const total=frames+(loop?0:Math.round(.48*frames/seconds));
        function advance() {
            const passed=(performance.now()-startTime)/ms;
            const next=Math.min(frames-1,(baseFrame+Math.floor(passed))%total);
            if(next!==state.frame) {
                state.frame=next;
                requestPaint();
            }
            timer=setTimeout(advance,Math.max(12,ms*(1-passed%1)));
        }
        timer=setTimeout(advance,ms);
    }
    function seek(frame) {
        state.playing=false;
        state.frame=(state.action.frames+frame)%state.action.frames;
        play();
    }
    $('seek').oninput=e=>seek(Number(e.target.value)-1);
    $('prevFrame').onclick=()=>seek(state.frame-1);
    $('nextFrame').onclick=()=>seek(state.frame+1);
    $('toggle').onclick=()=>{state.playing=!state.playing;play();};
    $('speed').onchange=play;
    document.addEventListener('visibilitychange',play);

    function option(parent,label,choose,before=null) {
        const button=document.createElement('button');
        button.textContent=label;
        button.setAttribute('aria-pressed','false');
        button.onclick=choose;
        parent.insertBefore(button,before);
        return button;
    }
    function mark(parent,selected) {
        for(const button of parent.querySelectorAll('button')) {
            button.setAttribute('aria-pressed',button===selected);
        }
    }
    function selectCat(cat) {
        state.cat=cat;
        $('name').textContent=cat.name;
        $('about').textContent=cat.description;
        $('bodyHint').textContent=`推荐 · ${profiles[cat.body].label}型`;
        mark($('cats'),tiles.get(cat));
        requestPaint();
    }
    const tiles=new Map();
    for(const [i,cat] of cats.entries()) {
        const button=option($('cats'),'',()=>{
            selectCat(cat);
            if(matchMedia('(max-width:900px)').matches) $('stage').scrollIntoView({block:'start'});
        });
        button.className='tile';
        button.style.setProperty('--tile',thumbColors[i]);
        button.setAttribute('aria-label',cat.name);
        button.innerHTML=`<small>${String(i+1).padStart(2,'0')}</small>
            <canvas width="260" height="224"></canvas><b>${cat.name}</b>
            <svg class="icon" aria-hidden="true"><use href="#check"/></svg>`;
        tiles.set(cat,button);
    }
    // Static model portraits, progressively drawn once to keep startup responsive.
    const portraits=Array.from(tiles);
    function portrait() {
        const [cat,button]=portraits.shift();
        const thumb=button.querySelector('canvas');
        draw(thumb.getContext('2d'),cat,'',actions[0],3,-30,130,183,1.79);
        if(portraits.length) requestAnimationFrame(portrait);
    }
    function filter(group,button) {
        mark($('filters'),button);
        const visible=cats.filter(c=>!group||c.group===group);
        for(const [cat,tile] of tiles)tile.hidden=!visible.includes(cat);
        $('count').textContent=visible.length;
        if(!visible.includes(state.cat)) selectCat(visible[0]);
    }
    for(const [group,label] of Object.entries({'':'全部','经典':'经典猫咪','品种':'品种猫咪','幻想':'幻想主题'})) {
        const button=option($('filters'),label,()=>filter(group,button));
        if(!group)filter(group,button);
    }
    for(const [id,{label}] of Object.entries({'':{label:'默认'},...profiles})) {
        const button=option($('bodies'),label,()=>{
            state.body=id;
            mark($('bodies'),button);
            requestPaint();
        });
        if(!id)mark($('bodies'),button);
    }
    const extra=$('extra'), more=extra.parentNode;
    function chooseAction(action,button) {
        state.action=action;
        state.frame=0;
        mark($('actions'),button);
        more.classList.toggle('selected',!button);
        more.querySelector('span').textContent=button?'更多':action.label;
        extra.value=button?'':action.id;
        $('seek').max=action.frames;
        $('actionHint').textContent=`${action.seconds} 秒 · ${action.frames} 帧`;
        play();
    }
    extra.add(new Option('更多动作',''));
    extra.options[0].disabled=true;
    for(const [index,action] of actions.entries()) {
        if(index<6) {
            const button=option($('actions'),action.label,()=>chooseAction(action,button),more);
        }else extra.add(new Option(action.label,action.id));
    }
    extra.onchange=()=>chooseAction(actions.find(a=>a.id===extra.value));
    function camera(angle,zoom) {
        state.angle=(Math.round(angle)%360+360)%360;
        state.zoom=Math.max(65,Math.min(180,zoom));
        $('angle').textContent=state.angle+'°';
        $('zoom').textContent=state.zoom+'%';
        $('minus').disabled=state.zoom===65;
        $('plus').disabled=state.zoom===180;
        requestPaint();
    }
    $('left').onclick=()=>camera(state.angle-15,state.zoom);
    $('right').onclick=()=>camera(state.angle+15,state.zoom);
    $('plus').onclick=()=>camera(state.angle,state.zoom+10);
    $('minus').onclick=()=>camera(state.angle,state.zoom-10);
    $('reset').onclick=viewer.ondblclick=()=>camera(-30,100);
    viewer.onwheel=e=>{
        if(e.ctrlKey)return;
        e.preventDefault();
        camera(state.angle,state.zoom-Math.sign(e.deltaY)*5);
    };
    let drag;
    viewer.onpointerdown=e=>{
        if(!e.isPrimary || e.button!==0)return;
        viewer.setPointerCapture(e.pointerId);
        drag={x:e.clientX,angle:state.angle,id:e.pointerId};
    };
    viewer.onpointermove=e=>{
        if(drag && e.pointerId===drag.id)camera(drag.angle+(e.clientX-drag.x)*360/viewer.clientWidth,state.zoom);
    };
    viewer.onlostpointercapture=()=>{drag=null;};
    for(const button of $('themes').querySelectorAll('button')) {
        button.onclick=()=>{
            $('stage').dataset.bg=button.dataset.bg;
            mark($('themes'),button);
        };
    }
    const help=document.querySelector('dialog');
    $('help').onclick=()=>help.showModal();
    const keys={' ':'toggle',arrowleft:'prevFrame',arrowright:'nextFrame',a:'left',d:'right',
        '-':'minus','+':'plus','=':'plus',r:'reset'};
    document.addEventListener('keydown',e=>{
        if (help.open || e.altKey || e.ctrlKey || e.metaKey || e.target.matches('input,select'))return;
        if(e.key===' ' && e.target.matches('button:focus-visible')) return;
        const id=keys[e.key.toLowerCase()];
        if(id){ e.preventDefault();$(id).click(); }
    });
    $('themes').firstElementChild.click();
    camera(-30,100);
    selectCat(state.cat);
    chooseAction(state.action,$('actions').firstElementChild);
    requestAnimationFrame(portrait);
})();
