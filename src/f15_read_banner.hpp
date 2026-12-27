// One borrowed native BGRX picture. The caller validates the byte capacity
// and owns timing, independent observations and exception handling.
#ifndef F15_READ_BANNER_HPP
#define F15_READ_BANNER_HPP

#include "f15_turn.hpp"
#include <waze_banner.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace f15card {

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

inline bool supported_distance(const cp::waze::ParsedBanner& p) {
    // dist_score measures glyph correlation only. The icon classifier can
    // read a solid bar as straight, and infer a roundabout direction from
    // an exit number alone. Neither is sufficient to issue a turn.
    return p.valid && p.dist_score>=0.80f && p.dist_score<=1.0f &&
           distance_matches(p) && !p.roundabout_exit && !p.arrival;
}

inline bool supported(const cp::waze::ParsedBanner& p) {
    using namespace cp::kombi;
    return supported_distance(p) &&
           (p.direction==DIR_LEFT || p.direction==DIR_RIGHT ||
            p.direction==DIR_UTURN_LEFT || p.direction==DIR_UTURN_RIGHT);
}

inline bool agree(const cp::waze::ParsedBanner& a,const cp::waze::ParsedBanner& b) {
    return a.layout==b.layout && a.direction==b.direction &&
           a.arrival==b.arrival && a.roundabout_exit==b.roundabout_exit &&
           a.unit==b.unit && a.distance_m==b.distance_m && a.dist_text==b.dist_text;
}

// Mirror left turns into the same local coordinates as right turns. A
// filled arrow has a continuous band of ink along its horizontal shaft,
// a vertical entry on the inside, and a shoulder tapering to a narrow tip.
struct Column {
    int top,bottom,ink;
    Column() : top(540),bottom(-1),ink(0) {}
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
        } else {
            // A second vertical stem on the head side means overlapping
            // turns, even if the outer silhouette still has a sharp tip.
            if(c.bottom>y+24) return false;
            if(c.top<=y-9 && c.bottom>=y+9) ++shoulder;
        }
    }
    return stem>=3 && stem<=16 && shoulder>=3 && columns[end].ink<=7;
}

// Check the enclosed spaces in a numeral independently of its OCR score.
// Each column stores 68 pixels top to bottom. Adjacent columns are packed
// side by side. Once a component meets a border, it is outside the digit.
constexpr int strip_height=68;

