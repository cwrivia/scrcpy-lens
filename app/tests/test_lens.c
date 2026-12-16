#include "common.h"

#include <assert.h>
#include <math.h>

#include "lens.h"

static void
check_mesh(struct sc_lens *lens) {
    assert(lens->indices.size && !(lens->indices.size % 3));
    for (size_t i = 0; i < lens->indices.size; ++i) {
        int index = lens->indices.data[i];
        assert(index >= 0 && (size_t) index < lens->vertices.size);
        SDL_FPoint uv = lens->vertices.data[index].tex_coord;
        assert(uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1);
    }
}

static void
test_mapping(void) {
    struct sc_size size = {1792, 1008};
    SDL_FRect rect = {10, 20, 896, 504};
    struct sc_lens lens = {.options = {.cx = 0.53, .cy = 0.51}};
    assert(sc_lens_update(&lens, size, rect, SC_ORIENTATION_0));
    check_mesh(&lens);
    for (size_t i = 0; i < lens.vertices.size; ++i) {
        SDL_Vertex v = lens.vertices.data[i];
        assert(v.position.x == rect.x + v.tex_coord.x * rect.w);
        assert(v.position.y == rect.y + v.tex_coord.y * rect.h);
    }
    assert(sc_lens_update(&lens, size, rect, SC_ORIENTATION_FLIP_90));
    SDL_FPoint pos = lens.vertices.data[0].position;
    assert(pos.x == rect.x + rect.w && pos.y == rect.y + rect.h);
    sc_lens_destroy(&lens);

    lens = (struct sc_lens) {.options = {.cx = 0.53, .cy = 0.51, .k1 = -0.15}};
    assert(sc_lens_update(&lens, size, rect, SC_ORIENTATION_0));
    check_mesh(&lens);
    SDL_Vertex *v = lens.vertices.data;
    // Pixel-space radius and the truncated, off-axis center at (949, 514).
    double r2 = 4 * (949.5 * 949.5 + 514.5 * 514.5)
                  / (1792 * 1792 + 1008 * 1008);
    assert(fabs(v[0].tex_coord.x * 1792 - 949.5 * 0.15 * r2) < 0.001);
    assert(fabs(v[0].tex_coord.y * 1008 - 514.5 * 0.15 * r2) < 0.001);
    assert(sc_lens_update(&lens, size, rect, SC_ORIENTATION_0));
    assert(lens.vertices.data == v);
    size.width = 1280;
    assert(sc_lens_update(&lens, size, rect, SC_ORIENTATION_0));
    assert(lens.frame.width == 1280);
    rect.x = 42;
    assert(sc_lens_update(&lens, size, rect, SC_ORIENTATION_0));
    assert(lens.vertices.data[0].position.x == 42);
    sc_lens_destroy(&lens);
}

static void
test_syphon_view(void) {
    struct sc_lens_options opts = {
        .enabled = true, .cx = 0.56536, .cy = 0.54676,
        .k1 = -0.21811224, .k2 = 0.03294526,
    };
    struct sc_lens hd = {.options = opts};
    struct sc_lens hq = {.options = opts, .view = {1920, 1080, 20, 2}};
    SDL_FRect rect = {-1, -1, 2, 2};
    struct sc_size original = {1920, 1080}, raw = {1920, 1440};
    assert(sc_lens_update(&hd, original, rect, SC_ORIENTATION_0));
    assert(sc_lens_update(&hq, raw, rect, SC_ORIENTATION_0));
    check_mesh(&hq);
    assert(hd.indices.size == hq.indices.size);
    assert(hd.vertices.size == hq.vertices.size);
    for (size_t i = 0; i < hq.vertices.size; ++i) {
        SDL_FPoint a = hd.vertices.data[i].tex_coord;
        SDL_FPoint b = hq.vertices.data[i].tex_coord;
        // Forward rotation of raw samples must match the old calibrated
        // coordinates within a thousandth of an input pixel.
        double x = (b.x - 0.5) * raw.width;
        double y = (b.y - 0.5) * raw.height;
        double c = 0.9396926207859084, s = 0.3420201433256687;
        assert(fabs(c*x - s*y - (a.x - 0.5)*original.width) < 0.001);
        assert(fabs(s*x + c*y - (a.y - 0.5)*original.height) < 0.001);
    }
    sc_lens_destroy(&hd);
    sc_lens_destroy(&hq);
}

static void
test_clipping(void) {
    struct sc_size size = {1023, 511};
    SDL_FRect rect = {0, 0, 1023, 511};
    struct sc_lens lens = {.options = {.cx = 0.5, .cy = 0.5, .k2 = 0.2}};
    assert(sc_lens_update(&lens, size, rect, SC_ORIENTATION_0));
    check_mesh(&lens);
    bool center = false;
    for (size_t i = 0; i < lens.indices.size; ++i) {
        SDL_Vertex v = lens.vertices.data[lens.indices.data[i]];
        // Positive k2 pushes samples outwards, leaving black corners.
        assert(v.position.x > 0 && v.position.x < rect.w);
        assert(v.position.y > 0 && v.position.y < rect.h);
        if (v.position.x == 511.5f && v.position.y == 255.5f) {
            assert(v.tex_coord.x == 0.5f && v.tex_coord.y == 0.5f);
            center = true;
        }
    }
    assert(center);
    sc_lens_destroy(&lens);
}

int
main(int argc, char *argv[]) {
    (void) argc;
    (void) argv;
    test_mapping();
    test_syphon_view();
    test_clipping();
    return 0;
}
