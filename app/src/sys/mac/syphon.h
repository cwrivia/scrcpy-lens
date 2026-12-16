#ifndef SC_SYPHON_H
#define SC_SYPHON_H

#include "common.h"

#include <SDL3/SDL.h>
#include <libavutil/frame.h>

#include "options.h"

struct sc_syphon;

struct sc_syphon *
sc_syphon_create(SDL_Renderer *renderer, const struct sc_lens_options *options,
                 struct sc_lens_view view, bool background_audio);

bool
sc_syphon_publish(struct sc_syphon *syphon, const AVFrame *frame,
                  enum sc_orientation orientation, bool measure);

void
sc_syphon_destroy(struct sc_syphon *syphon);

#endif
