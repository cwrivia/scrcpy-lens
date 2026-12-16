#include "lens.h"

#include <string.h>

static SDL_FPoint
map_uv(const struct sc_lens_options *opts, struct sc_size frame,
       float u, float v) {
    double w = frame.width;
    double h = frame.height;
    // FFmpeg truncates the center to a pixel index. In SDL, pixel i is
    // sampled at (i + 0.5) / size. Both coordinate systems start at the top.
    double dx = u * w - ((int) (opts->cx * w) + 0.5);
    double dy = v * h - ((int) (opts->cy * h) + 0.5);
    double r2 = 4 * (dx * dx + dy * dy) / (w * w + h * h);
    double delta = r2 * (opts->k1 + opts->k2 * r2);
    return (SDL_FPoint) {u + dx * delta / w, v + dy * delta / h};
}

static SDL_FPoint
position(SDL_FRect rect, enum sc_orientation orientation, float u, float v) {
    // Mirror before clockwise rotation, like SDL_RenderTextureRotated().
    if (sc_orientation_is_mirror(orientation)) {
        u = 1 - u;
    }
    for (unsigned i = 0; i < sc_orientation_get_rotation(orientation); ++i) {
        float tmp = u;
        u = 1 - v;
        v = tmp;
    }
    return (SDL_FPoint) {rect.x + u * rect.w, rect.y + v * rect.h};
}

static float
edge_distance(SDL_FPoint uv, unsigned edge) {
    switch (edge) {
        case 0: return uv.x;
        case 1: return 1 - uv.x;
        case 2: return uv.y;
        default: return 1 - uv.y;
    }
}

static SDL_FPoint
lerp(SDL_FPoint a, SDL_FPoint b, float t) {
    return (SDL_FPoint) {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
}

// Clip a convex polygon against one UV edge. Interpolate the corresponding
// screen positions too, leaving the out-of-bounds part of the frame black.
static unsigned
clip_edge(SDL_Vertex *dst, const SDL_Vertex *src, unsigned count, unsigned edge) {
    SDL_Vertex a = src[count - 1];
    float da = edge_distance(a.tex_coord, edge);
    unsigned n = 0;
    for (unsigned i = 0; i < count; ++i) {
        SDL_Vertex b = src[i];
        float db = edge_distance(b.tex_coord, edge);
        if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
            float t = da / (da - db);
            dst[n++] = (SDL_Vertex) {
                .position = lerp(a.position, b.position, t),
                .color = a.color,
                .tex_coord = lerp(a.tex_coord, b.tex_coord, t),
            };
        }
        if (db >= 0) {
            dst[n++] = b;
        }
        a = b;
        da = db;
    }
    return n;
}

static bool
inside(SDL_FPoint uv) {
    return uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1;
}

static bool
add_triangle(struct sc_lens *lens, int a, int b, int c) {
    SDL_Vertex *v = lens->vertices.data;
    if (inside(v[a].tex_coord) && inside(v[b].tex_coord)
            && inside(v[c].tex_coord)) {
        int indices[] = {a, b, c};
        return sc_vector_push_all(&lens->indices, indices, 3);
    }

    // Each half-plane adds at most one vertex to the triangle.
    SDL_Vertex poly[2][7] = {{v[a], v[b], v[c]}};
    unsigned n = 3;
    for (unsigned i = 0; i < 4; ++i) {
        n = clip_edge(poly[1 - i % 2], poly[i % 2], n, i);
        if (n < 3) {
            return true;
        }
    }

    int first = lens->vertices.size;
    if (!sc_vector_push_all(&lens->vertices, poly[0], n)) {
        return false;
    }
    for (int i = 2; i < (int) n; ++i) {
        int indices[] = {first, first + i - 1, first + i};
        if (!sc_vector_push_all(&lens->indices, indices, 3)) {
            return false;
        }
    }
    return true;
}

bool
sc_lens_update(struct sc_lens *lens, struct sc_size frame, SDL_FRect rect,
               enum sc_orientation orientation) {
    if (frame.width == lens->frame.width && frame.height == lens->frame.height
            && orientation == lens->orientation
            && SDL_RectsEqualFloat(&rect, &lens->rect)) {
        return true;
    }

    // Invalidate the cache until the entire mesh is ready.
    lens->frame.width = 0;
    lens->vertices.size = 0;
    lens->indices.size = 0;
    const struct sc_lens_options *opts = &lens->options;
    struct sc_size view = frame;
    double c = 1, s = 0;
    if (lens->view.scale) {
        view = (struct sc_size) {lens->view.width, lens->view.height};
        double radians = lens->view.angle * (SDL_PI_D / 180);
        c = SDL_cos(radians);
        s = SDL_sin(radians);
    }
    // Use a denser mesh for stronger or higher-order distortion.
    bool dense = opts->k1 < -0.25 || opts->k1 > 0.25 || opts->k2 != 0;
    int cells = dense ? 128 : 64;
    int stride = cells + 1;
    if (!sc_vector_reserve(&lens->vertices, stride * stride)
            || !sc_vector_reserve(&lens->indices, 6 * cells * cells)) {
        return SDL_OutOfMemory();
    }

    for (int y = 0; y <= cells; ++y) {
        for (int x = 0; x <= cells; ++x) {
            float u = (float) x / cells;
            float v = (float) y / cells;
            SDL_FPoint uv = map_uv(opts, view, u, v);
            if (lens->view.scale) {
                // Invert the clockwise capture rotation around the original
                // view center, then clip in the larger decoded frame.
                double dx = (uv.x - 0.5) * view.width;
                double dy = (uv.y - 0.5) * view.height;
                uv.x = 0.5 + (c * dx + s * dy) / frame.width;
                uv.y = 0.5 + (c * dy - s * dx) / frame.height;
            }
            SDL_Vertex vertex = {
                .position = position(rect, orientation, u, v),
                .color = {1, 1, 1, 1},
                .tex_coord = uv,
            };
            lens->vertices.data[lens->vertices.size++] = vertex;
        }
    }
    for (int y = 0; y < cells; ++y) {
        for (int x = 0; x < cells; ++x) {
            int a = y * stride + x;
            int b = a + stride;
            if (!add_triangle(lens, a, a + 1, b)
                    || !add_triangle(lens, b, a + 1, b + 1)) {
                return SDL_OutOfMemory();
            }
        }
    }

    // SDL 3.2 validates even unused UVs. Also absorb clipping roundoff.
    for (size_t i = 0; i < lens->vertices.size; ++i) {
        SDL_FPoint *uv = &lens->vertices.data[i].tex_coord;
        uv->x = CLAMP(uv->x, 0, 1);
        uv->y = CLAMP(uv->y, 0, 1);
    }
    lens->frame = frame;
    lens->rect = rect;
    lens->orientation = orientation;
    return true;
}

void
sc_lens_destroy(struct sc_lens *lens) {
    sc_vector_destroy(&lens->vertices);
    sc_vector_destroy(&lens->indices);
}