// A covered digit can have the right number of holes for a different
// digit. Only the Standard simulator profile has measured stroke sizes.
inline bool standard_strokes(char digit,const std::vector<unsigned char>& glyph,int top,int bottom) {
    const int h=strip_height,w=int(glyph.size())/h;
    const int rows=bottom-top+1;
    auto rightEdge=[&](int y) {
        int x=w;
        while(x && !glyph[(x-1)*h+y]) --x;
        return x;
    };
    if(digit=='1') {
        // A narrow remnant of a curve lacks the long, solid stem of a one.
        int stems=0;
        for(int x=0;x<w;++x) {
            int longest=0,span=0;
            for(int y=top;y<=bottom;++y) {
                span=glyph[x*h+y]?span+1:0;
                longest=std::max(longest,span);
            }
            if(10*longest>=9*rows) ++stems;
        }
        // A clipped four can leave a stem and a projecting crossbar.
        // Allow small shifts in the upright edge, above any bottom serif.
        int left=w,right=0;
        for(int y=top+rows/2;y<=bottom-rows/5;++y) {
            const int edge=rightEdge(y);
            left=std::min(left,edge);
            right=std::max(right,edge);
        }
        return 5*stems>=w && 8*(right-left)<=w;
    }
    // A clipped eight retains its inward waist. Follow the outer edge
    // of a six from the top left or a nine from the bottom right.
    const int inset=(2*rows+4)/5;
    auto outerCurve=[&]() {
        int nearest=w;
        for(int y=top;y<=bottom-inset;++y) {
            int x=0;
            if(digit=='9') x=w-rightEdge(top+bottom-y);
            else while(x<w && !glyph[x*h+y]) ++x;
            nearest=std::min(nearest,x);
            if(10*(x-nearest)>w) return false;
        }
        return true;
    };
    if(digit=='6' && !outerCurve()) return false;
    // Inspect the middle fifth of the glyph. A three has a centre
    // arm and a notch between the two lobes on the right. A six or
    // nine carries a shoulder near the right or left edge.
    if(digit=='3' || digit=='6' || digit=='9') {
        int reach=w,padding=0,notch=0;
        for(int y=top+inset;y<=bottom-inset;++y) {
            int x=0;
            while(x<w && !glyph[(digit=='6'?w-1-x:x)*h+y]) ++x;
            reach=std::min(reach,x);
            padding+=x;
            if(digit=='3') notch=std::max(notch,w-rightEdge(y));
        }
        if(digit=='3') {
            if(4*reach<w || 2*reach>w || 10*notch<w) return false;
        } else if(6*padding>w*(rows-2*inset)) return false;
    }
    // A seven needs a broader top bar than a five. Allow antialiasing
    // to weaken the first row.
    if(digit=='5' || digit=='7') {
        int bar=0;
        for(int y=top;y<=std::min(top+1,bottom);++y) {
            int span=0;
            for(int x=0;x<w;++x) {
                span=glyph[x*h+y]?span+1:0;
                bar=std::max(bar,span);
            }
        }
        if(digit=='7' ? 4*bar<3*w : 5*bar<3*w) return false;
    }
    if(digit!='3' && digit!='5' && digit!='9') return true;
    // Three and five reach the left edge in both outer thirds. A nine
    // may end diagonally. Reject a flat cut across the lower left of an
    // eight even when the remaining upper loop is intact.
    int upper=0,lower=0,edge=w,depth=0;
    for(int x=0;x<w;++x) for(int y=top;y<=bottom;++y) {
        if(!glyph[x*h+y]) continue;
        if((digit=='3'?8:5)*x<w && 3*(y-top)<=bottom-top) ++upper;
        if(3*(bottom-y)<=bottom-top) {
            if(5*x<w) ++lower;
            edge=std::min(edge,x);
            if(x==edge) ++depth;
        }
    }
    if(upper<3) return false;
    if(digit!='9') return lower>=3 && edge==0;
    if(3*edge>w || (5*edge>=w && depth>=4)) return false;
    if(6*edge<w) return outerCurve();
    // A diagonal nine progresses toward the left without an abrupt cut.
    // A covered lower loop can leave a notch or a flat vertical stem.
    int first=w,previous=0;
    for(int y=bottom-(bottom-top)/3;y<=bottom;++y) {
        int x=0;
        while(x<w && !glyph[x*h+y]) ++x;
        if(x==w || previous-x>3) return false;
        if(first==w) first=x;
        previous=x;
    }
    return 6*(first-edge)>=w && outerCurve();
}

inline bool numeral_shape(char digit,std::vector<unsigned char> glyph,bool standard=false) {
    // The top of a four can be open or closed. A point has no useful loop.
    if(digit=='4' || digit=='.') return true;
    const int h=strip_height,size=int(glyph.size());
    int holes=0,top=h,bottom=-1;
    for(int p=0;p<size;++p) {
        if(glyph[p]) {
            top=std::min(top,p%h);
            bottom=std::max(bottom,p%h);
        }
    }

    if(standard && !standard_strokes(digit,glyph,top,bottom)) return false;

    // Visit each background pixel once, without recursion. The mask is a
    // private copy. Its total area is bounded by the native text strip.
    std::vector<int> work;
    for(int p=0;p<size;++p) {
        if(glyph[p]) continue;
        work.clear();
        work.push_back(p);
        glyph[p]=1;
        bool outside=false;
        int low=h,high=-1;
        for(std::size_t k=0;k<work.size();++k) {
            const int pos=work[k],row=pos%h;
            low=std::min(low,row);
            high=std::max(high,row);
            if(pos<h || pos>=size-h || row==0 || row==h-1) outside=true;
            for(int next:{pos-h,pos+h,pos-1,pos+1}) {
                // A step between the bottom of one column and the top of
                // the next can only join two exterior components.
                if(next>=0 && next<size && !glyph[next]) {
                    glyph[next]=1;
                    work.push_back(next);
                }
            }
        }
        // Ignore pinholes smaller than a 2 by 2 pixel area.
        if(outside || work.size()<4) continue;
        // A zero's loop spans its middle third. An isolated upper or lower
        // pocket is compatible with a damaged nine or six.
        if(digit=='0' && (3*(low-top)>bottom-top || 3*(bottom-high)>bottom-top)) return false;
        // In the Standard fonts a six encloses its lower loop and a
        // nine its upper loop. A clipped slashed zero can leave a single
        // pocket reaching too high, even on two consecutive frames.
        // A six's lower pocket starts below the upper two fifths.
        if(standard && digit=='6' && 5*(low-top)<=2*(bottom-top)) return false;
        if(standard && digit=='9' && 3*(bottom-high)<=bottom-top) return false;
        ++holes;
    }
    const int expected=digit=='8' ? 2 : (digit=='6' || digit=='9' || digit=='0') ? 1 : 0;
    return holes==expected;
}

