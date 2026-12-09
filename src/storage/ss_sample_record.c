/* SPDX-License-Identifier: GPL-3.0-only */
/* Stubs de tests previos, todavía no codec. */
#include "ss_sample_record.h"
ss_record_result_t ss_sample_record_encode(const ss_sample_record_t *r,uint8_t *b,size_t n)
{(void)r;(void)b;(void)n;return SS_RECORD_INVALID;}
ss_record_result_t ss_sample_record_decode(const uint8_t *b,size_t n,ss_sample_record_t *r)
{(void)r;(void)b;(void)n;return SS_RECORD_INVALID;}
ss_record_result_t ss_sample_record_publish(uint8_t *b,size_t n)
{(void)b;(void)n;return SS_RECORD_INVALID;}
ss_record_result_t ss_sample_record_invalidate(uint8_t *b,size_t n)
{(void)b;(void)n;return SS_RECORD_INVALID;}
