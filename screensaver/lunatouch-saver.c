// SPDX-License-Identifier: GPL-3.0-or-later
// LunaTouch screensaver: the real solar system, drawn as if it were 3D printed.
// Follows the HelixScreen journal (idle / wake) and shows its own image on the display while HelixScreen rests.
// Usage: lunatouch-saver                                      service
//        lunatouch-saver --photo PLANET out.ppm [tilt] [yaw]  render to a file, never touches the display (0 Mercury .. 7 Neptune)
//        lunatouch-saver --cleanup                            give the display back after a crash
// Environment: LUNATOUCH_MAPS, LUNATOUCH_CONFIG, LUNATOUCH_HELIX_SETTINGS, LUNATOUCH_LANG, LUNATOUCH_ROTATE (0 or 180), LUNATOUCH_TOUCH, LUNATOUCH_DATE (unix time)
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <poll.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <linux/input.h>
#include "font.h"
#include "lang.h"
#define W 800
#define H 480
#define N (W*H)
#define TW 2048
#define TH 1024
#define CX 549
#define CY 389
#define X0 256
#define Y0 96
#define D 544
#define DH 384
#define LN 64
#define PI 3.14159265f
#define ROLL .1f
typedef struct{float r,g,b,a;}V4;
static inline float cl(float v){return v<0?0:v>1?1:v;}
static inline float ss(float a,float b,float v){v=cl((v-a)/(b-a));return v*v*(3-2*v);}
static inline V4 mx(V4 a,V4 b,float t){return(V4){a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,0};}
#define C3(r,g,b) ((V4){r,g,b,0})
static float HT[4096];static uint8_t GM[8193];
static inline unsigned gm(float v){return GM[(int)(cl(v)*8192)];}
static inline float hh(int a,int b,int c){return HT[(a*157+b*1031+c*2657)&4095];}
static float n3(float X,float Y,float Z){int i=floorf(X),j=floorf(Y),k=floorf(Z);float a=X-i,b=Y-j,c=Z-k;a*=a*(3-2*a);b*=b*(3-2*b);c*=c*(3-2*c);
 #define Q(J,K) ({float p=hh(i,J,K);p+(hh(i+1,J,K)-p)*a;})
 float m=Q(j,k),n=Q(j,k+1),u=m+(Q(j+1,k)-m)*b,v=n+(Q(j+1,k+1)-n)*b;return u+(v-u)*c;}
static float fb(float a,float b,float c){return n3(a,b,c)*.5f+n3(a*2.03f+7,b*2.03f+7,c*2.03f+7)*.27f+n3(a*4.1f+3,b*4.1f+3,c*4.1f+3)*.15f+n3(a*8.3f,b*8.3f,c*8.3f)*.08f;}
// ---- real planets ----
typedef struct{const char*nome;V4 atm,date,n0,n1;float rp,a,L,Lc,w,e,ra,de,giro;int anelli;float km;}Skin;
// colours | drawn radius (no longer used, see dress) | orbit: semi-major axis (AU), longitude and motion per century, perihelion, eccentricity | north pole (RA, dec) | spin | rings | real radius in km (JPL / IAU values)
static const Skin SK[8]={
{"Mercury",{.16,.15,.14},{214,205,196},{.05,.045,.05},{.06,.05,.03},200,.38710f,252.25032f,149472.67411f,77.45780f,.20564f,281.01f,61.41f,.00026f,0,2440},
{"Venus",{.95,.75,.38},{240,216,164},{.1,.06,.03},{.12,.08,.04},248,.72334f,181.97910f,58517.81539f,131.60247f,.00678f,272.76f,67.16f,-.00006f,0,6052},
{"Earth",{.3,.62,1},{166,208,240},{.02,.07,.16},{.03,.1,.16},208,1.f,100.46457f,35999.37245f,102.93768f,.01671f,0,90,.0155f,0,6371},
{"Mars",{.95,.5,.3},{240,176,142},{.14,.04,.02},{.12,.07,.05},218,1.52371f,-4.55343f,19140.30268f,-23.94363f,.09339f,317.68f,52.89f,.0151f,0,3390},
{"Jupiter",{.9,.66,.45},{238,206,172},{.1,.06,.04},{.05,.07,.13},288,5.20289f,34.39644f,3034.74613f,14.72848f,.04839f,268.06f,64.5f,.0374f,0,69911},
{"Saturn",{.95,.8,.5},{238,220,176},{.09,.06,.03},{.05,.05,.12},196,9.53668f,49.95424f,1222.49362f,92.59888f,.05386f,40.59f,83.54f,.0349f,1,58232},
{"Uranus",{.5,.92,.95},{176,228,232},{.02,.1,.12},{.03,.07,.15},232,19.18916f,313.23810f,428.48202f,170.95428f,.04726f,257.31f,-15.18f,-.0216f,2,25362},
{"Neptune",{.25,.45,1},{152,184,244},{.02,.04,.17},{.06,.04,.18},238,30.06992f,-55.12003f,218.45945f,44.96476f,.00859f,299.4f,42.95f,.0231f,0,24622}};
static float EL0=.46f,DELTA=-.85f;static const float VE[8]={.42f,.42f,.36f,.42f,.36f,.36f,.44f,.42f},VD[8]={-.85f,-.85f,-.85f,-.85f,-.85f,-.85f,-.85f,-.85f};   // camera for each planet
// user choices, changed from the settings page (gear icon)
static int cM,cF=2,cV,cR,cG[7]={9,2,3,0,4,1,5};static float cE,cY,VL,VY;   // mode, fixed planet, view, spin, weekdays (9 = Uranus and Neptune alternate), saved view
static const char*cfile(){const char*f=getenv("LUNATOUCH_CONFIG");return f?f:"/var/lib/lunatouch/config";}
static void vista(){VL=cV==1?.5f:cV==2?-.3f:cV==3?cE:0;VY=cV==3?cY:0;}
static void leggi(){FILE*f=fopen(cfile(),"r");int a,b,c,d,g[7];float e,y;if(f){if(fscanf(f,"%d %d %d %d %d%d%d%d%d%d%d %f %f",&a,&b,&c,&d,g,g+1,g+2,g+3,g+4,g+5,g+6,&e,&y)==13&&a>=0&&a<4&&b>=0&&b<8&&c>=0&&c<4&&d>=0&&d<2&&fabsf(e)<3&&fabsf(y)<7){int k=0;for(int i=0;i<7;i++)k+=(g[i]>=0&&g[i]<8)||g[i]==9;if(k==7){cM=a;cF=b;cV=c;cR=d;cE=e;cY=y;memcpy(cG,g,sizeof g);}}fclose(f);}vista();}
static void scrivi(){char t[256];snprintf(t,256,"%s.new",cfile());FILE*f=fopen(t,"w");if(!f){fprintf(stderr,"settings not saved: %s\n",strerror(errno));return;}int k=fprintf(f,"%d %d %d %d %d %d %d %d %d %d %d %.4f %.4f\n",cM,cF,cV,cR,cG[0],cG[1],cG[2],cG[3],cG[4],cG[5],cG[6],cE,cY);if(fclose(f)||k<0||rename(t,cfile()))fprintf(stderr,"settings not saved\n");}
// planet of the day, as in the names of the days: Monday Moon (Earth and Moon), Tuesday Mars, Wednesday Mercury, Thursday Jupiter, Friday Venus,
// Saturday Saturn; on Sundays Uranus and Neptune take turns
static int slot(const struct tm*t){long d=t->tm_yday+(t->tm_year-100)*365L+(t->tm_year-97)/4;if(cM==3)return cF;if(cM==1)return t->tm_hour/3;if(cM==2)return(d*24+t->tm_hour)%8;int g=cG[t->tm_wday];return g<8?g:d/7&1?7:6;}
static uint32_t tex[TW*TH],px[N],bgp[N],cmp[N],old[N],AD[D*DH],RO[N],RC[N];static uint16_t U[D*DH],V[D*DH],SH[D*DH],RU[N];static uint8_t RL[N],RT[LN*TW],isP[N];
static float stars[N][3],LS[LN],yaw,yv;static int rn,sk=-1;static float el=.46f,spin,rs,vs,fade,RP=250;
static volatile sig_atomic_t quit,force,tapsig;
static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
// rings: colour and opacity along the radius, as running sums for smooth filtering
#define RG 1024
static float RI[3]={0,1.236f,1.60f},RE[3]={0,2.327f,2.03f},RS[3][RG+1][4],RN=46;static uint8_t pl_[256][512][3];
static void ringat(int t,float r,float w,float*o){float s=RG/(RE[t]-RI[t]),a=(r-w-RI[t])*s,b=(r+w-RI[t])*s;o[0]=o[1]=o[2]=o[3]=0;if(b<=0||a>=RG||!t)return;float n=b-a;if(n<1){a-=(1-n)*.5f;b=a+1;n=1;}
 for(int c=0;c<4;c++){float v[2];for(int k=0;k<2;k++){float x=k?b:a;x=x<0?0:x>RG?RG:x;int i=x;if(i>=RG)v[k]=RS[t][RG][c];else v[k]=RS[t][i][c]+(RS[t][i+1][c]-RS[t][i][c])*(x-i);}o[c]=(v[1]-v[0])/n;}}