// Rendering the same numeral at fractional advances can shift an edge by
// one column. Require ink within one native pixel of every stroke in both
// directions. A missing or extra stroke cannot be supplied by this check.
inline bool nearby_strokes(const std::vector<unsigned char>& a,
                           const std::vector<unsigned char>& b) {
    constexpr std::size_t h=strip_height;
    if(a.size()>b.size()+h) return false;
    for(std::size_t p=0;p<a.size();++p) {
        if(!a[p]) continue;
        if(p<b.size() && b[p]) continue;
        if(p>=h && b[p-h]) continue;
        if(p+h>=b.size() || !b[p+h]) return false;
    }
    return true;
}

// On a translucent light widget, the third column beyond a curved digit
// can just cross the faint threshold. Require a short, smooth falloff
// from actual ink into clear space. Never apply this to a unit or suffix.
inline bool digit_fringe(const cp::waze::FrameView& f,int x,int y,int bg) {
    const int limit=bg/10;
    int previous=0,last=-1;
    for(int j=0;j<strip_height;++j) {
        // Check the whole band, including the two inner columns. A
        // detached mark elsewhere in either column can hide a stroke.
        int contrast[5];
        for(int k=0;k<5;++k) {
            int sat;
            contrast[k]=bg-cp::waze::detail::pixelLumaSat(f,x+k-3,y+j,sat);
            if(sat>=42) return false;
        }
        for(int k=1;k<=2;++k) {
            if(contrast[k]>bg/2 || (contrast[k]>limit && contrast[k]>=contrast[k-1])) return false;
        }
        const int c=contrast[3];
        if(contrast[4]>limit || c>limit+2 || (j && std::abs(c-previous)>4)) return false;
        previous=c;
        if(c<=limit) continue;
        if(contrast[0]<=bg/2 || contrast[2]<=c || (last>=0 && j!=last+1)) return false;
        last=j;
    }
    return true;
}

// A partially hidden character can still produce a high average score.
// Check each visible run against the proposed reading. No inferred text
// or scores from this check can create a turn.
enum class DistanceUse { active, competing, standard, lightWidget };

