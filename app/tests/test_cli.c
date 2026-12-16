#include "common.h"

#include <assert.h>
#include <string.h>

#include "cli.h"
#include "options.h"

static void test_flag_version(void) {
    struct scrcpy_cli_args args = {
        .opts = scrcpy_options_default,
        .help = false,
        .version = false,
    };

    char *argv[] = {"scrcpy", "-v"};

    bool ok = scrcpy_init_from_argv(&args, 2, argv);
    assert(ok);
    assert(!args.help);
    assert(args.version);
}

static void test_flag_help(void) {
    struct scrcpy_cli_args args = {
        .opts = scrcpy_options_default,
        .help = false,
        .version = false,
    };

    char *argv[] = {"scrcpy", "-h"};

    bool ok = scrcpy_init_from_argv(&args, 2, argv);
    assert(ok);
    assert(args.help);
    assert(!args.version);
}

static void test_options(void) {
    struct scrcpy_cli_args args = {
        .opts = scrcpy_options_default,
        .help = false,
        .version = false,
    };

    char *argv[] = {
        "scrcpy",
        "--always-on-top",
        "--video-bit-rate", "5M",
        "--crop", "100:200:300:400",
        "--fullscreen",
        "--max-fps", "30",
        "--max-size", "1024",
        // "--no-control" is not compatible with "--turn-screen-off"
        // "--no-playback" is not compatible with "--fulscreen"
        "--port", "1234:1236",
        "--push-target", "/sdcard/Movies",
        "--record", "file",
        "--record-format", "mkv",
        "--serial", "0123456789abcdef",
        "--show-touches",
        "--turn-screen-off",
        "--prefer-text",
        "--window-title", "my device",
        "--window-x", "100",
        "--window-y", "-1",
        "--window-width", "600",
        "--window-height", "0",
        "--window-borderless",
    };

    bool ok = scrcpy_init_from_argv(&args, ARRAY_LEN(argv), argv);
    assert(ok);

    const struct scrcpy_options *opts = &args.opts;
    assert(opts->always_on_top);
    assert(opts->video_bit_rate == 5000000);
    assert(!strcmp(opts->crop, "100:200:300:400"));
    assert(opts->fullscreen);
    assert(!strcmp(opts->max_fps, "30"));
    assert(opts->max_size == 1024);
    assert(opts->port_range.first == 1234);
    assert(opts->port_range.last == 1236);
    assert(!strcmp(opts->push_target, "/sdcard/Movies"));
    assert(!strcmp(opts->record_filename, "file"));
    assert(opts->record_format == SC_RECORD_FORMAT_MKV);
    assert(!strcmp(opts->serial, "0123456789abcdef"));
    assert(opts->show_touches);
    assert(opts->turn_screen_off);
    assert(opts->key_inject_mode == SC_KEY_INJECT_MODE_TEXT);
    assert(!strcmp(opts->window_title, "my device"));
    assert(opts->window_x == 100);
    assert(opts->window_y == -1);
    assert(opts->window_width == 600);
    assert(opts->window_height == 0);
    assert(opts->window_borderless);
}

static void test_options2(void) {
    struct scrcpy_cli_args args = {
        .opts = scrcpy_options_default,
        .help = false,
        .version = false,
    };

    char *argv[] = {
        "scrcpy",
        "--no-control",
        "--no-playback",
        "--record", "file.mp4", // cannot enable --no-playback without recording
    };

    bool ok = scrcpy_init_from_argv(&args, ARRAY_LEN(argv), argv);
    assert(ok);

    const struct scrcpy_options *opts = &args.opts;
    assert(!opts->control);
    assert(!opts->video_playback);
    assert(!opts->audio_playback);
    assert(!strcmp(opts->record_filename, "file.mp4"));
    assert(opts->record_format == SC_RECORD_FORMAT_MP4);
}

