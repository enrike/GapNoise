// Port of gap_noise.lua (original author metadata: custom; original license: MIT).
// No allocation, locks, UI, or I/O in audio processing.
#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gap {
enum Parameter { THR, RATIO, MAXG, ATT, HOLD, REL, CURVE, DFLOOR, DRIVE, MODE,
    HPF, LPF, TONE, DLVL, MIX, OUT, CEIL, IN, LIFT, DIST, COUNT };
struct Spec { const char* name; const char* symbol; const char* unit; float min, max, def; bool logarithmic; constexpr Spec(const char* n,const char* s,const char* u,float lo,float hi,float d,bool log=false) : name(n),symbol(s),unit(u),min(lo),max(hi),def(d),logarithmic(log) {} };
static const Spec specs[COUNT] = {
    {"Threshold","threshold","dB",-70,0,-12}, {"Ratio","ratio","",1,10,3,true},
    {"Max Lift","max_lift","dB",0,60,36}, {"Attack","attack","ms",0.5,200,5,true},
    {"Hold","hold","s",0,5,0}, {"Release","release","ms",50,10000,2000,true},
    {"Distortion Curve","distortion_curve","",0.3,4,1}, {"Distortion Floor","distortion_floor","%",0,100,0},
    {"Max Drive","max_drive","dB",0,40,24}, {"Distortion Type","distortion_type","",0,4,0},
    {"Low Cut","low_cut","Hz",20,2000,120,true}, {"High Cut","high_cut","Hz",500,20000,7000,true},
    {"Tone","tone","%",0,100,0}, {"Distortion Level","distortion_level","dB",-24,24,6},
    {"Mix","mix","%",0,100,100}, {"Output","output","dB",-24,12,0}, {"Ceiling","ceiling","dB",-24,0,-1},
    {"Input Level","input_level","dB",-120,0,-120}, {"Lift dB","lift_db","dB",0,60,0},
    {"Distortion %","distortion_percent","%",0,100,0}
};
using Controls = std::array<float, IN>;
inline Controls defaults() { Controls p{}; for(unsigned i=0;i<IN;++i) p[i]=specs[i].def; return p; }
inline float sanitize(unsigned i,float v) noexcept {
    return std::isfinite(v) ? std::max(specs[i].min,std::min(specs[i].max,v)) : specs[i].def;
}
static constexpr float presets[2][IN]={
    {-23.907f,4.654f,32.289f,0.97f,0.026f,77.4f,0.981f,0,36.289f,0,80.2f,7000,0,12.68f,98.97f,0,-1},
    {-10.557f,2.664f,33.835f,0.5f,0.077f,65.8f,1.006f,38.14f,32.454f,0,56.1f,7000,23.71f,17.381f,100,3.34f,-1}
};