static uint8_t raw[1024*512*3],pt[9][128][256][3];static int mfd=-1;
static void mappe(){const char*f=getenv("LUNATOUCH_MAPS");mfd=open(f?f:"/usr/local/share/lunatouch/maps.bin",O_RDONLY|O_CLOEXEC);uint8_t q[RG][4];off_t o=9L*sizeof raw;if(mfd<0||pread(mfd,pl_,sizeof pl_,o+sizeof pt+sizeof q)!=sizeof pl_||pread(mfd,pt,sizeof pt,o)!=sizeof pt||pread(mfd,q,sizeof q,o+sizeof pt)!=sizeof q){fprintf(stderr,"mappe dei pianeti non trovate\n");exit(1);}
 for(int i=0;i<RG;i++){float a=q[i][3]/255.f,r=RI[2]+(i+.5f)*(RE[2]-RI[2])/RG,u=0;for(int c=0;c<3;c++)RS[1][i+1][c]=RS[1][i][c]+powf(q[i][c]/255.f*1.75f,1.15f)*a;RS[1][i+1][3]=RS[1][i][3]+a*.97f;
  static const float R[9]={1.637f,1.652f,1.666f,1.750f,1.786f,1.834f,1.863f,1.900f,2.006f};for(int k=0;k<9;k++)if(fabsf(r-R[k])<(k==8?.011f:.0045f))u=k==8?.85f:.5f;for(int c=0;c<3;c++)RS[2][i+1][c]=RS[2][i][c]+u*(c==0?.5f:c==1?.56f:.6f);RS[2][i+1][3]=RS[2][i][3]+u;}}
static void init(){uint64_t s=7;for(int i=0;i<4096;i++){s=s*16807%2147483647;HT[i]=s/2147483647.f;}for(int i=0;i<=8192;i++)GM[i]=lroundf(255*powf(i/8192.f,.82f));
 for(int l=0;l<LN;l++)for(int i=0;i<TW;i++){float a=i*2*PI/TW,c=cosf(a),q=sinf(a);RT[l*TW+i]=255*cl(.62f+.2f*ss(.2f,.8f,n3(c*5+9,q*5+9,l*.9f+1))+.16f*ss(.7f,.85f,n3(c*15+20,q*15+20,l*5.1f+1)));}mappe();}

// ---- solar system: real positions for today, true orbit distances; planet sizes follow one rule (km^0.29) that keeps their order but softens the differences ----
#define F 420.f
#define NS 3600
#define DEG (PI/180)
static float sdir[NS][5],neb[65][129][2],LV[3],VM[3][3],Y0_,DCAM,ax[8][3][3],pos[8][3];
static inline void tov(const float*w,float*v){for(int k=0;k<3;k++)v[k]=VM[k][0]*w[0]+VM[k][1]*w[1]+VM[k][2]*w[2];}
static void nrm(float*v){float l=1/sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);v[0]*=l;v[1]*=l;v[2]*=l;}
static void crs(const float*a,const float*b,float*c){c[0]=a[1]*b[2]-a[2]*b[1];c[1]=a[2]*b[0]-a[0]*b[2];c[2]=a[0]*b[1]-a[1]*b[0];}
static float corta(float r){return r;}
static double secoli(){const char*t=getenv("LUNATOUCH_DATE");return((t?atof(t):time(0))/86400.-10957.5)/36525.;}
static double dist(int n,double nu){const Skin*S=&SK[n];return S->a*(1-S->e*S->e)/(1+S->e*cos(nu));}
static double vera(int n){const Skin*S=&SK[n];double M=fmod(S->L-S->w+S->Lc*secoli(),360)*M_PI/180,e=S->e,E=M;for(int i=0;i<6;i++)E-=(E-e*sin(E)-M)/(1-e*cos(E));return 2*atan2(sqrt(1+e)*sin(E/2),sqrt(1-e)*cos(E/2));}
static void punto(int n,double nu,float*p){double r=corta(dist(n,nu)),t=nu+SK[n].w*M_PI/180;p[0]=r*cos(t);p[1]=0;p[2]=-r*sin(t);}
static void view(){float y=Y0_+yaw,cy=cosf(y),sy=sinf(y),c=cosf(el),n=sinf(el),cr=cosf(ROLL),sr=sinf(ROLL);for(int k=0;k<3;k++){float X=k==0,Y=k==1,Z=k==2,A=X*cy+Z*sy,P=Z*cy-X*sy,B=Y*c-P*n;VM[2][k]=Y*n+P*c;VM[0][k]=A*cr+B*sr;VM[1][k]=B*cr-A*sr;}}
static void space(){uint64_t s=99;
 #define R_ ({s=s*16807%2147483647;s/2147483647.0;})
 for(int n=0;n<NS;n++){float z=2*R_-1,a=2*PI*R_,q=sqrtf(1-z*z);sdir[n][0]=q*cosf(a);sdir[n][1]=z;sdir[n][2]=q*sinf(a);sdir[n][3]=powf(R_,3);sdir[n][4]=R_;}
 for(int j=0;j<65;j++)for(int i=0;i<129;i++){float la=PI*(.5f-j/64.f),lo=2*PI*(i&127)/128,x=cosf(la)*cosf(lo)*1.5f,y=sinf(la)*1.5f,z=cosf(la)*sinf(lo)*1.5f;neb[j][i][0]=powf(fb(x+9,y+9,z+2),4)*3;neb[j][i][1]=powf(fb(x+4,y+4,z+7),4)*3;}
 // real axes: from the north pole (equatorial) to the ecliptic
 for(int n=0;n<8;n++){float a=SK[n].ra*DEG,d=SK[n].de*DEG,ce=cosf(23.4393f*DEG),se=sinf(23.4393f*DEG),x=cosf(d)*cosf(a),y=cosf(d)*sinf(a),z=sinf(d),*P=ax[n][1],f[3]={0,0,1};P[0]=x;P[1]=z*ce-y*se;P[2]=-(y*ce+z*se);nrm(P);crs(P,f,ax[n][0]);nrm(ax[n][0]);crs(ax[n][0],P,ax[n][2]);}}
static void light(){float w[3]={-pos[sk][0],0,-pos[sk][2]},v[3];tov(w,v);nrm(v);float h=hypotf(v[0],v[1]),t=acosf(v[2]<-1?-1:v[2]>1?1:v[2])*.48f;if(h<1e-4f)h=1e-4f;LV[0]=v[0]/h*sinf(t);LV[1]=v[1]/h*sinf(t);LV[2]=cosf(t);}
// world to screen: x, y and depth
static inline void proj(const float*w,float*o){float r[3]={w[0]-pos[sk][0],w[1]-pos[sk][1],w[2]-pos[sk][2]},v[3];tov(r,v);o[2]=DCAM-v[2];float q=F/fmaxf(o[2],1e-3f);o[0]=CX+v[0]*q;o[1]=CY-v[1]*q;}
static inline void dot(float x,float y,const float*c,float f,int st){if(st>1){int i=(int)x&~1,j=(int)y&~1;if(i<0||j<0||i>=W||j>=H)return;float*o=stars[j*W+i];for(int k=0;k<3;k++)o[k]+=c[k]*f;return;}
 x-=.5f;y-=.5f;int i=floorf(x),j=floorf(y);if(i<0||j<0||i>=W-1||j>=H-1)return;float a=x-i,b=y-j;for(int k=0;k<4;k++){float w=((k&1)?a:1-a)*((k>>1)?b:1-b)*f,*o=stars[(j+(k>>1))*W+i+(k&1)];for(int c_=0;c_<3;c_++)o[c_]+=c[c_]*w;}}
