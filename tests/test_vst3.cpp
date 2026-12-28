// Minimal cross-platform VST3 host ABI smoke test using DPF's ISC-licensed travesty headers.
#include <cstdint>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <cmath>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// Windows SDK annotation macros conflict with the DSP parameter enum.
#undef IN
#undef OUT
#else
#include <dlfcn.h>
#endif
#include "travesty/factory.h"
#include "travesty/component.h"
#include "travesty/audio_processor.h"
#include "GapDSP.hpp"
static unsigned points=0;
static v3_param_value_queue_cpp queue{};
static v3_param_value_queue* qptr=reinterpret_cast<v3_param_value_queue*>(&queue);
static v3_result V3_API add_point(void*,int32_t,double val,int32_t* index) {
    assert(std::isfinite(val)); if(index) *index=0; ++points; return V3_OK;
}
static v3_param_value_queue** V3_API add_data(void*,const v3_param_id*,int32_t* index){
    if(index) *index=0; return &qptr;
}
int main(int argc,char** argv) {
    assert(argc==2);
#ifdef _WIN32
    char fullpath[32768];
    const DWORD len=GetFullPathNameA(argv[1],sizeof(fullpath),fullpath,nullptr);
    assert(len>0 && len<sizeof(fullpath));
    HMODULE lib=LoadLibraryExA(fullpath,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if(!lib){std::fprintf(stderr,"LoadLibraryEx failed: %lu\n",static_cast<unsigned long>(GetLastError()));return 1;}
    auto entry=reinterpret_cast<bool(*)()>(GetProcAddress(lib,"InitDll"));
    auto exit=reinterpret_cast<bool(*)()>(GetProcAddress(lib,"ExitDll"));
    auto factoryFn=reinterpret_cast<const void*(*)()>(GetProcAddress(lib,"GetPluginFactory"));
    assert(entry&&exit&&factoryFn&&entry());
#else
    void* lib=dlopen(argv[1],RTLD_NOW); if(!lib){std::fprintf(stderr,"%s\n",dlerror());return 1;}
#ifdef __APPLE__
    auto entry=reinterpret_cast<bool(*)(void*)>(dlsym(lib,"bundleEntry"));
    auto exit=reinterpret_cast<bool(*)()>(dlsym(lib,"bundleExit"));
#else
    auto entry=reinterpret_cast<bool(*)(void*)>(dlsym(lib,"ModuleEntry"));
    auto exit=reinterpret_cast<bool(*)()>(dlsym(lib,"ModuleExit"));
#endif
    auto factoryFn=reinterpret_cast<const void*(*)()>(dlsym(lib,"GetPluginFactory"));
    assert(entry&&exit&&factoryFn&&entry(lib));
#endif
    auto factory=reinterpret_cast<v3_plugin_factory**>(const_cast<void*>(factoryFn()));
    assert(factory);
    v3_class_info info{}; assert(v3_cpp_obj(factory)->get_class_info(factory,0,&info)==V3_OK);
    std::printf("VST3 factory: %s (%s)\n",info.name,info.category);
    v3_component** comp=nullptr;
    assert(v3_cpp_obj(factory)->create_instance(factory,info.class_id,v3_component_iid,reinterpret_cast<void**>(&comp))==V3_OK);
    assert(v3_cpp_obj_initialize(comp,nullptr)==V3_OK);
    v3_audio_processor** proc=nullptr;
    assert(v3_cpp_obj_query_interface(comp,v3_audio_processor_iid,&proc)==V3_OK);
    assert(v3_cpp_obj(comp)->get_bus_count(comp,V3_AUDIO,V3_INPUT)==1);
    assert(v3_cpp_obj(comp)->get_bus_count(comp,V3_AUDIO,V3_OUTPUT)==1);
    v3_bus_info bus{};
    assert(v3_cpp_obj(comp)->get_bus_info(comp,V3_AUDIO,V3_INPUT,0,&bus)==V3_OK&&bus.channel_count==1);
    assert(v3_cpp_obj(comp)->get_bus_info(comp,V3_AUDIO,V3_OUTPUT,0,&bus)==V3_OK&&bus.channel_count==1);
    v3_speaker_arrangement input=0,output=0;
    assert(v3_cpp_obj(proc)->get_bus_arrangement(proc,V3_INPUT,0,&input)==V3_OK);
    assert(v3_cpp_obj(proc)->get_bus_arrangement(proc,V3_OUTPUT,0,&output)==V3_OK);
    assert(v3_cpp_obj(proc)->set_bus_arrangements(proc,&input,1,&output,1)==V3_OK);
    assert(v3_cpp_obj(comp)->activate_bus(comp,V3_AUDIO,V3_INPUT,0,true)==V3_OK);
    assert(v3_cpp_obj(comp)->activate_bus(comp,V3_AUDIO,V3_OUTPUT,0,true)==V3_OK);
    v3_process_setup setup{V3_REALTIME,V3_SAMPLE_32,128,48000};
    assert(v3_cpp_obj(proc)->setup_processing(proc,&setup)==V3_OK);
    assert(v3_cpp_obj(comp)->set_active(comp,true)==V3_OK);
    assert(v3_cpp_obj(proc)->set_processing(proc,true)==V3_OK);
    assert(v3_cpp_obj(proc)->get_latency_samples(proc)==0);
    gap::DSP dsp; dsp.reset(48000);
    auto controls=gap::defaults();
    float x[128]{},y[128]{},reference[128]{};
    float* inp[]={x};float* out[]={y};
    v3_audio_bus_buffers ib{},ob{};ib.num_channels=ob.num_channels=1;ib.channel_buffers_32=inp;ob.channel_buffers_32=out;
    v3_process_data data{};data.process_mode=V3_REALTIME;data.symbolic_sample_size=V3_SAMPLE_32;data.nframes=128;
    data.num_input_buses=data.num_output_buses=1;data.inputs=&ib;data.outputs=&ob;
    queue.queue.add_point=add_point;
    v3_param_changes_cpp changes{};
    changes.changes.add_param_data=add_data;
    auto changesPtr=reinterpret_cast<v3_param_changes*>(&changes);
    data.output_params=&changesPtr;
    double worst=0;
    for(int block=0;block<500;block++){
        for(int i=0;i<128;i++){double t=(block*128+i)/48000.0;x[i]=0.5*std::sin(110*6.283185307*t)*std::exp(-3*t);}
        assert(v3_cpp_obj(proc)->process(proc,&data)==V3_OK);
        dsp.process(controls,x,reference,128);
        for(int i=0;i<128;i++){assert(std::isfinite(y[i]));worst=std::max(worst,std::abs(double(reference[i])-double(y[i])));}
    }
    assert(worst<2e-6 && points>0);
    std::printf("Mono process, 0 samples latency, 64000 samples, maximum difference from native DSP %.3g: PASS\n",worst);
    assert(v3_cpp_obj(proc)->set_processing(proc,false)==V3_OK);
    assert(v3_cpp_obj(comp)->set_active(comp,false)==V3_OK);
    v3_cpp_obj_unref(proc); assert(v3_cpp_obj_terminate(comp)==V3_OK);v3_cpp_obj_unref(comp);v3_cpp_obj_unref(factory);
    assert(exit());
#ifdef _WIN32
    FreeLibrary(lib);
#else
    dlclose(lib);
#endif
}
