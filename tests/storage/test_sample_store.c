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
    printf("store: groups=%u checks=%u failures=0\n",groups,checks);
    return 0;
}