#define LIN(v) ({float qq_=(v)/255.f;qq_*(.55f+.45f*qq_);})
static void sky(int st){const Skin*S=&SK[sk];for(int n=0;n<8;n++)punto(n,vera(n),pos[n]);float D0=hypotf(pos[sk][0],pos[sk][2]);DCAM=.4f*D0;Y0_=-(atan2f(-pos[sk][2],pos[sk][0])+DELTA)-PI/2;view();light();
 float zero[3]={0},su[3];proj(zero,su);int son=su[2]>.1f*DCAM;float sx=su[0],sy=su[1],sr=fminf(30,fmaxf(7,13*powf(2/su[2],.35f)));
 static float g[H/8+1][W/8+1][3];
 for(int j=0;j<=H/8;j++)for(int i=0;i<=W/8;i++){float a=(i*8-CX)/F,b=(CY-j*8)/F,l=1/sqrtf(a*a+b*b+1),x=l*(VM[0][0]*a+VM[1][0]*b-VM[2][0]),y=l*(VM[0][1]*a+VM[1][1]*b-VM[2][1]),z=l*(VM[0][2]*a+VM[1][2]*b-VM[2][2]);
  float u=(atan2f(z,x)/(2*PI)+1)*128,v=(.5f-asinf(y<-1?-1:y>1?1:y)/PI)*64;int J=v;if(J>63)J=63;float fv=v-J;int I=floorf(u);float fu=u-I;I&=127;float p=(neb[J][I][0]*(1-fu)+neb[J][I+1][0]*fu)*(1-fv)+(neb[J+1][I][0]*(1-fu)+neb[J+1][I+1][0]*fu)*fv,q=(neb[J][I][1]*(1-fu)+neb[J][I+1][1]*fu)*(1-fv)+(neb[J+1][I][1]*(1-fu)+neb[J+1][I+1][1]*fu)*fv;
  float*c=g[j][i];c[0]=.006f+S->n0.r*p+S->n1.r*q;c[1]=.008f+S->n0.g*p+S->n1.g*q;c[2]=.02f+S->n0.b*p+S->n1.b*q;if(son){float h=.13f*expf(-hypotf(i*8-sx,j*8-sy)/95);c[0]+=h;c[1]+=h*.7f;c[2]+=h*.4f;}}
 for(int j=0;j<H;j+=st){int J=j>>3;float v=(j&7)/8.f;for(int i=0;i<W;i+=st){int I=i>>3;float u=(i&7)/8.f,a=(1-u)*(1-v),b=u*(1-v),c=(1-u)*v,d=u*v,*o=stars[j*W+i];for(int k=0;k<3;k++)o[k]=g[J][I][k]*a+g[J][I+1][k]*b+g[J+1][I][k]*c+g[J+1][I+1][k]*d;}}
 for(int n=0;n<NS;n++){float v[3];tov(sdir[n],v);if(v[2]>-.25f)continue;float x=CX+F*v[0]/-v[2],y=CY-F*v[1]/-v[2],m=sdir[n][3],t=sdir[n][4];if(x<1||y<1||x>=W-1||y>=H-1)continue;float c[3]={.7f+.3f*t,.85f,1-.3f*t};dot(x,y,c,(.15f+m)*1.25f,st);}
 // real elliptical orbits; the one of the foreground planet is brighter and runs through its centre
 for(int n=0;n<8;n++){static float P[8][361][3];static int fatto;if(!fatto){for(int m=0;m<8;m++)for(int i=0;i<=360;i++)punto(m,i*M_PI/180,P[m][i]);fatto=1;}
  float a[3],b[3];proj(P[n][0],a);for(int i=1;i<=360;i++,memcpy(a,b,12)){proj(P[n][i],b);if(a[2]<.12f*DCAM||b[2]<.12f*DCAM||(a[0]<0&&b[0]<0)||(a[1]<0&&b[1]<0)||(a[0]>W&&b[0]>W)||(a[1]>H&&b[1]>H))continue;
   float L=hypotf(b[0]-a[0],b[1]-a[1]);int k=L/st+1;if(k>3000)continue;float f=(n==sk?.5f:.11f)*fminf(1,L/st/k+.15f);V4 q=S->atm;float c[3]={.55f,.7f,1};if(n==sk){c[0]=.5f+.5f*q.r;c[1]=.5f+.5f*q.g;c[2]=.5f+.5f*q.b;}for(int t=0;t<k;t++){float u=(t+.5f)/k;dot(a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,c,f,st);}}}
 if(son&&sx>-200&&sx<W+200&&sy>-200&&sy<H+200){int R=130;for(int j=((int)sy-R)&~1;j<sy+R;j+=st)if(j>=0&&j<H)for(int i=((int)sx-R)&~1;i<sx+R;i+=st)if(i>=0&&i<W){float dx=i+.5f-sx,dy=j+.5f-sy,m=hypotf(dx,dy);if(m>R)continue;float e=ss(R,R*.5f,m),h=(.8f*expf(-fmaxf(m-sr,0)/7)+.28f*expf(-m/28))*e,k=cl(sr-m+.5f),*o=stars[j*W+i];
   float A=dx/sr,B=-dy/sr,z=sqrtf(fmaxf(0,1-A*A-B*B)),c[3]={1,.8f,.5f};if(k>0){int u=(int)((atan2f(z,A)/(2*PI)+1)*256)&255,v=(.5f-asinf(B<-1?-1:B>1?1:B)/PI)*128;uint8_t*q=pt[8][v>127?127:v][u];float l=asinf(B<-1?-1:B>1?1:B)*sr/4,w=.8f+.4f*fabsf(l-floorf(l)-.5f)*2;for(int n=0;n<3;n++)c[n]=(LIN(q[n])*.75f+(n==0?.5f:n==1?.34f:.12f))*w*(.75f+.3f*z);}
   o[0]=(o[0]+h)*(1-k)+k*c[0]*1.15f;o[1]=(o[1]+h*.74f)*(1-k)+k*c[1]*1.1f;o[2]=(o[2]+h*.4f)*(1-k)+k*c[2];}}
 int od[7],m=0;float pp[8][3];for(int n=0;n<8;n++){proj(pos[n],pp[n]);if(n!=sk)od[m++]=n;}for(int a=0;a<7;a++)for(int b=a+1;b<7;b++)if(pp[od[b]][2]>pp[od[a]][2]){int t=od[a];od[a]=od[b];od[b]=t;}
 for(int q_=0;q_<7;q_++){int n=od[q_];float*p=pp[n],x=p[0],y=p[1];if(p[2]<.8f*DCAM)continue;const Skin*T=&SK[n];float vis=ss(.8f,1.1f,p[2]/DCAM),R=fminf(30,fmaxf(2.2f,6*powf(T->km/6371,.45f)*powf(3/p[2],.3f))),w[3]={-pos[n][0],0,-pos[n][2]},L[3],X[3],Pn[3],Z[3];tov(w,L);nrm(L);tov(ax[n][0],X);tov(ax[n][1],Pn);tov(ax[n][2],Z);
  int t=T->anelli;float ex=t?RE[t]:1,nz=fabsf(Pn[2])<.04f?(Pn[2]<0?-.04f:.04f):Pn[2];int B_=R*ex+2;if(x<-B_||y<-B_||x>W+B_||y>H+B_)continue;float lc=fmaxf(1.6f*st,R/7);
  for(int j=((int)y-B_)&~1;j<y+B_;j+=st)if(j>=0&&j<H)for(int i=((int)x-B_)&~1;i<x+B_;i+=st)if(i>=0&&i<W){float a=(i+.5f*st-x)/R,b=(y-j-.5f*st)/R,q=a*a+b*b;if(q>(ex+.3f)*(ex+.3f))continue;float mm=sqrtf(q),z=q<1?sqrtf(1-q):0,*o=stars[j*W+i],K=cl((1-mm)*R/st+.5f)*vis,rc[4]={0};int fr=0;
   if(t){float s=-(Pn[0]*a+Pn[1]*b)/nz,r=sqrtf(q+s*s);fr=s>0;ringat(t,r,fminf(.3f,.6f*st/R*(fabsf(s)/(r*fabsf(nz))+1)),rc);if(t==1){for(int c=0;c<4;c++)rc[c]*=vis;}else for(int c=0;c<4;c++)rc[c]*=.8f*vis;}
   #define AN for(int c=0;c<3;c++)o[c]=o[c]*(1-rc[3])+rc[c];
   if(rc[3]>0&&(!fr||q>=1)){AN}
   if(K>0){float A=X[0]*a+X[1]*b+X[2]*z,Py=Pn[0]*a+Pn[1]*b+Pn[2]*z,Pz=Z[0]*a+Z[1]*b+Z[2]*z;Py=Py<-1?-1:Py>1?1:Py;float la=asinf(Py);int u=(int)((atan2f(Pz,A)/(2*PI)+1)*256)&255,v=(.5f-la/PI)*128;uint8_t*c=pt[n][v>127?127:v][u];float l=la*R/lc,k=R>6?.86f+.28f*fabsf(l-floorf(l)-.5f)*2:1,d=(ss(-.12f,1,a*L[0]+b*L[1]+z*L[2])*1.3f+.11f)*k,f=(1-z)*(1-z)*d*.6f,at[3]={T->atm.r,T->atm.g,T->atm.b};for(int e=0;e<3;e++)o[e]=o[e]*(1-K)+(LIN(c[e])*d+at[e]*f)*K;}
   if(rc[3]>0&&fr&&q<1){AN}}}}

// loads a planet map; 'tick' is called now and then so that the picture keeps moving
static uint32_t*mkt;
static void make(int n,uint32_t*t,void(*tick)(void)){for(int k=0;k<8;k++){if(pread(mfd,raw+k*sizeof raw/8,sizeof raw/8,(off_t)n*sizeof raw+k*sizeof raw/8)<0){}if(tick)tick();if(quit)return;}
 for(int j=0;j<TH;j++){float y=(j-.5f)/2;if(y<0)y=0;if(y>511)y=511;int J=y,J1=J<511?J+1:511,v=(y-J)*256;for(int i=0;i<TW;i++){int I=i>>1,u=(i&1)*128,I1=(I+1)&1023;const uint8_t*a=raw+(J*1024+I)*3,*b=raw+(J*1024+I1)*3,*c=raw+(J1*1024+I)*3,*d=raw+(J1*1024+I1)*3;uint32_t o=0;for(int k=0;k<3;k++)o|=(uint32_t)(((a[k]*(256-u)+b[k]*u)*(256-v)+(c[k]*(256-u)+d[k]*u)*v)>>16)<<(8*k);t[j*TW+i]=o;}if(tick&&!(j&15))tick();}}
