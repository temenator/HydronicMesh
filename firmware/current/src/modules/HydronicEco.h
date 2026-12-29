#pragma once
#include <stdint.h>
// -5 blank, -6 OFF, -4 SEND_OFF, -3 START, -2 XXX, -1 waiting, 00..30 minutes.
inline int &hydronicPage(){ static int page=-5; return page; }
template<class Display> inline void hydronicWord(Display *d,int x,int y,const char *word,int width,int height) {
    int count=0; while(word[count]) ++count;
    int start=x+(128-(count*6-1)*width)/2;
    for(int i=0;i<count;i++){
        uint8_t s=0;
        switch(word[i]){
            case 'S':s=0;break; case 'E':s=1;break; case 'N':s=2;break;
            case 'D':s=3;break; case '_':s=4;break; case 'O':s=5;break;
            case 'F':s=6;break; case 'T':s=8;break; case 'A':s=9;break;
            case 'R':s=10;break; default:s=7;
        }
        static const uint8_t rows[][7]={{15,16,16,14,1,1,30},{31,16,16,30,16,16,31},
            {17,25,25,21,19,19,17},{30,17,17,17,17,17,30},{0,0,0,0,0,0,31},
            {14,17,17,17,17,17,14},{31,16,16,30,16,16,16},{17,17,10,4,10,17,17},
            {31,4,4,4,4,4,4},{14,17,17,31,17,17,17},{30,17,17,30,20,18,17}};
        for(int r=0;r<7;r++)for(int c=0;c<5;c++)
            if(rows[s][r]&(16>>c)) d->fillRect(start+(i*6+c)*width,y+r*height,width,height);
    }
}
template<class Display> inline void hydronicEcoDraw(Display *d,int x,int y,int value){
    if(value==-5) return;
    if(value==-2){hydronicWord(d,x,y+4,"XXX",7,8);return;}
    if(value==-3){hydronicWord(d,x,y+4,"START",4,8);return;}
    if(value==-6){hydronicWord(d,x,y+4,"OFF",7,8);return;}
    if(value==-4){
        hydronicWord(d,x,y,"SEND",5,4);
        hydronicWord(d,x,y+33,"_OFF",5,4);
        return;
    }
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
