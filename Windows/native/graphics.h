#pragma once
#include <wincodec.h>
#include <wrl/client.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <stdexcept>
using Microsoft::WRL::ComPtr;
inline void check(bool ok) { if(!ok) throw std::runtime_error("Windows operation failed"); }
inline void hr(HRESULT result) { check(SUCCEEDED(result)); }
#include "pack.h"

struct Bitmap {
    int id=-1, width=0,height=0,x=0,y=0;
    double scale=0;
    HBITMAP image=nullptr;
    size_t bytes() const {return size_t(width)*height*4;}
    void reset(){
        if(image) DeleteObject(image);
        image=nullptr;
        id=-1;
    }
    ~Bitmap() {reset();}
};

// The current pet's two small indices share one bitmap budget with the ball.
class Atlas {
    ComPtr<IWICImagingFactory> factory;
    std::filesystem::path folder=packDirectory();
    using Base=PetPack<frameCount,packLayout>;
    using Ambient=PetPack<extraCount,extraLayout>;
    std::unique_ptr<Base> active;
    std::unique_ptr<Ambient> ambient;
    const BYTE* yarn=nullptr;
    std::array<Frame,ball.count> yarnFrames{};
    std::array<Bitmap,40> cache; // Fits the 36-frame sleep loop.
    static constexpr size_t budget=4*1024*1024;
    size_t first=0,count=0,used=0;
    void evict(){
        auto& b=cache[first];
        used-=b.bytes();
        b.reset();
        first=(first+1)%cache.size();
        --count;
    }
public:
    void clear(){while(count)evict();}
    void init(){
        hr(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
        auto res=FindResource(nullptr,MAKEINTRESOURCE(102),RT_RCDATA);
        check(res!=nullptr);
        yarn=static_cast<const BYTE*>(LockResource(LoadResource(nullptr,res)));
        DWORD bytes=SizeofResource(nullptr,res);
        PackHeader header{};
        check(yarn && bytes>=sizeof(header)+sizeof(yarnFrames));
        memcpy(&header,yarn,sizeof(header));
        check(header.matches(-1,-1,ball.count));
        memcpy(yarnFrames.data(),yarn+sizeof(header),sizeof(yarnFrames));
        check(validIndex(yarnFrames,bytes));
    }
    bool load(const Selection& selection){
        auto next=std::make_unique<Base>();
        if(!next->open(folder,selection))return false;
        auto extra=std::make_unique<Ambient>();
        if(!extra->open(folder,selection))extra.reset();
        ambient=std::move(extra);
        active=std::move(next);
        clear();
        return true;
    }
    bool hasAmbient() const {return ambient!=nullptr;}
    size_t cachedBytes() const {return used;}
    Bitmap& get(int id,double scale){
        for(auto& b:cache) if(b.id==id && b.scale==scale) return b;
        const bool extra=id>=extraFirst;
        const bool isBall=id>=ball.first && !extra;
        check(!extra || hasAmbient());
        const Frame& f=extra?ambient->frame(id-extraFirst):isBall?yarnFrames.at(id-ball.first):active->frame(id);
        int width=std::max(1,int(std::round(f.w*scale)));
        int height=std::max(1,int(std::round(f.h*scale)));
        // Multiple DPI scales share one budget. An oversized frame can only
        // occupy the cache on its own, and is evicted on the next miss.
        while(count && (count==cache.size() || used+size_t(width)*height*4>budget))evict();
        auto& b=cache[(first+count)%cache.size()];
        ComPtr<IWICStream> stream;
        hr(factory->CreateStream(&stream));
        BYTE* data=extra?ambient->read(f):isBall?const_cast<BYTE*>(yarn+f.offset):active->read(f);
        hr(stream->InitializeFromMemory(data,f.length));
        ComPtr<IWICBitmapDecoder> decoder;
        hr(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder));
        ComPtr<IWICBitmapFrameDecode> png;
        hr(decoder->GetFrame(0,&png));
        UINT w=0,h=0;
        hr(png->GetSize(&w,&h));
        check(w==static_cast<UINT>(f.w) && h==static_cast<UINT>(f.h));
        ComPtr<IWICFormatConverter> rgba;
        hr(factory->CreateFormatConverter(&rgba));
        hr(rgba->Initialize(png.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        b.width=width;
        b.height=height;
        b.x=int(std::round(f.x*scale)); b.y=int(std::round(f.y*scale));
        ComPtr<IWICBitmapScaler> scaled;
        hr(factory->CreateBitmapScaler(&scaled));
        hr(scaled->Initialize(rgba.Get(),b.width,b.height,WICBitmapInterpolationModeLinear));
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),b.width,-b.height,1,32,BI_RGB};
        void* pixels=nullptr;
        b.image=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        check(b.image!=nullptr);
        hr(scaled->CopyPixels(nullptr,4*b.width,4*b.width*b.height,static_cast<BYTE*>(pixels)));
        b.id=id;b.scale=scale;
        used+=b.bytes();
        ++count;
        return b;
    }
};
struct Layer {
    HWND hwnd=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    int last=-1,opacity=0;
    double zoom=0;
    POINT pos{};
    ~Layer(){DeleteDC(dc);}
    void hide(){if(last!=-1)ShowWindow(hwnd,SW_HIDE);last=-1;}
    void show(Atlas& atlas,int id,double scale,double x,double y,int alpha=255,const RECT* bounds=nullptr){
        auto& b=atlas.get(id,scale);
        POINT p{LONG(std::round(x))+b.x,LONG(std::round(y))+b.y};
        if(bounds){
            p.x=std::clamp(p.x,bounds->left,std::max(bounds->left,bounds->right-b.width));
            p.y=std::clamp(p.y,bounds->top,std::max(bounds->top,bounds->bottom-b.height));
        }
        if(last==id && zoom==scale && alpha==opacity){
            if(p.x!=pos.x||p.y!=pos.y)
                SetWindowPos(hwnd,nullptr,p.x,p.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }else{
            auto old=SelectObject(dc,b.image);
            SIZE sz{b.width,b.height}; POINT src{};
            BLENDFUNCTION blend{AC_SRC_OVER,0,BYTE(alpha),AC_SRC_ALPHA};
            auto ok=UpdateLayeredWindow(hwnd,nullptr,&p,&sz,dc,&src,0,&blend,ULW_ALPHA);
            SelectObject(dc,old);
            check(ok!=FALSE);
            if(last==-1) ShowWindow(hwnd,SW_SHOWNOACTIVATE);
        }
        pos=p;last=id;zoom=scale;opacity=alpha;
    }
};
