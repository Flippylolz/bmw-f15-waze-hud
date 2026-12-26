// Generated BGRX frames for the desktop reader. No captures or system fonts.
#ifndef F15_BANNER_FIXTURE_HPP
#define F15_BANNER_FIXTURE_HPP

#include <cstddef>
#include <vector>

namespace f15card_test {

struct Banner {
    enum { width=1440, height=540 };
    int stride;
    std::vector<unsigned char> bytes;

    explicit Banner(bool right=true, bool split=false, int padding=0)
        : stride(width*4+padding), bytes(stride*height,128) {
        paint(right,split);
    }

    unsigned char *data() { return &bytes[0]; }
    const unsigned char *data() const { return &bytes[0]; }
    std::size_t size() const { return bytes.size(); }

    void paint(bool right,bool split) {
        // Light ink on black for full-screen, dark ink on the dashboard.
        const int x=split ? 880 : 122, y=split ? 19 : 12;
        const unsigned char ink=split ? 0 : 255;
        for(int j=0;j<(split ? 144 : 167);++j)
            for(int i=0;i<(split ? 542 : 487);++i)
                put(x+i,y+j,255-ink);

        // A right-angle turn. Mirror the actual stroke for the opposite turn.
        for(int j=0;j<68;++j) for(int i=0;i<64;++i) {
            if((i>=10 && i<18 && j>=22 && j<64) ||
               (i>=10 && i<48 && j>=22 && j<30) ||
               (i>=42 && i<=60 && j>=i-34 && j<=86-i))
                put(x+28+(right ? i : 63-i),y+25+j,ink);
        }

        // Draw "100 m" independently from the recognizer's templates.
        for(int j=0;j<47;++j) for(int i=0;i<22;++i)
            if(i>=12 || (j>=6-i/2 && j<16-i/2)) put(x+118+i,y+35+j,ink);
        for(int n=0;n<2;++n) for(int j=-24;j<=24;++j) for(int i=-19;i<=19;++i) {
            if(i*i*24*24+j*j*19*19<=19*19*24*24 && i*i*15*15+j*j*10*10>=10*10*15*15)
                put(x+165+n*44+i,y+58+j,ink);
        }
        for(int j=0;j<36;++j) for(int i=0;i<51;++i) {
            const int dx=i<25 ? i-15 : i-35, dy=j-14;
            if((i<10 || (j>=14 && i%20<10)) ||
               (j<=14 && dx*dx+dy*dy<=14*14 && dx*dx+dy*dy>=5*5))
                put(x+249+i,y+46+j,ink);
        }
    }

    // Independent integer construction. Two strokes meet a half ring.
    // The triangular point is on the downward, returning leg only.
    void returning(bool right,bool split) {
        const int x=split ? 880 : 122, y=split ? 19 : 12;
        for(int j=18;j<96;++j) for(int i=14;i<104;++i) {
            const int a=right ? 116-i : i;
            const int d=(a-58)*(a-58)+(j-43)*(j-43);
            const bool bend=j<=43 && d>=14*14 && d<=22*22;
            const bool legs=j>43 && j<=79 && ((a>=36 && a<=44) || (a>=72 && a<=80));
            const bool cap=(a-76)*(a-76)+(j-79)*(j-79)<=16;
            const int delta=a<40 ? 40-a : a-40;
            const bool point=j>=69 && 10*delta<=9*(86-j);
            put(x+i,y+j,(bend || legs || cap || point)!=split ? 255 : 0);
        }
    }

    // Add only the suffix's dot and stem. Removing this character makes
    // "100 mi" exactly the same bitmap as our original "100 m" fixture.
    void miles(bool split) {
        const int x=split ? 880 : 122, y=split ? 19 : 12;
        for(int j=34;j<82;++j) for(int i=308;i<318;++i)
            if(j<44 || (j>=47 && i>308 && i<317)) put(x+i,y+j,split ? 0 : 255);
    }

private:
    void put(int x,int y,unsigned char gray) {
        unsigned char *p=data()+stride*y+4*x;
        p[0]=p[1]=p[2]=gray;
        p[3]=255;
    }
};

} // namespace f15card_test
#endif