// Moon: real direction, face and phase; the distance is shortened (the real one is 60 Earth radii)
#define ML 150
static uint32_t MO[ML*ML],MC[ML*ML];static uint8_t MA[ML*ML];static int mn;static float lun[3];
static void lunadir(){double T=secoli();
 #define SI(a,b) sin(fmod((a)+(b)*T,360)*M_PI/180)
 double l=218.32+481267.881*T+6.29*SI(135.,477198.87)-1.27*SI(259.3,-413335.36)+.66*SI(235.7,890534.22)+.21*SI(269.9,954397.74)-.19*SI(357.5,35999.05)-.11*SI(186.5,966404.03),b=5.13*SI(93.3,483202.02)+.28*SI(228.2,960400.89)-.28*SI(318.3,6003.15)-.17*SI(217.6,-407332.21);
 l=fmod(l,360)*M_PI/180;b*=M_PI/180;lun[0]=cos(b)*cos(l);lun[1]=sin(b);lun[2]=-cos(b)*sin(l);}
static void lunafai(){mn=0;if(sk!=2)return;lunadir();float d[3],R=RP*.273f,x,y,e1[3],e2[3],p[3],n[3]={0,1,0},k=-lun[1];tov(lun,d);x=CX+1.5f*RP*d[0];y=CY-1.5f*RP*d[1];
 float w1[3]={-lun[0],-lun[1],-lun[2]},wp[3],w2[3];for(int c=0;c<3;c++)wp[c]=n[c]-k*w1[c];nrm(wp);crs(w1,wp,w2);tov(w1,e1);tov(wp,p);tov(w2,e2);
 for(int j=y-R-1;j<=y+R+1;j++)if(j>=0&&j<H)for(int i=x-R-1;i<=x+R+1;i++)if(i>=0&&i<W&&mn<ML*ML){float a=(i+.5f-x)/R,b=(y-j-.5f)/R,m=hypotf(a,b),K=cl((1-m)*R+.5f);if(K<=0)continue;if(d[2]<0)K*=1-cl((1-hypotf(i+.5f-CX,j+.5f-CY)/RP)*RP+.5f);if(K<=0)continue;
  float z=m<1?sqrtf(1-m*m):0,A=a*e1[0]+b*e1[1]+z*e1[2],Py=a*p[0]+b*p[1]+z*p[2],Pz=a*e2[0]+b*e2[1]+z*e2[2];Py=Py<-1?-1:Py>1?1:Py;float la=asinf(Py),l=la*R/5,g=(l-floorf(l)-.5f)*ss(.08f,.5f,z),gf=g*.75f,nl=sqrtf(1+2*Py*gf+gf*gf),Ly=p[0]*LV[0]+p[1]*LV[1]+p[2]*LV[2],q=(a*LV[0]+b*LV[1]+z*LV[2]+gf*Ly)/nl,li=(ss(-.08f,1,q)*1.3f+.02f)*(.75f+.25f*ss(.5f,.34f,fabsf(g)));
  int u=(int)((atan2f(Pz,A)/(2*PI)+1)*512)&511,v=(.5f-la/PI)*256;uint8_t*c=pl_[v>255?255:v][u];int s=256*powf(fminf(li,1),.82f);MO[mn]=j*W+i;MC[mn]=(uint32_t)(c[0]*s>>8)|(uint32_t)(c[1]*s>>8)<<8|(uint32_t)(c[2]*s>>8)<<16;MA[mn++]=255*K;}}
static void luna(){for(int k=0;k<mn;k++){uint32_t*o=&cmp[MO[k]],a=*o,b=MC[k];int f=MA[k]+(MA[k]>>7);*o=((((b&0xff00ff)*f+(a&0xff00ff)*(256-f))>>8)&0xff00ff)|((((b&0xff00)*f+(a&0xff00)*(256-f))>>8)&0xff00);}}
static void build(int st){sky(st);lunafai();rn=0;const Skin*S=&SK[sk];const int t=S->anelli;float X[3],P[3],Z[3];tov(ax[sk][0],X);tov(ax[sk][1],P);tov(ax[sk][2],Z);
 const float LX=LV[0],LY=LV[1],LZ=LV[2],Ly=P[0]*LX+P[1]*LY+P[2]*LZ,nz=fabsf(P[2])<.02f?(P[2]<0?-.02f:.02f):P[2],dw=1.f/RP,ln=RP/5.8f,r0=t?RI[t]:9,r1=t?RE[t]:9;
 memset(isP,0,N);
 for(int j=0;j<H;j+=st)for(int i=0;i<W;i+=st){int o=j*W+i;float a=(i+.5f*st-CX)/RP,b=(CY-j-.5f*st)/RP,c0=stars[o][0],c1=stars[o][1],c2=stars[o][2],q=a*a+b*b,m=sqrtf(q);
  if(m<1.9f){float e=expf(-fmaxf(m-1,0)*8)*.36f*ss(-.9f,.7f,(a*LX+b*LY)/(m>0?m:1));c0+=S->atm.r*e;c1+=S->atm.g*e;c2+=S->atm.b*e;}
  float z=q<1?sqrtf(1-q):0,ra=0,k0=0,k1=0,k2=0,ang=0;int rl=0;
  if(t&&q<(r1+.05f)*(r1+.05f)){float s=-(P[0]*a+P[1]*b)/nz,r=sqrtf(q+s*s);if(r>r0-.03f&&r<r1+.03f&&!(q<1&&s<z)){float rc[4],pw=dw*fminf(12,fabsf(s)/(r*fabsf(nz))+1);ringat(t,r,pw*.6f,rc);{float k=1-.8f*ss(400,300,i)*ss(215,150,j);for(int c=0;c<4;c++)rc[c]*=k;}ra=rc[3];
   if(ra>.004f){float rr=(r-r0)*RN;rl=rr<0?0:rr>LN-1?LN-1:(int)rr;float g=rr+9-floorf(rr+9)-.5f,tb=sqrtf(fmaxf(0,1-4*g*g)),tu=tb+(.78f-tb)*cl(pw*RN*1.3f-.5f),pl=a*LX+b*LY+s*LZ,p1=a-pl*LX,p2=b-pl*LY,p3=s-pl*LZ,dl=sqrtf(p1*p1+p2*p2+p3*p3),sh=pl<0?.05f+.95f*ss(.97f,1.03f,dl):1,hl=powf(fmaxf(0,(a*LX+b*LY+s*(LZ+.6f))/r*.8f),6)*.3f*tu*sh*ra,f=(.3f+.85f*tu)*sh;if(t==2)f=1.1f*sh;k0=rc[0]*f+hl;k1=rc[1]*f+hl*.95f;k2=rc[2]*f+hl*.88f;ang=atan2f(Z[0]*a+Z[1]*b+Z[2]*s,X[0]*a+X[1]*b+X[2]*s);}}}
  float ed=cl((1-m)*RP+.5f);uint32_t bg=gm(c0*(1-ra))|gm(c1*(1-ra))<<8|gm(c2*(1-ra))<<16,ad=0;uint16_t u_=0,v_=0,s_=0;
  if(ed>0){float A=X[0]*a+X[1]*b+X[2]*z,Py=P[0]*a+P[1]*b+P[2]*z,Pz=Z[0]*a+Z[1]*b+Z[2]*z;Py=Py<-1?-1:Py>1?1:Py;float la=asinf(Py),lr=la*ln,g=(lr-floorf(lr)-.5f)*ss(.08f,.5f,z),gf=g*.75f,nl=sqrtf(1+2*Py*gf+gf*gf),pL=a*LX+b*LY+z*LZ,ndl=(pL+gf*Ly)/nl,df=ss(-.12f,1,ndl),sd=0,k=fabsf(Ly)>1e-3f?-Py/Ly:-1;
   if(t&&k>0){float h1=a+LX*k,h2=b+LY*k,h3=z+LZ*k,h[4];ringat(t,sqrtf(h1*h1+h2*h2+h3*h3),.012f,h);sd=h[3]*.65f;}
   float li=(df*1.3f*(1-sd)+.018f)*(.72f+.28f*ss(.5f,.34f,fabsf(g))),nv=(z+gf*P[2])/nl,rv=powf(fmaxf(0,2*ndl*nv-LZ),30)*.2f*(1-sd),fr=(1-z)*(1-z)*(1-z)*df*.9f,w=(1-ra)*ed,e=1-ed;
   u_=(int)((atan2f(Pz,A)/(2*PI)+1)*TW)&(TW-1);int vv=(.5f-la/PI)*TH;v_=vv>TH-1?TH-1:vv<0?0:vv;int s1=lroundf(256*powf(fminf(li,1),.82f)*w);s_=s1>255?255:s1;
   ad=(gm((rv+S->atm.r*fr)*w)+(int)((bg&255)*e))|(uint32_t)(gm((rv+S->atm.g*fr)*w)+(int)((bg>>8&255)*e))<<8|(uint32_t)(gm((rv+S->atm.b*fr)*w)+(int)((bg>>16&255)*e))<<16|1u<<24;}
  uint16_t ru=0;uint32_t rc=0;if(ra>.004f){ru=(int)((ang/(2*PI)+1)*TW)&(TW-1);rc=gm(k0)|gm(k1)<<8|gm(k2)<<16;}
  for(int J=j;J<j+st&&J<H;J++)for(int I=i;I<i+st&&I<W;I++){int O=J*W+I;bgp[O]=bg;if(I>=X0&&J>=Y0){int d=(J-Y0)*D+I-X0;AD[d]=ad;U[d]=u_;V[d]=v_;SH[d]=s_;isP[O]=ad!=0;}if(ra>.004f){RO[rn]=O;RU[rn]=ru;RL[rn]=rl;RC[rn++]=rc;}}}
 memcpy(px,bgp,sizeof px);}
