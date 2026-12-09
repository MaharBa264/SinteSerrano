/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sample_store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, groups;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(EXIT_FAILURE); \
} } while(0)

typedef struct {
    int16_t banks[2][16];
    ss_sample_store_persist_t persist;
    ss_sample_store_t store;
} fixture_t;

static const int16_t old_pcm[] = {1000,-2000,3000,-4000,5000,-6000};
static const int16_t new_pcm[] = {7,8,9,10};

static uint32_t crc(const int16_t *pcm, uint64_t count)
{
    uint32_t value = 0;
    CHECK(ss_sample_store_crc_pcm16(pcm,count,&value) == SS_STORE_OK);
    return value;
}

static void init(fixture_t *f)
{
    ss_sample_store_backend_t backend = {{f->banks[0],f->banks[1]},{16,16}};
    memset(f,0,sizeof *f);
    CHECK(ss_sample_store_mount(&f->store,&f->persist,&backend,1) == SS_STORE_OK);
}

static uint64_t generation(fixture_t *f)
{
    uint64_t value = UINT64_MAX;
    CHECK(ss_sample_store_generation(&f->store,&value) == SS_STORE_OK);
    return value;
}

static void put(fixture_t *f,const int16_t *pcm,uint32_t count)
{
    CHECK(ss_sample_store_begin(&f->store,generation(f),count,22050,crc(pcm,count)) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f->store,0,pcm,count,crc(pcm,count)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&f->store) == SS_STORE_OK);
    CHECK(ss_sample_store_commit(&f->store) == SS_STORE_OK);
}

static void expect_active(fixture_t *f,uint64_t gen,const int16_t *pcm,uint32_t count)
{
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    CHECK(ss_sample_store_acquire(&f->store,&reader) == SS_STORE_OK);
    CHECK(ss_sample_store_view(&f->store,&reader,&view) == SS_STORE_OK);
    CHECK(view.generation == gen && view.frame_count == count && view.sample_rate_hz == 22050);
    CHECK(memcmp(view.pcm,pcm,count*sizeof *pcm) == 0);
    CHECK(ss_sample_store_release(&f->store,&reader) == SS_STORE_OK);
}

static void crc_and_empty_mount(void)
{
    fixture_t f;
    const int16_t ascii[] = {0x3231,0x3433,0x3635,0x3837};
    uint32_t value = 99;
    ss_sample_store_reader_t reader = {0};
    init(&f);
    CHECK(crc(ascii,4) == UINT32_C(0x9AE0DAAF)); /* ASCII12345678, bytes LE. */
    CHECK(crc(old_pcm,6) == UINT32_C(0x47BA9380));
    CHECK(crc(new_pcm,4) == UINT32_C(0x0453F31D));
    CHECK(ss_sample_store_crc_pcm16(NULL,0,&value) == SS_STORE_OK && value == 0);
    value=99;
    CHECK(ss_sample_store_crc_pcm16(NULL,1,&value) == SS_STORE_INVALID && value == 99);
    CHECK(ss_sample_store_crc_pcm16(old_pcm,6,NULL) == SS_STORE_INVALID);
    CHECK(generation(&f) == 0);
    CHECK(ss_sample_store_acquire(&f.store,&reader) == SS_STORE_EMPTY && reader.id == 0);
}

static void publication_keeps_old_reader_exact(void)
{
    fixture_t f;
    ss_sample_store_reader_t old_reader;
    ss_sample_store_view_t old_view;
    init(&f); put(&f,old_pcm,6);
    CHECK(generation(&f) == 1);
    CHECK(ss_sample_store_acquire(&f.store,&old_reader) == SS_STORE_OK);
    CHECK(ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,2,crc(new_pcm,2)) == SS_STORE_OK);
    expect_active(&f,1,old_pcm,6);
    CHECK(ss_sample_store_write(&f.store,2,new_pcm+2,2,crc(new_pcm+2,2)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&f.store) == SS_STORE_OK);
    CHECK(generation(&f) == 1);
    CHECK(ss_sample_store_commit(&f.store) == SS_STORE_OK);
    expect_active(&f,2,new_pcm,4);
    CHECK(ss_sample_store_view(&f.store,&old_reader,&old_view) == SS_STORE_OK);
    CHECK(old_view.generation == 1 && old_view.frame_count == 6);
    CHECK(memcmp(old_view.pcm,old_pcm,sizeof old_pcm) == 0);
    CHECK(ss_sample_store_commit(&f.store) == SS_STORE_OK);
    CHECK(ss_sample_store_abort(&f.store) == SS_STORE_ALREADY_COMMITTED);
    CHECK(ss_sample_store_release(&f.store,&old_reader) == SS_STORE_OK);
}

