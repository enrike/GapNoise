// Original Lua author metadata: custom; original license: MIT.
#include "DistrhoPlugin.hpp"
#include "extra/ScopedDenormalDisable.hpp"
#include "GapDSP.hpp"
START_NAMESPACE_DISTRHO
class GapNoise : public Plugin {
    gap::Controls controls=gap::defaults();
    gap::DSP dsp;
    float meters[3]={-120,0,0};
public:
    GapNoise():Plugin(gap::COUNT,2,0) { dsp.reset(getSampleRate()); }
protected:
    const char* getLabel() const override { return "GapNoise"; }
    const char* getDescription() const override { return "Upward compression and level-dependent distortion for decaying notes and gaps."; }
    const char* getMaker() const override { return "ixi audio"; }
    const char* getHomePage() const override { return "https://www.ixi-audio.net/"; }
    const char* getLicense() const override { return "MIT"; }
    uint32_t getVersion() const override { return d_version(0,1,0); }
    void initParameter(uint32_t i,Parameter& p) override {
        const auto& s=gap::specs[i];
        p.name=s.name; p.symbol=s.symbol; p.unit=s.unit;
        p.ranges.min=s.min; p.ranges.max=s.max; p.ranges.def=s.def;
        p.hints=i>=gap::IN?kParameterIsOutput:kParameterIsAutomatable;
        if(s.logarithmic) p.hints|=kParameterIsLogarithmic;
        if(i==gap::MODE) {
            p.hints|=kParameterIsInteger;
            p.enumValues.count=5; p.enumValues.restrictedMode=true;
            p.enumValues.values=new ParameterEnumerationValue[5];
            const char* names[]={"Saturation","Hard Clip","Wavefolder","Asymmetric Fuzz","Bitcrush"};
            for(unsigned k=0;k<5;++k) p.enumValues.values[k]=ParameterEnumerationValue(float(k),names[k]);
        }
    }
    float getParameterValue(uint32_t i) const override { return i<gap::IN?controls[i]:meters[i-gap::IN]; }
    void setParameterValue(uint32_t i,float v) override { if(i<gap::IN) controls[i]=gap::sanitize(i,v); }
    void initProgramName(uint32_t i,String& name) override { name=i==0?"Void Gaps":"impro"; }
    void loadProgram(uint32_t i) override { if(i<2) for(unsigned k=0;k<gap::IN;++k) controls[k]=gap::presets[i][k]; }
    void activate() override { dsp.reset(getSampleRate()); meters[0]=-120; meters[1]=meters[2]=0; }
    void run(const float** inputs,float** outputs,uint32_t frames) override {
        ScopedDenormalDisable ftz;
        dsp.process(controls,inputs[0],outputs[0],frames);
        for(unsigned i=gap::IN;i<gap::COUNT;++i) meters[i-gap::IN]=dsp.meter(i);
    }
};
Plugin* createPlugin() { return new GapNoise(); }
END_NAMESPACE_DISTRHO