inline bool distance_evidence(const cp::waze::FrameView& f,int x,int y,int w,int bg,
                              const cp::waze::ParsedBanner& card,int max_first=20,
                              DistanceUse use=DistanceUse::active) {
    const bool yardTail=use==DistanceUse::competing && card.unit==cp::kombi::U_YD;
    const bool dark=bg<128;
    const int threshold=(dark ? 255-bg : bg)/2;
    const std::size_t digits=card.dist_text.size();
    const std::size_t expected=digits+(card.unit==cp::kombi::U_M ? 1 : 2);
    std::vector<std::vector<unsigned char>> shapes(digits);
    std::size_t count=0;
    int last=-1,trail=0,faded=0,lastDigitGap=0;
    const bool wholeDistance=(card.unit==cp::kombi::U_KM || card.unit==cp::kombi::U_MI) &&
                             card.dist_text.find('.')==std::string::npos;
    for(int i=0;i<w;++i) {
        const std::size_t activeRun=count+(i!=last+1);
        unsigned char column[strip_height]={};
        int ink=0,faint=0,run=0,longest=0,previous=0;
        for(int j=0;j<strip_height;++j) {
            int sat;
            const int lum=cp::waze::detail::pixelLumaSat(f,x+i,y+j,sat);
            const int contrast=dark ? lum-bg : bg-lum;
            // A colored overlay can hide a character even when its
            // luminance matches the card. Only neutral ink can confirm
            // a stroke, but both colored and faint marks can veto it.
            if(sat>=75) {
                ++faint;
                run=0;
                continue;
            }
            run=contrast==previous ? run+1 : 1;
            previous=contrast;
            if(contrast>0) longest=std::max(longest,run);
            if(contrast>threshold/5) ++faint;
            if(contrast>threshold) {
                // Another Dashboard position can clip the end of a unit.
                // Only a competing yard label can lose the tail of its y.
                // Keep both borders intact when confirming any distance.
                if(!j || (j==strip_height-1 && (!yardTail || activeRun!=digits+1))) return false;
                ++ink;
                column[j]=1;
            }
        }
        // Check just after a candidate m for a fading i. Even a very
        // dim stem can reveal miles instead of metres. A uniform vertical
        // stroke excludes scattered noise and an entire solid column.
        // The last edge of the m can leave up to three dim columns.
        const bool suffix=card.unit==cp::kombi::U_M && count==expected && i-last>3 &&
                          i-last<=24 && longest>=16 && longest<=strip_height-8;
        // Allow up to two antialiased edge columns around a solid stroke.
        faded=ink<3 && (faint>=3 || suffix) ? faded+1 : 0;
        if(faded>=3) {
            // Count this column too, so any fourth one still vetoes the card.
            if(use!=DistanceUse::lightWidget || bg<164 || last<0 || count!=digits ||
               i-last!=3 || i+1>=w || ink || faint!=3 || !digit_fringe(f,x+i,y,bg)) return false;
        }
        if(ink<3) {
            // A thin remnant of an i after m can turn miles into metres.
            if(!ink) trail=0;
            else if(count==expected && i-last>1 && (trail+=ink)>=3) return false;
            continue;
        }
        trail=0;
        if(last<0 || i!=last+1) {
            // Native crops start halfway across the icon/text gap. When
            // the first glyph is covered, the remaining label can still
            // score perfectly (130 m -> 30 m). Fixed crops pass their own
            // limit, measured from the left edge of the distance strip.
            if(last<0 && i>max_first) return false;
            // A gap of 32 native pixels could hide an entire digit.
            if(last>=0 && i-last>32) return false;
            // A covered decimal in 1.2 km can still yield a high score
            // for 12 km. Compare the space before the last digit with
            // the spacing inside the same label's two-letter unit.
            const int gap=i-last-1;
            if(last>=0 && count+1==digits) lastDigitGap=gap;
            if(wholeDistance && count==digits+1 && lastDigitGap>=7 && lastDigitGap>=gap+4)
                return false;
            ++count;
        }
        if(count<=digits) shapes[count-1].insert(shapes[count-1].end(),column,column+strip_height);
        last=i;
    }
    if(count!=expected) return false;
    for(std::size_t i=0;i<digits;++i) {
        const auto first=card.dist_text.find(card.dist_text[i]);
        if(first!=i && (!nearby_strokes(shapes[i],shapes[first]) ||
                        !nearby_strokes(shapes[first],shapes[i]))) return false;
        if(!numeral_shape(card.dist_text[i],shapes[i],
                          use==DistanceUse::standard || use==DistanceUse::lightWidget)) return false;
    }
    return true;
}

// An unresolved leading glyph supplies no number. A large aligned row
// with subsequent digits, a separate distance unit and substantial ink
// in the opposite symbol area is still reason to withdraw the old card.
inline bool partial_label(const std::string& text) {
    const auto end=text.find_first_not_of("0123456789.,",1);
    if(end<2 || end>5 || text[end]!=' ' || text.find_first_of("0123456789")>=end)
        return false;
    const auto suffix=text.substr(end+1);
    return suffix=="m" || suffix=="km" || suffix=="mi" || suffix=="yd" || suffix=="ft";
}

// Additional vetoes only. Preserve an existing cue beside an unrelated
// visible control. An absent icon requires a fully parsed label.
inline bool competing_symbol(const cp::waze::FrameView& f,int x,int y,int bg,bool allowEmpty) {
    const bool dark=bg<128;
    const int range=dark ? 255-bg : bg;
    // A bend must span a continuous band of ink. Two pause bars
    // or a lone pointer cannot establish the pair of return legs.
    Column columns[84];
    int widest=0,axis=0,bottom=-1,occupied=0;
    for(int j=0;j<78;++j) {
        int run=0;
        for(int i=0;i<84;++i) {
            int sat;
            const int lum=cp::waze::detail::pixelLumaSat(f,x+i,y+j,sat);
            if(sat<75 && (dark ? lum-bg : bg-lum)*5<range) {
                run=0;
                continue;
            }
            ++occupied;
            if(sat>=75) { run=0; continue; }
            columns[i].add(j);
            if(++run>widest) { widest=run; axis=j; }
            bottom=j;
        }
    }
    if(occupied<48) return allowEmpty;
    if(widest<18) return false;
    int first=84,last=-1,stemColumns=0,left=84,right=-1;
    for(int i=0;i<84;++i) {
        const auto& c=columns[i];
        if(c.ink>=2) { left=std::min(left,i); right=i; }
        if(c.bottom>=bottom-8 && c.ink>=23 && c.bottom-c.top<=c.ink) {
            first=std::min(first,i);
            last=i;
            ++stemColumns;
        }
    }
    // A single lower stem needs a long, narrow shaft and a taper.
    // Two separated stems need an open gap between their lower ends.
    if(last-first<16) {
        if(stemColumns<3 || widest<32 || bottom-axis<18) return false;
        return columns[(left+right)/2].ink<=14 && std::min(columns[left].ink,columns[right].ink)<=7;
    }
    return last-first>=24 && stemColumns>=5 && stemColumns<=21 &&
           columns[(first+last)/2].bottom<bottom-14;
}