static void bad_block_and_offsets_do_not_mutate(void)
{
    fixture_t f,before;
    init(&f); put(&f,old_pcm,6);
    CHECK(ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4)) == SS_STORE_OK);
    before=f;
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,2,crc(new_pcm,2)^1u) == SS_STORE_CRC);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
    CHECK(ss_sample_store_write(&f.store,1,new_pcm,2,crc(new_pcm,2)) == SS_STORE_CONFLICT);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
    CHECK(ss_sample_store_write(&f.store,UINT64_MAX,new_pcm,2,0) == SS_STORE_RANGE);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,0,0) == SS_STORE_RANGE);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,SS_STORE_MAX_BLOCK_FRAMES+1u,0) == SS_STORE_RANGE);
    CHECK(ss_sample_store_write(&f.store,0,NULL,2,0) == SS_STORE_INVALID);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
    CHECK(ss_sample_store_verify(&f.store) == SS_STORE_STATE);
    CHECK(ss_sample_store_commit(&f.store) == SS_STORE_STATE);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,4,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&f.store) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f.store,4,new_pcm,1,0) == SS_STORE_STATE);
}

static void payload_corruption_and_abort_preserve_previous(void)
{
    fixture_t f;
    init(&f); put(&f,old_pcm,6);
    CHECK(ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4)^1u) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,4,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&f.store) == SS_STORE_CRC);
    CHECK(ss_sample_store_abort(&f.store) == SS_STORE_OK);
    CHECK(ss_sample_store_abort(&f.store) == SS_STORE_OK);
    expect_active(&f,1,old_pcm,6);
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
    expect_active(&f,1,old_pcm,6);
    CHECK(ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,4,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&f.store) == SS_STORE_OK);
    f.banks[f.store.candidate_bank][2]^=1;
    CHECK(ss_sample_store_commit(&f.store) == SS_STORE_CRC);
    expect_active(&f,1,old_pcm,6);
    CHECK(ss_sample_store_abort(&f.store) == SS_STORE_OK);
}

static void rejection_before_invalidation(void)
{
    fixture_t f,before;
    init(&f);
    f.store.backend.capacity_frames[0]=8;
    f.store.backend.capacity_frames[1]=4;
    put(&f,old_pcm,6);
    before=f;
    CHECK(ss_sample_store_begin(&f.store,1,5,22050,0) == SS_STORE_NO_SPACE);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
    CHECK(ss_sample_store_begin(&f.store,0,4,22050,0) == SS_STORE_CONFLICT);
    CHECK(ss_sample_store_begin(&f.store,1,0,22050,0) == SS_STORE_RANGE);
    CHECK(ss_sample_store_begin(&f.store,1,UINT64_MAX,22050,0) == SS_STORE_RANGE);
    CHECK(ss_sample_store_begin(&f.store,1,4,0,0) == SS_STORE_RANGE);
    CHECK(ss_sample_store_begin(&f.store,1,4,192001,0) == SS_STORE_RANGE);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
    CHECK(ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_begin(&f.store,1,4,22050,0) == SS_STORE_BUSY);
}

static void reader_pin_blocks_reclamation_and_duplicate_release(void)
{
    fixture_t f,before;
    ss_sample_store_reader_t reader,copy;
    ss_sample_store_view_t view;
    init(&f); put(&f,old_pcm,6);
    CHECK(ss_sample_store_acquire(&f.store,&reader) == SS_STORE_OK);
    copy=reader;
    put(&f,new_pcm,4);
    before=f;
    CHECK(ss_sample_store_begin(&f.store,2,6,22050,crc(old_pcm,6)) == SS_STORE_BUSY);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
    CHECK(ss_sample_store_view(&f.store,&reader,&view) == SS_STORE_OK);
    CHECK(memcmp(view.pcm,old_pcm,sizeof old_pcm) == 0);
    CHECK(ss_sample_store_release(&f.store,&reader) == SS_STORE_OK);
    CHECK(ss_sample_store_release(&f.store,&copy) == SS_STORE_STALE);
    put(&f,old_pcm,6);
    CHECK(generation(&f) == 3);
    CHECK(ss_sample_store_view(&f.store,&copy,&view) == SS_STORE_STALE);
}