class DSP {
    static constexpr double pi2=6.2831853071795864769, ln10_20=0.1151292546497022842, db_per_ln=8.685889638065036553;
    static constexpr int step=16;
    double sr=48000;
    Controls saved{};
    bool initialized=false;
    // State shared across host block boundaries.
    double env=0,lift=0,hold_left=0,g=1,d=1,b=0,q=64,gi=0,di=0,bi=0,qi=0,ws=1,wsi=0;
    int cnt=0,rk=1,crc=0;
    double crv=0,h1=0,h2=0,l1=0,l2=0,dcx=0,dcy=0,tf=0;
    // Cached coefficients, updated only when controls or rate change.
    double thr=0,slope=0,maxg=0,att_k=0,rel_k=0,hold_n=0,curve=1,dfloor=0,dmax=0;
    int mode=0;
    double hpa=0,lpa=0,tna=0,dlvl_ln=0,mix=0,outg=1,ceiling=1,det_a=0,det_r=0,dcr=0;
    bool tone_on=false;
    double onepole(double hz) const noexcept { return 1-std::exp(-pi2*hz/sr); }
    static double clip(double x,double limit) noexcept { return std::max(-limit,std::min(limit,x)); }
    static void zap(double& v) noexcept { if(std::abs(v)<1e-30) v=0; }
    double distortion() const noexcept {
        double dl=maxg>0 ? lift/maxg : 0;
        if(dl>0 && curve!=1) dl=std::pow(dl,curve);
        return dfloor+(1-dfloor)*dl;
    }
    void update(const Controls& p) noexcept {
        if(initialized && p==saved) return;
        saved=p; initialized=true;
        thr=p[THR]; slope=1-1.0/p[RATIO]; maxg=p[MAXG];
        att_k=1-std::exp(-step/(p[ATT]*0.001*sr)); rel_k=1-std::exp(-step/(p[REL]*0.001*sr));
        hold_n=p[HOLD]*sr/step; curve=p[CURVE]; dfloor=p[DFLOOR]/100.0; dmax=p[DRIVE]*ln10_20;
        mode=std::min(4,std::max(0,int(p[MODE]+0.5f))); hpa=onepole(p[HPF]); lpa=onepole(p[LPF]);
        double tone=p[TONE]/100.0; tna=onepole(20000*std::pow(475.0/20000,tone)); tone_on=tone>0;
        dlvl_ln=p[DLVL]*ln10_20; mix=p[MIX]/100.0; outg=std::exp(p[OUT]*ln10_20); ceiling=std::exp(p[CEIL]*ln10_20);
    }
    template<int M> void run(const float* in,float* out,uint32_t n) noexcept {
        for(uint32_t s=0;s<n;++s) {
            const double x=in[s];
            const double ax=std::abs(x);
            env+=(ax-env)*(ax>env?det_a:det_r);
            if(--cnt<=0) {
                cnt=step;
                const double lvl=std::log(env+1e-9)*db_per_ln;
                double target=(thr-lvl)*slope;
                if(target<=0) { target=0; hold_left=hold_n; }
                else if(target>maxg) target=maxg;
                if(target<lift) {
                    if(target<lift-6) hold_left=hold_n;
                    lift+=(target-lift)*att_k;
                } else if(hold_left>0) --hold_left;
                else lift+=(target-lift)*rel_k;
                double dl=maxg>0?lift/maxg:0;
                if(dl>0 && curve!=1) dl=std::pow(dl,curve);
                const double dist=dfloor+(1-dfloor)*dl;
                const double share=dist>0?dl/dist:1;
                wsi=(std::exp(dlvl_ln*share)-ws)/step;
                gi=(std::exp(lift*ln10_20)-g)/step;
                di=(std::exp(dist*dmax)-d)/step;
                bi=(dist*mix-b)/step;
                qi=((2+62*(1-dist)*(1-dist))-q)/step;
                rk=1+int(std::floor(dist*dist*15));
            }
            g+=gi; d+=di; b+=bi; q+=qi; ws+=wsi;
            const double y=x*g;
            double h=x;
            h1+=(h-h1)*hpa; h-=h1; h2+=(h-h2)*hpa; h-=h2;
            const double lvl=env+1e-6;
            const double v=h*d/lvl;
            double w=0;
            // Each template is compiled as a separate loop: no mode switch per sample.
            if(M==0) w=std::tanh(v);
            else if(M==1) w=clip(v,1);
            else if(M==2) {
                double t=std::fmod(v+1,4.0); if(t<0) t+=4; if(t>2) t=4-t; w=t-1;
            } else if(M==3) w=std::tanh(v*1.5+0.6)-0.5370496;
            else {
                if(--crc<=0) { crc=rk; crv=std::floor(clip(v*0.3,1)*q+0.5)/q; }
                w=crv;
            }
            const double dc=w-dcx+dcr*dcy;
            dcx=w; dcy=dc;
            l1+=(dc-l1)*lpa; l2+=(l1-l2)*lpa;
            w=l2*lvl*g*ws;
            double o=y+(w-y)*b;
            tf+=(o-tf)*tna;
            if(tone_on) o=tf;
            out[s]=static_cast<float>(clip(o*outg,ceiling));
        }
    }
public:
    void reset(double rate) noexcept {
        *this=DSP{};
        sr=std::max(1000.0,rate);
        det_a=1-std::exp(-1/(0.001*sr)); det_r=1-std::exp(-1/(0.05*sr));
        dcr=1-pi2*10/sr;
    }
    void process(const Controls& p,const float* in,float* out,uint32_t n) noexcept {
        update(p);
        switch(mode) {
        case 0: run<0>(in,out,n); break; case 1: run<1>(in,out,n); break;
        case 2: run<2>(in,out,n); break; case 3: run<3>(in,out,n); break;
        default: run<4>(in,out,n); break;
        }
        // A very small floor avoids slow subnormals during long silent tails.
        zap(env); zap(h1); zap(h2); zap(l1); zap(l2); zap(dcx); zap(dcy); zap(tf);
    }
    float meter(unsigned i) const noexcept {
        if(i==IN) return std::max(-120.0f,std::min(0.0f,float(env>1e-6?std::log(env)*db_per_ln:-120)));
        if(i==LIFT) return std::max(0.0f,std::min(60.0f,float(lift)));
        return std::max(0.0f,std::min(100.0f,float(distortion()*100)));
    }
};
}