static inline uint32_t add3(unsigned r,unsigned g,unsigned b){return(r>255?255:r)|(g>255?255:g)<<8|(b>255?255:b)<<16;}
static int turn(float a){float f=a/(2*PI);return(int)((f-floorf(f))*TW)&(TW-1);}
static void planet(){int f=turn(spin);for(int j=0;j<DH;j++){int d=j*D;uint32_t*o=px+(j+Y0)*W+X0;for(int i=0;i<D;i++,d++,o++){uint32_t a=AD[d];if(!a)continue;uint32_t c=tex[V[d]*TW+((U[d]+f)&(TW-1))];int s=SH[d]&255;*o=add3(((c&255)*s>>8)+(a&255),((c>>8&255)*s>>8)+(a>>8&255),((c>>16&255)*s>>8)+(a>>16&255));}}}
static void rings(){int LO[LN];for(int l=0;l<LN;l++)LO[l]=turn(rs*LS[l]);
 for(int k=0;k<rn;k++){uint32_t o=RO[k],b=isP[o]?px[o]:bgp[o],c=RC[k];int l=RL[k];unsigned m=RT[l*TW+((RU[k]+LO[l])&(TW-1))]*320>>8;px[o]=add3(((c&255)*m>>8)+(b&255),((c>>8&255)*m>>8)+(b>>8&255),((c>>16&255)*m>>8)+(b>>16&255));}}
// text: prepared once a minute, with its soft shadow
#define CW 480
#define CH 200
static float ta[2][CH][CW],sh1[CH][CW];static uint16_t cm[CH][CW];static uint32_t ca[CH][CW];static int cmin=-1,csk=-1;
static void text(const Gl*g,int n,const char*s,float x,int y,float(*t)[CW]){while(*s){unsigned c=(uint8_t)*s++;if((c&0xE0)==0xC0)c=(c&31)<<6|((uint8_t)*s++&63);for(int i=0;i<n;i++)if(g[i].c==c){int X=lroundf(x)+g[i].x,Yy=y+g[i].y;for(int b=0;b<g[i].h;b++)for(int a=0;a<g[i].w;a++){float v=GD[g[i].o+b*g[i].w+a]/255.f;int P=X+a,Qy=Yy+b;if(P>=0&&P<CW&&Qy>=0&&Qy<CH&&v>t[Qy][P])t[Qy][P]=v;}x+=g[i].adv;break;}}}
static struct tm TM;
static int rot;
static const Lingua*lin=LING;
// language: from the HelixScreen settings, then the system; English if it is not one of ours
static void lingua(){char b[8]="";const char*e=getenv("LUNATOUCH_LANG"),*f=getenv("LUNATOUCH_HELIX_SETTINGS");if(e)snprintf(b,8,"%s",e);else{FILE*q=fopen(f?f:"/etc/lunatouch/none","r");char l[512],*p;while(q&&!*b&&fgets(l,512,q))if((p=strstr(l,"\"language\"")))sscanf(p+10," : \"%7[^\"]",b);if(q)fclose(q);if(!*b&&(e=getenv("LANG")))snprintf(b,8,"%s",e);}
 e=getenv("LUNATOUCH_ROTATE");if(e)rot=atoi(e)!=0;else{FILE*q=fopen(f?f:"/etc/lunatouch/none","r");char l[512],*p;while(q&&fgets(l,512,q))if((p=strstr(l,"\"rotate\""))){rot=atoi(p+9)==180;break;}if(q)fclose(q);}
 const Lingua*o=lin;lin=&LING[1];for(unsigned i=0;i<sizeof LING/sizeof*LING;i++)if(!strncmp(b,LING[i].id,2))lin=&LING[i];if(o!=lin)cmin=-1;}
static void clockbox(){time_t t=time(0);localtime_r(&t,&TM);if(TM.tm_min==cmin&&csk==sk)return;cmin=TM.tm_min;csk=sk;
 char a[16],b[128],k_[24];snprintf(a,16,"%02d:%02d",TM.tm_hour%24,TM.tm_min%60);snprintf(b,128,lin->data,lin->g[TM.tm_wday],TM.tm_mday,lin->m[TM.tm_mon]);memset(ta,0,sizeof ta);
 text(GB,sizeof GB/sizeof*GB,a,30,112,ta[0]);text(GS,sizeof GS/sizeof*GS,b,38,152,ta[1]);{int r=lround(dist(sk,vera(sk))*149.5979);if(r<1000)snprintf(k_,24,"%d",r);else snprintf(k_,24,"%d%s%03d",r/1000,lin->mila,r%1000);snprintf(b,128,lin->km,lin->p[sk],k_);text(GT,sizeof GT/sizeof*GT,b,38,182,ta[1]);}
 float k[25];for(int i=0;i<25;i++)k[i]=expf(-(i-12)*(i-12)/50.f)/12.533f;
 for(int y=0;y<CH;y++)for(int x=0;x<CW;x++){float s=0;for(int i=0;i<25;i++){int X=x+i-12;if(X>=0&&X<CW)s+=k[i]*cl(ta[0][y][X]+ta[1][y][X]);}sh1[y][x]=s;}
 for(int y=0;y<CH;y++)for(int x=0;x<CW;x++){float s=0;for(int i=0;i<25;i++){int Y=y+i-12;if(Y>=0&&Y<CH)s+=k[i]*sh1[Y][x];}float p=ta[0][y][x],q=ta[1][y][x];V4 d=SK[sk].date;cm[y][x]=256*(1-s*.55f)*(1-p)*(1-q);ca[y][x]=add3(243*p+d.r*q,247*p+d.g*q,248*p+d.b*q);}}
static void clockdraw(){for(int y=0;y<CH;y++)for(int x=0;x<CW;x++){int m=cm[y][x];if(m==256)continue;uint32_t*o=&cmp[y*W+x],p=*o,a=ca[y][x];*o=add3(((p&255)*m>>8)+(a&255),((p>>8&255)*m>>8)+(a>>8&255),((p>>16&255)*m>>8)+(a>>16&255));}}
static void ingranaggio();
static void frame(){planet();rings();memcpy(cmp,px,sizeof px);luna();
 if(fade>0){int f=256*fade*fade*(3-2*fade);for(int i=0;i<N;i++){uint32_t a=old[i],b=cmp[i];cmp[i]=((((a&0xff00ff)*f+(b&0xff00ff)*(256-f))>>8)&0xff00ff)|((((a&0xff00)*f+(b&0xff00)*(256-f))>>8)&0xff00);}}
 clockbox();clockdraw();ingranaggio();}
// the side facing us right now: IAU prime meridian angle
static float faccia(int n){static const double Q[8][2]={{329.5988,6.1385108},{160.2,-1.4813688},{190.147,360.9856235},{176.63,350.89198226},{284.95,870.536},{38.9,810.7939024},{203.81,-501.1600928},{249.978,541.1397757}};
 double w=fmod(Q[n][0]+Q[n][1]*secoli()*36525,360)*M_PI/180;float a=(SK[n].ra+90)*DEG,ce=cosf(23.4393f*DEG),se=sinf(23.4393f*DEG),x=cosf(a),y=sinf(a),N_[3]={x,-y*se,-y*ce},K[3],m[3];crs(ax[n][1],N_,K);for(int c=0;c<3;c++)m[c]=N_[c]*cosf(w)+K[c]*sinf(w);
 return PI-atan2f(m[0]*ax[n][2][0]+m[1]*ax[n][2][1]+m[2]*ax[n][2][2],m[0]*ax[n][0][0]+m[1]*ax[n][0][1]+m[2]*ax[n][0][2]);}
static void fronte(){spin=faccia(sk);}
static void dress(int n){sk=n;float e0=EL0;EL0=VE[n]+VL;EL0=EL0>1.4f?1.4f:EL0<-1.2f?-1.2f:EL0;DELTA=VD[n];el+=EL0-e0;RP=135*powf(SK[n].km/6371,.29f);RN=RP/5.6f;vs=SK[n].giro;int t=SK[n].anelli;for(int l=0;l<LN;l++)LS[l]=powf(1.4f/((t?RI[t]:1)+(l+.5f)/RN),1.5f)*1.25f;build(1);fronte();}