static void reader_capacity_and_reset_session(void)
{
    fixture_t f;
    ss_sample_store_reader_t readers[SS_STORE_READER_LIMIT],extra={0},old;
    ss_sample_store_view_t view;
    unsigned i;
    init(&f); put(&f,old_pcm,6);
    for(i=0;i<SS_STORE_READER_LIMIT;++i)
        CHECK(ss_sample_store_acquire(&f.store,&readers[i]) == SS_STORE_OK);
    CHECK(ss_sample_store_acquire(&f.store,&extra) == SS_STORE_BUSY && extra.id == 0);
    old=readers[0];
    /* Simular reset sólo tras detener las voces; los handles ya no se usan como PCM. */
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
    CHECK(ss_sample_store_view(&f.store,&old,&view) == SS_STORE_STALE);
    CHECK(ss_sample_store_release(&f.store,&old) == SS_STORE_STALE);
    CHECK(ss_sample_store_acquire(&f.store,&extra) == SS_STORE_OK);
    CHECK(extra.session != readers[0].session);
    CHECK(ss_sample_store_release(&f.store,&extra) == SS_STORE_OK);
    f.store.last_reader_id=UINT64_MAX;
    CHECK(ss_sample_store_acquire(&f.store,&extra) == SS_STORE_OVERFLOW);
}

static void cuts_at_each_stage_recover_whole_generation(void)
{
    unsigned point,occurrence;
    for(point=SS_STORE_CUT_AFTER_BEGIN;point<=SS_STORE_CUT_AFTER_ABORT;++point) {
        for(occurrence=1;occurrence<=(point==SS_STORE_CUT_AFTER_WRITE?2u:1u);++occurrence) {
            fixture_t f;
            ss_store_result_t result;
            uint64_t ignored=999;
            init(&f); put(&f,old_pcm,6);
            CHECK(ss_sample_store_arm_cut(&f.store,(ss_store_cut_point_t)point,occurrence) == SS_STORE_OK);
            result=ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4));
            if(result==SS_STORE_OK) result=ss_sample_store_write(&f.store,0,new_pcm,2,crc(new_pcm,2));
            if(result==SS_STORE_OK) result=ss_sample_store_write(&f.store,2,new_pcm+2,2,crc(new_pcm+2,2));
            if(result==SS_STORE_OK) result=ss_sample_store_verify(&f.store);
            if(result==SS_STORE_OK) result=point==SS_STORE_CUT_AFTER_ABORT ?
                ss_sample_store_abort(&f.store) : ss_sample_store_commit(&f.store);
            CHECK(result == SS_STORE_CUT);
            CHECK(ss_sample_store_generation(&f.store,&ignored) == SS_STORE_CUT && ignored==999);
            CHECK(ss_sample_store_begin(&f.store,1,1,22050,0) == SS_STORE_CUT);
            CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
            if(point==SS_STORE_CUT_AFTER_PUBLISH) expect_active(&f,2,new_pcm,4);
            else expect_active(&f,1,old_pcm,6);
        }
    }
}

static void first_upload_cut_is_empty_or_new(void)
{
    fixture_t f;
    ss_sample_store_reader_t reader={0};
    init(&f);
    CHECK(ss_sample_store_begin(&f.store,0,4,22050,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,2,crc(new_pcm,2)) == SS_STORE_OK);
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
    CHECK(generation(&f) == 0);
    CHECK(ss_sample_store_acquire(&f.store,&reader) == SS_STORE_EMPTY);
    CHECK(ss_sample_store_arm_cut(&f.store,SS_STORE_CUT_AFTER_PUBLISH,1) == SS_STORE_OK);
    CHECK(ss_sample_store_begin(&f.store,0,4,22050,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f.store,0,new_pcm,4,crc(new_pcm,4)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&f.store) == SS_STORE_OK);
    CHECK(ss_sample_store_commit(&f.store) == SS_STORE_CUT);
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
    expect_active(&f,1,new_pcm,4);
}

static void corruption_fallback_and_generation_high_water(void)
{
    fixture_t f;
    int newer;
    init(&f); put(&f,old_pcm,6); put(&f,new_pcm,4);
    newer=f.store.active_bank;
    f.banks[newer][0]^=1;
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
    expect_active(&f,1,old_pcm,6);
    put(&f,new_pcm,4);
    CHECK(generation(&f) == 3); /* Nunca reutiliza gen2 con metadata válida. */
    f.persist.records[f.store.active_bank].record_crc32^=1;
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
    expect_active(&f,1,old_pcm,6);
    /* Metadata publicada indescifrable: lectura anterior sí, reemplazo no. */
    CHECK(ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4)) == SS_STORE_CORRUPT);
    f.banks[f.store.active_bank][0]^=1;
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_CORRUPT);
}

