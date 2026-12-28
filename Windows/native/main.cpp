#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <chrono>
#include <string>
#include <fstream>
#include <sstream>
#include "graphics.h"
#include "laser.h"
#include "behavior.h"

constexpr double interval=1./60;
double now(){
    using namespace std::chrono;
    static auto start=steady_clock::now();
    return duration<double>(steady_clock::now()-start).count();
}
struct Pet {
    Atlas atlas;
    Layer cat,yarn;
    HMONITOR screen=nullptr;
    RECT area{},work{};
    Behavior behavior;
    double dpi=1,actionTime=-10;
    double ballX=0,ballY=0,vx=0,vy=0,spin=0,released=-10;
    double lastTurn=-10;
    int direction=0,turns=0;
    Selection selection;
    bool drag=false,held=false,interacted=false;
    POINT last{};
    Clip action{};
    double duration=0;

    bool select(const Selection& next,bool initial=false){
        if(initial || next.pet!=selection.pet || next.shape()!=selection.shape()){
            if(!atlas.load(next))return false;
            // Frame numbers repeat across packs, so invalidate the cached window too.
            cat.last=-1;
            screen=nullptr;
            actionTime=-10;
            turns=0;
        }else if(next.size!=selection.size)atlas.clear();
        interacted=true;
        selection=next;
        return true;
    }
    void play(Clip clip,double seconds,double t){
        action=clip;duration=seconds;actionTime=t;interacted=true;
    }
    void drop(double t){
        if(!drag)return;
        drag=false; released=t; interacted=true;
    }
    static int frame(Clip c,double yaw,double progress){
        int d=(int(std::round(yaw*c.dirs/tau))%c.dirs+c.dirs)%c.dirs;
        return c.first+d*c.count+std::clamp(int(progress*c.count),0,c.count-1);
    }
    double render(POINT p,double t,double dt){
        auto monitor=MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
        bool changed=monitor!=screen;
        const bool crossing=screen && changed && behavior.away;
        if(changed){
            screen=monitor;
            MONITORINFO info{};info.cbSize=sizeof(info);
            check(GetMonitorInfo(screen,&info)!=FALSE);
            area=info.rcMonitor;work=info.rcWork;
            UINT a=96,b=96;GetDpiForMonitor(screen,MDT_EFFECTIVE_DPI,&a,&b);
            dpi=a/96.;
        }
        double s=dpi*selection.size/100.;
        if(changed){
            if(!crossing){behavior.reset(p,t,s,selection);last=p;}
            interacted=true;
            released=-10;vx=vy=0;
            atlas.clear();
        }
        double dx=p.x-last.x,dy=p.y-last.y;
        if(dx||dy){
            if(!drag && std::abs(dx)>6*dpi){
                int sign=dx>0?1:-1;
                if(sign!=direction){
                    turns=t-lastTurn<.19?turns+1:1;
                    direction=sign;lastTurn=t;
                    if(turns>=6 && t-actionTime>2){
                        play(cat_spinFall,2.2,t);turns=0;
                    }
                }
            }
        }
        const bool acting=t-actionTime<duration;
        auto animation=behavior.update(p,last,area,work,t,dt,dpi,selection,atlas.hasAmbient(),
            held||drag||acting||interacted,drag);
        last=p;interacted=false;
        if(behavior.mode!=Behavior::Mode::Return){
            if(drag)animation={cat_stretch,std::fmod(t/2.8,1.),60};
            else if(acting)animation={action,(t-actionTime)/duration,60};
        }
        double hz=animation.hz;
        int id=frame(animation.clip,behavior.angle,animation.progress);
        const RECT* bounds=behavior.mode==Behavior::Mode::Return?nullptr:(behavior.away?&work:&area);
        cat.show(atlas,id,s/spriteScale,behavior.x,behavior.y,255,bounds);
        if(drag || t-released<.9){
            if(drag){
                vx=std::clamp(.65*vx+.35*dx/dt,-1100*s,1100*s);
                vy=std::clamp(.65*vy+.35*dy/dt,-1100*s,1100*s);
                ballX=p.x;ballY=p.y+16*s;
            }else{
                vx*=std::exp(-5*dt);vy*=std::exp(-5*dt);
                ballX+=vx*dt;ballY+=vy*dt;
            }
            spin=std::fmod(spin+std::hypot(vx,vy)*dt/(tau*17*s),1.);
            int alpha=drag?255:int(255*std::min(1.,(.9-t+released)*2));
            yarn.show(atlas,frame(ball,0,spin),s/spriteScale,ballX,ballY,alpha);
            hz=60;
        }else yarn.hide();
        return 1/hz;
    }
};