static void test_list_options(void) {
    struct scrcpy_cli_args args = {
        .opts = scrcpy_options_default,
        .help = false,
        .version = false,
    };

    assert(!args.opts.list);

    char *argv[] = {
        "scrcpy",
        "--list-encoders",
        "--list-displays",
        "--list-cameras",
        "--list-camera-sizes",
        "--list-apps",
    };

    bool ok = scrcpy_init_from_argv(&args, ARRAY_LEN(argv), argv);
    assert(ok);

    const struct scrcpy_options *opts = &args.opts;
    assert(opts->list == (SC_OPTION_LIST_ENCODERS
                        | SC_OPTION_LIST_DISPLAYS
                        | SC_OPTION_LIST_CAMERAS
                        | SC_OPTION_LIST_CAMERA_SIZES
                        | SC_OPTION_LIST_APPS));
}

static void test_parse_shortcut_mods(void) {
    uint8_t mods;
    bool ok;

    ok = sc_parse_shortcut_mods("lctrl", &mods);
    assert(ok);
    assert(mods == SC_SHORTCUT_MOD_LCTRL);

    ok = sc_parse_shortcut_mods("rctrl,lalt", &mods);
    assert(ok);
    assert(mods == (SC_SHORTCUT_MOD_RCTRL | SC_SHORTCUT_MOD_LALT));

    ok = sc_parse_shortcut_mods("lsuper,rsuper,lctrl", &mods);
    assert(ok);
    assert(mods == (SC_SHORTCUT_MOD_LSUPER
                  | SC_SHORTCUT_MOD_RSUPER
                  | SC_SHORTCUT_MOD_LCTRL));

    ok = sc_parse_shortcut_mods("", &mods);
    assert(!ok);

    ok = sc_parse_shortcut_mods("lctrl+", &mods);
    assert(!ok);

    ok = sc_parse_shortcut_mods("lctrl,", &mods);
    assert(!ok);

    ok = sc_parse_shortcut_mods(",lctrl", &mods);
    assert(!ok);

    ok = sc_parse_shortcut_mods("lctrl,,rctrl", &mods);
    assert(!ok);
}

static void test_audio_output_device(void) {
    struct scrcpy_cli_args args = {.opts = scrcpy_options_default};
    assert(!args.opts.audio_output_device);
    char *named[] = {"scrcpy", "--audio-dup", "--audio-output-device=Test Sink"};
    assert(scrcpy_init_from_argv(&args, ARRAY_LEN(named), named));
    assert(!strcmp(args.opts.audio_output_device, "Test Sink"));
    assert(args.opts.audio_dup && args.opts.audio_playback);

    args.opts = scrcpy_options_default;
    char *reset[] = {"scrcpy", "--audio-output-device=Test Sink",
                     "--audio-output-device=default"};
    assert(scrcpy_init_from_argv(&args, ARRAY_LEN(reset), reset));
    assert(!args.opts.audio_output_device);

    args.opts = scrcpy_options_default;
    char *empty[] = {"scrcpy", "--audio-output-device="};
    assert(!scrcpy_init_from_argv(&args, ARRAY_LEN(empty), empty));
}