static void generation_and_session_never_wrap(void)
{
    fixture_t f,before;
    init(&f); put(&f,old_pcm,6);
    f.store.high_generation=UINT64_MAX-1;
    put(&f,new_pcm,4);
    CHECK(generation(&f) == UINT64_MAX);
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
    before=f;
    CHECK(ss_sample_store_begin(&f.store,UINT64_MAX,6,22050,0) == SS_STORE_OVERFLOW);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
    f.store.session=UINT64_MAX;
    before=f;
    CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OVERFLOW);
    CHECK(memcmp(&f,&before,sizeof f) == 0);
}

static void backend_validation_and_invalid_calls(void)
{
    fixture_t f;
    ss_sample_store_t out={0};
    ss_sample_store_backend_t backend;
    ss_sample_store_reader_t reader={0};
    ss_sample_store_view_t view={0};
    uint64_t gen=88;
    init(&f);
    backend=f.store.backend;
    CHECK(ss_sample_store_mount(NULL,&f.persist,&backend,1) == SS_STORE_INVALID);
    CHECK(ss_sample_store_mount(&out,NULL,&backend,1) == SS_STORE_INVALID);
    CHECK(ss_sample_store_mount(&out,&f.persist,NULL,1) == SS_STORE_INVALID);
    CHECK(ss_sample_store_mount(&out,&f.persist,&backend,0) == SS_STORE_INVALID);
    backend.pcm[1]=backend.pcm[0]+1;
    CHECK(ss_sample_store_mount(&out,&f.persist,&backend,1) == SS_STORE_INVALID);
    backend=f.store.backend; backend.capacity_frames[1]=0;
    CHECK(ss_sample_store_mount(&out,&f.persist,&backend,1) == SS_STORE_RANGE);
    backend=f.store.backend; backend.capacity_frames[1]=UINT64_MAX;
    CHECK(ss_sample_store_mount(&out,&f.persist,&backend,1) == SS_STORE_RANGE);
    CHECK(ss_sample_store_generation(&out,&gen) == SS_STORE_INVALID && gen==88);
    CHECK(ss_sample_store_generation(&f.store,NULL) == SS_STORE_INVALID);
    CHECK(ss_sample_store_acquire(&f.store,NULL) == SS_STORE_INVALID);
    CHECK(ss_sample_store_view(&f.store,&reader,&view) == SS_STORE_STALE);
    CHECK(ss_sample_store_release(&f.store,&reader) == SS_STORE_STALE);
    CHECK(ss_sample_store_view(&f.store,&reader,NULL) == SS_STORE_INVALID);
    CHECK(ss_sample_store_commit(&f.store) == SS_STORE_STATE);
    CHECK(ss_sample_store_abort(&f.store) == SS_STORE_STATE);
    CHECK(ss_sample_store_arm_cut(&f.store,(ss_store_cut_point_t)99,1) == SS_STORE_INVALID);
    CHECK(ss_sample_store_arm_cut(&f.store,SS_STORE_CUT_AFTER_WRITE,0) == SS_STORE_INVALID);
    CHECK(ss_sample_store_arm_cut(&f.store,SS_STORE_CUT_NONE,0) == SS_STORE_OK);
}

