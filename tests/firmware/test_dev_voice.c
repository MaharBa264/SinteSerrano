/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_dev_voice.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks,groups;
#define CHECK(c) do { ++checks; if(!(c)) { \
 fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);exit(EXIT_FAILURE); } } while(0)

static ss_bridge_event_t on(uint64_t id,uint8_t pitch)
{
    ss_bridge_event_t e={0};
    e.epoch=1;e.note_id=id;e.layer_id=SS_BRIDGE_LEAD;
    e.kind=SS_BRIDGE_ON;e.origin=SS_BRIDGE_MANUAL;e.pitch_midi=pitch;e.velocity=127;
    return e;
}
static ss_bridge_event_t off(ss_bridge_event_t e)
{
    e.kind=SS_BRIDGE_OFF;e.velocity=0;return e;
}
static void all_zero(const int32_t *out,uint32_t frames)
{
    uint32_t i;
    for(i=0;i<frames*2u;++i) CHECK(out[i]==0);
}
static uint32_t peak(const int32_t *out,uint32_t frames)
{
    uint32_t i,result=0;
    for(i=0;i<frames*2u;++i) {
        int64_t value=out[i];
        uint32_t magnitude=(uint32_t)(value<0?-value:value);
        if(magnitude>result) result=magnitude;
    }
    return result;
}
static void stereo(const int32_t *out,uint32_t frames)
{
    uint32_t i;
    for(i=0;i<frames;++i) CHECK(out[2*i]==out[2*i+1]);
}

static void init_silence_bounds_and_epoch(void)
{
    ss_dev_voice_t v;
    int32_t out[8]={1,2,3,4,5,6,7,8};
    CHECK(ss_dev_voice_init(&v,28160)==SS_DEV_VOICE_OK && v.epoch==1);
    CHECK(ss_dev_voice_render(&v,out,4,4096)==SS_DEV_VOICE_OK);all_zero(out,4);
    CHECK(ss_dev_voice_render(&v,NULL,0,4096)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,NULL,1,4096)==SS_DEV_VOICE_INVALID);
    out[0]=123;
    CHECK(ss_dev_voice_render(&v,out,SS_DEV_VOICE_MAX_FRAMES+1u,4096)==SS_DEV_VOICE_RANGE);
    CHECK(out[0]==123);
    CHECK(ss_dev_voice_render(NULL,out,4,4096)==SS_DEV_VOICE_INVALID);all_zero(out,4);
    CHECK(ss_dev_voice_init(&v,0)==SS_DEV_VOICE_RANGE);
    CHECK(v.note_id==0 && v.initialized==0);
    CHECK(ss_dev_voice_render(&v,out,4,4096)==SS_DEV_VOICE_INVALID);all_zero(out,4);
    CHECK(ss_dev_voice_init(&v,192001)==SS_DEV_VOICE_RANGE);
    CHECK(ss_dev_voice_init(NULL,44100)==SS_DEV_VOICE_INVALID);
    CHECK(ss_dev_voice_init(&v,8000)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_init(&v,192000)==SS_DEV_VOICE_OK);
}

static void tone_peak_and_gain_clamp(void)
{
    ss_dev_voice_t v,a,b;
    ss_bridge_event_t e=on(1,69);
    int32_t out[2048],limited[2048],over[2048];
    CHECK(ss_dev_voice_init(&v,28160)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    CHECK(v.voice.cursor.step_q32==SS_SAMPLE_STEP_ONE);
    CHECK(ss_dev_voice_render(&v,out,1024,4096)==SS_DEV_VOICE_OK);
    CHECK(peak(out,1024)==1037500u);stereo(out,1024);
    CHECK(peak(out,1024)<=(uint32_t)SS_DEV_VOICE_BUS_LIMIT);
    CHECK(ss_dev_voice_init(&a,44100)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_init(&b,44100)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&a,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&b,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&a,limited,1024,4096)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&b,over,1024,UINT32_MAX)==SS_DEV_VOICE_OK);
    CHECK(memcmp(limited,over,sizeof limited)==0);
    CHECK(ss_dev_voice_init(&b,44100)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&b,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&b,over,1024,8192)==SS_DEV_VOICE_OK);
    CHECK(memcmp(limited,over,sizeof limited)==0);
}