static void test_lens_options(void) {
    struct scrcpy_cli_args args = {.opts = scrcpy_options_default};
    const struct sc_lens_options *lens = &args.opts.lens;
    assert(!lens->enabled);
    assert(lens->cx == 0.5 && lens->cy == 0.5);
    assert(lens->k1 == 0 && lens->k2 == 0);

    char *argv[] = {"scrcpy", "--no-control", "--lens-cx=0", "--lens-cy=1",
                    "--lens-k1=-1", "--lens-k2=1", "--lens-correction"};
    assert(scrcpy_init_from_argv(&args, ARRAY_LEN(argv), argv));
    assert(lens->enabled && lens->cx == 0 && lens->cy == 1);
    assert(lens->k1 == -1 && lens->k2 == 1);

    args.opts = scrcpy_options_default;
    char *params[] = {"scrcpy", "--lens-cx=0.53", "--lens-k1=-0.15"};
    assert(scrcpy_init_from_argv(&args, ARRAY_LEN(params), params));
    assert(!lens->enabled && lens->cx == 0.53 && lens->k1 == -0.15);

    char *bad[] = {"--lens-cx=", "--lens-cx=-0.01", "--lens-cy=1.01",
                   "--lens-k1=-1.1", "--lens-k2=1.1", "--lens-k2=0x",
                   "--lens-k1=nan", "--lens-k1=inf", "--lens-cy=1e999",
                   "--no-playback"};
    for (size_t i = 0; i < ARRAY_LEN(bad); ++i) {
        args.opts = scrcpy_options_default;
        char *invalid[] = {"scrcpy", "-n", "--lens-correction", bad[i]};
        assert(!scrcpy_init_from_argv(&args, ARRAY_LEN(invalid), invalid));
    }

    args.opts = scrcpy_options_default;
    char *control[] = {"scrcpy", "--lens-correction"};
    assert(!scrcpy_init_from_argv(&args, ARRAY_LEN(control), control));
}

#ifdef HAVE_SYPHON
static void test_syphon_options(void) {
    struct scrcpy_cli_args args = {.opts = scrcpy_options_default};
    assert(args.opts.syphon == SC_SYPHON_DISABLED);
    char *preview[] = {"scrcpy", "--syphon", "--record=test.mkv"};
    assert(scrcpy_init_from_argv(&args, ARRAY_LEN(preview), preview));
    assert(args.opts.syphon == SC_SYPHON_PREVIEW);
    assert(args.opts.video_playback && args.opts.control);

    args.opts = scrcpy_options_default;
    char *only[] = {"scrcpy", "--syphon-only", "--lens-correction"};
    assert(scrcpy_init_from_argv(&args, ARRAY_LEN(only), only));
    assert(args.opts.syphon == SC_SYPHON_ONLY && !args.opts.control);

    args.opts = scrcpy_options_default;
    char *view[] = {"scrcpy", "--syphon-view=1920:1080:20:2", "--syphon-only"};
    assert(scrcpy_init_from_argv(&args, ARRAY_LEN(view), view));
    assert(args.opts.syphon_view.width == 1920);
    assert(args.opts.syphon_view.height == 1080);
    assert(args.opts.syphon_view.angle == 20);
    assert(args.opts.syphon_view.scale == 2);
    args.opts = scrcpy_options_default;
    assert(!scrcpy_init_from_argv(&args, 2, view));

    for (int i = 0; i < 2; ++i) {
        args.opts = scrcpy_options_default;
        char *both[] = {"scrcpy", i ? "--syphon" : "--syphon-only",
                                 i ? "--syphon-only" : "--syphon"};
        assert(scrcpy_init_from_argv(&args, ARRAY_LEN(both), both));
        assert(args.opts.syphon == SC_SYPHON_ONLY);
        assert(args.opts.video_playback && !args.opts.control);
    }

    char *bad[] = {"--no-video", "--no-playback", "--no-window",
                   "--fullscreen", "--render-driver=opengl",
                   "--syphon-view=1920:1080:20", "--syphon-view=0:1080:20:2",
                   "--syphon-view=1920:1080:20:0", "--syphon-view=1920:1080:361:1",
                   "--syphon-view=4096:2160:0:2", "--syphon-view=1920:1080:0:1:2"};
    for (size_t i = 0; i < ARRAY_LEN(bad); ++i) {
        args.opts = scrcpy_options_default;
        char *invalid[] = {"scrcpy", "--syphon-only", bad[i]};
        assert(!scrcpy_init_from_argv(&args, ARRAY_LEN(invalid), invalid));
    }
}
#endif

int main(int argc, char *argv[]) {
    (void) argc;
    (void) argv;

    test_flag_version();
    test_flag_help();
    test_options();
    test_options2();
    test_list_options();
    test_parse_shortcut_mods();
    test_lens_options();
    test_audio_output_device();
#ifdef HAVE_SYPHON
    test_syphon_options();
#endif
    return 0;
}
