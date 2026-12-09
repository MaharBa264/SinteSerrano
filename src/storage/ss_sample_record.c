/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sample_record.h"
#include <string.h>

static ss_record_result_t buffer_valid(const void *bytes,size_t size)
{
    if(!bytes) return SS_RECORD_INVALID;
    if(size<SS_SAMPLE_RECORD_BYTES) return SS_RECORD_TRUNCATED;
    if(size>SS_SAMPLE_RECORD_BYTES) return SS_RECORD_RANGE;
    return SS_RECORD_OK;
}
static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));
}
static uint32_t get32(const uint8_t *p)
{
    uint32_t value=0;
    unsigned i;
    for(i=0;i<4;++i) value|=(uint32_t)p[i]<<(i*8);
    return value;
}
static uint64_t get64(const uint8_t *p)
{
    uint64_t value=0;
    unsigned i;
    for(i=0;i<8;++i) value|=(uint64_t)p[i]<<(i*8);
    return value;
}
static void put16(uint8_t *p,uint16_t value)
{
    p[0]=(uint8_t)value;
    p[1]=(uint8_t)(value>>8);
}
static void put32(uint8_t *p,uint32_t value)
{
    unsigned i;
    for(i=0;i<4;++i) p[i]=(uint8_t)(value>>(i*8));
}
static void put64(uint8_t *p,uint64_t value)
{
    unsigned i;
    for(i=0;i<8;++i) p[i]=(uint8_t)(value>>(i*8));
}
static uint32_t header_crc(const uint8_t *bytes)
{
    uint32_t crc=UINT32_MAX;
    unsigned i,bit;
    for(i=0;i<40;++i) {
        crc^=bytes[i];
        for(bit=0;bit<8;++bit)
            crc=(crc>>1)^((crc&1u)?UINT32_C(0xEDB88320):0u);
    }
    return crc^UINT32_MAX;
}
static ss_record_result_t fields_valid(const ss_sample_record_t *record)
{
    if(!record) return SS_RECORD_INVALID;
    if(record->generation==0 || record->frame_count==0 ||
       record->frame_count>UINT64_MAX/2 ||
       record->sample_rate_hz<8000 || record->sample_rate_hz>192000)
        return SS_RECORD_RANGE;
    return SS_RECORD_OK;
}
/* Requiere48 bytes comprobados. Publicación se comprueba por separado. */
static ss_record_result_t read_header(const uint8_t *bytes,ss_sample_record_t *out)
{
    ss_sample_record_t record;
    ss_record_result_t result;
    unsigned i;
    if(memcmp(bytes,"SSMP",4)!=0 || get16(bytes+4)!=1 ||
       get16(bytes+6)!=SS_SAMPLE_RECORD_BYTES) return SS_RECORD_FORMAT;
    for(i=32;i<40;++i) if(bytes[i]!=0) return SS_RECORD_FORMAT;
    if(get32(bytes+40)!=header_crc(bytes)) return SS_RECORD_CRC;
    record.generation=get64(bytes+8);
    record.frame_count=get64(bytes+16);
    record.sample_rate_hz=get32(bytes+24);
    record.payload_crc32=get32(bytes+28);
    result=fields_valid(&record);
    if(result==SS_RECORD_OK && out) *out=record;
    return result;
}
ss_record_result_t ss_sample_record_encode(const ss_sample_record_t *record,
                                            uint8_t *bytes,size_t size)
{
    uint8_t encoded[SS_SAMPLE_RECORD_BYTES]={0};
    ss_record_result_t result=buffer_valid(bytes,size);
    if(result!=SS_RECORD_OK) return result;
    result=fields_valid(record);
    if(result!=SS_RECORD_OK) return result;
    memcpy(encoded,"SSMP",4);
    put16(encoded+4,1);
    put16(encoded+6,SS_SAMPLE_RECORD_BYTES);
    put64(encoded+8,record->generation);
    put64(encoded+16,record->frame_count);
    put32(encoded+24,record->sample_rate_hz);
    put32(encoded+28,record->payload_crc32);
    put32(encoded+40,header_crc(encoded));
    memset(encoded+SS_SAMPLE_RECORD_MARKER_OFFSET,0xff,4);
    memcpy(bytes,encoded,sizeof encoded);
    return SS_RECORD_OK;
}
ss_record_result_t ss_sample_record_decode(const uint8_t *bytes,size_t size,
                                            ss_sample_record_t *record)
{
    ss_record_result_t result=buffer_valid(bytes,size);
    if(!record) return SS_RECORD_INVALID;
    if(result!=SS_RECORD_OK) return result;
    if(memcmp(bytes+SS_SAMPLE_RECORD_MARKER_OFFSET,"PUB1",4)!=0)
        return SS_RECORD_UNPUBLISHED;
    return read_header(bytes,record);
}
ss_record_result_t ss_sample_record_publish(uint8_t *bytes,size_t size)
{
    unsigned i;
    ss_record_result_t result=buffer_valid(bytes,size);
    if(result!=SS_RECORD_OK) return result;
    result=read_header(bytes,NULL);
    if(result!=SS_RECORD_OK) return result;
    if(memcmp(bytes+SS_SAMPLE_RECORD_MARKER_OFFSET,"PUB1",4)==0) return SS_RECORD_OK;
    for(i=SS_SAMPLE_RECORD_MARKER_OFFSET;i<SS_SAMPLE_RECORD_BYTES;++i)
        if(bytes[i]!=0xff) return SS_RECORD_STATE;
    /* Sólo buffer RAM validado: no es una llamada HAL ni garantía atómica. */
    memcpy(bytes+SS_SAMPLE_RECORD_MARKER_OFFSET,"PUB1",4);
    return SS_RECORD_OK;
}
ss_record_result_t ss_sample_record_invalidate(uint8_t *bytes,size_t size)
{
    ss_record_result_t result=buffer_valid(bytes,size);
    if(result!=SS_RECORD_OK) return result;
    memset(bytes+SS_SAMPLE_RECORD_MARKER_OFFSET,0,4);
    return SS_RECORD_OK;
}
