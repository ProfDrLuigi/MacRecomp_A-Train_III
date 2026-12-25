#ifdef __APPLE__
extern void plat_stop_display_link(void);
extern double plat_start_display_link(SDL_Window *window);
extern uint64_t plat_refresh_stamp(void);
extern uint64_t plat_refresh_interval(void);
#endif

static uint64_t frame_period, next_frame, last_refresh, nominal_period, pending_period;
static int use_display_link;
static double motion_sample, motion_period;
static uint64_t last_scene_ms;

static void reset_frame_clock(void) {
    if (!win) return;
    SDL_DisplayMode mode;
    int index = SDL_GetWindowDisplayIndex(win);
    double hz = index >= 0 && SDL_GetCurrentDisplayMode(index, &mode) == 0 ? mode.refresh_rate : 0;
    use_display_link = 0;
#ifdef __APPLE__
    if (vsync_enabled && !getenv("MR_TEST_HIDDEN_WINDOW")) {
        double rate = plat_start_display_link(win);
        use_display_link = rate > 0;
        if (rate > 0) hz = rate;
    } else {
        plat_stop_display_link();
    }
#endif
    // An offscreen renderer or a display without a reported refresh rate
    // still needs a clock. Keep it independent of the simulation's idle interval.
    if (!vsync_enabled) hz = frame_limit;
    else if (hz < 20 || hz > 360 || getenv("MR_TEST_HIDDEN_WINDOW")) hz = 60;
    frame_period = (uint64_t)llround(SDL_GetPerformanceFrequency() / hz);
    nominal_period = frame_period;
    next_frame = last_refresh = pending_period = 0;
    last_scene_ms = 0;
    if (getenv("MR_PERF_TRACE"))
        fprintf(stderr, "[display-clock] %.2f Hz, %s, vsync=%d limit=%d\n",
                hz, use_display_link ? "display link" : "timer",vsync_enabled,frame_limit);
}

static uint64_t frame_refresh(void) {
#ifdef __APPLE__
    if (use_display_link)
        return plat_refresh_stamp();
#endif
    return 0;
}

static int frame_due(uint64_t now) {
    if (!next_frame) return 1;
    uint64_t refresh = frame_refresh();
    // A variable-refresh display can send 60 callbacks per second even
    // when it advertises 120 Hz. Do not submit a second frame for the
    // same callback while waiting for the actual refresh.
    if (refresh && (now < refresh || now - refresh < 3 * frame_period))
        return refresh != last_refresh;
    return now >= next_frame;
}

// Use a uniform visual interval when the event loop or a texture upload
// runs a few milliseconds late. Catch up gradually, with at most two
// display intervals of lag. A pause or a long gap starts a fresh timeline.
static double sample_motion_time(void) {
    uint64_t scene = mr_scene_ticks();
    double period = 1000. * frame_period / SDL_GetPerformanceFrequency();
    if (!last_scene_ms || scene <= last_scene_ms || scene - last_scene_ms > 5 * fmax(period,motion_period)) {
        motion_period = period;
        motion_sample = (double)scene;
    } else {
        // With the software limiter the requested FPS can exceed the
        // sustained presentation rate. Estimate the actual cadence for
        // interpolation only, leaving the user's limit and simulation alone.
        if (vsync_enabled) motion_period = period;
        else {
            double elapsed = (double)(scene - last_scene_ms);
            double observed = fmin(elapsed, 2 * motion_period);
            motion_period = fmax(period, motion_period + (observed - motion_period) * .0625);
        }
        // Keep a small margin between the visual clock and the simulation.
        // Otherwise a single early wake-up clips the next step to wall
        // time and makes the following step look faster.
        double target = (double)scene - motion_period*.5;
        double drift = target - (motion_sample + motion_period);
        double step = motion_period + drift*.0625;
        motion_sample = fmax((double)scene - 2*motion_period, fmin((double)scene, motion_sample + step));
    }
    last_scene_ms = scene;
    return motion_sample;
}

static void schedule_frame(uint64_t now) {
    uint64_t refresh = frame_refresh();
    if (refresh && (now < refresh || now - refresh < 3 * frame_period)) {
#ifdef __APPLE__
        uint64_t interval=plat_refresh_interval();
        if(interval>=nominal_period/2 && interval<=nominal_period*3){
            // Follow real refresh intervals without passing callback jitter
            // on to the trains. Switch quickly when the display changes rate.
            if(interval>frame_period*3/2 || interval<frame_period*2/3){
                // A single missed callback is not a change of refresh rate.
                if(pending_period && interval>=pending_period*7/8 && interval<=pending_period*9/8){
                    frame_period=(pending_period+interval)/2;
                    pending_period=0;
                }else pending_period=interval;
            }else{
                pending_period=0;
                frame_period=(frame_period*7+interval)/8;
            }
        }
#endif
        last_refresh = refresh;
        next_frame = refresh + frame_period;
    } else {
        // Keep the phase across short overruns. After a stall skip missed
        // slots instead of submitting several frames for one refresh.
        if (!next_frame || (now >= next_frame && now - next_frame >= frame_period)) next_frame = now;
        next_frame += frame_period;
    }
}
