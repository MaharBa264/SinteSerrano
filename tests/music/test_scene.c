/* SPDX-License-Identifier: GPL-3.0-only */
/* Continuidad de escena (M15 host): el mismo pipeline de tools/render_scene.c
 * (perfil -> bridge -> anillo ss_safety -> voces) corre 60 minutos simulados
 * por perfil sin escribir WAV. Ver docs/research/f2-render.md. */
#define SS_SCENE_NO_MAIN
#include "../../tools/render_scene.c"

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

/* N global: ningún hueco entre ataques de una capa activa supera 4 s.
 * La capa más lenta por diseño es el bajo de libre (288 ticks a 60 BPM
 * negra = 3,000 s); humanización ±3 ticks (<= 62,5 ms) y el bloque de 256
 * frames (10,7 ms) no alcanzan a 4 s. Un hueco mayor sólo puede venir de
 * una pérdida del pipeline, no del patrón. */
#define SILENCE_N_SECONDS 4u
#define TEST_MINUTES 60u

/* Cota por capa: mayor distancia nominal entre ataques consecutivos del
 * ciclo (con vuelta), más 2*humanize ticks, en frames (techo) + 1 bloque. */
/* Compases consecutivos que la forma silencia la capa (0 si nunca). */
static uint32_t form_muted_run(ss_music_profile_id_t p, uint8_t layer)
{
    ss_music_form_info_t form;
    uint32_t bar, run = 0u, worst = 0u;
    CHECK(ss_music_form_info(p, &form) == SS_MUSIC_OK);
    for (bar = 0u; bar < 2u * form.total_bars; ++bar) {
        run = ss_music_form_layer_active(p, bar, layer) ? 0u : run + 1u;
        if (run > worst) worst = run;
    }
    return worst;
}

static uint64_t layer_gap_bound(ss_music_profile_id_t p, uint8_t layer, uint8_t humanize)
{
    ss_music_profile_info_t info;
    ss_music_profile_layer_info_t li;
    ss_music_profile_request_t r;
    ss_music_profile_event_t ev[128];
    size_t n = 0, i;
    uint64_t resume, max_gap = 0, ticks_per_min;
    CHECK(ss_music_profile_info(p, &info) == SS_MUSIC_OK);
    CHECK(ss_music_profile_layer(p, layer, &li) == SS_MUSIC_OK);
    memset(&r, 0, sizeof r);
    r.profile = p;
    r.layer = layer;
    r.seed = 1u;
    CHECK(ss_music_profile_emit(&r, 0u, 2u * li.cycle_ticks, ev, 128u, &n, &resume) == SS_MUSIC_OK);
    CHECK(n == 2u * li.count && n >= 2u);
    for (i = 1; i < n; ++i)
        if (ev[i].tick - ev[i - 1u].tick > max_gap) max_gap = ev[i].tick - ev[i - 1u].tick;
    max_gap += 2u * humanize;
    /* La forma puede silenciar la capa compases enteros (arreglo). */
    max_gap += (uint64_t)form_muted_run(p, layer) * info.anchor_ticks;
    ticks_per_min = (uint64_t)info.default_bpm_milli * (uint32_t)info.pulse / 1000u;
    /* frames = ticks * 60 * rate / ticks_por_minuto, con techo. */
    return (max_gap * 60u * SCENE_RATE + ticks_per_min - 1u) / ticks_per_min + 256u;
}

static void check_run(const ss_scene_config_t *c, const ss_scene_stats_t *st)
{
    uint8_t layer;
    uint32_t m;
    CHECK(st->scene_frames == (uint64_t)c->seconds * SCENE_RATE);
    CHECK(st->frames >= st->scene_frames && st->frames - st->scene_frames <= SCENE_TAIL_MAX);
    CHECK(st->ons > 0u && st->ons == st->offs);
    CHECK(st->orphan_on == 0u && st->orphan_off == 0u && st->closed_by_all_off == 0u);
    CHECK(st->all_off == 0u && st->discarded == 0u);
    CHECK(st->submit_late == 0u && st->submit_other == 0u && st->submit_capacity == 0u);
    CHECK(st->tick_regressions == 0u && st->frame_regressions == 0u);
    CHECK(st->voice_errors == 0u && st->voice_steals == 0u && st->clipped == 0u);
    CHECK(st->max_ledger <= SS_BRIDGE_NOTES);
    for (layer = 1; layer < SCENE_LAYERS; ++layer) {
        ss_music_profile_layer_info_t li;
        CHECK(ss_music_profile_layer(c->profile, layer, &li) == SS_MUSIC_OK);
        if (layer == 4u) { /* Lead: melodía generada, sin tabla. */
            if (!ss_music_melody_available(c->profile)) { CHECK(st->layer_ons[layer] == 0u); continue; }
            CHECK(st->layer_ons[layer] > 0u);
            CHECK(st->max_gap_frames[layer] <= (uint64_t)SILENCE_N_SECONDS * SCENE_RATE);
            continue;
        }
        if (li.count == 0u) { CHECK(st->layer_ons[layer] == 0u); continue; }
        CHECK(st->layer_ons[layer] > 0u);
        CHECK(st->max_gap_frames[layer] <= layer_gap_bound(c->profile, layer, c->humanize));
        /* Una capa sin silencios de forma no calla más de N s; una que la
         * forma silencia queda acotada arriba por layer_gap_bound. */
        if (form_muted_run(c->profile, layer) == 0u)
            CHECK(st->max_gap_frames[layer] <= (uint64_t)SILENCE_N_SECONDS * SCENE_RATE);
    }
    if (c->render_audio) {
        CHECK(st->peak > 0.05f && st->peak <= 1.0f);
        for (m = 0; m < c->seconds / 60u; ++m) {
            double rms = sqrt(st->sum_sq[m] / (double)st->minute_frames[m]);
            CHECK(st->minute_frames[m] == (uint64_t)SCENE_RATE * 60u);
            CHECK(rms > 0.005); /* Ningún minuto completo en silencio. */
        }
    }
}