/* ------------------------------------------------ A09-manifest (schema v2) */
static ss_sample_store_manifest_t manifest_a(void)
{
    ss_sample_store_manifest_t m;
    unsigned i;
    memset(&m,0,sizeof m);
    for(i=0;i<16;++i) m.asset_id[i]=(uint8_t)(0xA0+i);
    m.format=SS_STORE_FORMAT_PCM16_MONO;
    m.tonal_mode=0; m.root_midi=57; m.root_cents=-12;
    m.loop_mode=1; m.loop_start=1; m.loop_end=4;
    m.name_len=6; memcpy(m.name,"Vidala",6);
    return m;
}
static ss_sample_store_manifest_t manifest_b(void)
{
    ss_sample_store_manifest_t m;
    unsigned i;
    memset(&m,0,sizeof m);
    for(i=0;i<16;++i) m.asset_id[i]=(uint8_t)(0x10*i+1);
    m.format=SS_STORE_FORMAT_PCM16_MONO;
    m.tonal_mode=1; m.root_midi=SS_STORE_UNPITCHED_ROOT; m.root_cents=0;
    m.loop_mode=0;
    m.name_len=32; memset(m.name,'b',32);
    return m;
}
static int manifest_eq(const ss_sample_store_manifest_t *a,const ss_sample_store_manifest_t *b)
{
    return memcmp(a->asset_id,b->asset_id,16)==0 && a->loop_start==b->loop_start &&
        a->loop_end==b->loop_end && a->root_cents==b->root_cents && a->format==b->format &&
        a->tonal_mode==b->tonal_mode && a->loop_mode==b->loop_mode &&
        a->root_midi==b->root_midi && a->name_len==b->name_len &&
        memcmp(a->name,b->name,sizeof a->name)==0;
}
static void put_manifest(fixture_t *f,const int16_t *pcm,uint32_t count,
    const ss_sample_store_manifest_t *m)
{
    CHECK(ss_sample_store_begin_manifest(&f->store,generation(f),count,22050,crc(pcm,count),m) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&f->store,0,pcm,count,crc(pcm,count)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&f->store) == SS_STORE_OK);
    CHECK(ss_sample_store_commit(&f->store) == SS_STORE_OK);
}
/* "Reinicio": store nuevo montado sobre el mismo persist y bancos. */
static ss_store_result_t remount(fixture_t *f,uint64_t session)
{
    ss_sample_store_backend_t backend = {{f->banks[0],f->banks[1]},{16,16}};
    memset(&f->store,0x5A,sizeof f->store);
    return ss_sample_store_mount(&f->store,&f->persist,&backend,session);
}
static void expect_asset(fixture_t *f,uint64_t gen,uint64_t previous,uint32_t frames,
    const int16_t *pcm,const ss_sample_store_manifest_t *m)
{
    ss_sample_store_asset_t asset;
    CHECK(ss_sample_store_active_asset(&f->store,&asset) == SS_STORE_OK);
    CHECK(asset.schema_version==SS_STORE_SCHEMA_V2 && asset.generation==gen &&
          asset.previous_generation==previous && asset.frame_count==frames &&
          asset.sample_rate_hz==22050 && asset.payload_crc32==crc(pcm,frames));
    CHECK(manifest_eq(&asset.manifest,m));
    expect_active(f,gen,pcm,frames);
}
static uint32_t crc_bytes(const uint8_t *p,size_t n)
{
    uint32_t c=UINT32_MAX;
    size_t i;
    unsigned bit;
    for(i=0;i<n;++i) { c^=p[i]; for(bit=0;bit<8;++bit) c=(c>>1)^((c&1u)?UINT32_C(0xEDB88320):0u); }
    return c^UINT32_MAX;
}

static void manifest_v2_persists_across_mount(void)
{
    fixture_t f;
    ss_sample_store_manifest_t a=manifest_a(),b=manifest_b();
    ss_sample_store_asset_t asset;
    uint8_t bytes[SS_STORE_RECORD_V2_BYTES];
    const ss_sample_store_record_t *r;
    init(&f);
    CHECK(ss_sample_store_active_asset(&f.store,&asset) == SS_STORE_EMPTY);
    CHECK(ss_sample_store_active_asset(&f.store,NULL) == SS_STORE_INVALID);
    put_manifest(&f,old_pcm,6,&a);
    expect_asset(&f,1,0,6,old_pcm,&a);
    CHECK(remount(&f,2) == SS_STORE_OK);
    expect_asset(&f,1,0,6,old_pcm,&a);
    put_manifest(&f,new_pcm,4,&b);
    CHECK(remount(&f,3) == SS_STORE_OK);
    expect_asset(&f,2,1,4,new_pcm,&b);
    /* Serialización canónica: offsets documentados y CRC sobre 108 bytes. */
    r=&f.persist.records[f.store.active_bank];
    CHECK(r->schema_version==SS_STORE_SCHEMA_V2 && r->manifest_present==1);
    ss_sample_store_record_encode(r,bytes);
    CHECK(bytes[0]==2 && bytes[1]==0 && bytes[4]==2 && bytes[12]==1 && bytes[20]==4);
    CHECK(bytes[28]==(22050&255) && bytes[29]==(22050>>8) && bytes[36]==1 && bytes[37]==1);
    CHECK(bytes[38]==1 && bytes[39]==0 && bytes[40]==0xFF && bytes[41]==32);
    CHECK(bytes[44]==1 && bytes[59]==0xF1 && bytes[76]=='b' && bytes[107]=='b');
    CHECK(crc_bytes(bytes,SS_STORE_RECORD_V2_CRC_BYTES)==r->record_crc32);
    CHECK(((uint32_t)bytes[108]|(uint32_t)bytes[109]<<8|(uint32_t)bytes[110]<<16|
          (uint32_t)bytes[111]<<24) == r->record_crc32);
    /* El banco anterior conserva su registro v2 íntegro (generación 1). */
    CHECK(f.persist.records[1-f.store.active_bank].generation==1 &&
          manifest_eq(&f.persist.records[1-f.store.active_bank].manifest,&a));
    /* begin sin manifest publica v2 sin manifest: NO_MANIFEST, datos sí. */
    put(&f,old_pcm,6);
    CHECK(remount(&f,4) == SS_STORE_OK);
    CHECK(ss_sample_store_active_asset(&f.store,&asset) == SS_STORE_NO_MANIFEST);
    CHECK(asset.generation==3 && asset.previous_generation==2 && asset.schema_version==2 &&
          asset.manifest.name_len==0);
    expect_active(&f,3,old_pcm,6);
}