// During a layout change the new card can lose its icon before its
// distance. Only veto an otherwise complete cue. The opposite layout's
// fixed numeric strip can never supply a maneuver or a distance to show.
inline bool competing_distance(const cp::waze::FrameView& f,int dashboard) {
    using namespace cp::waze;
    using namespace cp::waze::detail;
    const int x=(dashboard ? 880 : 122)+106, y=(dashboard ? dashboard : 12)+28;
    const int w=364;
    int sat;
    const int bg=pixelLumaSat(f,x,y,sat);
    if(dashboard ? (bg>115 && bg<135) : bg>38) return false;
    // Require a quiet backing and full-size leading numerals. Small
    // subheadings, map labels and horizontal controls are common here.
    int lower=0;
    for(int j:{0,strip_height-1}) for(int i=0;i<w;i+=16) {
        const int lum=pixelLumaSat(f,x+i,y+j,sat);
        if(sat>=75 || (std::abs(lum-bg)>28 && (!j || ++lower>1))) return false;
    }
    const bool dark=bg<128;
    const int threshold=(dark ? 255-bg : bg)/2;
    int first=strip_height,last=-1;
    for(int j=0;j<strip_height;++j) for(int i=0;i<60;++i) {
        const int lum=pixelLumaSat(f,x+i,y+j,sat);
        if(sat<75 && (dark ? lum-bg : bg-lum)>threshold) {
            first=std::min(first,j);
            last=j;
        }
    }
    // The usual baseline is 54 pixels into the strip. A lower Dashboard
    // position can otherwise overlap a different row in a higher tile.
    if(last-first+1<36 || first>21 || std::abs(last-53)>8) return false;
    ParsedBanner row;
    const auto text=ocrLine(f,x,y,w,strip_height,dark,bg,kDistTemplates,kDistCount,
                            false,row.dist_score);
    // These scores only suppress competing pictures. The publication
    // threshold and the requirement for a complete label remain unchanged.
    if(row.dist_score<0.65f) return false;
    if(!parseDistance(text,row.dist_text,row.unit,row.distance_m))
        return !lower && partial_label(text) && competing_symbol(f,x-86,y-10,bg,false);
    if(!distance_matches(row)) return false;
    // Keep every existing withdrawal. Require a compatible symbol area
    // before allowing a lower decimal score, a slight shift or a y tail.
    const bool strict=!lower && first<=20 && row.dist_score>=0.70f;
    if(strict && distance_evidence(f,x,y,w,bg,row,32)) return true;
    if((lower || strict) && row.unit!=cp::kombi::U_YD) return false;
    if(row.dist_score<0.70f && row.dist_text.find('.')==std::string::npos) return false;
    return distance_evidence(f,x,y,w,bg,row,32,DistanceUse::competing) &&
           competing_symbol(f,x-86,y-10,bg,true);
}

// A returning arrow has a semicircular bend and a separate downward
// point on one stem. Positive recognition tests both the interior and
// the clear space around the silhouette in local 84-unit coordinates.
inline double return_edge(double x,double y) {
    const double arc=std::abs(std::hypot(x-67.5,std::min(y-45,0.))-23.5);
    const double stem=std::hypot(arc,std::max(y-92,0.))-5;
    const double tip=std::max(79.-y,std::abs(x-44.)-.89*(101.-y));
    return std::min(stem,tip);
}

