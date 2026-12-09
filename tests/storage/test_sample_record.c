/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sample_record.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks,groups;
#define CHECK(c) do { ++checks; if(!(c)) { \
    fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(EXIT_FAILURE); \
} } while(0)

static const uint8_t golden_staged[48] = {
    0x53,0x53,0x4d,0x50,0x01,0x00,0x30,0x00,0x07,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x06,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x22,0x56,0x00,0x00,0x80,0x93,0xba,0x47,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xa8,0xca,0x68,0x5b,0xff,0xff,0xff,0xff
};
static const uint8_t published_marker[4]={'P','U','B','1'};
static const ss_sample_record_t fields={7,6,22050,UINT32_C(0x47BA9380)};

static int same(const ss_sample_record_t *a,const ss_sample_record_t *b)
{
    return a->generation==b->generation && a->frame_count==b->frame_count &&
        a->sample_rate_hz==b->sample_rate_hz && a->payload_crc32==b->payload_crc32;
}
static void published(uint8_t *out)
{
    memcpy(out,golden_staged,48);
    memcpy(out+44,published_marker,4);
}
static void put32(uint8_t *out,uint32_t value)
{
    unsigned i;
    for(i=0;i<4;++i) out[i]=(uint8_t)(value>>(8*i));
}
static void put64(uint8_t *out,uint64_t value)
{
    unsigned i;
    for(i=0;i<8;++i) out[i]=(uint8_t)(value>>(8*i));
}
/* Preparación de fixtures válidos con campos semánticos corruptos.
 * El vector dorado se obtiene por Python zlib, independiente de este helper. */
static void fix_crc(uint8_t *bytes)
{
    uint32_t crc=UINT32_MAX;
    unsigned i,bit;
    for(i=0;i<40;++i) {
        crc^=bytes[i];
        for(bit=0;bit<8;++bit)
            crc=(crc>>1)^((crc&1u)?UINT32_C(0xEDB88320):0u);
    }
    put32(bytes+40,crc^UINT32_MAX);
}
/* Backend borradoFF de juguete: no se permite subir ningún bit0->1.
 * No corresponde a garantía de un chip o unidad de programación real. */
static int program(uint8_t *out,const uint8_t *input,size_t count)
{
    size_t i;
    for(i=0;i<count;++i) if((out[i]&input[i])!=input[i]) return 0;
    for(i=0;i<count;++i) out[i]&=input[i];
    return 1;
}

static void golden_staging_and_publication(void)
{
    uint8_t bytes[48],before[48],expected[48];
    ss_sample_record_t out={99,88,8000,0};
    memset(bytes,0xa5,sizeof bytes);
    CHECK(ss_sample_record_encode(&fields,bytes,sizeof bytes)==SS_RECORD_OK);
    CHECK(memcmp(bytes,golden_staged,48)==0);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_UNPUBLISHED);
    CHECK(out.generation==99 && out.frame_count==88);
    memcpy(before,bytes,48);
    CHECK(ss_sample_record_publish(bytes,48)==SS_RECORD_OK);
    CHECK(memcmp(bytes,before,44)==0);
    published(expected);
    CHECK(memcmp(bytes,expected,48)==0);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_OK && same(&out,&fields));
    CHECK(ss_sample_record_publish(bytes,48)==SS_RECORD_OK);
    CHECK(memcmp(bytes,expected,48)==0);
}

