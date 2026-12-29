#pragma once
#include <stdint.h>
inline int hydronicEcoDigits(int phase,uint32_t left,uint32_t elapsed,bool error){
    if(error || phase==8) return -2;
    if(phase==7) return 0;
    if(phase<4 || phase>6) return -1;
    if(left>uint32_t(phase==5?20:5)) return -2;
    uint32_t total=left+(phase==4?25:phase==5?5:0);
    return elapsed/1000>=total ? -1 : int(total-elapsed/1000);
}
template<class Display> inline void hydronicEcoDraw(Display *d,int x,int y,int value){
    static const uint8_t masks[]={63,6,91,79,102,109,125,7,127,111};
    static const uint8_t rect[][4]={{4,1,46,9},{44,5,10,25},{44,34,10,25},
        {4,54,46,9},{0,34,10,25},{0,5,10,25},{4,28,46,8}};
    for(int i=0;i<2;i++){
        int v=value<0||value>99?-1:(i?value%10:value/10);
        int mask=value==-2?121:v<0?64:masks[v];
        int base=x+5+i*64-(v==1?22:0);
        for(int j=0;j<7;j++) if(mask&(1<<j))
            d->fillRect(base+rect[j][0],y+rect[j][1],rect[j][2],rect[j][3]);
    }
}