static void manifest_validation_before_write(void)
{
    typedef struct { const char *what; ss_store_result_t expected; } bad_t;
    static const bad_t cases[] = {
        {"format",SS_STORE_INVALID},{"tonal",SS_STORE_INVALID},{"root128",SS_STORE_INVALID},
        {"cents100",SS_STORE_INVALID},{"cents-100",SS_STORE_INVALID},{"unpitched_root",SS_STORE_INVALID},
        {"unpitched_cents",SS_STORE_INVALID},{"name0",SS_STORE_INVALID},{"name33",SS_STORE_INVALID},
        {"name_nul",SS_STORE_INVALID},{"name_pad",SS_STORE_INVALID},{"loop_mode",SS_STORE_INVALID},
        {"loop_off_start",SS_STORE_INVALID},{"loop_off_end",SS_STORE_INVALID},
        {"loop_end_gt",SS_STORE_RANGE},{"loop_inverted",SS_STORE_RANGE},{"loop_short",SS_STORE_RANGE},
    };
    unsigned i;
    for(i=0;i<sizeof cases/sizeof cases[0];++i) {
        fixture_t f;
        ss_sample_store_persist_t before;
        int16_t banks_before[2][16];
        ss_sample_store_manifest_t m=manifest_a();
        switch(i) {
        case 0: m.format=2; break;
        case 1: m.tonal_mode=2; break;
        case 2: m.root_midi=128; break;
        case 3: m.root_cents=100; break;
        case 4: m.root_cents=-100; break;
        case 5: m.tonal_mode=1; m.root_cents=0; break;
        case 6: m.tonal_mode=1; m.root_midi=SS_STORE_UNPITCHED_ROOT; break;
        case 7: m.name_len=0; memset(m.name,0,sizeof m.name); break;
        case 8: m.name_len=33; break;
        case 9: m.name[2]=0; break;
        case 10: m.name[20]='x'; break;
        case 11: m.loop_mode=2; break;
        case 12: m.loop_mode=0; m.loop_start=1; m.loop_end=0; break;
        case 13: m.loop_mode=0; m.loop_start=0; m.loop_end=4; break;
        case 14: m.loop_end=5; break; /* frames=4 abajo */
        case 15: m.loop_start=3; m.loop_end=3; break;
        default: m.loop_start=2; m.loop_end=3; break;
        }
        init(&f); put(&f,old_pcm,6);
        memcpy(&before,&f.persist,sizeof before);
        memcpy(banks_before,f.banks,sizeof banks_before);
        CHECK(ss_sample_store_manifest_check(&m,4) == cases[i].expected);
        CHECK(ss_sample_store_begin_manifest(&f.store,1,4,22050,crc(new_pcm,4),&m) == cases[i].expected);
        /* Rechazo antes de cualquier efecto: persist/bancos idénticos y libre. */
        CHECK(memcmp(&before,&f.persist,sizeof before)==0);
        CHECK(memcmp(banks_before,f.banks,sizeof banks_before)==0);
        CHECK(ss_sample_store_write(&f.store,0,new_pcm,4,crc(new_pcm,4)) == SS_STORE_STATE);
        CHECK(remount(&f,2) == SS_STORE_OK);
        CHECK(ss_sample_store_active_asset(&f.store,NULL) == SS_STORE_INVALID);
        expect_active(&f,1,old_pcm,6);
    }
    CHECK(ss_sample_store_manifest_check(NULL,4) == SS_STORE_INVALID);
}

