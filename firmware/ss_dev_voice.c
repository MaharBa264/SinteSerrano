/* SPDX-License-Identifier: GPL-3.0-only */
/* Stubs de tests antes de implementación. */
#include "ss_dev_voice.h"
ss_dev_voice_result_t ss_dev_voice_init(ss_dev_voice_t *v,uint32_t r)
{(void)v;(void)r;return SS_DEV_VOICE_INVALID;}
ss_dev_voice_result_t ss_dev_voice_event(ss_dev_voice_t *v,const ss_bridge_event_t *e)
{(void)v;(void)e;return SS_DEV_VOICE_INVALID;}
ss_dev_voice_result_t ss_dev_voice_render(ss_dev_voice_t *v,int32_t *o,uint32_t f,uint32_t g)
{(void)v;(void)o;(void)f;(void)g;return SS_DEV_VOICE_INVALID;}
ss_dev_voice_result_t ss_dev_voice_all_off(ss_dev_voice_t *v,uint32_t e)
{(void)v;(void)e;return SS_DEV_VOICE_INVALID;}
