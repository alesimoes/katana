#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#include "body/all.c"
#include "view.h"
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static const char*PA(const char*n){static char q[2][200];char*s=q[*n==104];snprintf(s,200,"/mnt/dados/work-katana/anat/%s%s.ppm",getenv("OUT")?getenv("OUT"):"",n);return s;}
int main(int c,char**v){ AnParams p={0};p.age=30;p.height=1.756;p.mass=78;p.fat=-1;p.muscle=1;p.max_tris=20000;
 for(int i=1;i+1<c;i+=2){double x=atof(v[i+1]);if(!strcmp(v[i],"sp")){p.species=(int)x;p.height=p.mass=p.age=0;}if(!strcmp(v[i],"b"))snprintf(p.breed,24,"%s",v[i+1]);if(!strcmp(v[i],"f"))p.female=x;if(!strcmp(v[i],"age"))p.age=x;if(!strcmp(v[i],"h"))p.height=x;if(!strcmp(v[i],"m"))p.mass=x;if(!strcmp(v[i],"fat"))p.fat=x;if(!strcmp(v[i],"mus"))p.muscle=x;if(!strcmp(v[i],"t"))p.max_tris=(long)x;}
 AnBody*b=calloc(1,sizeof*b);char e[200]="";uint8_t sk[3]={201,164,142};double t=now();int ok=p.species==0?an_human(b,&p,sk,e,200):p.species==4?an_avian(b,&p,e,200):an_quadruped(b,&p,e,200);
 printf("ok %d %s %.2fs nv %d nt %d bones %d musc %d dens %.0f fat %.1f mus %.1f\n",ok,e,now()-t,b->mesh.nv,b->mesh.nt,b->nb,b->nm,b->density,b->fat_kg,b->muscle_kg);
 if(ok){double H=b->height;if(p.species){double r=H*(p.species==4?1.5:.95);View a[4]={{90,0,H*.62,H*.05,r},{0,0,H*.62,0,r},{p.species==4?150:180,0,H*.62,0,r},{40,0,H*.62,0,r}};view_sheet(b,a,4,700,560,getenv("MODE")?atoi(getenv("MODE")):0,PA("a"));AnBone*q=&b->bone[an_bone(b,"head")];float*y=q->head,*w=q->tail;double cy=(y[1]+w[1])/2,cz=(y[2]+w[2])/2,R=an_blen(q)*.95;View h[4]={{90,0,cy,cz,R},{0,0,cy,cz,R},{40,0,cy,cz,R},{60,0,H*.2,0,H*.3}};view_sheet(b,h,4,620,620,0,PA("h"));return 0;}View a[4]={{0,0,H/2,0,H*.56},{90,0,H/2,0,H*.56},{180,0,H/2,0,H*.56},{35,0,H/2,0,H*.56}};view_sheet(b,a,4,760,860,getenv("MODE")?atoi(getenv("MODE")):0,PA("a"));
 double hy=H-.07*H;View h[4]={{0,0,hy,0,H*.09},{90,0,hy,0,H*.09},{35,0,hy,0,H*.09},{0,b->bone[an_bone(b,"hand_L")].head[0]+.05,b->bone[an_bone(b,"hand_L")].head[1]-.06,0,.13}};h[3].yaw=60;view_sheet(b,h,4,620,620,getenv("MODE")?atoi(getenv("MODE")):0,PA("h"));}
 return !ok;}
