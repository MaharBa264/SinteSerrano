/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sample_store.h"
#include <string.h>

#define STORE_MAGIC UINT32_C(0x53535431)
#define PUBLISHED_MARK UINT32_C(0x50434D31)

static uint32_t crc_byte(uint32_t crc,uint8_t byte)
{
    unsigned bit;
    crc^=byte;
    for(bit=0;bit<8;++bit)
        crc=(crc>>1)^((crc&1u)?UINT32_C(0xEDB88320):0u);
    return crc;
}
static uint32_t crc_u32(uint32_t crc,uint32_t value)
{
    unsigned i;
    for(i=0;i<4;++i) crc=crc_byte(crc,(uint8_t)(value>>(i*8)));
    return crc;
}
static uint32_t crc_u64(uint32_t crc,uint64_t value)
{
    unsigned i;
    for(i=0;i<8;++i) crc=crc_byte(crc,(uint8_t)(value>>(i*8)));
    return crc;
}
ss_store_result_t ss_sample_store_crc_pcm16(const int16_t *pcm,uint64_t frames,uint32_t *out)
{
    uint64_t i;
    uint32_t crc=UINT32_MAX;
    if(!out || (!pcm && frames)) return SS_STORE_INVALID;
    if(frames>SIZE_MAX/sizeof(int16_t)) return SS_STORE_RANGE;
    if(frames && (uintptr_t)pcm % _Alignof(int16_t)) return SS_STORE_INVALID;
    for(i=0;i<frames;++i) {
        uint16_t sample=(uint16_t)pcm[(size_t)i];
        crc=crc_byte(crc,(uint8_t)sample);
        crc=crc_byte(crc,(uint8_t)(sample>>8));
    }
    *out=crc^UINT32_MAX;
    return SS_STORE_OK;
}
static uint32_t record_crc(const ss_sample_store_record_t *r)
{
    uint32_t crc=UINT32_MAX;
    crc=crc_u32(crc,r->schema_version);
    crc=crc_u64(crc,r->generation);
    crc=crc_u64(crc,r->frame_count);
    crc=crc_u32(crc,r->sample_rate_hz);
    crc=crc_u32(crc,r->payload_crc32);
    return crc^UINT32_MAX;
}