/* Cortes en cada etapa con manifests distintos: tras reset o tras reinicio
 * (mount nuevo) queda el asset viejo completo (A, gen1) o el nuevo completo
 * (B, gen2, previa 1); nunca PCM de uno con manifest del otro. */
static void manifest_cuts_at_each_stage(void)
{
    unsigned point,occurrence,mode;
    ss_sample_store_manifest_t a=manifest_a(),b=manifest_b(),a4=manifest_a();
    a4.loop_end=4;
    for(mode=0;mode<2;++mode)
    for(point=SS_STORE_CUT_AFTER_BEGIN;point<=SS_STORE_CUT_AFTER_ABORT;++point) {
        for(occurrence=1;occurrence<=(point==SS_STORE_CUT_AFTER_WRITE?2u:1u);++occurrence) {
            fixture_t f;
            ss_store_result_t result;
            ss_sample_store_asset_t asset;
            init(&f); put_manifest(&f,old_pcm,6,&a);
            CHECK(ss_sample_store_arm_cut(&f.store,(ss_store_cut_point_t)point,occurrence) == SS_STORE_OK);
            result=ss_sample_store_begin_manifest(&f.store,1,4,22050,crc(new_pcm,4),&b);
            if(result==SS_STORE_OK) result=ss_sample_store_write(&f.store,0,new_pcm,2,crc(new_pcm,2));
            if(result==SS_STORE_OK) result=ss_sample_store_write(&f.store,2,new_pcm+2,2,crc(new_pcm+2,2));
            if(result==SS_STORE_OK) result=ss_sample_store_verify(&f.store);
            if(result==SS_STORE_OK) result=point==SS_STORE_CUT_AFTER_ABORT ?
                ss_sample_store_abort(&f.store) : ss_sample_store_commit(&f.store);
            CHECK(result == SS_STORE_CUT);
            CHECK(ss_sample_store_active_asset(&f.store,&asset) == SS_STORE_CUT);
            if(mode==0) CHECK(ss_sample_store_reset(&f.store) == SS_STORE_OK);
            else CHECK(remount(&f,7) == SS_STORE_OK);
            if(point==SS_STORE_CUT_AFTER_PUBLISH) expect_asset(&f,2,1,4,new_pcm,&b);
            else expect_asset(&f,1,0,6,old_pcm,&a);
            /* Tras recuperar se puede publicar otra vez y persiste. */
            put_manifest(&f,new_pcm,4,&a4);
            CHECK(remount(&f,9) == SS_STORE_OK);
            /* La generación nueva respeta el high-water (un registro escrito
             * sin publicar en AFTER_RECORD consume la 2). */
            CHECK(ss_sample_store_active_asset(&f.store,&asset) == SS_STORE_OK);
            CHECK(asset.previous_generation==(point==SS_STORE_CUT_AFTER_PUBLISH?2u:1u) &&
                  asset.generation==(point==SS_STORE_CUT_AFTER_PUBLISH ||
                                     point==SS_STORE_CUT_AFTER_RECORD?3u:2u) &&
                  manifest_eq(&asset.manifest,&a4));
            expect_active(&f,asset.generation,new_pcm,4);
        }
    }
}

/* Registros rotos o forjados: CRC roto (escritura parcial), CRC recalculado
 * con límites inválidos, schema desconocido, previa>=generación, presencia
 * inválida y manifest residual con presencia 0. Todos se rechazan al montar
 * y queda la generación anterior íntegra. */
static void torn_and_forged_v2_records(void)
{
    unsigned i;
    ss_sample_store_manifest_t a=manifest_a(),b=manifest_b();
    for(i=0;i<9;++i) {
        fixture_t f;
        ss_sample_store_record_t *r;
        uint64_t g=999;
        init(&f); put_manifest(&f,old_pcm,6,&a); put_manifest(&f,new_pcm,4,&b);
        r=&f.persist.records[f.store.active_bank];
        switch(i) {
        case 0: r->manifest.name[0]^=1; break;                       /* torn: CRC */
        case 1: r->manifest.loop_mode=1; r->manifest.loop_start=0;
                r->manifest.loop_end=5; r->record_crc32=ss_sample_store_record_crc(r); break;
        case 2: r->manifest.root_midi=60; r->record_crc32=ss_sample_store_record_crc(r); break;
        case 3: r->schema_version=3; r->record_crc32=ss_sample_store_record_crc(r); break;
        case 4: r->previous_generation=2; r->record_crc32=ss_sample_store_record_crc(r); break;
        case 5: r->manifest_present=2; r->record_crc32=ss_sample_store_record_crc(r); break;
        case 6: r->manifest_present=0; r->record_crc32=ss_sample_store_record_crc(r); break;
        case 7: r->manifest.name[31]=0; r->manifest.name_len=31;     /* sin re-sellar */
                break;
        default: r->manifest.name[5]=0; r->record_crc32=ss_sample_store_record_crc(r); break;
        }
        CHECK(remount(&f,2) == SS_STORE_OK);
        expect_asset(&f,1,0,6,old_pcm,&a);
        /* La publicación dudosa bloquea nuevas escrituras (sin adivinar). */
        CHECK(ss_sample_store_generation(&f.store,&g) == SS_STORE_OK && g==1);
        CHECK(ss_sample_store_begin(&f.store,1,4,22050,crc(new_pcm,4)) == SS_STORE_CORRUPT);
    }
}