static void decode_literal_and_unaligned_buffers(void)
{
    uint8_t literal[48],unaligned[50];
    ss_sample_record_t out;
    published(literal);
    CHECK(ss_sample_record_decode(literal,48,&out)==SS_RECORD_OK && same(&out,&fields));
    memset(unaligned,0x5a,sizeof unaligned);
    CHECK(ss_sample_record_encode(&fields,unaligned+1,48)==SS_RECORD_OK);
    CHECK(unaligned[0]==0x5a && unaligned[49]==0x5a);
    CHECK(ss_sample_record_publish(unaligned+1,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_decode(unaligned+1,48,&out)==SS_RECORD_OK && same(&out,&fields));
}

static void every_short_buffer_preserves_outputs(void)
{
    uint8_t bytes[49],before[49];
    ss_sample_record_t out={99,88,8000,123};
    ss_sample_record_t saved=out;
    size_t cut;
    published(bytes); bytes[48]=0x66;
    for(cut=0;cut<48;++cut) {
        CHECK(ss_sample_record_decode(bytes,cut,&out)==SS_RECORD_TRUNCATED);
        CHECK(same(&out,&saved));
        memset(bytes,0xa5,sizeof bytes); memcpy(before,bytes,sizeof bytes);
        CHECK(ss_sample_record_encode(&fields,bytes,cut)==SS_RECORD_TRUNCATED);
        CHECK(memcmp(bytes,before,sizeof bytes)==0);
        CHECK(ss_sample_record_publish(bytes,cut)==SS_RECORD_TRUNCATED);
        CHECK(ss_sample_record_invalidate(bytes,cut)==SS_RECORD_TRUNCATED);
        CHECK(memcmp(bytes,before,sizeof bytes)==0);
        published(bytes); bytes[48]=0x66;
    }
    CHECK(ss_sample_record_decode(bytes,49,&out)==SS_RECORD_RANGE);
    CHECK(ss_sample_record_encode(&fields,bytes,49)==SS_RECORD_RANGE);
    CHECK(ss_sample_record_publish(bytes,49)==SS_RECORD_RANGE);
    CHECK(ss_sample_record_invalidate(bytes,49)==SS_RECORD_RANGE);
}

static void single_bit_damage_never_decodes(void)
{
    uint8_t good[48],damaged[48],before[48];
    unsigned byte,bit;
    ss_sample_record_t out={99,88,8000,123},saved=out;
    published(good);
    for(byte=0;byte<48;++byte) for(bit=0;bit<8;++bit) {
        memcpy(damaged,good,48);
        damaged[byte]^=(uint8_t)(1u<<bit);
        CHECK(ss_sample_record_decode(damaged,48,&out)!=SS_RECORD_OK);
        CHECK(same(&out,&saved));
    }
    memcpy(damaged,golden_staged,48); damaged[40]^=1;
    memcpy(before,damaged,48);
    CHECK(ss_sample_record_publish(damaged,48)==SS_RECORD_CRC);
    CHECK(memcmp(damaged,before,48)==0);
}

static void prefixes_in_erased_slot_only_publish_when_complete(void)
{
    uint8_t full[48],slot[48];
    ss_sample_record_t out={0};
    size_t cut;
    published(full);
    for(cut=0;cut<=48;++cut) {
        memset(slot,0xff,48);
        CHECK(program(slot,full,cut));
        if(cut<48) CHECK(ss_sample_record_decode(slot,48,&out)==SS_RECORD_UNPUBLISHED);
        else CHECK(ss_sample_record_decode(slot,48,&out)==SS_RECORD_OK && same(&out,&fields));
    }
    for(cut=0;cut<=4;++cut) {
        memset(slot,0xff,48);
        CHECK(program(slot,golden_staged,44));
        CHECK(program(slot+44,published_marker,cut));
        CHECK(ss_sample_record_decode(slot,48,&out)==
              (cut<4?SS_RECORD_UNPUBLISHED:SS_RECORD_OK));
    }
}

static void invalidation_cannot_be_republished_without_erase(void)
{
    uint8_t slot[48],before[48];
    const uint8_t zero[4]={0};
    ss_sample_record_t out;
    size_t cut;
    for(cut=1;cut<=4;++cut) {
        published(slot); memcpy(before,slot,48);
        CHECK(program(slot+44,zero,cut));
        CHECK(memcmp(slot,before,44)==0);
        CHECK(ss_sample_record_decode(slot,48,&out)==SS_RECORD_UNPUBLISHED);
        memcpy(before,slot,48);
        CHECK(ss_sample_record_publish(slot,48)==SS_RECORD_STATE);
        CHECK(memcmp(slot,before,48)==0);
        CHECK(!program(slot+44,published_marker,4));
    }
    published(slot);
    CHECK(ss_sample_record_invalidate(slot,48)==SS_RECORD_OK);
    CHECK(memcmp(slot,golden_staged,44)==0);
    CHECK(memcmp(slot+44,zero,4)==0);
    CHECK(ss_sample_record_invalidate(slot,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_publish(slot,48)==SS_RECORD_STATE);
    /* Borrado simulado explícito, ajeno al codec. */
    memset(slot,0xff,48);
    CHECK(program(slot,golden_staged,44));
    CHECK(ss_sample_record_publish(slot,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_decode(slot,48,&out)==SS_RECORD_OK);
    memset(slot,0xff,48);
    CHECK(ss_sample_record_invalidate(slot,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_decode(slot,48,&out)==SS_RECORD_UNPUBLISHED);
}

static void version_size_reserved_and_semantics(void)
{
    uint8_t bytes[48],before[48];
    ss_sample_record_t out={99,88,8000,123},saved=out;
    unsigned offset;
    for(offset=32;offset<40;++offset) {
        published(bytes);bytes[offset]=1;fix_crc(bytes);
        CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_FORMAT);
        CHECK(same(&out,&saved));
    }
    published(bytes);bytes[4]=2;fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_FORMAT);
    published(bytes);bytes[6]=47;fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_FORMAT);
    published(bytes);bytes[0]='X';fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_FORMAT);
    published(bytes);put64(bytes+8,0);fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_RANGE);
    published(bytes);put64(bytes+16,0);fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_RANGE);
    published(bytes);put64(bytes+16,UINT64_MAX);fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_RANGE);
    published(bytes);put32(bytes+24,7999);fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_RANGE);
    published(bytes);put32(bytes+24,192001);fix_crc(bytes);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_RANGE);
    memcpy(bytes,golden_staged,48);bytes[4]=2;fix_crc(bytes);
    memcpy(before,bytes,48);
    CHECK(ss_sample_record_publish(bytes,48)==SS_RECORD_FORMAT);
    CHECK(memcmp(bytes,before,48)==0);
}