struct App {
    Pet pet;
    Laser laser;
    NOTIFYICONDATA tray{};
    HWND control=nullptr;
    HANDLE timer=nullptr;
    UINT taskbar=RegisterWindowMessage(L"TaskbarCreated");
    bool paused=false,dirty=true,quit=false,benchmark=false,petDemo=false,roamDemo=false,failed=false;
    POINT down{};
    double fps=0;
    std::wstring prefs;
    void loadSettings(){
        Selection next;
        if(!benchmark){
            std::ifstream file(prefs.c_str());
            next.read(file);
        }else if(petDemo){
            std::istringstream demo("calico 78 auto");
            next.read(demo);
            next.randomActions=next.explore=false;
        }else if(roamDemo){
            std::istringstream demo("galaxy 78 auto active 350 10 1 1 1");
            next.read(demo);
            pet.behavior.rng.seed(13);
        }
        if(!pet.select(next,true)){
            if(!benchmark)MessageBox(control,L"所选猫咪的资源包缺失或版本不匹配。请将完整的 pets 文件夹放在程序旁。",L"猫猫光标",MB_ICONWARNING);
            check(!benchmark && pet.select(Selection{},true));
        }
    }
    void pause(){
        paused=!paused;pet.held=pet.drag=false;
        if(paused){
            wcscpy_s(tray.szTip,L"猫猫光标 · 已暂停");
            Shell_NotifyIcon(NIM_MODIFY,&tray);
            laser.set(0);pet.cat.hide();pet.yarn.hide();
            pet.atlas.clear();
            CancelWaitableTimer(timer);
        }else{
            pet.screen=nullptr;dirty=true;
        }
    }
    enum Command { Pause=1,Quit,Explore,Gestures,Saver,PetStart=1000,BodyStart=2000,
                   SizeStart=3000,NatureStart=4000,RangeStart=5000,DelayStart=6000 };
    HMENU makeMenu(){
        HMENU m=CreatePopupMenu();
        const auto& selected=pet.selection;
        auto add=[](HMENU menu,UINT id,const wchar_t* name,bool on=false){
            AppendMenu(menu,MF_STRING|(on?MF_CHECKED:0),id,name);
        };
        auto submenu=[&](const std::wstring& title){
            HMENU sub=CreatePopupMenu();
            AppendMenu(m,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),title.c_str());
            return sub;
        };
        const auto& kind=pets[selected.pet];
        std::wstring title=std::wstring(kind.name)+L"  ·  "+bodies[selected.shape()].name+
            L"型  ·  "+selected.traits().name;
        AppendMenu(m,MF_STRING|MF_GRAYED,0,title.c_str());
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        for(int g=0;g<static_cast<int>(std::size(groups));++g){
            std::wstring label=groups[g];
            if(g==kind.group)label+=std::wstring(L"  ·  ")+kind.name;
            HMENU group=submenu(label);
            for(int i=0;i<petCount;++i)if(pets[i].group==g)
                add(group,PetStart+i,pets[i].name,i==selected.pet);
        }
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        HMENU body=submenu(L"体型");
        const auto recommended=std::wstring(L"随品种 · ")+bodies[kind.body].name;
        add(body,BodyStart,recommended.c_str(),selected.body==automatic);
        AppendMenu(body,MF_SEPARATOR,0,nullptr);
        for(int i=0;i<bodyCount;++i)add(body,BodyStart+1+i,bodies[i].name,selected.body==i);
        HMENU sizes=submenu(L"尺寸");
        add(sizes,SizeStart+55,L"小",selected.size==55);
        add(sizes,SizeStart+78,L"中",selected.size==78);
        add(sizes,SizeStart+116,L"大",selected.size==116);
        HMENU nature=submenu(L"宠物性格");
        const auto preset=std::wstring(L"随品种 · ")+personalities[naturalPersonality(kind.key)].name;
        add(nature,NatureStart,preset.c_str(),selected.personality==automatic);
        AppendMenu(nature,MF_SEPARATOR,0,nullptr);
        for(int i=0;i<personalityCount;i++)
            add(nature,NatureStart+1+i,personalities[i].name,selected.personality==i);
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        add(m,Explore,L"自动自由活动",selected.explore);
        HMENU range=submenu(L"自由活动范围");
        constexpr const wchar_t* names[]={L"鼠标附近 · 150 像素",L"小范围 · 350 像素",L"大范围 · 700 像素",
            L"全屏探索",L"边缘探索"};
        static_assert(std::size(names)==std::size(radii));
        for(int i=0;i<static_cast<int>(std::size(radii));i++)
            add(range,RangeStart+i,names[i],selected.radius==radii[i]);
        HMENU delay=submenu(L"自由活动等待时间");
        for(int i=0;i<static_cast<int>(std::size(delays));i++)
            add(delay,DelayStart+i,(std::to_wstring(delays[i])+L" 秒").c_str(),selected.delay==delays[i]);
        if(pet.atlas.hasAmbient())add(m,Gestures,L"随机互动动作",selected.randomActions);
        else AppendMenu(m,MF_STRING|MF_GRAYED,0,L"缺少附加动作包");
        add(m,Saver,L"长时间待机节能",selected.energySaver);
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        add(m,Pause,paused?L"恢复猫猫光标":L"暂停并恢复系统指针");add(m,Quit,L"退出");
        return m;
    }
    void command(int id){
        if(id==Pause){pause();return;}
        if(id==Quit){quit=true;return;}
        Selection next=pet.selection;
        if(id>=PetStart && id<PetStart+petCount)next.pet=id-PetStart;
        else if(id>=BodyStart && id<=BodyStart+bodyCount)next.body=id-BodyStart-1;
        else if(id==SizeStart+55||id==SizeStart+78||id==SizeStart+116)next.size=id-SizeStart;
        else if(id>=NatureStart && id<=NatureStart+personalityCount)next.personality=id-NatureStart-1;
        else if(id>=RangeStart && id<RangeStart+int(std::size(radii)))next.radius=radii[id-RangeStart];
        else if(id>=DelayStart && id<DelayStart+int(std::size(delays)))next.delay=delays[id-DelayStart];
        else if(id==Explore)next.explore=!next.explore;
        else if(id==Gestures)next.randomActions=!next.randomActions;
        else if(id==Saver)next.energySaver=!next.energySaver;
        else return;
        if(!pet.select(next)){
            check(!benchmark);
            MessageBox(control,L"该组合的资源包缺失或与程序版本不匹配，已保留原来的猫咪。请检查 pets 文件夹。",L"猫猫光标",MB_ICONWARNING);
            return;
        }
        if(!benchmark){
            std::ofstream file(prefs.c_str());
            pet.selection.write(file);
            file.close();
            if(!file)MessageBox(control,L"当前选择已生效，但无法保存偏好。",L"猫猫光标",MB_ICONWARNING);
        }
    }
    void menu(){
        HMENU m=makeMenu();
        POINT p{};GetCursorPos(&p);SetForegroundWindow(control);
        int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,control,nullptr);
        DestroyMenu(m);PostMessage(control,WM_NULL,0,0);
        command(id);
        dirty=true;
    }
    void input(HRAWINPUT h){
        if(paused||benchmark)return;
        RAWINPUT ri{};UINT len=sizeof(ri);
        if(GetRawInputData(h,RID_INPUT,&ri,&len,sizeof(RAWINPUTHEADER))==UINT(-1))return;
        auto& m=ri.data.mouse;
        auto f=m.usButtonFlags;
        if(!f&&!m.lLastX&&!m.lLastY)return;
        dirty=true;
        if(!f)return;
        double t=now();
        if(f&RI_MOUSE_LEFT_BUTTON_DOWN){
            GetCursorPos(&down);pet.held=true;pet.play(cat_pawLeft,.42,t);
        }
        if(f&RI_MOUSE_LEFT_BUTTON_UP){pet.held=false;pet.drop(t);laser.set(1);}
        if(f&RI_MOUSE_RIGHT_BUTTON_DOWN)pet.play(cat_pawRight,.42,t);
        if(f&RI_MOUSE_MIDDLE_BUTTON_DOWN)pet.play(cat_pawBoth,.52,t);
        if(f&(RI_MOUSE_WHEEL|RI_MOUSE_HWHEEL)){
            if(pet.action.first!=cat_roll.first || t-pet.actionTime>=.64)
                pet.play(cat_roll,.64,t);
        }
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<App*>(GetWindowLongPtr(w,GWLP_USERDATA));
        if(self)try{
            if(msg==WM_INPUT)self->input(reinterpret_cast<HRAWINPUT>(lp));
            if(msg==WM_DISPLAYCHANGE || (msg==WM_SETTINGCHANGE && wp==SPI_SETWORKAREA) ||
               (msg==WM_DPICHANGED && w==self->control))
                self->pet.screen=nullptr;
            if(msg==WM_APP+1){
                if(lp==WM_RBUTTONUP)self->menu();
                if(lp==WM_LBUTTONDBLCLK)self->pause();
            }
            if(msg==self->taskbar&&!self->benchmark)Shell_NotifyIcon(NIM_ADD,&self->tray);
            if(msg==WM_CLOSE||msg==WM_ENDSESSION){self->quit=true;return 0;}
        }catch(...){self->failed=self->quit=true;}
        return DefWindowProc(w,msg,wp,lp);
    }
    void init(HINSTANCE instance){
        pet.atlas.init();
        WNDCLASS cls{};
        cls.lpfnWndProc=proc;cls.hInstance=instance;cls.lpszClassName=L"CatCursor.Native";
        check(RegisterClass(&cls)!=0);
        auto window=[&](DWORD extra){
            HWND w=CreateWindowEx(WS_EX_TOOLWINDOW|extra,cls.lpszClassName,L"CatCursor",
                WS_POPUP,0,0,1,1,nullptr,nullptr,instance,nullptr);
            check(w!=nullptr);
            SetWindowLongPtr(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
            return w;
        };
        control=window(0);
        DWORD overlay=WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_LAYERED|WS_EX_TOPMOST;
        pet.cat.hwnd=window(overlay);pet.yarn.hwnd=window(overlay);
        timer=CreateWaitableTimerEx(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
        if(!timer)timer=CreateWaitableTimer(nullptr,FALSE,nullptr);
        check(timer!=nullptr);
        wchar_t folder[MAX_PATH]{};
        GetEnvironmentVariable(L"LOCALAPPDATA",folder,MAX_PATH);
        prefs=std::wstring(folder)+L"\\CatCursor";
        CreateDirectory(prefs.c_str(),nullptr);prefs+=L"\\preferences.txt";
        loadSettings();
        if(benchmark)return;
        laser.init();
        RAWINPUTDEVICE mouse{1,2,RIDEV_INPUTSINK,control};
        check(RegisterRawInputDevices(&mouse,1,sizeof(mouse))!=FALSE);
        tray.cbSize=sizeof(tray);tray.hWnd=control;tray.uID=1;
        tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;tray.uCallbackMessage=WM_APP+1;
        tray.hIcon=LoadIcon(instance,MAKEINTRESOURCE(101));
        wcscpy_s(tray.szTip,L"猫猫光标");
        check(Shell_NotifyIcon(NIM_ADD,&tray)!=FALSE);
    }
    ~App(){
        laser.set(0);
        if(tray.hWnd)Shell_NotifyIcon(NIM_DELETE,&tray);
        if(timer)CloseHandle(timer);
        for(auto w:{pet.cat.hwnd,pet.yarn.hwnd,control})if(w)DestroyWindow(w);
    }
    void run(){
        double last=-1,deadline=0,armed=-1,report=0,shortest=1;
        int frames=0,total=0;
        bool groomed=false,stretched=false,stood=false,sat=false;
        bool traveled=false,returned=false;
        double farthest=0;
        HANDLE waits[]{timer,laser.guard};
        int count=benchmark?1:2;
        double start=now();
        while(!quit){
            MSG msg;
            for(int i=0;i<64 && PeekMessage(&msg,nullptr,0,0,PM_REMOVE);++i){
                TranslateMessage(&msg);DispatchMessage(&msg);
            }
            if(quit)break;
            double t=now();
            if(!paused){
                if(dirty){deadline=std::min(deadline,last+interval);dirty=false;}
                if(t>=deadline && t-last>=interval){
                    POINT p=pet.last;GetCursorPos(&p);
                    if(benchmark){
                        double u=t-start;
                        if(u>=(roamDemo?20:10)){
                            std::ofstream out("benchmark.txt");
                            out<<"seconds "<<u<<" frames "<<total<<" fps "<<total/u<<" minimum_interval_ms "<<shortest*1000<<"\n";
                            if(petDemo){
                                out<<"groom "<<groomed<<" wakeStretch "<<stretched
                                   <<" idleAfterStretch "<<stood<<" sitAfterIdle "<<sat<<"\n";
                                check(groomed && stretched && stood && sat);
                            }
                            if(roamDemo){
                                out<<"traveled "<<traveled<<" max_distance_px "<<farthest<<" returned "<<returned<<"\n";
                                check(traveled && returned && farthest<=350.01);
                            }
                            check(shortest>=interval && total>0);break;
                        }
                        if(roamDemo){
                            p={u<17?500L:580L,400};
                        }else if(petDemo){
                            p={u<6.5?500L:504L,400};
                        }else{
                            p={LONG(700+350*sin(u*4)),LONG(600+210*sin(u*6))};
                            pet.drag=u>=3&&u<6;
                            if(u>=6&&pet.released<0)pet.released=t;
                            if(u>=7 && pet.selection.pet==0)command(PetStart+1);
                            if(u>=8&&pet.actionTime<0)pet.play(cat_roll,.64,t);
                        }
                    }else{
                        if(pet.held && !(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
                            pet.held=false;pet.drop(t);
                        }
                        if(pet.held && std::hypot(p.x-down.x,p.y-down.y)>=3)pet.drag=true;
                    }
                    double dt=std::clamp(t-last,.001,.1);
                    double period=pet.render(p,t,dt);
                    if(roamDemo){
                        const auto& b=pet.behavior;
                        if(b.mode==Behavior::Mode::Travel){
                            traveled=true;
                            farthest=std::max(farthest,std::hypot(b.x-p.x,b.y-p.y));
                        }
                        if(traveled && t-start>=17 && b.mode==Behavior::Mode::Follow)returned=true;
                    }
                    if(petDemo){
                        auto showing=[&](Clip c){return pet.cat.last>=c.first && pet.cat.last<c.first+c.count*c.dirs;};
                        groomed|=showing(cat_groom);
                        stretched|=showing(cat_wakeStretch);
                        if(stretched && showing(cat_idle))stood=true;
                        if(stood && showing(cat_sit))sat=true;
                    }
                    if(!benchmark)laser.set(pet.drag?2:1);
                    if(total)shortest=std::min(shortest,t-last);
                    ++total;++frames;last=t;deadline=t+std::max(interval,period);
                    if(!benchmark&&t-report>=2){
                        fps=frames/(t-report);frames=0;report=t;
                        swprintf_s(tray.szTip,L"%s · %s型 · %s · %.1f FPS",pets[pet.selection.pet].name,
                            bodies[pet.selection.shape()].name,pet.selection.traits().name,fps);
                        Shell_NotifyIcon(NIM_MODIFY,&tray);
                    }
                }
                // Never catch up with a burst after a missed deadline.
                if(armed!=deadline){
                    LARGE_INTEGER due;
                    due.QuadPart=-std::max(1LL,(long long)std::ceil((deadline-now())*1e7));
                    check(SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)!=FALSE);
                    armed=deadline;
                }
            }else armed=-1;
            DWORD result=MsgWaitForMultipleObjectsEx(count,waits,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            if(result==WAIT_OBJECT_0)armed=-1;
            check(result!=WAIT_FAILED && (benchmark || result!=WAIT_OBJECT_0+1));
        }
        check(!failed);
    }
};

// Exercise the same selection and WIC paths without creating windows, writing
// preferences or touching the system cursor. This can run beside the desktop pet.
void checkPacks(App& app){
    std::ofstream report("pack-check.txt");
    check(report.good());
    app.benchmark=true;
    app.pet.atlas.init();
    check(app.pet.select(Selection{},true));
    const Clip clips[]={cat_idle,cat_walk,cat_run,cat_stretch,cat_pawLeft,cat_pawRight,
        cat_pawBoth,cat_sit,cat_groom,cat_lieDown,cat_sleep,cat_wakeStretch,cat_roll,cat_spinFall,ball,
        cat_yawn,cat_scratch,cat_tilt,cat_chase,cat_pounce,cat_twitch,cat_look,cat_belly};
    size_t peak=0;
    for(int i=0;i<petCount;++i){
        app.command(App::BodyStart);
        app.command(App::PetStart+i);
        check(app.pet.selection.shape()==pets[i].body);
        for(int j=0;j<bodyCount;++j){
            report<<pets[i].key<<'-'<<bodies[j].key<<' '<<std::flush;
            app.command(App::BodyStart+1+j);
            check(app.pet.selection.pet==i && app.pet.selection.shape()==j);
            check(app.pet.atlas.hasAmbient());
            for(int size:{55,78,116}){
                app.command(App::SizeStart+size);
                const double scale=app.pet.selection.size/100./spriteScale;
                for(Clip c:clips){
                    app.pet.atlas.get(c.first,scale);
                    app.pet.atlas.get(c.first+c.count*c.dirs-1,scale);
                }
                for(int f=0;f<cat_wakeStretch.count;++f){
                    app.pet.atlas.get(cat_wakeStretch.first+f,scale);
                    peak=std::max(peak,app.pet.atlas.cachedBytes());
                }
            }
            report<<"OK\n";
        }
    }
    report<<"combinations "<<petCount*bodyCount<<" peak_cached_pixels_bytes "<<peak<<"\n";
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int){
    if(!wcsncmp(args,L"--guard ",8))return guardMain(args);
    // Some launchers append whitespace. Never change cursors on an
    // unrecognized command line, particularly a malformed benchmark request.
    int argc=0;
    LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)return 1;
    std::wstring mode=argc==2?argv[1]:L"";
    LocalFree(argv);
    if(argc>2 || (argc==2 && mode.empty()))return 2;
    if(mode==L"--restore")return restoreScheme()?0:1;
    const bool verify=mode==L"--check-packs";
    if(!mode.empty() && mode!=L"--benchmark" && mode!=L"--benchmark-pets" &&
       mode!=L"--benchmark-roam" && !verify)return 2;
    HANDLE single=CreateMutex(nullptr,FALSE,verify?L"Local\\CatCursor.PackCheck":L"Local\\CatCursor.Windows");
    if(!single||GetLastError()==ERROR_ALREADY_EXISTS)return 2;
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
    int code=0;
    try{
        App app;
        app.petDemo=mode==L"--benchmark-pets";
        app.roamDemo=mode==L"--benchmark-roam";
        app.benchmark=app.petDemo||app.roamDemo||mode==L"--benchmark";
        if(verify)checkPacks(app);
        else {app.init(instance);app.run();}
    }catch(...){
        code=1;
        if(!*args)MessageBox(nullptr,L"猫猫光标运行失败，已尝试恢复系统指针。",L"猫猫光标",MB_ICONERROR);
    }
    CoUninitialize();CloseHandle(single);return code;
}