static void release_precise_and_duplicate_off(void)
{
    ss_dev_voice_t v;
    ss_bridge_event_t e=on(8,69),ending=off(e);
    int32_t out[2048];
    uint32_t release;
    CHECK(ss_dev_voice_init(&v,28160)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    CHECK(v.voice.config.attack_frames==141 && v.voice.config.release_frames==845);
    CHECK(ss_dev_voice_render(&v,out,192,4096)==SS_DEV_VOICE_OK);
    CHECK(v.voice.envelope==1.0f);
    CHECK(ss_dev_voice_event(&v,&ending)==SS_DEV_VOICE_OK);
    release=v.voice.config.release_frames;
    CHECK(ss_dev_voice_render(&v,out,release-1,4096)==SS_DEV_VOICE_OK);
    CHECK(v.note_id==8 && v.voice.cursor.active && v.voice.release_position==release-1);
    CHECK(ss_dev_voice_event(&v,&ending)==SS_DEV_VOICE_IGNORED);
    CHECK(ss_dev_voice_render(&v,out,1,4096)==SS_DEV_VOICE_OK);
    CHECK(v.note_id==0 && !v.voice.cursor.active);all_zero(out,1);
    CHECK(ss_dev_voice_render(&v,out,1024,4096)==SS_DEV_VOICE_OK);all_zero(out,1024);
    CHECK(ss_dev_voice_event(&v,&ending)==SS_DEV_VOICE_IGNORED);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&ending)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,128,4096)==SS_DEV_VOICE_OK);all_zero(out,128);
}

static void off_during_attack_and_identity(void)
{
    ss_dev_voice_t v;
    ss_bridge_event_t a=on(1,69),b=on(2,69),ending;
    int32_t out[2048];
    CHECK(ss_dev_voice_init(&v,28160)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&a)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,32,4096)==SS_DEV_VOICE_OK);
    CHECK(v.voice.envelope>0.0f && v.voice.envelope<1.0f);
    ending=off(a);
    CHECK(ss_dev_voice_event(&v,&ending)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,846,4096)==SS_DEV_VOICE_OK);
    all_zero(out+845*2,1);
    CHECK(!v.voice.cursor.active && v.note_id==0);
    CHECK(ss_dev_voice_event(&v,&a)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,128,4096)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&b)==SS_DEV_VOICE_STOLEN);
    CHECK(v.last_stolen_note_id==1 && v.last_stolen_epoch==1 &&
          v.last_stolen_layer==SS_BRIDGE_LEAD && v.stolen_events==1);
    ending=off(a);
    CHECK(ss_dev_voice_event(&v,&ending)==SS_DEV_VOICE_IGNORED && v.note_id==2);
    CHECK(ss_dev_voice_render(&v,out,256,4096)==SS_DEV_VOICE_OK);
    ending=off(b);
    ending.pitch_midi=255;ending.pitch_cents=INT16_MAX;
    ending.velocity=255;ending.origin=(ss_bridge_origin_t)99;
    CHECK(ss_dev_voice_event(&v,&ending)==SS_DEV_VOICE_OK && v.voice.releasing);
}

static void manual_priority_layers_and_bad_pitch(void)
{
    ss_dev_voice_t v,reference;
    ss_bridge_event_t e=on(1,69),new_note;
    int32_t out[256],expected[256];
    CHECK(ss_dev_voice_init(&v,28160)==SS_DEV_VOICE_OK);
    e.origin=SS_BRIDGE_AUTO;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    new_note=on(2,72);
    CHECK(ss_dev_voice_event(&v,&new_note)==SS_DEV_VOICE_STOLEN);
    e=on(3,76);e.origin=SS_BRIDGE_AUTO;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_BUSY && v.note_id==2);
    e=off(new_note);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    /* Antes de emitir el primer frame termina de inmediato: empezar de nuevo. */
    new_note=on(4,69);
    CHECK(ss_dev_voice_event(&v,&new_note)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,64,4096)==SS_DEV_VOICE_OK);
    e=off(new_note);CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    e=on(5,69);e.origin=SS_BRIDGE_AUTO;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_BUSY);
    e=on(6,69);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_STOLEN);
    reference=v;
    e=on(7,127);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_RANGE && v.note_id==6);
    e=on(8,69);e.layer_id=1;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_IGNORED && v.note_id==6);
    e=off(on(6,69));e.layer_id=1;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_IGNORED && !v.voice.releasing);
    CHECK(ss_dev_voice_render(&v,out,128,4096)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&reference,expected,128,4096)==SS_DEV_VOICE_OK);
    CHECK(memcmp(out,expected,sizeof out)==0);
}

static void all_off_is_immediate_and_epochs_are_separate(void)
{
    ss_dev_voice_t v;
    ss_bridge_event_t e=on(10,69);
    int32_t out[512];
    CHECK(ss_dev_voice_init(&v,44100)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,256,4096)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_all_off(&v,2)==SS_DEV_VOICE_OK);
    CHECK(v.epoch==2 && v.note_id==0 && !v.voice.cursor.active);
    CHECK(ss_dev_voice_render(&v,out,256,4096)==SS_DEV_VOICE_OK);all_zero(out,256);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_STALE);
    e.epoch=2;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_all_off(&v,1)==SS_DEV_VOICE_STALE && v.note_id==10);
    CHECK(ss_dev_voice_all_off(&v,0)==SS_DEV_VOICE_INVALID && v.note_id==10);
    CHECK(ss_dev_voice_all_off(&v,2)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,256,4096)==SS_DEV_VOICE_OK);all_zero(out,256);
}