// ---- display (DRM) ----
struct cd{uint32_t h,w,bpp,flags,handle,pitch;uint64_t size;};struct md{uint32_t handle,pad;uint64_t off;};struct fbc{uint32_t id,w,h,pitch,bpp,depth,handle;};
struct sp{uint32_t plane,crtc,fb,flags;int32_t x,y;uint32_t w,h,sx,sy,sh,sw;};struct gpr{uint64_t ptr;uint32_t n;};struct gp{uint32_t plane,crtc,fb,poss,gamma,nf;uint64_t ptr;};
struct res{uint64_t f,c,k,e;uint32_t nf,nc,nk,ne,a,b,c1,d;};
#define IO(n,t) _IOWR('d',n,t)
#define STATO "/run/lunatouch.state"
static int dfd=-1,pidfd=-1;static uint32_t plane,crtc,fbid[2],hnd[2],*map[2];static int cur,shown;
static int helix(){DIR*d=opendir("/proc");struct dirent*e;int r=0;if(!d)return 0;while(!r&&(e=readdir(d))){int p=atoi(e->d_name);if(!p)continue;char f[64],b[32]="";snprintf(f,64,"/proc/%d/comm",p);FILE*q=fopen(f,"r");if(q){if(fgets(b,32,q)&&!strcmp(b,"helix-screen\n"))r=p;fclose(q);}}closedir(d);return r;}
static int setp(uint32_t pl,uint32_t fb){struct sp s={pl,fb?crtc:0,fb,0,0,0,W,H,0,0,H<<16,W<<16};if(!fb)s.w=s.h=s.sw=s.sh=0;int r,n=0;while((r=ioctl(dfd,IO(0xB7,struct sp),&s))&&(errno==EINTR||errno==EBUSY)&&n++<40)usleep(2000);return r;}
static int ofd=-1,own;   // our own handle: stays open, but without control while hidden
static uint32_t fb0;   // HelixScreen image to put back
static int cerca(){uint32_t cr[8]={0},pl[32]={0};struct res r={0};r.c=(uintptr_t)cr;r.nc=8;if(ioctl(ofd,IO(0xA0,struct res),&r))return-1;crtc=cr[0];
 struct gpr q={(uintptr_t)pl,32};if(ioctl(ofd,IO(0xB5,struct gpr),&q))return-1;plane=fb0=0;for(unsigned i=0;i<q.n&&i<32;i++){struct gp a={0};a.plane=pl[i];if(!ioctl(ofd,IO(0xB6,struct gp),&a)&&a.crtc==crtc&&a.fb){plane=pl[i];fb0=a.fb;return 0;}}return-1;}
static int prova(int g){dfd=g;if(!setp(plane,fb0))return 0;dfd=-1;return-1;}
static void apri(){if(ofd<0){ofd=open("/dev/dri/card0",O_RDWR|O_CLOEXEC);if(ofd>=0){uint64_t cap[2]={2,1};ioctl(ofd,_IOW('d',0x0d,uint64_t[2]),cap);ioctl(ofd,_IO('d',0x1f));}}}
static int steal(){int p=helix();if(!p)return-1;apri();own=0;if(ofd<0||cerca())return-1;
 if(ofd>=0&&!ioctl(ofd,_IO('d',0x1e))){if(!prova(ofd)){own=1;pidfd=syscall(434,p,0);return 0;}ioctl(ofd,_IO('d',0x1f));}
 pidfd=syscall(434,p,0);if(pidfd<0)return-1;char f[64];snprintf(f,64,"/proc/%d/fd",p);DIR*d=opendir(f);struct dirent*e;
 while(d&&(e=readdir(d))){char l[400],t[64]={0};snprintf(l,400,"%s/%s",f,e->d_name);if(readlink(l,t,63)<0||strcmp(t,"/dev/dri/card0"))continue;int g=syscall(438,pidfd,atoi(e->d_name),0);if(g<0)continue;dfd=g;
  if(!prova(g))break;close(g);}
 if(d)closedir(d);if(dfd<0){close(pidfd);pidfd=-1;return-1;}return 0;}
static void drop(){if(dfd>=0){if(shown&&setp(plane,fb0))fprintf(stderr,"restore: %s\n",strerror(errno));for(int k=0;k<2;k++){if(fbid[k])ioctl(dfd,IO(0xAF,uint32_t),&fbid[k]);if(map[k])munmap(map[k],N*4);if(hnd[k])ioctl(dfd,IO(0xB4,uint32_t),&hnd[k]);fbid[k]=hnd[k]=0;map[k]=0;}if(own)ioctl(ofd,_IO('d',0x1f));else close(dfd);own=0;}if(pidfd>=0)close(pidfd);dfd=pidfd=-1;shown=0;unlink(STATO);}
static int take(){if(steal()){fprintf(stderr,"display not available\n");return-1;}
 for(int k=0;k<2;k++){struct cd c={H,W,32};if(ioctl(dfd,IO(0xB2,struct cd),&c))goto no;hnd[k]=c.handle;if(c.pitch!=W*4)goto no;struct fbc f={0,W,H,c.pitch,32,24,c.handle};if(ioctl(dfd,IO(0xAE,struct fbc),&f))goto no;fbid[k]=f.id;struct md m={c.handle};if(ioctl(dfd,IO(0xB3,struct md),&m))goto no;map[k]=mmap(0,N*4,PROT_WRITE|PROT_READ,MAP_SHARED,dfd,m.off);if(map[k]==MAP_FAILED){map[k]=0;goto no;}}
 FILE*q=fopen(STATO,"w");if(q){fprintf(q,"%u %u %u %u %u\n",fb0,fbid[0],fbid[1],hnd[0],hnd[1]);fclose(q);}return 0;
 no:fprintf(stderr,"buffer: %s\n",strerror(errno));drop();return-1;}
static int rot;
static int push(){cur^=1;uint32_t*o=map[cur];static uint32_t line[W];for(int j=0;j<H;j++){const uint32_t*s=cmp+(rot?H-1-j:j)*W;for(int i=0;i<W;i++){uint32_t p=s[rot?W-1-i:i];line[i]=(p&0xff00)|(p&255)<<16|(p>>16&255)|0xff000000u;}memcpy(o+j*W,line,W*4);}
 if(setp(plane,fbid[cur])){fprintf(stderr,"plane: %s\n",strerror(errno));return-1;}shown=1;return 0;}

// ---- touch ----
static int rot=1;   // 1 = upside down (180 degrees), as in the HelixScreen settings
static int tfd=-1,maxx=2048,maxy=2048;
// any touchscreen: absolute multitouch position plus BTN_TOUCH, direct input
static int test(const unsigned long*b,int k){return b[k/(8*sizeof*b)]>>k%(8*sizeof*b)&1;}
static int ismt(int g){unsigned long a[2]={0},p[2]={0};ioctl(g,EVIOCGBIT(EV_ABS,sizeof a),a);ioctl(g,EVIOCGPROP(sizeof p),p);return test(a,ABS_MT_POSITION_X)&&test(a,ABS_X)&&test(p,INPUT_PROP_DIRECT);}
static int topen(){const char*tv=getenv("LUNATOUCH_TOUCH");for(int i=0;i<16;i++){char f[32],n[80]="";snprintf(f,32,"/dev/input/event%d",i);int g=open(f,O_RDWR|O_NONBLOCK|O_CLOEXEC);if(g<0)continue;ioctl(g,EVIOCGNAME(79),n);if(tv?!strcmp(f,tv):ismt(g)){struct input_absinfo a;if(!ioctl(g,EVIOCGABS(ABS_X),&a)&&a.maximum)maxx=a.maximum;if(!ioctl(g,EVIOCGABS(ABS_Y),&a)&&a.maximum)maxy=a.maximum;if(!ioctl(g,EVIOCGRAB,1)){tfd=g;return 0;}}close(g);}return-1;}
static void ev(int t,int c,int v){struct input_event e;memset(&e,0,sizeof e);e.type=t;e.code=c;e.value=v;if(write(tfd,&e,sizeof e)<0){}}
// wake HelixScreen with a synthetic tap: while it sleeps it discards it, so nothing gets pressed
static void wake(){int x=maxx/2,y=maxy/2;ev(EV_ABS,ABS_MT_SLOT,0);ev(EV_ABS,ABS_MT_TRACKING_ID,7);ev(EV_ABS,ABS_MT_POSITION_X,x);ev(EV_ABS,ABS_MT_POSITION_Y,y);ev(EV_KEY,BTN_TOUCH,1);ev(EV_ABS,ABS_X,x);ev(EV_ABS,ABS_Y,y);ev(EV_SYN,SYN_REPORT,0);usleep(120000);ev(EV_ABS,ABS_MT_TRACKING_ID,-1);ev(EV_KEY,BTN_TOUCH,0);ev(EV_SYN,SYN_REPORT,0);}
static void tclose(int w){if(tfd<0)return;ioctl(tfd,EVIOCGRAB,0);if(w)wake();close(tfd);tfd=-1;}

