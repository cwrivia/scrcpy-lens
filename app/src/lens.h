#ifndef SC_LENS_H
#define SC_LENS_H

#include "common.h"

#include <SDL3/SDL.h>

#include "coords.h"
#include "options.h"
#include "util/vector.h"

// Zero-initialize with the immutable options before the first update.
struct sc_lens {
    struct sc_lens_options options;
    struct sc_lens_view view;
    struct sc_size frame;
    SDL_FRect rect;
    enum sc_orientation orientation;
    struct SC_VECTOR(SDL_Vertex) vertices;
    struct SC_VECTOR(int) indices;
};

bool
sc_lens_update(struct sc_lens *lens, struct sc_size frame, SDL_FRect rect,
               enum sc_orientation orientation);

void
sc_lens_destroy(struct sc_lens *lens);

#endif