// The upstream direction nominates one side. Fit one uniformly scaled
// silhouette to all ink in the native icon band. Never try the opposite
// side as a fallback or reconstruct a point outside the picture.
inline bool return_shape(const cp::waze::FrameView& f,int ix,int iw,int first,int end,
                         int bg,bool right) {
    const bool light=bg<128;
    const int range=light ? 255-bg : bg;
    auto ink=[&](int x,int y) {
        int sat;
        const int lum=cp::waze::detail::pixelLumaSat(f,ix+x,y,sat);
        return sat<75 ? (light ? lum-bg : bg-lum)*255 : 0;
    };
    int left=iw,rightmost=-1,top=end,bottom=first-1;
    for(int y=first;y<end;++y) for(int x=0;x<iw;++x) {
        if(ink(x,y)<145*range) continue;
        top=std::min(top,y);
        bottom=std::max(bottom,y);
        left=std::min(left,x);
        rightmost=std::max(rightmost,x);
    }
    const int height=bottom-top+1;
    if(height<50 || height>74 || top==first || bottom==end-1 ||
       left==0 || rightmost==iw-1) return false;
    const double scale=84./height,center=(left+rightmost)*.5;
    for(int y=first;y<end;++y) for(int x=0;x<iw;++x) {
        const double u=60.2+(right ? center-x : x-center)*scale;
        const double v=17.+(y-top+.5)*scale;
        const double edge=return_edge(u,v);
        const int pixel=ink(x,y);
        if((edge>2.5 && pixel>=145*range) || (edge< -2.5 && pixel<165*range)) return false;
    }
    return true;
}

inline bool turn_evidence(const cp::waze::FrameView& f,int dashboard,
                          const cp::waze::ParsedBanner& card) {
    using namespace cp::waze::detail;
    const int cx=dashboard ? 880 : 122, cy=dashboard ? dashboard : 12;
    const int cw=dashboard ? 542 : 487;
    // Sample the area above the icon and digits to support both polarities.
    int shades[15],sat;
    for(int i=0;i<15;++i) shades[i]=pixelLumaSat(f,cx+70+i*22,cy+14,sat);
    std::sort(shades,shades+15);
    const int bg=shades[7];
    const bool dark=bg<128;
    int ix=0,iw=0,dx=0,dw=0,left=0;
    findIconAndDistSpans(f,cx,cy,cw,dark,bg,false,ix,iw,dx,dw,left);
    if(!distance_evidence(f,dx,cy+28,dw,bg,card)) return false;
    const int threshold=(dark ? 255-bg : bg)*2/3;
    const bool right=card.direction==cp::kombi::DIR_RIGHT;
    // A wipe between two Dashboard positions can leave part of the old
    // arrow just outside this position. Inspect the combined icon band.
    const int first=dashboard ? 5+18 : cy+18, end=dashboard ? 55+18+88 : cy+96;
    if(card.direction==cp::kombi::DIR_UTURN_LEFT || card.direction==cp::kombi::DIR_UTURN_RIGHT)
        return return_shape(f,ix,iw,first,end,bg,card.direction==cp::kombi::DIR_UTURN_RIGHT);
    std::vector<Column> columns(iw);
    for(int x=0;x<iw;++x) for(int y=first;y<end;++y) {
        const int luma=pixelLumaSat(f,ix+x,y,sat);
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
    // At native size these are the five positions in RC7 parseFrame.
    // A weak first read can clip a Dashboard card. Require the number
    // and arrow to pass together at one position. Even after that, any
    // conflicting read (including a second layout) vetoes this picture.
    cp::waze::ParsedBanner card;
    bool confirmed=false;
    const int positions[]={0,19,55,37,5};
    for(int top:positions) {
        cp::waze::ParsedBanner next;
        const bool parsed=top
            ? cp::waze::detail::tryReadCard(frame,1,880,top,542,144,false,next)
            : cp::waze::detail::tryReadCard(frame,0,122,12,487,167,true,next);
        if(!parsed) continue;
        if(!card.valid) card=next;
        else if(!detail::agree(card,next)) return false;
        if(!confirmed && detail::supported(next) &&
           detail::turn_evidence(frame,top,next))
            confirmed=true;
    }
    if(!confirmed) return false;
    for(int top:positions)
        if(bool(top)!=bool(card.layout) && detail::competing_distance(frame,top)) return false;

    // Do not export street text, lane details, thumbnails or previous results.
    Reading reading={card.direction,0,card.unit,card.distance_m,card.layout,{0}};
    std::memcpy(reading.digits,card.dist_text.data(),card.dist_text.size());
    out=reading;
    return true;
}

} // namespace f15card
#endif
