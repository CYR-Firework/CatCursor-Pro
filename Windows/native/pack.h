#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>
#include <string_view>

struct Clip {int first,dirs,count;};
struct Body {const char* key; const wchar_t* name;};
struct PetInfo {const char* key; const wchar_t* name; int group,body;};
#include "catalog.h"

constexpr int petCount=static_cast<int>(std::size(pets));
constexpr int bodyCount=static_cast<int>(std::size(bodies));
constexpr int automatic=-1;
struct Personality {
    const char* key;
    const wchar_t* name;
    double pace,reach,outing,sprint,rest,scratch,yawn;
    Clip favorite;
};
constexpr Personality personalities[]={
    {"lazy",L"慵懒",.76,.55,.32,.04,24,.20,.86,cat_belly},
    {"active",L"活泼",1.22,1.,.94,.73,5,.35,.12,cat_pounce},
    {"clingy",L"黏人",1.12,.38,.55,.13,13,.25,.34,cat_tilt},
    {"aloof",L"高冷",.88,.90,.67,.18,15,.48,.46,cat_look},
    {"shy",L"胆小",.81,.48,.43,.06,17,.24,.36,cat_tilt},
    {"playful",L"调皮",1.17,1.,.90,.56,6,.43,.16,cat_chase},
    {"curious",L"好奇",1.,1.,.86,.25,9,.38,.25,cat_look}
};
constexpr int personalityCount=static_cast<int>(std::size(personalities));
constexpr int radii[]={150,350,700,0,-1};
constexpr int delays[]={5,10,15,30,60};
inline int naturalPersonality(std::string_view id){
    if(id=="orange"||id=="blue")return 0;
    if(id=="siamese"||id=="tiger")return 1;
    if(id=="calico"||id=="ragdoll"||id=="sakura")return 2;
    if(id=="black"||id=="galaxy")return 3;
    if(id=="white")return 4;
    if(id=="cow"||id=="ghost")return 5;
    return 6;
}
struct Selection {
    int pet=0,body=automatic,size=78;
    int personality=automatic,radius=350,delay=10;
    bool explore=true,randomActions=true,energySaver=true;
    int shape() const {return body==automatic?pets[pet].body:body;}
    const Personality& traits() const {
        return personalities[personality==automatic?naturalPersonality(pets[pet].key):personality];
    }
    void read(std::istream& file){
        // The first two fields also work with v1.2's black/orange/calico preferences.
        std::string key,profile;
        int zoom=0;
        if(!(file>>key>>zoom))return;
        for(int i=0;i<petCount;++i)if(key==pets[i].key)pet=i;
        if(zoom==55||zoom==78||zoom==116)size=zoom;
        body=automatic;
        if(file>>profile)for(int i=0;i<bodyCount;++i)if(profile==bodies[i].key)body=i;
        int range,wait;
        bool roam,gestures,saver;
        if(file>>key>>range>>wait>>roam>>gestures>>saver){
            for(int i=0;i<personalityCount;++i)if(key==personalities[i].key)personality=i;
            for(int value:radii)if(value==range)radius=value;
            for(int value:delays)if(value==wait)delay=value;
            explore=roam;randomActions=gestures;energySaver=saver;
        }
    }
    void write(std::ostream& file) const {
        file<<pets[pet].key<<'\n'<<size<<'\n'<<(body==automatic?"auto":bodies[body].key)<<'\n';
        file<<(personality==automatic?"auto":personalities[personality].key)<<' '
            <<radius<<' '<<delay<<' '<<explore<<' '<<randomActions<<' '<<energySaver<<'\n';
    }
};

// CCP1 stores a little-endian header and cropped PNG frame offsets. Never
// trust file offsets or dimensions until they have been checked against the
// actual file size and the expected rig layout.
struct PackHeader {
    char magic[4];
    unsigned layout;
    int pet,body,count;
    bool matches(int p,int b,int n,unsigned signature=packLayout) const {
        return !memcmp(magic,"CCP1",4) && layout==signature && pet==p && body==b && count==n;
    }
};
struct Frame {
    int x,y,w,h,offset,length;
};
static_assert(sizeof(PackHeader)==20 && sizeof(Frame)==24);
template<size_t N>
bool validIndex(const std::array<Frame,N>& frames,long long bytes){
    long long pos=sizeof(PackHeader)+N*sizeof(Frame);
    for(const auto& f:frames){
        if(f.offset!=pos || f.length<24 || f.length>1024*1024 ||
           f.w<=0 || f.w>512 || f.h<=0 || f.h>512 ||
           f.x < -256 || f.x>256 || f.y < -256 || f.y>256)return false;
        pos+=f.length;
        if(pos>bytes)return false;
    }
    return pos==bytes;
}

inline std::filesystem::path packDirectory(){
    std::wstring path(32768,L'\0');
    DWORD n=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    check(n && n<path.size());
    path.resize(n);
    return std::filesystem::path(path).parent_path()/L"pets";
}

template<int Count,unsigned Layout>
class PetPack {
    std::ifstream file;
    std::array<Frame,Count> frames{};
    std::vector<BYTE> buffer;
public:
    bool open(const std::filesystem::path& folder,const Selection& selection){
        const int pet=selection.pet,body=selection.shape();
        std::string name=std::string(pets[pet].key)+"-"+bodies[body].key+(Layout==packLayout?".ccp":".cca");
        file.open(folder/name,std::ios::binary|std::ios::ate);
        if(!file)return false;
        const auto bytes=file.tellg();
        file.seekg(0);
        PackHeader header{};
        file.read(reinterpret_cast<char*>(&header),sizeof(header));
        if(!file || !header.matches(pet,body,Count,Layout))return false;
        file.read(reinterpret_cast<char*>(frames.data()),sizeof(frames));
        return file && validIndex(frames,bytes);
    }
    const Frame& frame(int id) const {return frames.at(id);}
    BYTE* read(const Frame& f){
        buffer.resize(f.length);
        file.seekg(f.offset);
        file.read(reinterpret_cast<char*>(buffer.data()),f.length);
        check(file.good());
        return buffer.data();
    }
};
