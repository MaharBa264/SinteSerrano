/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_dev_voice.h"
#include "ss_mem.h"

#define DEV_MAGIC UINT32_C(0x53535631)

/* Fixture original: round(16384*sin(2*pi*i/64)), dos ciclos idénticos.
 * Generado offline, no generador trigonométrico en el dispositivo. */
static const int16_t demo_pcm[128]={
    0,1606,3196,4756,6270,7723,9102,10394,11585,12665,13623,14449,15137,15679,16069,16305,
    16384,16305,16069,15679,15137,14449,13623,12665,11585,10394,9102,7723,6270,4756,3196,1606,
    0,-1606,-3196,-4756,-6270,-7723,-9102,-10394,-11585,-12665,-13623,-14449,-15137,-15679,-16069,-16305,
    -16384,-16305,-16069,-15679,-15137,-14449,-13623,-12665,-11585,-10394,-9102,-7723,-6270,-4756,-3196,-1606,
    0,1606,3196,4756,6270,7723,9102,10394,11585,12665,13623,14449,15137,15679,16069,16305,
    16384,16305,16069,15679,15137,14449,13623,12665,11585,10394,9102,7723,6270,4756,3196,1606,
    0,-1606,-3196,-4756,-6270,-7723,-9102,-10394,-11585,-12665,-13623,-14449,-15137,-15679,-16069,-16305,
    -16384,-16305,-16069,-15679,-15137,-14449,-13623,-12665,-11585,-10394,-9102,-7723,-6270,-4756,-3196,-1606
};

