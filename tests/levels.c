/* SPDX-License-Identifier: MPL-2.0 */
/* Each factory program played (three notes, or one when it is a bass, a lead or a chord on a key) and its loudness: BS.1770 momentary, peak */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "engine.h"
#include "programs.h"
typedef struct{double b0,b1,b2,a1,a2,x1,x2,y1,y2;}bq;
static double run(bq*f,double x){double y=f->b0*x+f->b1*f->x1+f->b2*f->x2-f->a1*f->y1-f->a2*f->y2;f->x2=f->x1;f->x1=x;f->y2=f->y1;f->y1=y;return y;}
int main(void){
 int p,i; 
 for(p=0;p<(int)(sizeof FACTORY/sizeof FACTORY[0]);p++){
  static float l[CB],r[CB]; double e=0,best=0,pk=0; static double win[4096]; int b,n=0;
  /* K-weighting at 44.1k (approx: 48k coefs re-derived) */
  bq s1[2],s2[2]; memset(s1,0,sizeof s1); memset(s2,0,sizeof s2);
  for(i=0;i<2;i++){ s1[i]=(bq){1.5308412300503478,-2.6509799951547297,1.1690790799215869,-1.6636551132560202,0.7125954280732254}; s2[i]=(bq){1,-2,1,-1.9891696736297957,0.9891990357870394}; }
  for(i=0;i<NPARAM;i++) eng_p[i]=FACTORY[p].p[i];
  eng_init(); eng_tempo(120);
  int low=eng_p[P_SEMI1]<=-12&&eng_p[P_A2]<16, one=low||eng_p[P_KEYB]>=2;
  for(b=0;b<(int)(4.0*44100/CB);b++){
   double sum=0;
   if(b==10){ if(one) eng_note_on(low?48:60,100); else {eng_note_on(60,100);eng_note_on(64,100);eng_note_on(67,100);} }
   if(b==(int)(3.0*44100/CB)) eng_all_off();
   eng_render(l,r);
   for(i=0;i<(int)CB;i++){ double a=run(&s2[0],run(&s1[0],l[i])),c=run(&s2[1],run(&s1[1],r[i])); sum+=a*a+c*c; if(fabs(l[i])>pk)pk=fabs(l[i]); if(fabs(r[i])>pk)pk=fabs(r[i]); }
   win[n%4096]=sum; e+=sum; if(n>=551) e-=win[(n-551)%4096]; n++; if(e>best)best=e;
  }
  printf("%2d %-16s %s lev %3d  LUFSm %6.1f  peak %5.1f dB\n",p,FACTORY[p].name,one?"mono":"    ",FACTORY[p].p[P_E2LOUD],-0.691+10*log10(best/(551*CB)),20*log10(pk));
 }}
