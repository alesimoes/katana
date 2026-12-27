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
int main(int c,char**v){ AnParams p={0};p.age=30;p.height=1.756;p.mass=78;p.fat=-1;p.muscle=1;p.max_tris=20000;
 for(int i=1;i+1<c;i+=2){double x=atof(v[i+1]);if(!strcmp(v[i],"f"))p.female=x;if(!strcmp(v[i],"age"))p.age=x;if(!strcmp(v[i],"h"))p.height=x;if(!strcmp(v[i],"m"))p.mass=x;if(!strcmp(v[i],"fat"))p.fat=x;if(!strcmp(v[i],"mus"))p.muscle=x;if(!strcmp(v[i],"t"))p.max_tris=(long)x;}
 AnBody*b=calloc(1,sizeof*b);char e[200]="";uint8_t sk[3]={150,95,68};double t=now();int ok=an_human(b,&p,sk,e,200);
 printf("ok %d %s %.2fs nv %d nt %d bones %d musc %d dens %.0f fat %.1f mus %.1f\n",ok,e,now()-t,b->mesh.nv,b->mesh.nt,b->nb,b->nm,b->density,b->fat_kg,b->muscle_kg);
 if(ok){double H=p.height;View a[4]={{0,0,H/2,0,H*.56},{90,0,H/2,0,H*.56},{180,0,H/2,0,H*.56},{35,0,H/2,0,H*.56}};view_sheet(b,a,4,760,860,getenv("MODE")?atoi(getenv("MODE")):0,"/mnt/dados/work-katana/anat/a.ppm");
 double hy=H-.07*H;View h[4]={{0,0,hy,0,H*.09},{90,0,hy,0,H*.09},{35,0,hy,0,H*.09},{0,b->bone[an_bone(b,"hand_L")].head[0]+.05,b->bone[an_bone(b,"hand_L")].head[1]-.06,0,.13}};h[3].yaw=60;view_sheet(b,h,4,620,620,getenv("MODE")?atoi(getenv("MODE")):0,"/mnt/dados/work-katana/anat/h.ppm");}
 return !ok;}