static int ready(const ss_dev_voice_t *v)
{
    return v && v->initialized==DEV_MAGIC && v->epoch!=0 &&
           v->sample_rate_hz>=8000u && v->sample_rate_hz<=192000u;
}
static void saturate_increment(uint32_t *counter)
{
    if(*counter!=UINT32_MAX) ++*counter;
}
static ss_dev_voice_result_t reject(ss_dev_voice_t *v,ss_dev_voice_result_t result)
{
    if(ready(v)) saturate_increment(&v->rejected_events);
    return result;
}
static void clear_identity(ss_dev_voice_t *v)
{
    v->note_id=0;
    v->layer_id=0;
    v->origin=SS_BRIDGE_AUTO;
    v->active_bank_mask=0;
}
static void stop_now(ss_dev_voice_t *v)
{
    ss_mem_set(&v->voice,0,sizeof v->voice);
    clear_identity(v);
}
static void silence(int32_t *out,uint32_t frames)
{
    uint32_t i;
    for(i=0;i<frames;++i) {
        size_t at=(size_t)i*2u;
        out[at]=0;
        out[at+1u]=0;
    }
}
ss_dev_voice_result_t ss_dev_voice_init(ss_dev_voice_t *v,uint32_t rate)
{
    if(!v) return SS_DEV_VOICE_INVALID;
    ss_mem_set(v,0,sizeof *v);
    if(rate<8000u || rate>192000u) return SS_DEV_VOICE_RANGE;
    v->sample_rate_hz=rate;
    v->epoch=1;
    v->initialized=DEV_MAGIC;
    return SS_DEV_VOICE_OK;
}
ss_dev_voice_result_t ss_dev_voice_select_sample(ss_dev_voice_t *v,
    const ss_dev_sample_desc_t *sample,uint32_t token)
{
    if(!ready(v) || !sample || token==0 || sample->generation==0 ||
       sample->output_rate_hz!=v->sample_rate_hz ||
       (sample->bank_mask!=1u && sample->bank_mask!=2u) ||
       ss_pcm_source_validate(&sample->source)!=SS_AUDIO_OK)
        return SS_DEV_VOICE_INVALID;
    /* Sin store, CRC ni pitch calculation. Main ya validó manifest/config. */
    ss_mem_copy(&v->sample,sample,sizeof *sample);
    v->sample_token=token;
    return SS_DEV_VOICE_OK;
}
uint32_t ss_dev_voice_sample_refs(const ss_dev_voice_t *v)
{
    if(!ready(v)) return 0;
    return (v->sample_token?v->sample.bank_mask:0u) |
           (v->voice.cursor.active?v->active_bank_mask:0u);
}
ss_dev_voice_result_t ss_dev_voice_all_off(ss_dev_voice_t *v,uint32_t epoch)
{
    if(!ready(v) || epoch==0) return SS_DEV_VOICE_INVALID;
    if(epoch<v->epoch) return reject(v,SS_DEV_VOICE_STALE);
    stop_now(v);
    v->epoch=epoch;
    return SS_DEV_VOICE_OK;
}
ss_dev_voice_result_t ss_dev_voice_event(ss_dev_voice_t *v,const ss_bridge_event_t *e)
{
    ss_sample_voice_t next_voice;
    ss_pcm_source_t source;
    ss_audio_result_t audio;
    int occupied;
    if(!ready(v)) return SS_DEV_VOICE_INVALID;
    if(!e || e->epoch==0 || e->note_id==0 || e->layer_id>=SS_BRIDGE_LAYER_COUNT ||
       (e->kind!=SS_BRIDGE_ON && e->kind!=SS_BRIDGE_OFF))
        return reject(v,SS_DEV_VOICE_INVALID);
    if(e->epoch!=v->epoch) return reject(v,SS_DEV_VOICE_STALE);
    if(e->layer_id!=SS_BRIDGE_LEAD) return reject(v,SS_DEV_VOICE_IGNORED);
    if(e->kind==SS_BRIDGE_OFF) {
        if(!v->voice.cursor.active || v->note_id!=e->note_id ||
           v->layer_id!=e->layer_id) return SS_DEV_VOICE_IGNORED;
        if(v->voice.releasing) return SS_DEV_VOICE_IGNORED;
        /* Sólo identidad: metadata de pitch/origin/velocity no decide OFF. */
        audio=ss_sample_voice_note_off(&v->voice);
        if(audio!=SS_AUDIO_OK && audio!=SS_AUDIO_END) {
            stop_now(v);
            return reject(v,SS_DEV_VOICE_AUDIO_ERROR);
        }
        if(!v->voice.cursor.active) clear_identity(v);
        return SS_DEV_VOICE_OK;
    }
    if((e->origin!=SS_BRIDGE_MANUAL && e->origin!=SS_BRIDGE_AUTO) ||
       e->pitch_midi>127 || e->velocity==0 || e->velocity>127 ||
       e->pitch_cents < -1200 || e->pitch_cents > 1200)
        return reject(v,SS_DEV_VOICE_INVALID);
    occupied=v->voice.cursor.active!=0;
    if(occupied && v->note_id==e->note_id && v->layer_id==e->layer_id)
        return SS_DEV_VOICE_IGNORED;
    if(occupied && e->origin==SS_BRIDGE_AUTO && v->origin==SS_BRIDGE_MANUAL)
        return reject(v,SS_DEV_VOICE_BUSY);

    /* Toda la preparación ocurre antes de reemplazar la voz actual.
     * Operaciones de control32, source/step enteros y FPU simple. */
    if(v->sample_token) {
        ss_sample_pitch_t pitch=v->sample.pitch;
        ss_sample_voice_config_t config=v->sample.config;
        pitch.target_midi=e->pitch_midi;
        pitch.target_cents=e->pitch_cents;
        config.gain*=((float)e->velocity/127.0f);
        audio=ss_sample_voice_prepare(&next_voice,&v->sample.source,v->sample_rate_hz,&pitch,&config);
    } else {
        const ss_sample_pitch_t pitch={1,69,e->pitch_midi,0,e->pitch_cents,0};
        const ss_sample_voice_config_t config={
            .loop={1,0,128,64},
            .attack_frames=(v->sample_rate_hz+199u)/200u,
            .release_frames=(v->sample_rate_hz*3u+99u)/100u,
            .gain=(float)e->velocity/127.0f
        };
        audio=ss_pcm_source_init(&source,demo_pcm,128,28160);
        if(audio==SS_AUDIO_OK)
            audio=ss_sample_voice_prepare(&next_voice,&source,v->sample_rate_hz,&pitch,&config);
    }
    if(audio!=SS_AUDIO_OK) {
        if(audio==SS_AUDIO_RANGE) return reject(v,SS_DEV_VOICE_RANGE);
        if(audio==SS_AUDIO_INVALID) return reject(v,SS_DEV_VOICE_INVALID);
        return reject(v,SS_DEV_VOICE_AUDIO_ERROR);
    }
    if(occupied) {
        v->last_stolen_note_id=v->note_id;
        v->last_stolen_epoch=v->epoch;
        v->last_stolen_layer=v->layer_id;
        saturate_increment(&v->stolen_events);
    }
    ss_mem_copy(&v->voice,&next_voice,sizeof next_voice);
    v->note_id=e->note_id;
    v->layer_id=e->layer_id;
    v->origin=e->origin;
    v->active_bank_mask=v->sample_token?v->sample.bank_mask:0u;
    return occupied?SS_DEV_VOICE_STOLEN:SS_DEV_VOICE_OK;
}
ss_dev_voice_result_t ss_dev_voice_render(ss_dev_voice_t *v,int32_t *out,
                                         uint32_t frames,uint32_t gain_q12)
{
    float mono[SS_DEV_VOICE_CHUNK_FRAMES];
    uint32_t offset=0;
    uint32_t clamped=gain_q12>SS_DEV_VOICE_GAIN_ONE?SS_DEV_VOICE_GAIN_ONE:gain_q12;
    float scale=(float)(int32_t)clamped*(2075000.0f/4096.0f);
    if(frames>SS_DEV_VOICE_MAX_FRAMES) return SS_DEV_VOICE_RANGE;
    if(frames!=0 && !out) return SS_DEV_VOICE_INVALID;
    if(frames) silence(out,frames);
    if(!ready(v)) return SS_DEV_VOICE_INVALID;
    while(offset<frames && v->voice.cursor.active) {
        uint32_t count=frames-offset;
        uint32_t rendered,i;
        ss_audio_result_t result;
        if(count>SS_DEV_VOICE_CHUNK_FRAMES) count=SS_DEV_VOICE_CHUNK_FRAMES;
        result=ss_sample_voice_render(&v->voice,mono,count,&rendered);
        if((result!=SS_AUDIO_OK && result!=SS_AUDIO_END) || rendered>count) {
            silence(out,frames);
            stop_now(v);
            return reject(v,SS_DEV_VOICE_AUDIO_ERROR);
        }
        for(i=0;i<count;++i) {
            float sample=mono[i];
            float scaled;
            int32_t value;
            size_t at=(size_t)(offset+i)*2u;
            if(!(sample>=-1.0f && sample<=1.0f)) {
                silence(out,frames);
                stop_now(v);
                return reject(v,SS_DEV_VOICE_AUDIO_ERROR);
            }
            scaled=sample*scale;
            if(scaled>2075000.0f) scaled=2075000.0f;
            if(scaled < -2075000.0f) scaled = -2075000.0f;
            value=(int32_t)scaled;
            out[at]=value;
            out[at+1u]=value;
        }
        offset+=count;
    }
    if(!v->voice.cursor.active) clear_identity(v);
    return SS_DEV_VOICE_OK;
}