static const char *info_name(ss_music_profile_id_t p)
{
    ss_music_profile_info_t info;
    CHECK(ss_music_profile_info(p, &info) == SS_MUSIC_OK);
    return info.name;
}

int main(int argc, char **argv)
{
    static ss_scene_stats_t a, b;
    uint32_t minutes = TEST_MINUTES;
    int p;
    if (argc > 1) minutes = (uint32_t)strtoul(argv[1], NULL, 10);
    CHECK(minutes >= 1u && minutes <= 120u);
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        ss_scene_config_t c = {0};
        uint8_t layer;
        c.profile = (ss_music_profile_id_t)p;
        c.seed = 0xA08u + (uint32_t)p;
        c.seconds = minutes * 60u;
        c.humanize = SS_MUSIC_PROFILE_HUMANIZE_MAX;
        c.block_frames = 256u;
        c.render_audio = 1;
        CHECK(ss_scene_run(&c, &a, NULL));
        check_run(&c, &a);
        CHECK(ss_scene_run(&c, &b, NULL)); /* Misma semilla: mismo resultado. */
        check_run(&c, &b);
        CHECK(a.event_hash == b.event_hash && a.audio_hash == b.audio_hash);
        CHECK(a.ons == b.ons && a.frames == b.frames && a.peak == b.peak);
        c.render_audio = 0; /* Las voces no realimentan el flujo de eventos. */
        CHECK(ss_scene_run(&c, &b, NULL));
        check_run(&c, &b);
        CHECK(a.event_hash == b.event_hash && a.ons == b.ons);
        {
            /* Otra semilla cambia la humanización (comparado a igual duración). */
            uint64_t same_seed;
            c.seconds = 60u;
            CHECK(ss_scene_run(&c, &b, NULL));
            same_seed = b.event_hash;
            c.seed ^= 0x5A5Au;
            CHECK(ss_scene_run(&c, &b, NULL));
            check_run(&c, &b);
            CHECK(b.event_hash != same_seed);
        }
        printf("scene %s: %u min, on=%llu off=%llu huerfanas=0 pico=%.4f hash=%016llx",
               info_name(c.profile), (unsigned)minutes, (unsigned long long)a.ons,
               (unsigned long long)a.offs, (double)a.peak, (unsigned long long)a.event_hash);
        for (layer = 1; layer < SCENE_LAYERS; ++layer)
            printf(" hueco%u=%.3fs", (unsigned)layer, (double)a.max_gap_frames[layer] / SCENE_RATE);
        printf("\n");
    }
    {
        /* Sonidos por capa: cada sonido del banco suena en algún perfil, sin
         * errores de voz, sin clip, y no cambia el flujo de eventos. */
        static const uint8_t sets[][4] = {
            {SS_SOUND_CHARANGO, SS_SOUND_BAJO_ELECTRICO, SS_SOUND_KIT_ELECTRONICO, SS_SOUND_QUENA},
            {SS_SOUND_TECLADO, SS_SOUND_BAJO_SINTE, SS_SOUND_KIT_CAJON, SS_SOUND_ACORDEON},
            {SS_SOUND_GUITARRA, SS_SOUND_BORDON, SS_SOUND_KIT_LEGUERO, SS_SOUND_SINTE}
        };
        size_t k;
        for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_CHAMAME; ++p) {
            ss_scene_config_t c = {0};
            c.profile = (ss_music_profile_id_t)p;
            c.seed = 0x50Du + (uint32_t)p;
            c.seconds = 90u;
            c.humanize = 2u;
            c.block_frames = 256u;
            c.render_audio = 1;
            CHECK(ss_scene_run(&c, &a, NULL)); /* Por defecto. */
            for (k = 0u; k < sizeof sets / sizeof sets[0]; ++k) {
                uint8_t l;
                ss_sound_assignment_default(&c.sounds);
                for (l = 0u; l < 4u; ++l) CHECK(ss_sound_assign(&c.sounds, (uint8_t)(l + 1u), sets[k][l]) == SS_AUDIO_OK);
                CHECK(ss_scene_run(&c, &b, NULL));
                check_run(&c, &b);
                CHECK(b.event_hash == a.event_hash && b.ons == a.ons);
                if (k < 2u) CHECK(b.audio_hash != a.audio_hash);
            }
            memset(&c.sounds, 0, sizeof c.sounds);
            c.sounds.id[1] = SS_SOUND_VIOLIN; /* Sonido de otra capa: rechazado. */
            CHECK(!ss_scene_run(&c, &b, NULL));
        }
        printf("scene: sonidos por capa, %u juegos x 4 perfiles sin errores ni clip\n",
               (unsigned)(sizeof sets / sizeof sets[0]));
    }
    printf("scene: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