/* Sólo rangos RAM del host. No mapa físico ni autorización de escritura. */
static int region(const void *ptr,uint64_t bytes,uintptr_t range[2])
{
    uintptr_t begin=(uintptr_t)ptr;
    if(!ptr || bytes==0 || bytes>UINTPTR_MAX-begin) return 0;
    range[0]=begin;
    range[1]=begin+(uintptr_t)bytes;
    return 1;
}
static ss_store_result_t backend_valid(const ss_sample_store_t *store,
    const ss_sample_store_persist_t *persist,const ss_sample_store_backend_t *backend)
{
    uintptr_t ranges[4][2];
    unsigned i,j;
    if(!store || !persist || !backend) return SS_STORE_INVALID;
    if((uintptr_t)store % _Alignof(ss_sample_store_t) ||
       (uintptr_t)persist % _Alignof(ss_sample_store_persist_t)) return SS_STORE_INVALID;
    if(!region(store,sizeof *store,ranges[0]) ||
       !region(persist,sizeof *persist,ranges[1])) return SS_STORE_INVALID;
    for(i=0;i<2;++i) {
        uint64_t frames=backend->capacity_frames[i];
        if(frames==0 || frames>SIZE_MAX/sizeof(int16_t)) return SS_STORE_RANGE;
        if((uintptr_t)backend->pcm[i] % _Alignof(int16_t) ||
           !region(backend->pcm[i],frames*sizeof(int16_t),ranges[i+2]))
            return SS_STORE_INVALID;
    }
    for(i=0;i<4;++i) for(j=i+1;j<4;++j)
        if(ranges[i][0]<ranges[j][1] && ranges[j][0]<ranges[i][1])
            return SS_STORE_INVALID;
    return SS_STORE_OK;
}
static ss_store_result_t base_valid(const ss_sample_store_t *s)
{
    unsigned i;
    ss_store_result_t result;
    if(!s || s->initialized!=STORE_MAGIC || s->session==0 ||
       s->active_bank < -1 || s->active_bank>1 ||
       s->candidate_bank < -1 || s->candidate_bank>1 ||
       (unsigned)s->phase>(unsigned)SS_STORE_ABORTED)
        return SS_STORE_INVALID;
    result=backend_valid(s,s->persist,&s->backend);
    if(result!=SS_STORE_OK) return result;
    if(s->candidate_bank>=0 &&
       (s->candidate_bank==s->active_bank || s->candidate_frames==0 ||
        s->candidate_frames>s->backend.capacity_frames[s->candidate_bank] ||
        s->written_frames>s->candidate_frames ||
        (s->phase!=SS_STORE_RECEIVING && s->phase!=SS_STORE_VERIFIED)))
        return SS_STORE_INVALID;
    for(i=0;i<SS_STORE_READER_LIMIT;++i)
        if(s->leases[i].id && (s->leases[i].bank>1 ||
           s->leases[i].generation==0 || s->leases[i].id>s->last_reader_id))
            return SS_STORE_INVALID;
    return SS_STORE_OK;
}
static ss_store_result_t ready(const ss_sample_store_t *s)
{
    ss_store_result_t result=base_valid(s);
    if(result!=SS_STORE_OK) return result;
    return s->needs_reset?SS_STORE_CUT:SS_STORE_OK;
}
static int header_valid(const ss_sample_store_t *s,unsigned bank)
{
    const ss_sample_store_record_t *r=&s->persist->records[bank];
    return r->schema_version==1 && r->generation!=0 && r->frame_count!=0 &&
        r->frame_count<=s->backend.capacity_frames[bank] &&
        r->sample_rate_hz>=8000 && r->sample_rate_hz<=192000 &&
        r->record_crc32==record_crc(r);
}
static int published_valid(const ss_sample_store_t *s,unsigned bank)
{
    const ss_sample_store_record_t *r=&s->persist->records[bank];
    uint32_t crc;
    return r->committed==PUBLISHED_MARK && header_valid(s,bank) &&
        ss_sample_store_crc_pcm16(s->backend.pcm[bank],r->frame_count,&crc)==SS_STORE_OK &&
        crc==r->payload_crc32;
}
static ss_store_result_t current_generation(const ss_sample_store_t *s,uint64_t *out)
{
    if(s->active_bank<0) { *out=0; return SS_STORE_OK; }
    if(!published_valid(s,(unsigned)s->active_bank)) return SS_STORE_CORRUPT;
    *out=s->persist->records[s->active_bank].generation;
    return SS_STORE_OK;
}
ss_store_result_t ss_sample_store_mount(ss_sample_store_t *store,
    ss_sample_store_persist_t *persist,const ss_sample_store_backend_t *backend,uint64_t session)
{
    ss_sample_store_t candidate={0};
    ss_store_result_t result=backend_valid(store,persist,backend);
    unsigned bank;
    int corrupt_publication=0;
    if(result!=SS_STORE_OK) return result;
    if(session==0) return SS_STORE_INVALID;
    candidate.persist=persist;
    candidate.backend=*backend;
    candidate.session=session;
    candidate.active_bank=-1;
    candidate.candidate_bank=-1;
    candidate.initialized=STORE_MAGIC;
    for(bank=0;bank<2;++bank) {
        const ss_sample_store_record_t *r=&persist->records[bank];
        int valid_header=header_valid(&candidate,bank);
        if(valid_header && r->generation>candidate.high_generation)
            candidate.high_generation=r->generation;
        if(r->committed!=0 && !valid_header) candidate.generation_uncertain=1;
        if(published_valid(&candidate,bank)) {
            if(candidate.active_bank>=0) {
                uint64_t previous=persist->records[candidate.active_bank].generation;
                if(previous==r->generation) return SS_STORE_CORRUPT;
                if(previous>r->generation) continue;
            }
            candidate.active_bank=(int)bank;
        } else if(r->committed!=0) corrupt_publication=1;
    }
    if(candidate.active_bank<0 && corrupt_publication) return SS_STORE_CORRUPT;
    *store=candidate;
    return SS_STORE_OK;
}
ss_store_result_t ss_sample_store_reset(ss_sample_store_t *store)
{
    ss_sample_store_t candidate;
    ss_store_result_t result=base_valid(store);
    if(result!=SS_STORE_OK) return result;
    if(store->session==UINT64_MAX) return SS_STORE_OVERFLOW;
    result=ss_sample_store_mount(&candidate,store->persist,&store->backend,store->session+1);
    if(result!=SS_STORE_OK) return result;
    *store=candidate;
    return SS_STORE_OK;
}
ss_store_result_t ss_sample_store_generation(const ss_sample_store_t *store,uint64_t *out)
{
    uint64_t generation;
    ss_store_result_t result=ready(store);
    if(!out) return SS_STORE_INVALID;
    if(result!=SS_STORE_OK) return result;
    result=current_generation(store,&generation);
    if(result==SS_STORE_OK) *out=generation;
    return result;
}
static int bank_pinned(const ss_sample_store_t *s,unsigned bank)
{
    unsigned i;
    for(i=0;i<SS_STORE_READER_LIMIT;++i)
        if(s->leases[i].id && s->leases[i].bank==bank) return 1;
    return 0;
}
static ss_store_result_t checkpoint(ss_sample_store_t *s,ss_store_cut_point_t point)
{
    if(s->cut_point!=point) return SS_STORE_OK;
    if(s->cut_occurrence>1) { --s->cut_occurrence; return SS_STORE_OK; }
    s->cut_point=SS_STORE_CUT_NONE;
    s->cut_occurrence=0;
    s->needs_reset=1;
    return SS_STORE_CUT;
}
ss_store_result_t ss_sample_store_begin(ss_sample_store_t *s,uint64_t expected,
    uint64_t frames,uint32_t rate,uint32_t crc)
{
    uint64_t generation;
    int bank;
    ss_store_result_t result=ready(s);
    if(result!=SS_STORE_OK) return result;
    if(s->candidate_bank>=0) return SS_STORE_BUSY;
    if(s->generation_uncertain) return SS_STORE_CORRUPT;
    result=current_generation(s,&generation);
    if(result!=SS_STORE_OK) return result;
    if(expected!=generation) return SS_STORE_CONFLICT;
    if(frames==0 || frames>SIZE_MAX/sizeof(int16_t) || rate<8000 || rate>192000)
        return SS_STORE_RANGE;
    if(s->high_generation==UINT64_MAX) return SS_STORE_OVERFLOW;
    bank=s->active_bank<0?0:1-s->active_bank;
    if(s->active_bank<0 &&
       (s->backend.capacity_frames[bank]<frames || bank_pinned(s,(unsigned)bank)))
        bank=1;
    if(s->backend.capacity_frames[bank]<frames) return SS_STORE_NO_SPACE;
    if(bank_pinned(s,(unsigned)bank)) return SS_STORE_BUSY;
    /* Primer efecto persistente sólo después de toda validación/reserva. */
    s->persist->records[bank].committed=0;
    s->candidate_bank=bank;
    s->expected_generation=expected;
    s->candidate_generation=s->high_generation+1;
    s->candidate_frames=frames;
    s->written_frames=0;
    s->candidate_rate_hz=rate;
    s->expected_crc32=crc;
    s->phase=SS_STORE_RECEIVING;
    return checkpoint(s,SS_STORE_CUT_AFTER_BEGIN);
}
ss_store_result_t ss_sample_store_write(ss_sample_store_t *s,uint64_t offset,
    const int16_t *pcm,uint32_t frames,uint32_t expected_crc)
{
    uint32_t crc;
    ss_store_result_t result=ready(s);
    if(result!=SS_STORE_OK) return result;
    if(s->candidate_bank<0 || s->phase!=SS_STORE_RECEIVING) return SS_STORE_STATE;
    if(frames==0 || frames>SS_STORE_MAX_BLOCK_FRAMES ||
       offset>s->candidate_frames || frames>s->candidate_frames-offset)
        return SS_STORE_RANGE;
    if(offset!=s->written_frames) return SS_STORE_CONFLICT;
    result=ss_sample_store_crc_pcm16(pcm,frames,&crc);
    if(result!=SS_STORE_OK) return result;
    if(crc!=expected_crc) return SS_STORE_CRC;
    memmove(s->backend.pcm[s->candidate_bank]+(size_t)offset,pcm,frames*sizeof *pcm);
    s->written_frames+=frames;
    return checkpoint(s,SS_STORE_CUT_AFTER_WRITE);
}
ss_store_result_t ss_sample_store_verify(ss_sample_store_t *s)
{
    uint32_t crc;
    ss_store_result_t result=ready(s);
    if(result!=SS_STORE_OK) return result;
    if(s->candidate_bank<0 ||
       (s->phase!=SS_STORE_RECEIVING && s->phase!=SS_STORE_VERIFIED) ||
       s->written_frames!=s->candidate_frames) return SS_STORE_STATE;
    result=ss_sample_store_crc_pcm16(s->backend.pcm[s->candidate_bank],s->candidate_frames,&crc);
    if(result!=SS_STORE_OK) return result;
    if(crc!=s->expected_crc32) return SS_STORE_CRC;
    s->phase=SS_STORE_VERIFIED;
    return checkpoint(s,SS_STORE_CUT_AFTER_VERIFY);
}
static void clear_candidate(ss_sample_store_t *s)
{
    s->candidate_bank=-1;
    s->expected_generation=0;
    s->candidate_generation=0;
    s->candidate_frames=0;
    s->written_frames=0;
    s->candidate_rate_hz=0;
    s->expected_crc32=0;
}
ss_store_result_t ss_sample_store_commit(ss_sample_store_t *s)
{
    uint64_t generation;
    uint32_t crc;
    ss_sample_store_record_t record={0};
    ss_store_result_t result=ready(s);
    int bank;
    if(result!=SS_STORE_OK) return result;
    result=current_generation(s,&generation);
    if(result!=SS_STORE_OK) return result;
    if(s->phase==SS_STORE_PUBLISHED && s->candidate_bank<0) return SS_STORE_OK;
    if(s->candidate_bank<0 || s->phase!=SS_STORE_VERIFIED) return SS_STORE_STATE;
    if(generation!=s->expected_generation) return SS_STORE_CONFLICT;
    bank=s->candidate_bank;
    result=ss_sample_store_crc_pcm16(s->backend.pcm[bank],s->candidate_frames,&crc);
    if(result!=SS_STORE_OK) return result;
    if(crc!=s->expected_crc32) return SS_STORE_CRC;
    record.schema_version=1;
    record.generation=s->candidate_generation;
    record.frame_count=s->candidate_frames;
    record.sample_rate_hz=s->candidate_rate_hz;
    record.payload_crc32=crc;
    record.record_crc32=record_crc(&record);
    s->persist->records[bank]=record; /* committed0: todavía invisible. */
    s->high_generation=record.generation;
    result=checkpoint(s,SS_STORE_CUT_AFTER_RECORD);
    if(result!=SS_STORE_OK) return result;
    s->persist->records[bank].committed=PUBLISHED_MARK; /* Atómico sólo en modelo. */
    result=checkpoint(s,SS_STORE_CUT_AFTER_PUBLISH);
    if(result!=SS_STORE_OK) return result;
    s->active_bank=bank;
    clear_candidate(s);
    s->phase=SS_STORE_PUBLISHED;
    return SS_STORE_OK;
}
ss_store_result_t ss_sample_store_abort(ss_sample_store_t *s)
{
    ss_store_result_t result=ready(s);
    if(result!=SS_STORE_OK) return result;
    if(s->candidate_bank<0) {
        if(s->phase==SS_STORE_PUBLISHED) return SS_STORE_ALREADY_COMMITTED;
        return s->phase==SS_STORE_ABORTED?SS_STORE_OK:SS_STORE_STATE;
    }
    s->persist->records[s->candidate_bank].committed=0;
    clear_candidate(s);
    s->phase=SS_STORE_ABORTED;
    return checkpoint(s,SS_STORE_CUT_AFTER_ABORT);
}
static unsigned find_reader(const ss_sample_store_t *s,const ss_sample_store_reader_t *r)
{
    unsigned i;
    if(!r || r->owner!=s || r->session!=s->session || r->id==0)
        return SS_STORE_READER_LIMIT;
    for(i=0;i<SS_STORE_READER_LIMIT;++i)
        if(s->leases[i].id==r->id) return i;
    return SS_STORE_READER_LIMIT;
}
ss_store_result_t ss_sample_store_acquire(ss_sample_store_t *s,ss_sample_store_reader_t *out)
{
    ss_sample_store_reader_t reader;
    const ss_sample_store_record_t *record;
    ss_store_result_t result=ready(s);
    unsigned i;
    if(!out) return SS_STORE_INVALID;
    if(result!=SS_STORE_OK) return result;
    if(s->active_bank<0) return SS_STORE_EMPTY;
    if(!published_valid(s,(unsigned)s->active_bank)) return SS_STORE_CORRUPT;
    for(i=0;i<SS_STORE_READER_LIMIT;++i) if(s->leases[i].id==0) break;
    if(i==SS_STORE_READER_LIMIT) return SS_STORE_BUSY;
    if(s->last_reader_id==UINT64_MAX) return SS_STORE_OVERFLOW;
    record=&s->persist->records[s->active_bank];
    reader.owner=s;
    reader.session=s->session;
    reader.id=s->last_reader_id+1;
    s->leases[i]=(ss_sample_store_lease_t){reader.id,record->generation,(unsigned)s->active_bank};
    s->last_reader_id=reader.id;
    *out=reader;
    return SS_STORE_OK;
}
ss_store_result_t ss_sample_store_view(const ss_sample_store_t *s,
    const ss_sample_store_reader_t *reader,ss_sample_store_view_t *out)
{
    ss_sample_store_view_t view;
    const ss_sample_store_lease_t *lease;
    const ss_sample_store_record_t *record;
    unsigned slot;
    ss_store_result_t result=ready(s);
    if(!out) return SS_STORE_INVALID;
    if(result!=SS_STORE_OK) return result;
    slot=find_reader(s,reader);
    if(slot==SS_STORE_READER_LIMIT) return SS_STORE_STALE;
    lease=&s->leases[slot];
    record=&s->persist->records[lease->bank];
    if(!published_valid(s,lease->bank) || record->generation!=lease->generation)
        return SS_STORE_CORRUPT;
    view.pcm=s->backend.pcm[lease->bank];
    view.frame_count=record->frame_count;
    view.generation=record->generation;
    view.sample_rate_hz=record->sample_rate_hz;
    *out=view;
    return SS_STORE_OK;
}
ss_store_result_t ss_sample_store_release(ss_sample_store_t *s,ss_sample_store_reader_t *reader)
{
    unsigned slot;
    ss_store_result_t result=ready(s);
    if(result!=SS_STORE_OK) return result;
    slot=find_reader(s,reader);
    if(slot==SS_STORE_READER_LIMIT) return SS_STORE_STALE;
    s->leases[slot]=(ss_sample_store_lease_t){0};
    *reader=(ss_sample_store_reader_t){0};
    return SS_STORE_OK;
}
ss_store_result_t ss_sample_store_arm_cut(ss_sample_store_t *s,
    ss_store_cut_point_t point,uint32_t occurrence)
{
    ss_store_result_t result=ready(s);
    if(result!=SS_STORE_OK) return result;
    if((unsigned)point>(unsigned)SS_STORE_CUT_AFTER_ABORT ||
       (point==SS_STORE_CUT_NONE?occurrence!=0:occurrence==0)) return SS_STORE_INVALID;
    s->cut_point=point;
    s->cut_occurrence=occurrence;
    return SS_STORE_OK;
}