// ---- main loop ----
static int menu;static void tocca(float,float);static void apri_menu();static void apply();static int forced,spegni;static int jfd=-1,resting,down,moved,rx,ry;static pid_t jp;static float lx,ly,sx,sy;static double downT,moveT,touchT;static int dirty;
static void sig(int s){if(s==SIGUSR1)force=1;else if(s==SIGUSR2)tapsig=1;else quit=1;}
static void journal(){int p[2];if(pipe2(p,O_CLOEXEC))exit(1);jp=fork();if(!jp){prctl(PR_SET_PDEATHSIG,SIGTERM);dup2(p[1],1);execlp("journalctl","journalctl","-f","-n0","-ocat","-uhelixscreen",(char*)0);_exit(1);}close(p[1]);jfd=p[0];fcntl(jfd,F_SETFL,O_NONBLOCK);}
static void readlog(){static char b[8192];static int n;int r;while((r=read(jfd,b+n,sizeof b-1-n))>0){n+=r;b[n]=0;char*s=b,*e;while((e=strchr(s,'\n'))){*e=0;static int prova_ui;if(strstr(s,"[ScreensaverManager] Started"))resting=prova_ui=1,forced=0;else if(strstr(s,"[ScreensaverManager] Stopped")){if(prova_ui)resting=prova_ui=0;}else if(strstr(s,"[DisplaySleep]")){prova_ui=0;if(strstr(s,"Display dimmed to")||strstr(s,"Screensaver started after"))resting=1,forced=0;else if(strstr(s,"Display woken")||strstr(s,"Startup:"))resting=spegni=0;else if(strstr(s,"Display sleeping"))resting=0,spegni=dfd>=0;}s=e+1;}n=strlen(s);memmove(b,s,n+1);if(n>8000)n=0;}if(r==0){fprintf(stderr,"journal closed\n");quit=1;}}
static void hide(int w){if(dfd>=0)fprintf(stderr,"hidden%s\n",w?" (touch)":"");drop();tclose(w&&!forced);forced=0;if(spegni){int f=open("/dev/fb0",O_RDWR|O_CLOEXEC);if(f>=0){int e=ioctl(f,0x4611,4);fprintf(stderr,"display off%s\n",e?" NO":"");close(f);}spegni=0;}resting=0;down=0;if(menu){menu=0;scrivi();vista();}}
static void touch(){struct input_event e;static float vx;while(tfd>=0&&read(tfd,&e,sizeof e)==sizeof e){if(e.type==EV_ABS){if(e.code==ABS_X)rx=e.value;else if(e.code==ABS_Y)ry=e.value;continue;}if(e.type==EV_KEY&&e.code==BTN_TOUCH){if(e.value)down=-1;else if(down){double t=now();int tap=down==1&&!moved&&t-downT<(menu?1.5:.5);down=0;touchT=t;if(tap&&menu){tocca(lx,ly);continue;}if(tap&&sx<84&&sy>H-84){apri_menu();continue;}if(tap){hide(1);return;}if(menu)continue;if(t-moveT>.12)yv=0;yv=yv<-2?-2:yv>2?2:yv;dirty=1;}continue;}
  if(e.type!=EV_SYN||!down)continue;float x=rx*(float)W/maxx,y=ry*(float)H/maxy;if(rot){x=W-x;y=H-y;}double t=now();if(down==-1){down=1;moved=0;lx=sx=x;ly=sy=y;downT=moveT=t;vx=0;continue;}
  if(hypotf(x-sx,y-sy)>12)moved=1;if(!moved||menu)continue;float a=(x-lx)/250,b=(y-ly)/250,c=cosf(ROLL),s=sinf(ROLL),h=a*c+b*s,v=b*c-a*s;yaw+=h;yv=.6f*yv+.4f*h/fmaxf(.008f,t-moveT);if(fabsf(h)>1e-4f)dirty=2;if(fabsf(v)>1e-4f){el+=v;el=el<-1.2f?-1.2f:el>1.45f?1.45f:el;dirty=2;}lx=x;ly=y;moveT=t;}(void)vx;}
// ---- settings page ----
static int mdirty;static uint32_t sotto[N];
static float larg(const Gl*g,int n,const char*s){float x=0;while(*s){unsigned c=(uint8_t)*s++;if((c&0xE0)==0xC0)c=(c&31)<<6|((uint8_t)*s++&63);for(int i=0;i<n;i++)if(g[i].c==c)x+=g[i].adv;}return x;}
static void misto(uint32_t*o,uint32_t c,int f){uint32_t a=*o;*o=((((c&0xff00ff)*f+(a&0xff00ff)*(256-f))>>8)&0xff00ff)|((((c&0xff00)*f+(a&0xff00)*(256-f))>>8)&0xff00);}
#define COL(r,g,b) ((uint32_t)(r)|(uint32_t)(g)<<8|(uint32_t)(b)<<16)
// al = 0 left, 1 centred
static void scr(const Gl*g,int n,const char*s,float x,int y,uint32_t col,int al){if(al)x-=larg(g,n,s)/2;while(*s){unsigned c=(uint8_t)*s++;if((c&0xE0)==0xC0)c=(c&31)<<6|((uint8_t)*s++&63);for(int i=0;i<n;i++)if(g[i].c==c){int X=lroundf(x)+g[i].x,Q=y+g[i].y;for(int b=0;b<g[i].h;b++)for(int a=0;a<g[i].w;a++){int P=X+a,R=Q+b,v=GD[g[i].o+b*g[i].w+a];if(v&&P>=0&&P<W&&R>=0&&R<H)misto(&cmp[R*W+P],col,v+(v>>7));}x+=g[i].adv;break;}}}
#define TX(F_,...) scr(F_,sizeof F_/sizeof*F_,__VA_ARGS__)
static void box(int x,int y,int w,int h,int R,uint32_t c,int f){for(int j=0;j<h;j++)for(int i=0;i<w;i++){float a=fmaxf(0,fmaxf(R-i-.5f,i+.5f-(w-R))),b=fmaxf(0,fmaxf(R-j-.5f,j+.5f-(h-R))),k=cl(R-hypotf(a,b)+.5f);if(k>0)misto(&cmp[(y+j)*W+x+i],c,f*k);}}
#define TESTO COL(236,241,243)
#define SPENTO COL(158,172,180)
#define ACCESO COL(0,155,185)
#define FONDO COL(42,52,60)
static void tasto(int x,int y,int w,int h,const char*s,int on){box(x,y,w,h,10,on?ACCESO:FONDO,235);if(larg(GB19,sizeof GB19/sizeof*GB19,s)<w-12)TX(GB19,s,x+w/2.f,y+h/2+7,TESTO,1);else TX(GT,s,x+w/2.f,y+h/2+6,TESTO,1);}
static void palla(int n,float X,float Y,float R){float ro=.4f;for(int j=Y-R*2.4f;j<=Y+R*2.4f;j++)for(int i=X-R*2.4f;i<=X+R*2.4f;i++)if(i>=0&&j>=0&&i<W&&j<H){float a=(i+.5f-X)/R,b=(Y-j-.5f)/R,A=a*cosf(ro)-b*sinf(ro),B=a*sinf(ro)+b*cosf(ro),q=a*a+b*b;uint32_t*o=&cmp[j*W+i];int fr=0;float rc[4]={0};
  if(SK[n].anelli==1){float s=-B*3.2f,r=sqrtf(A*A+B*B+s*s);r=hypotf(A,B*3.35f);fr=B<0;ringat(1,r,.06f,rc);(void)s;}
  uint32_t c=COL(gm(rc[0]),gm(rc[1]),gm(rc[2]));int f=255*cl(rc[3]);if(f&&(!fr||q>=1))misto(o,c,f);
  if(q<1.1f){float z=q<1?sqrtf(1-q):0,k=cl((1-sqrtf(q))*R+.5f),y=B<-1?-1:B>1?1:B,li=(ss(-.2f,1,-.5f*a+.5f*b+.7f*z)*1.15f+.05f)*(.85f+.3f*fabsf(asinf(y)*R/4-floorf(asinf(y)*R/4)-.5f));if(li>1)li=1;int u=(int)((atan2f(z,A)/(2*PI)+1.3f)*256)&255,v=(.5f-asinf(y)/PI)*128;uint8_t*p=pt[n][v>127?127:v][u];misto(o,COL(p[0]*li,p[1]*li,p[2]*li),255*k+1);}
  if(f&&fr&&q<1)misto(o,c,f);}}
static void inizio(char*o,const char*s){int k=0;while(*s&&k<3){do*o++=*s++;while((*s&0xC0)==0x80);k++;}*o=0;}
static void disegna(){memcpy(cmp,sotto,sizeof cmp);const char*const*t=lin->t;TX(GS,t[0],32,46,TESTO,0);tasto(618,14,148,46,t[1],1);TX(GT,t[2],32,86,SPENTO,0);
 for(int i=0;i<4;i++){tasto(32+i*186,96,176,46,t[3+i],cM==i);tasto(32+i*186,324,176,46,t[8+i],cV==i);}
 if(!cM)for(int i=0;i<7;i++){int g=(i+1)%7,x=32+i*106,n=cG[g];char b[16],c[40],d[16];box(x,152,98,132,12,FONDO,205);inizio(b,lin->g[g]);TX(GT,b,x+49,173,SPENTO,1);if(n<8){palla(n,x+49,216,n==5?17:25);snprintf(c,40,"%s",lin->p[n]);}else{palla(6,x+33,216,16);palla(7,x+66,216,16);inizio(b,lin->p[6]);inizio(d,lin->p[7]);snprintf(c,40,"%s / %s",b,d);}TX(GT,c,x+49,271,TESTO,1);}
 else for(int n=0;n<8;n++){int x=32+n*93,on=cM==3?cF==n:0;char o[24]="";box(x,152,84,132,12,on?ACCESO:FONDO,on?235:205);if(cM==1)snprintf(o,24,"%d - %d",n*3,n*3+3);TX(GT,o,x+42,173,SPENTO,1);palla(n,x+42,216,n==5?15:23);TX(GT,lin->p[n],x+42,271,TESTO,1);}
 TX(GT,t[7],32,313,SPENTO,0);tasto(32,418,362,46,t[12],0);TX(GT,t[13],404,407,SPENTO,0);for(int i=0;i<2;i++)tasto(404+i*186,418,176,46,t[14+i],cR==i);mdirty=0;}
