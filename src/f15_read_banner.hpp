// One borrowed native BGRX picture. The caller validates the byte capacity
// and owns timing, independent observations and exception handling.
#ifndef F15_READ_BANNER_HPP
#define F15_READ_BANNER_HPP

#include <waze_banner.hpp>
#include <algorithm>
#include <cstring>
#include <vector>

namespace f15card {

struct Reading {
    int direction, exit_number, unit, distance_m, layout;
    char digits[6];
};

namespace detail {

inline bool distance_matches(const cp::waze::ParsedBanner& p) {
    using namespace cp::kombi;
    const std::string& s=p.dist_text;
    if(s.empty() || s.size()>5 || p.distance_m<=0) return false;
    const std::size_t dot=s.find('.');
    if(dot!=std::string::npos) {
        if(!dot || dot+2!=s.size() || (p.unit!=U_KM && p.unit!=U_MI)) return false;
    } else if(s.size()>4) return false;
    if(s[0]=='0' && dot!=1) return false;
    int64_t tenths=0;
    for(std::size_t i=0;i<s.size();++i) {
        if(i==dot) continue;
        if(s[i]<'0' || s[i]>'9') return false;
        tenths=tenths*10+(s[i]-'0');
    }
    if(!tenths) return false;
    if(dot==std::string::npos) tenths*=10;

    // The pinned parser uses atof. Independently check its rounded metres
    // with integer arithmetic so a comma-decimal locale cannot truncate a turn.
    switch(p.unit) {
    case U_KM: return tenths<=20000 && p.distance_m==tenths*100;
    case U_MI: return p.distance_m==(tenths*160934+500)/1000;
    case U_M:  return tenths<=15000 && p.distance_m==tenths/10;
    case U_YD: return p.distance_m==(tenths*9144+50000)/100000;
    case U_FT: return p.distance_m==(tenths*3048+50000)/100000;
    default:   return false;
    }
}

inline bool supported(const cp::waze::ParsedBanner& p) {
    using namespace cp::kombi;
    // dist_score measures glyph correlation only. The icon classifier can
    // read a solid bar as straight, and infer a roundabout direction from
    // an exit number alone. Neither is sufficient to issue a turn.
    return p.valid && p.dist_score>=0.80f && p.dist_score<=1.0f &&
           distance_matches(p) && !p.roundabout_exit && !p.arrival &&
           (p.direction==DIR_LEFT || p.direction==DIR_RIGHT);
}

inline bool agree(const cp::waze::ParsedBanner& a,const cp::waze::ParsedBanner& b) {
    return a.layout==b.layout && a.direction==b.direction &&
           a.unit==b.unit && a.distance_m==b.distance_m && a.dist_text==b.dist_text;
}

// Mirror left turns into the same local coordinates as right turns. A
// filled arrow has a continuous band of ink along its horizontal shaft,
// a vertical entry on the inside, and a shoulder tapering to a narrow tip.
struct Column {
    int top,bottom,ink;
    Column() : top(88),bottom(-1),ink(0) {}
    void add(int y) { top=std::min(top,y); bottom=y; ++ink; }
};

inline bool turn_shape(const std::vector<Column>& columns) {
    int begin=int(columns.size()),end=-1;
    for(int x=0;x<int(columns.size());++x) {
        if(columns[x].ink<2) continue;
        begin=std::min(x,begin);
        end=x;
    }
    if(end-begin<30 || end-begin>90) return false;
    const int mid=(begin+end)/2, y=(columns[mid].top+columns[mid].bottom)/2;
    int stem=0,shoulder=0;
    for(int x=begin;x<=end;++x) {
        const Column& c=columns[x];
        // A single missing pixel is tolerable. Disconnected strokes, a
        // diagonal crossing the shaft or a clipped end are ambiguous.
        if(c.ink<c.bottom-c.top || c.top>y+1 || c.bottom<y-1) return false;
        if(x<mid-3) {
            if(c.bottom>=y+18 && c.top>=y-10) ++stem;
        } else if(x<=mid+3) {
            if(c.ink<3 || c.top<y-7 || c.bottom>y+7) return false;
        } else if(c.top<=y-9 && c.bottom>=y+9) ++shoulder;
    }
    return stem>=3 && stem<=16 && shoulder>=3 && columns[end].ink<=7;
}

inline bool turn_evidence(const cp::waze::FrameView& f,int dashboard,bool right) {
    using namespace cp::waze::detail;
    const int cx=dashboard ? 880 : 122, cy=dashboard ? dashboard : 12;
    const int cw=dashboard ? 542 : 487, h=dashboard ? 88 : 78;
    // Sample the area above the icon and digits to support both polarities.
    int shades[15],sat;
    for(int i=0;i<15;++i) shades[i]=pixelLumaSat(f,cx+70+i*22,cy+14,sat);
    std::sort(shades,shades+15);
    const int bg=shades[7];
    const bool dark=bg<128;
    int ix=0,iw=0,dx=0,dw=0,left=0;
    findIconAndDistSpans(f,cx,cy,cw,dark,bg,false,ix,iw,dx,dw,left);
    std::vector<Column> columns(iw);
    const int threshold=(dark ? 255-bg : bg)*2/3;
    for(int x=0;x<iw;++x) for(int y=0;y<h;++y) {
        const int luma=pixelLumaSat(f,ix+x,cy+18+y,sat);
        if(sat<75 && (dark ? luma-bg : bg-luma)>threshold)
            columns[right ? x : iw-1-x].add(y);
    }
    return turn_shape(columns);
}

} // namespace detail

inline bool read_banner(const unsigned char *bgra,int width,int height,int stride,Reading& out) {
    out=Reading();
    if(!bgra || width!=1440 || height!=540 || stride<5760 || stride>65536) return false;
    const cp::waze::FrameView frame(bgra,width,height,stride,cp::waze::FMT_BGRX);
    const cp::waze::ParsedBanner card=cp::waze::parseFrame(frame);
    if(!detail::supported(card)) return false;

    // parseFrame stops at its first hit. Check the pinned dashboard anchors
    // as well, so two cards or conflicting reads during a slide cause a blank.
    static const int top[]={19,55,37,5};
    int dashboard=0;
    for(unsigned i=0;i<sizeof(top)/sizeof(top[0]);++i) {
        cp::waze::ParsedBanner other;
        if(cp::waze::detail::tryReadCard(frame,1,880,top[i],542,144,false,other)) {
            if(!detail::agree(card,other)) return false;
            if(!dashboard) dashboard=top[i];
        }
    }
    if(!detail::turn_evidence(frame,dashboard,card.direction==cp::kombi::DIR_RIGHT)) return false;

    // Do not export street text, lane details, thumbnails or previous results.
    Reading reading={card.direction,0,card.unit,card.distance_m,card.layout,{0}};
    std::memcpy(reading.digits,card.dist_text.data(),card.dist_text.size());
    out=reading;
    return true;
}

} // namespace f15card
#endif
