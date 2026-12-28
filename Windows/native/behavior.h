#pragma once
#include <random>

constexpr double pi=3.141592653589793, tau=2*pi;

struct Animation {
    Clip clip;
    double progress,hz;
};

// Only the sprite moves. All input positions and the roaming origin are
// physical screen coordinates, including on monitors with negative offsets.
struct Behavior {
    enum class Mode { Follow, Wake, Travel, Rest, Return };
    Mode mode=Mode::Follow;
    double x=0,y=0,angle=-pi/4,phase=0;
    double lastInput=0,restAt=0,nextTrip=0,started=0;
    double fromX=0,fromY=0,toX=0,toY=0,travelTime=0,returnSpeed=0;
    POINT wakeOrigin{};
    bool sleeping=false,depart=false,away=false,running=false,settled=false;
    bool planned=false,scratch=false,yawn=false,slowMove=false;
    double nextTwitch=0,twitchAt=-10;
    Clip gesture{};
    double gestureAt=0,gestureTime=0;
    struct Cooldown {int clip=-1;double until=0;};
    std::array<Cooldown,8> cooldown{};
    std::minstd_rand rng{GetTickCount()|1u};

    double random(){return double(rng())/rng.max();}
    static double bound(double value,double lo,double hi){
        return lo<=hi?std::clamp(value,lo,hi):(lo+hi)/2;
    }
    void turn(double heading,double dt){
        const double diff=std::remainder(heading-angle,tau);
        angle=std::remainder(angle+std::clamp(diff,-14*dt,14*dt),tau);
    }
    Animation stride(double dt,bool fast,double pace,double hz){
        phase=std::fmod(phase+dt*(fast?2.27:1.39)*pace,1.);
        return {fast?cat_run:cat_walk,phase,hz};
    }
    void rest(double t){
        restAt=t;
        sleeping=planned=scratch=yawn=false;
        gestureTime=0;twitchAt=-10;
    }
    void reset(POINT p,double t,double s,const Selection& cfg){
        mode=Mode::Follow;
        angle=-pi/4;phase=returnSpeed=0;
        x=p.x+26*s;y=p.y-11*s;
        lastInput=t;nextTrip=t+cfg.delay;
        away=depart=settled=slowMove=false;
        rest(t);
    }
    bool ready(Clip c,double t) const {
        for(const auto& item:cooldown)if(item.clip==c.first)return t>=item.until;
        return true;
    }
    void defer(Clip c,double until){
        for(auto& item:cooldown)if(item.clip==c.first || item.clip<0){
            item={c.first,until};
            return;
        }
    }
    void perform(Clip c,double duration,double t){
        gesture=c;gestureAt=t;gestureTime=duration;
        defer(c,t+duration+16);
        restAt=t+duration;
    }
    void chooseGesture(double t,const Personality& nature){
        const Clip options[]={cat_look,cat_tilt,cat_chase,cat_pounce,cat_belly};
        const double times[]={lookDuration,tiltDuration,chaseDuration,pounceDuration,bellyDuration};
        const int first=int(rng()%std::size(options));
        const bool favorite=random()<.65 && ready(nature.favorite,t);
        for(int k=0;k<5;k++){
            const int i=(first+k)%5;
            if(favorite && options[i].first!=nature.favorite.first)continue;
            if(ready(options[i],t)){perform(options[i],times[i],t);return;}
        }
    }
    void walk(POINT p,RECT work,double s,double t,const Selection& cfg){
        const auto& nature=cfg.traits();
        // At high DPI the usual sprite margins can be wider than the
        // selected radius, especially in a corner. Reserve room to move.
        const double margin=cfg.radius>0?cfg.radius*.48:116*s;
        const double left=work.left+std::min(margin,100*s),right=work.right-std::min(margin,100*s);
        const double top=work.top+std::min(margin,116*s),bottom=work.bottom-std::min(margin,36*s);
        const auto clampX=[&](double v){return bound(v,left,right);};
        const auto clampY=[&](double v){return bound(v,top,bottom);};
        // Multiple candidates avoid choosing a destination behind the
        // nearest screen edge. Limit distance *after* clipping to the work area.
        double best=-1;
        for(int i=0;i<8;++i){
            double tx,ty;
            if(cfg.radius>0){
                const double a=tau*random(),r=cfg.radius*nature.reach*(.45+.55*random());
                tx=clampX(p.x+r*std::cos(a));ty=clampY(p.y+r*std::sin(a));
                const double dist=std::hypot(tx-p.x,ty-p.y);
                if(dist>cfg.radius+.01)continue;
            }else{
                tx=clampX(left+(right-left)*random());
                ty=clampY(top+(bottom-top)*random());
                if(cfg.radius==-1){
                    // Once on an edge, keep the next leg on that edge.
                    if(away && (x==left||x==right))tx=x;
                    else if(away && (y==top||y==bottom))ty=y;
                    else if(random()<.5)tx=clampX(random()<.5?left:right);
                    else ty=clampY(random()<.5?top:bottom);
                }
            }
            const double distance=std::hypot(tx-x,ty-y);
            if(distance>best){best=distance;toX=tx;toY=ty;}
            if(best>65*s)break;
        }
        if(best<8*s){
            mode=away?Mode::Rest:Mode::Follow;
            nextTrip=t+4;rest(t);return;
        }
        mode=Mode::Travel;away=true;started=t;
        fromX=x;fromY=y;
        running=random()<nature.sprint || best>650*s;
        travelTime=std::clamp(best/((running?280:120)*s*nature.pace),.8,8.);
        sleeping=false;
    }
    Animation idle(double t,const Selection& cfg,bool extras,bool deep){
        if(t<gestureAt+gestureTime)
            return {gesture,(t-gestureAt)/gestureTime,gesture.count/gestureTime};
        const auto& nature=cfg.traits();
        const double quiet=t-restAt;
        if(!planned && quiet>=.45){
            planned=true;
            if(extras && !deep){
                if(away)chooseGesture(t,nature);
                else if(slowMove && ready(cat_tilt,t) && random()<.35)
                    perform(cat_tilt,tiltDuration,t);
                scratch=ready(cat_scratch,t) && random()<nature.scratch;
                yawn=ready(cat_yawn,t) && random()<nature.yawn;
                if(t<gestureAt+gestureTime)return {gesture,0,gesture.count/gestureTime};
            }
        }
        if(quiet<1.1)return {cat_idle,settled?0:quiet/4,15};
        if(quiet<1.9)return {cat_sit,(quiet-1.1)/.8,24};
        double elapsed=quiet-1.9;
        if(scratch){
            if(elapsed<scratchDuration){
                defer(cat_scratch,t+16);
                return {cat_scratch,elapsed/scratchDuration,18};
            }
            elapsed-=scratchDuration;
        }else{
            if(elapsed<2)return {cat_groom,elapsed/2,18};
            elapsed-=2;
        }
        if(yawn){
            if(elapsed<yawnDuration){
                defer(cat_yawn,t+20);
                return {cat_yawn,elapsed/yawnDuration,15};
            }
            elapsed-=yawnDuration;
        }
        if(elapsed<2.1)return {cat_lieDown,elapsed/2.1,20};
        if(!sleeping){sleeping=true;nextTwitch=t+6+random()*9;}
        if(extras && !deep){
            if(t>=nextTwitch){twitchAt=t;nextTwitch=t+15+random()*15;}
            if(t-twitchAt<twitchDuration)return {cat_twitch,(t-twitchAt)/twitchDuration,18};
        }
        return {cat_sleep,std::fmod((elapsed-2.1)/3.6,1.),deep?5.:10.};
    }
    Animation update(POINT p,POINT last,RECT area,RECT work,double t,double dt,
                     double dpi,const Selection& cfg,bool extras,bool busy,bool drag){
        const double s=dpi*cfg.size/100.;
        const auto& nature=cfg.traits();
        const bool moved=p.x!=last.x || p.y!=last.y;
        const bool deep=cfg.energySaver && t-lastInput>=90;
        extras=extras && cfg.randomActions;
        if(moved || busy || (!cfg.explore && (away || depart))){
            const bool nudge=std::hypot(p.x-last.x,p.y-last.y)<=12*dpi;
            if(away){
                if(mode!=Mode::Return)returnSpeed=0;
                mode=Mode::Return;
            }else if(!busy && sleeping && nudge){
                mode=Mode::Wake;started=t;wakeOrigin=last;
            }else if(mode!=Mode::Wake || busy ||
                std::hypot(p.x-wakeOrigin.x,p.y-wakeOrigin.y)>12*dpi){
                mode=Mode::Follow;
            }
            depart=settled=false;
            slowMove=moved && nudge && !busy;
            lastInput=t;nextTrip=t+cfg.delay;
            rest(t);
        }
        if(cfg.explore && !deep && t>=nextTrip &&
           (mode==Mode::Follow || mode==Mode::Rest) &&
           (sleeping || (t>=restAt && t-restAt<1.1))){
            if(random()>nature.outing){
                nextTrip=t+2+random()*nature.rest;
            }else if(sleeping){
                depart=true;mode=Mode::Wake;started=t;wakeOrigin=p;
                sleeping=false;
            }else walk(p,work,s,t,cfg);
        }
        if(mode==Mode::Wake){
            if(t-started<stretchTime)return {cat_wakeStretch,(t-started)/stretchTime,cat_wakeStretch.count/stretchTime};
            mode=Mode::Follow;settled=true;slowMove=false;rest(t);
            if(depart && !deep)walk(p,work,s,t,cfg);
            else if(away)mode=Mode::Rest;
            depart=false;
        }
        if(mode==Mode::Travel){
            const double u=std::min(1.,(t-started)/travelTime);
            const double eased=u*u*(3-2*u);
            x=fromX+(toX-fromX)*eased;y=fromY+(toY-fromY)*eased;
            turn(std::atan2(toX-fromX,(toY-fromY)/.55),dt);
            if(u<1)return stride(dt,running,nature.pace,running?30:24);
            x=toX;y=toY;mode=Mode::Rest;rest(t);
            nextTrip=t+nature.rest*(.65+.7*random());
        }
        if(mode==Mode::Rest){
            turn(-pi/4,dt);
            return idle(t,cfg,extras,deep);
        }
        const double ax=p.x-x,ay=p.y-y;
        double heading=std::hypot(ax,ay)>6*s?std::atan2(ax,ay/.55):angle;
        if(t-lastInput>.35 && !drag && mode!=Mode::Return)heading=-pi/4;
        turn(heading,dt);
        const double gap=(drag?48:std::string_view(nature.key)=="clingy"?30:36)*s;
        const double tx=bound(p.x-gap*std::sin(angle),area.left+32*s,area.right-32*s);
        const double ty=bound(p.y-gap*.42*std::cos(angle),area.top+80*s,area.bottom-12*s);
        const double distance=std::hypot(tx-x,ty-y);
        if(mode==Mode::Return){
            // The goal follows live input, but the pet accelerates from its
            // current position. Never snap from a distant exploration target.
            const double step=std::min(dt,1./30);
            const double limit=(distance>400?2400:distance>100?950:400)*dpi*nature.pace;
            returnSpeed=std::min({limit,returnSpeed+step*5600*dpi,distance*13});
            if(distance>2*s){
                const double ratio=std::min(1.,step*returnSpeed/distance);
                x+=(tx-x)*ratio;y+=(ty-y)*ratio;
                return stride(step,distance>100,nature.pace,60);
            }
            mode=Mode::Follow;away=slowMove=false;rest(t);
            lastInput=t;nextTrip=t+cfg.delay;
        }
        const double follow=1-std::exp(-dt*(drag?28:15*nature.pace));
        x+=(tx-x)*follow;y+=(ty-y)*follow;
        if(distance<.3*s){x=tx;y=ty;}
        if(distance>2.5*s)return stride(dt,distance>20*s,nature.pace,60);
        if(busy)return {cat_idle,0,60};
        return idle(t,cfg,extras,deep);
    }
};