static void apri_menu(){menu=1;mdirty=1;yv=0;for(int i=0;i<N;i++){uint32_t c=cmp[i];sotto[i]=((c&0xf8f8f8)>>3)+COL(8,11,14);}fprintf(stderr,"settings opened\n");}
static void tocca(float x,float y){
 #define IN(X,Y,w,h) (x>=(X)&&x<(X)+(w)&&y>=(Y)&&y<(Y)+(h))
 if(IN(600,0,200,74)){menu=0;scrivi();vista();apply();fprintf(stderr,"settings closed: mode %d, view %d, spin %d\n",cM,cV,cR);return;}
 for(int i=0;i<4;i++){if(IN(32+i*186,94,184,52))cM=i;if(IN(32+i*186,322,184,50))cV=i;}
 if(IN(0,150,W,138)){if(!cM){int i=(x-32)/106;if(x>=32&&i<7){int*g=&cG[(i+1)%7];*g=*g==9?0:*g==7?9:*g+1;}}else if(cM==3){int n=(x-32)/93;if(x>=32&&n<8)cF=n;}}
 if(IN(32,414,362,54)){cE=el-VE[sk];cY=yaw-2*PI*roundf(yaw/(2*PI));cV=3;}
 for(int i=0;i<2;i++)if(IN(404+i*186,414,184,54))cR=i;mdirty=1;}
static void ingranaggio(){for(int j=H-54;j<H-14;j++)for(int i=14;i<54;i++){float a=i+.5f-34,b=j+.5f-(H-34),m=hypotf(a,b),R=11.5f+2.6f*ss(-.25f,.25f,cosf(atan2f(b,a)*8)),k=cl(R-m+.5f)*cl(m-5+.5f);if(k>0)misto(&cmp[j*W+i],COL(210,222,230),130*k);}}
static int want(){time_t t=time(0);struct tm m;localtime_r(&t,&m);return slot(&m);}
static double last;
// after the menu: apply the new view at once
static void apply(){float a=el,b=yaw;dress(sk);el=a;yaw=b;touchT=now()-9;last=now();dirty=1;}
static void step(){double t=now(),dt=t-last;last=t;if(menu){if(t-touchT>90){menu=0;scrivi();vista();apply();}else if(mdirty){disegna();if(push())hide(0);}return;}if(dt>.2)dt=.2;if(!down){if(t-touchT>8&&fabsf(el-EL0)>.002f){el+=(EL0-el)*fminf(1,dt*.9f);if(fabsf(el-EL0)<=.002f){el=EL0;dirty=1;}else dirty=2;}if(yv){float d=yv*dt;yaw+=d;yv-=yv*fminf(1,dt*1.3f);dirty=2;if(fabsf(yv)<.01f){yv=0;dirty=1;}}
  else if(t-touchT>8&&yaw!=VY){float g=yaw-VY-2*PI*roundf((yaw-VY)/(2*PI)),d=-g*fminf(1,dt*.9f);if(fabsf(g)<.002f){yaw=VY;dirty=1;}else{yaw=VY+g+d;dirty=2;}}
  if(cR)spin=faccia(sk);else{spin+=vs*dt;rs+=(vs<0?-1:1)*.025f*dt;}}
 {static int mi;int m=time(0)/60;if(m!=mi&&!dirty&&!down)dirty=1;mi=m;}
 if(fade>0){fade-=dt/2.5;if(fade<0)fade=0;}if(dirty){build(dirty);dirty=0;}frame();if(push())hide(0);}
// while a new planet is being computed keep the old one moving
static void tick(){if(dfd<0)return;struct pollfd p[2]={{jfd,POLLIN},{tfd,POLLIN}};poll(p,2,0);if(p[0].revents)readlog();if(p[1].revents)touch();if(!resting&&dfd>=0)hide(0);if(dfd>=0&&now()-last>.115)step();}
int main(int c,char**v){init();space();leggi();
 if(c>3&&!strcmp(v[1],"--photo")){double a=now();int n=atoi(v[2])&7;lingua();make(n,tex,0);double b=now();if(c>4)el+=atof(v[4]);if(c>5)yaw=atof(v[5]);dress(n);double d=now();build(2);double e=now();build(1);double g=now();for(int i=0;i<20;i++){spin-=.003f;rs-=.003f;frame();}double f=now();if(c>6){apri_menu();if(atoi(v[6])<4)cM=atoi(v[6]);disegna();}FILE*o=fopen(v[3],"wb");if(!o)return 1;fprintf(o,"P6 %d %d 255\n",W,H);for(int i=0;i<N;i++)fwrite(&cmp[i],3,1,o);fclose(o);lunadir();printf("Moon: %.0f degrees from the Sun\n",fmod(atan2(-lun[2],lun[0])*180/M_PI-atan2(pos[2][2],-pos[2][0])*180/M_PI+1080,360));printf("map %.2fs | dress %.2fs | tables %.0fms, half %.0fms | frame %.1fms\n",b-a,d-b,(g-e)*1e3,(e-d)*1e3,(f-g)*50);return 0;}
 if(c>1&&!strcmp(v[1],"--cleanup")){FILE*q=fopen(STATO,"r");uint32_t s[5]={0};if(!q)return 0;int n=fscanf(q,"%u %u %u %u %u",s,s+1,s+2,s+3,s+4);fclose(q);apri();if(n==5&&!steal()&&!own){setp(plane,s[0]);for(int k=1;k<3;k++)ioctl(dfd,IO(0xAF,uint32_t),&s[k]);for(int k=3;k<5;k++)ioctl(dfd,IO(0xB4,uint32_t),&s[k]);close(dfd);}unlink(STATO);return 0;}
 struct sigaction sa={0};sa.sa_handler=sig;sigaction(SIGTERM,&sa,0);sigaction(SIGINT,&sa,0);sigaction(SIGUSR1,&sa,0);sigaction(SIGUSR2,&sa,0);
 apri();journal();mkt=malloc(sizeof tex);int w=want();make(w,tex,0);dress(w);fprintf(stderr,"ready\n");
 while(!quit){int vis=dfd>=0;struct pollfd p[3]={{jfd,POLLIN},{tfd,POLLIN},{pidfd,POLLIN}};int ms=-1;if(vis){double g=(down||fade>0||yv?.033:menu?.12:cR&&!dirty&&el==EL0&&yaw==VY?1:.12)-(now()-last);ms=g>0?g*1000:0;}
  poll(p,vis?3:1,ms);if(quit)break;if(p[0].revents)readlog();if(force){force=0;if(!resting)resting=forced=1;}if(tapsig){tapsig=0;if(vis){hide(1);continue;}}
  if(vis){if(p[2].revents){hide(0);continue;}if(p[1].revents&(POLLERR|POLLHUP)){hide(0);continue;}if(p[1].revents)touch();if(dfd<0)continue;if(!resting){hide(0);continue;}
   int n=want();if(n!=sk&&!down&&!menu){make(n,mkt,tick);if(quit||dfd<0){if(quit)break;continue;}planet();rings();memcpy(cmp,px,sizeof px);luna();memcpy(old,cmp,sizeof old);memcpy(tex,mkt,sizeof tex);dress(n);dirty=0;fade=1;}
   if(now()-last>=(down||fade>0||yv?.03:menu?.03:cR&&!dirty&&el==EL0&&yaw==VY?.98:.115))step();}
  else if(resting){int n=want();if(n!=sk){make(n,tex,0);dress(n);}if(quit)break;readlog();if(!resting)continue;
   lingua();dress(sk);el=EL0;yaw=VY;yv=0;build(1);fronte();if(topen()){fprintf(stderr,"no touchscreen found, not starting\n");resting=0;continue;}if(take()){tclose(0);resting=0;continue;}vs=-.03f;fade=0;down=0;dirty=0;touchT=0;last=now();step();if(dfd>=0){unsigned m=0;for(int i=0;i<N;i+=997)m+=(map[cur][i]>>8&255);struct gp g={0};g.plane=plane;ioctl(ofd,IO(0xB6,struct gp),&g);fprintf(stderr,"shown (%d, %s) plane %u image %u%s, mean level %u\n",sk,own?"own handle":"HelixScreen handle",plane,g.fb,g.fb==fbid[cur]?" ok":" NO",m/(N/997));}}}
 hide(0);if(jp>0)kill(jp,SIGTERM);return 0;}
