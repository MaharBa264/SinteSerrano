/* SPDX-License-Identifier: GPL-3.0-only */
/* Stubs de tests previos; no almacenamiento implementado todavía. */
#include "ss_sample_store.h"
#define IGNORE(x) (void)(x)
ss_store_result_t ss_sample_store_mount(ss_sample_store_t *s,ss_sample_store_persist_t *p,const ss_sample_store_backend_t *b,uint64_t e)
{IGNORE(s);IGNORE(p);IGNORE(b);IGNORE(e);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_reset(ss_sample_store_t *s)
{IGNORE(s);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_generation(const ss_sample_store_t *s,uint64_t *g)
{IGNORE(s);IGNORE(g);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_begin(ss_sample_store_t *s,uint64_t g,uint64_t f,uint32_t r,uint32_t c)
{IGNORE(s);IGNORE(g);IGNORE(f);IGNORE(r);IGNORE(c);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_write(ss_sample_store_t *s,uint64_t o,const int16_t *p,uint32_t f,uint32_t c)
{IGNORE(s);IGNORE(o);IGNORE(p);IGNORE(f);IGNORE(c);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_verify(ss_sample_store_t *s)
{IGNORE(s);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_commit(ss_sample_store_t *s)
{IGNORE(s);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_abort(ss_sample_store_t *s)
{IGNORE(s);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_crc_pcm16(const int16_t *p,uint64_t f,uint32_t *c)
{IGNORE(p);IGNORE(f);IGNORE(c);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_acquire(ss_sample_store_t *s,ss_sample_store_reader_t *r)
{IGNORE(s);IGNORE(r);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_view(const ss_sample_store_t *s,const ss_sample_store_reader_t *r,ss_sample_store_view_t *v)
{IGNORE(s);IGNORE(r);IGNORE(v);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_release(ss_sample_store_t *s,ss_sample_store_reader_t *r)
{IGNORE(s);IGNORE(r);return SS_STORE_INVALID;}
ss_store_result_t ss_sample_store_arm_cut(ss_sample_store_t *s,ss_store_cut_point_t p,uint32_t n)
{IGNORE(s);IGNORE(p);IGNORE(n);return SS_STORE_INVALID;}