static void split_blocks_and_silent_gain_keep_phase(void)
{
    ss_dev_voice_t a,b,muted;
    ss_bridge_event_t e=on(1,69);
    int32_t whole[1024],split[1024],silent[1024];
    uint32_t offset=0;
    CHECK(ss_dev_voice_init(&a,44100)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&a,&e)==SS_DEV_VOICE_OK);
    b=a;muted=a;
    CHECK(ss_dev_voice_render(&a,whole,512,4096)==SS_DEV_VOICE_OK);
    while(offset<512) {
        uint32_t n=512-offset;if(n>31)n=31;
        CHECK(ss_dev_voice_render(&b,split+(size_t)offset*2,n,4096)==SS_DEV_VOICE_OK);
        offset+=n;
    }
    CHECK(memcmp(whole,split,sizeof whole)==0);
    CHECK(ss_dev_voice_render(&muted,silent,512,0)==SS_DEV_VOICE_OK);
    all_zero(silent,512);
    CHECK(muted.voice.cursor.source_frame==a.voice.cursor.source_frame &&
          muted.voice.cursor.fraction_q32==a.voice.cursor.fraction_q32 &&
          muted.voice.attack_position==a.voice.attack_position);
}

static void duplicate_on_diagnostics_and_validation(void)
{
    ss_dev_voice_t v,reference;
    ss_bridge_event_t e=on(1,69);
    int32_t out[256],expected[256];
    CHECK(ss_dev_voice_init(&v,28160)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,64,4096)==SS_DEV_VOICE_OK);
    reference=v;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_IGNORED);
    CHECK(ss_dev_voice_render(&v,out,128,4096)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&reference,expected,128,4096)==SS_DEV_VOICE_OK);
    CHECK(memcmp(out,expected,sizeof out)==0);
    e=on(2,69);e.velocity=0;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_INVALID && v.note_id==1);
    e=on(2,69);e.pitch_cents=1201;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_INVALID);
    e=on(0,69);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_INVALID);
    e=on(2,69);e.epoch=0;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_INVALID);
    e=on(2,69);e.kind=(ss_bridge_kind_t)99;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_INVALID);
    CHECK(ss_dev_voice_event(&v,NULL)==SS_DEV_VOICE_INVALID);
    CHECK(ss_dev_voice_event(NULL,&e)==SS_DEV_VOICE_INVALID);
    e=on(2,69);e.pitch_cents=1200;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_STOLEN);
    CHECK(v.voice.cursor.step_q32==SS_SAMPLE_STEP_ONE*2);
    CHECK(ss_dev_voice_all_off(NULL,1)==SS_DEV_VOICE_INVALID);
}

static void corrupted_audio_returns_silence_and_can_reset(void)
{
    ss_dev_voice_t v;
    ss_bridge_event_t e=on(1,69);
    int32_t out[256];
    union {uint32_t bits;float value;} nan_value={UINT32_C(0x7FC00000)};
    CHECK(ss_dev_voice_init(&v,28160)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    v.voice.config.gain=nan_value.value;
    CHECK(ss_dev_voice_render(&v,out,128,4096)==SS_DEV_VOICE_AUDIO_ERROR);
    all_zero(out,128);
    CHECK(v.note_id==0 && !v.voice.cursor.active);
    CHECK(ss_dev_voice_all_off(&v,2)==SS_DEV_VOICE_OK);
    e.epoch=2;
    CHECK(ss_dev_voice_event(&v,&e)==SS_DEV_VOICE_OK);
    CHECK(ss_dev_voice_render(&v,out,128,4096)==SS_DEV_VOICE_OK);
    CHECK(peak(out,128)>0);
}

static void run(const char *name,void(*test)(void))
{++groups;test();printf("PASS %s\n",name);}
int main(void)
{
    run("init_silence_bounds_and_epoch",init_silence_bounds_and_epoch);
    run("tone_peak_and_gain_clamp",tone_peak_and_gain_clamp);
    run("release_precise_and_duplicate_off",release_precise_and_duplicate_off);
    run("off_during_attack_and_identity",off_during_attack_and_identity);
    run("manual_priority_layers_and_bad_pitch",manual_priority_layers_and_bad_pitch);
    run("all_off_is_immediate_and_epochs_are_separate",all_off_is_immediate_and_epochs_are_separate);
    run("split_blocks_and_silent_gain_keep_phase",split_blocks_and_silent_gain_keep_phase);
    run("duplicate_on_diagnostics_and_validation",duplicate_on_diagnostics_and_validation);
    run("corrupted_audio_returns_silence_and_can_reset",corrupted_audio_returns_silence_and_can_reset);
    printf("dev_voice: groups=%u checks=%u failures=0\n",groups,checks);
    return 0;
}