/* Migración: un registro v1 (firmware previo) se lee sin manifest; la
 * siguiente publicación escribe v2 y persiste; el v1 queda como anterior. */
static void v1_record_is_read_and_superseded(void)
{
    fixture_t f;
    ss_sample_store_record_t *r;
    ss_sample_store_asset_t asset;
    ss_sample_store_manifest_t a=manifest_a();
    memset(&f,0,sizeof f);
    memcpy(f.banks[0],old_pcm,sizeof old_pcm);
    r=&f.persist.records[0];
    r->schema_version=SS_STORE_SCHEMA_V1;
    r->generation=1;
    r->frame_count=6;
    r->sample_rate_hz=22050;
    r->payload_crc32=crc(old_pcm,6);
    r->record_crc32=ss_sample_store_record_crc(r);
    r->committed=UINT32_C(0x50434D31);
    CHECK(remount(&f,1) == SS_STORE_OK);
    expect_active(&f,1,old_pcm,6);
    CHECK(ss_sample_store_active_asset(&f.store,&asset) == SS_STORE_NO_MANIFEST);
    CHECK(asset.schema_version==1 && asset.generation==1 && asset.previous_generation==0 &&
          asset.frame_count==6 && asset.manifest.name_len==0);
    /* v1 con CRC del layout v2 (o viceversa) no verifica. */
    r->schema_version=SS_STORE_SCHEMA_V2;
    CHECK(remount(&f,2) == SS_STORE_CORRUPT);
    r->schema_version=SS_STORE_SCHEMA_V1;
    CHECK(remount(&f,3) == SS_STORE_OK);
    put_manifest(&f,new_pcm,4,&a);
    CHECK(remount(&f,4) == SS_STORE_OK);
    expect_asset(&f,2,1,4,new_pcm,&a);
    CHECK(f.persist.records[0].schema_version==1 && f.persist.records[1].schema_version==2);
}

static void run(const char *name,void (*test)(void))
{
    ++groups; test(); printf("PASS %s\n",name);
}
int main(void)
{
    run("crc_and_empty_mount",crc_and_empty_mount);
    run("publication_keeps_old_reader_exact",publication_keeps_old_reader_exact);
    run("bad_block_and_offsets_do_not_mutate",bad_block_and_offsets_do_not_mutate);
    run("payload_corruption_and_abort_preserve_previous",payload_corruption_and_abort_preserve_previous);
    run("rejection_before_invalidation",rejection_before_invalidation);
    run("reader_pin_blocks_reclamation_and_duplicate_release",reader_pin_blocks_reclamation_and_duplicate_release);
    run("reader_capacity_and_reset_session",reader_capacity_and_reset_session);
    run("cuts_at_each_stage_recover_whole_generation",cuts_at_each_stage_recover_whole_generation);
    run("first_upload_cut_is_empty_or_new",first_upload_cut_is_empty_or_new);
    run("corruption_fallback_and_generation_high_water",corruption_fallback_and_generation_high_water);
    run("generation_and_session_never_wrap",generation_and_session_never_wrap);
    run("backend_validation_and_invalid_calls",backend_validation_and_invalid_calls);
    run("manifest_v2_persists_across_mount",manifest_v2_persists_across_mount);
    run("manifest_validation_before_write",manifest_validation_before_write);
    run("manifest_cuts_at_each_stage",manifest_cuts_at_each_stage);
    run("torn_and_forged_v2_records",torn_and_forged_v2_records);
    run("v1_record_is_read_and_superseded",v1_record_is_read_and_superseded);
    printf("store: groups=%u checks=%u failures=0\n",groups,checks);
    return 0;
}
