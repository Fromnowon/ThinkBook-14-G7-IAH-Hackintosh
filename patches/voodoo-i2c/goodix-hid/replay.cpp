#include "GoodixReportFix.hpp"
#include <cstdio>
#include <cassert>
#include <cstring>

int main() {
    GoodixReportFix s{};
    unsigned char p[40] = {4,3,0xe0,7,0x51,3}; p[38]=1;
    assert(!s.apply(p,40,1)); p[3]=0;
    assert(s.apply(p,40,6000001)==1 && p[3]==7); p[3]=0;
    assert(!s.apply(p,40,12000001) && p[3]==0);
    for(int scenario=0;scenario<8;scenario++) {
        s={}; p[0]=4;p[1]=3;p[3]=7;p[38]=1;p[8]=0;p[4]=81;p[5]=3;s.apply(p,40,1);p[3]=0;
        if(scenario==0)p[1]=1; if(scenario==1)p[1]=19; if(scenario==2)p[38]=2;
        if(scenario==3)p[8]=3; if(scenario==4)p[0]=1; if(scenario==5)p[5]=2;
        assert(!s.apply(p,scenario==6?39:40,scenario==7?21000001:6000001) && !p[3]);
    }
    s={}; char line[512]; unsigned frames=0,hits=0;
    while(fgets(line,sizeof(line),stdin)) {
        if(strncmp(line,"raw ",4))continue;
        unsigned scan,n; double ms; int pos, used;
        assert(sscanf(line,"raw %lf %u %u %n",&ms,&scan,&n,&pos)==3);
        memset(p,0,40); p[0]=4;p[36]=scan;p[37]=scan>>8;p[38]=n;
        for(unsigned i=0;i<5;i++) {unsigned id,flags,x,y,pressure;
            assert(sscanf(line+pos," %u:%u:%u:%u:%u%n",&id,&flags,&x,&y,&pressure,&used)==5); pos+=used;
            auto q=p+1+7*i;q[0]=(id<<4)|flags;q[1]=x;q[2]=x>>8;q[3]=y;q[4]=y>>8;q[5]=pressure;q[6]=pressure>>8;
        }
        unsigned char before[40];memcpy(before,p,40);
        unsigned mask=s.apply(p,40,static_cast<unsigned long long>(ms*1000000));
        for(unsigned i=0;i<40;i++)assert(before[i]==p[i] || (mask==1&&i==3) || (mask==2&&i==5));
        if(mask) printf("hit %.3f %u %u %u\n",ms,mask,s.word(p+2),s.word(p+4));
        hits+=(mask!=0);frames++;
    }
    printf("frames=%u hits=%u\n",frames,hits);
    return frames==15576 && hits==24 ? 0:1;
}