static void logical_fields_boundaries_and_encode_errors(void)
{
    uint8_t bytes[48],before[48];
    ss_sample_record_t input=fields,out={0};
    const ss_sample_record_t invalid[]={
        {0,6,22050,0},{1,0,22050,0},{1,UINT64_MAX,22050,0},
        {1,6,0,0},{1,6,192001,0}
    };
    unsigned i;
    input.generation=UINT64_MAX;
    input.frame_count=UINT64_MAX/2;
    input.sample_rate_hz=192000;
    input.payload_crc32=UINT32_MAX;
    CHECK(ss_sample_record_encode(&input,bytes,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_publish(bytes,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_OK && same(&out,&input));
    input.frame_count=1; input.sample_rate_hz=8000;input.payload_crc32=0;
    CHECK(ss_sample_record_encode(&input,bytes,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_publish(bytes,48)==SS_RECORD_OK);
    CHECK(ss_sample_record_decode(bytes,48,&out)==SS_RECORD_OK && same(&out,&input));
    memset(bytes,0xa5,48);memcpy(before,bytes,48);
    for(i=0;i<sizeof invalid/sizeof invalid[0];++i) {
        CHECK(ss_sample_record_encode(&invalid[i],bytes,48)==SS_RECORD_RANGE);
        CHECK(memcmp(bytes,before,48)==0);
    }
    CHECK(ss_sample_record_encode(NULL,bytes,48)==SS_RECORD_INVALID);
    CHECK(ss_sample_record_encode(&fields,NULL,48)==SS_RECORD_INVALID);
    CHECK(ss_sample_record_decode(NULL,48,&out)==SS_RECORD_INVALID);
    CHECK(ss_sample_record_decode(bytes,48,NULL)==SS_RECORD_INVALID);
    CHECK(ss_sample_record_publish(NULL,48)==SS_RECORD_INVALID);
    CHECK(ss_sample_record_invalidate(NULL,48)==SS_RECORD_INVALID);
}

static void run(const char *name,void (*test)(void))
{
    ++groups;test();printf("PASS %s\n",name);
}
int main(void)
{
    run("golden_staging_and_publication",golden_staging_and_publication);
    run("decode_literal_and_unaligned_buffers",decode_literal_and_unaligned_buffers);
    run("every_short_buffer_preserves_outputs",every_short_buffer_preserves_outputs);
    run("single_bit_damage_never_decodes",single_bit_damage_never_decodes);
    run("prefixes_in_erased_slot_only_publish_when_complete",prefixes_in_erased_slot_only_publish_when_complete);
    run("invalidation_cannot_be_republished_without_erase",invalidation_cannot_be_republished_without_erase);
    run("version_size_reserved_and_semantics",version_size_reserved_and_semantics);
    run("logical_fields_boundaries_and_encode_errors",logical_fields_boundaries_and_encode_errors);
    printf("record: groups=%u checks=%u failures=0\n",groups,checks);
    return 0;
}
