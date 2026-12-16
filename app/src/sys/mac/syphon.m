#import <AppKit/AppKit.h>
#import <CoreVideo/CoreVideo.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#undef MIN
#undef MAX
#include "syphon.h"

#include <stdatomic.h>
#include <libavutil/hwcontext.h>

#include "interop/interop.h"
#include "lens.h"
#include "util/log.h"

// The runtime framework (including the one shipped with OBS) needs no SDK
// headers or link dependency. Only resolve these public methods on opt-in.
@protocol SCMetalServer <NSObject>
- (instancetype)initWithName:(NSString *)name device:(id<MTLDevice>)device
                     options:(NSDictionary *)options;
- (BOOL)hasClients;
- (void)publishFrameTexture:(id<MTLTexture>)texture
            onCommandBuffer:(id<MTLCommandBuffer>)buffer
                imageRegion:(NSRect)region flipped:(BOOL)flipped;
- (void)stop;
@end

static Class
load_server(void) {
    NSArray *paths = @[
        @"/Library/Frameworks/Syphon.framework",
        @"/Applications/OBS.app/Contents/Frameworks/Syphon.framework",
    ];
    for (NSString *path in paths) {
        NSBundle *bundle = [NSBundle bundleWithPath:path];
        Class cls = [bundle classNamed:@"SyphonMetalServer"];
        if ([cls instancesRespondToSelector:@selector(initWithName:device:options:)]
                && [cls instancesRespondToSelector:@selector(hasClients)]
                && [cls instancesRespondToSelector:@selector(stop)]
                && [cls instancesRespondToSelector:
                    @selector(publishFrameTexture:onCommandBuffer:imageRegion:flipped:)]) {
            LOGD("Syphon framework: %s", path.UTF8String);
            return cls;
        }
    }
    LOGE("Syphon Metal server unavailable. Install OBS in /Applications "
         "or Syphon.framework in /Library/Frameworks");
    return Nil;
}

// The vertex format mirrors SDL_Vertex. Clipping, rotation and the lens
// model are shared with the preview. Only sampling and YUV conversion differ.
static NSString *const shader =
    @"#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct Vertex { float2 pos; packed_float4 color; float2 uv; };\n"
    "struct Out { float4 pos [[position]]; float2 uv; };\n"
    "vertex Out project(uint i [[vertex_id]], "
    "                   const device Vertex *v [[buffer(0)]]) {\n"
    "    return {float4(v[i].pos, 0, 1), v[i].uv};\n"
    "}\n"
    // Keys cubic convolution (a = -0.75). Limit the result to the four
    // closest samples to avoid bright/dark outlines around text.
    "#ifdef CUBIC_LUMA\n"
    "float4 weights(float t) {\n"
    "    float q = 1 - t;\n"
    "    return float4(-0.75f*t*q*q, 1 + t*t*(1.25f*t - 2.25f),\n"
    "                  1 + q*q*(1.25f*q - 2.25f), -0.75f*q*t*t);\n"
    "}\n"
    "float cubic_luma(texture2d<float> y, float2 uv) {\n"
    "    int2 size = int2(y.get_width(), y.get_height());\n"
    "    float2 p = uv * float2(size) - 0.5f;\n"
    "    int2 base = int2(floor(p)) - 1;\n"
    "    float4 wx = weights(fract(p.x)), wy = weights(fract(p.y));\n"
    "    float lo = 1, hi = 0;\n"
    "    float4 rows;\n"
    "    for (int j = 0; j < 4; j++) {\n"
    "        float4 row;\n"
    "        for (int i = 0; i < 4; i++) {\n"
    "            int2 xy = clamp(base + int2(i,j), int2(0), size - 1);\n"
    "            row[i] = y.read(uint2(xy)).r;\n"
    "        }\n"
    "        if (j == 1 || j == 2) {\n"
    "            lo = min(lo, min(row.y, row.z));\n"
    "            hi = max(hi, max(row.y, row.z));\n"
    "        }\n"
    "        rows[j] = dot(row, wx);\n"
    "    }\n"
    "    return clamp(dot(rows, wy), lo, hi);\n"
    "}\n"
    "#endif\n"
    "fragment float4 sample_yuv(Out in [[stage_in]],\n"
    "    texture2d<float> y [[texture(0)]], texture2d<float> u [[texture(1)]],\n"
    "    texture2d<float> v [[texture(2)]], constant float *p [[buffer(0)]]) {\n"
    "    constexpr sampler s(filter::linear, address::clamp_to_edge);\n"
    "#ifdef CUBIC_LUMA\n"
    "    float raw = cubic_luma(y, in.uv);\n"
    "#else\n"
    "    float raw = y.sample(s, in.uv).r;\n"
    "#endif\n"
    "    float l = (raw - p[0]) * p[1];\n"
    "    float2 c = u.sample(s, in.uv).rg;\n"
    "    if (p[7]) c.y = v.sample(s, in.uv).r;\n"
    "    c = (c - 128.0f / 255.0f) * p[2];\n"
    "    return float4(l + p[3]*c.y, l - p[4]*c.x - p[5]*c.y,\n"
    "                  l + p[6]*c.x, 1);\n"
    "}\n";

static_assert(sizeof(SDL_Vertex) == 32 && offsetof(SDL_Vertex, tex_coord) == 24,
              "Unexpected SDL vertex layout");

static id<MTLRenderPipelineState>
create_pipeline(id<MTLDevice> device, bool cubic) {
    NSError *error = nil;
    MTLCompileOptions *opts = [MTLCompileOptions new];
    if (cubic) {
        opts.preprocessorMacros = @{@"CUBIC_LUMA": @1};
    }
    id<MTLLibrary> lib = [device newLibraryWithSource:shader options:opts
                                               error:&error];
    if (!lib) {
        LOGE("Syphon shader: %s", error.localizedDescription.UTF8String);
        return nil;
    }
    MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [lib newFunctionWithName:@"project"];
    desc.fragmentFunction = [lib newFunctionWithName:@"sample_yuv"];
    desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pipeline =
        [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!pipeline) {
        LOGE("Syphon pipeline: %s", error.localizedDescription.UTF8String);
    }
    return pipeline;
}

// A bounded number of submissions, never a pending video frame queue.
#define SC_SYPHON_SLOTS 3
@interface SCOutput : NSObject {
@public
    id<SCMetalServer> server;
    NSPanel *audio_panel;
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLRenderPipelineState> pipeline;
    id<MTLTexture> target;
    id<MTLBuffer> vertices;
    id<MTLBuffer> indices;
    struct sc_lens mesh;
    dispatch_semaphore_t slots[SC_SYPHON_SLOTS];
    id<MTLTexture> uploads[SC_SYPHON_SLOTS][3];
    unsigned next;
    bool connected;
    unsigned dropped;
    atomic_bool failed;
    atomic_uint completed;
    atomic_uint gpu_us;
    sc_tick report;
}
@end

@implementation SCOutput
- (void)dealloc {
    sc_lens_destroy(&mesh);
}
@end

// OBS uses ScreenCaptureKit's on-screen application list for audio capture.
// A fully hidden SDL window leaves this app out of that list. Register an
// empty, transparent panel without activating the app or intercepting input.
static NSPanel *
create_audio_panel(void) {
    NSPanel *panel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(20, 20, 32, 32)
                  styleMask:NSWindowStyleMaskBorderless
                          | NSWindowStyleMaskNonactivatingPanel
                    backing:NSBackingStoreBuffered defer:NO];
    panel.opaque = NO;
    panel.hasShadow = NO;
    panel.backgroundColor = NSColor.clearColor;
    panel.ignoresMouseEvents = YES;
    panel.hidesOnDeactivate = NO;
    panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
                             | NSWindowCollectionBehaviorIgnoresCycle
                             | NSWindowCollectionBehaviorTransient;
    [panel orderBack:nil];
    return panel;
}

struct sc_syphon *
sc_syphon_create(SDL_Renderer *renderer, const struct sc_lens_options *options,
                 struct sc_lens_view view, bool background_audio) {
    @autoreleasepool {
        CAMetalLayer *layer = (__bridge CAMetalLayer *) SDL_GetRenderMetalLayer(renderer);
        if (!layer.device) {
            LOGE("Syphon requires a Metal renderer");
            return NULL;
        }
        Class cls = load_server();
        if (!cls) {
            return NULL;
        }
        SCOutput *out = [SCOutput new];
        out->device = layer.device;
        out->queue = [out->device newCommandQueue];
        out->mesh.view = view;
        out->pipeline = create_pipeline(out->device, view.scale != 0);
        for (unsigned i = 0; i < SC_SYPHON_SLOTS; ++i) {
            out->slots[i] = dispatch_semaphore_create(1);
            if (!out->slots[i]) {
                LOGE("Could not allocate Syphon submission slot");
                return NULL;
            }
        }
        if (!out->queue || !out->pipeline) {
            LOGE("Could not initialize Metal resources for Syphon");
            return NULL;
        }
        if (options->enabled) {
            out->mesh.options = *options;
        }
        out->server = [(id<SCMetalServer>)[cls alloc] initWithName:@"Scrcpy Lens"
                                                           device:out->device
                                                          options:nil];
        if (!out->server) {
            LOGE("Could not start Syphon server");
            return NULL;
        }
        if (background_audio) {
            out->audio_panel = create_audio_panel();
        }
        LOGI("Syphon server: Scrcpy Lens (waiting for a client)");
        return (__bridge_retained struct sc_syphon *)out;
    }
}

static bool
prepare_target(SCOutput *out, struct sc_size frame, enum sc_orientation orientation) {
    struct sc_lens *mesh = &out->mesh;
    if (mesh->frame.width == frame.width && mesh->frame.height == frame.height
            && mesh->orientation == orientation) {
        return true;
    }

    // OBS consumes Syphon textures with a bottom-left origin. Invert the
    // destination Y axis in the mesh, without a separate GPU flip pass.
    SDL_FRect rect = {-1, -1, 2, 2};
    if (!sc_lens_update(mesh, frame, rect, orientation)) {
        return false;
    }

    bool swap = sc_orientation_is_swap(orientation);
    unsigned w = swap ? frame.height : frame.width;
    unsigned h = swap ? frame.width : frame.height;
    if (mesh->view.scale) {
        struct sc_lens_view view = mesh->view;
        w = (swap ? view.height : view.width) * view.scale;
        h = (swap ? view.width : view.height) * view.scale;
        LOGI("Syphon cubic sampling: %ux%u input, %ux%u view at %d degrees",
             frame.width, frame.height, view.width, view.height, view.angle);
    }
    MTLTextureDescriptor *desc = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                    width:w height:h mipmapped:NO];
    desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModePrivate;
    out->target = [out->device newTextureWithDescriptor:desc];
    out->vertices = [out->device newBufferWithBytes:mesh->vertices.data
        length:mesh->vertices.size * sizeof(SDL_Vertex) options:0];
    out->indices = [out->device newBufferWithBytes:mesh->indices.data
        length:mesh->indices.size * sizeof(int) options:0];
    LOGI("Syphon output: %ux%u", w, h);
    return out->target && out->vertices && out->indices;
}

static id<MTLTexture>
get_plane(SCOutput *out, const AVFrame *frame, CVPixelBufferRef pixel, int plane) {
    unsigned w = plane ? (frame->width + 1) / 2 : frame->width;
    unsigned h = plane ? (frame->height + 1) / 2 : frame->height;
    MTLPixelFormat format = pixel && plane ? MTLPixelFormatRG8Unorm
                                          : MTLPixelFormatR8Unorm;
    if (pixel) {
        IOSurfaceRef surface = CVPixelBufferGetIOSurface(pixel);
        if (!surface) {
            return nil;
        }
        MTLTextureDescriptor *desc = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:format width:w height:h mipmapped:NO];
        desc.usage = MTLTextureUsageShaderRead;
        return [out->device newTextureWithDescriptor:desc iosurface:surface
                                              plane:plane];
    }

    // The decoder already produced planar YUV in system memory. Reuse the
    // upload textures once the previous command buffer for this slot retires.
    id<MTLTexture> tex = out->uploads[out->next][plane];
    if (!tex || tex.width != w || tex.height != h) {
        MTLTextureDescriptor *desc = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:format width:w height:h mipmapped:NO];
        desc.usage = MTLTextureUsageShaderRead;
        tex = [out->device newTextureWithDescriptor:desc];
        out->uploads[out->next][plane] = tex;
    }
    if (frame->linesize[plane] < (int) w) {
        return nil;
    }
    [tex replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0
             withBytes:frame->data[plane] bytesPerRow:frame->linesize[plane]];
    return tex;
}

static void
set_color(id<MTLRenderCommandEncoder> encoder, const AVFrame *frame, bool planar) {
    SDL_Colorspace space = sc_interop_to_sdl_color_space(frame->colorspace,
                                                        frame->color_range);
    float kr, kb;
    switch (space) {
        case SDL_COLORSPACE_BT709_LIMITED:
        case SDL_COLORSPACE_BT709_FULL:
            kr = 0.2126f;
            kb = 0.0722f;
            break;
        case SDL_COLORSPACE_BT2020_LIMITED:
        case SDL_COLORSPACE_BT2020_FULL:
            kr = 0.2627f;
            kb = 0.0593f;
            break;
        default:
            kr = 0.299f;
            kb = 0.114f;
            break;
    }
    float kg = 1 - kr - kb;
    bool full = SDL_ISCOLORSPACE_FULL_RANGE(space);
    float p[] = {
        full ? 0 : 16.f / 255, full ? 1 : 255.f / 219, full ? 1 : 255.f / 224,
        2 * (1 - kr), 2 * kb * (1 - kb) / kg, 2 * kr * (1 - kr) / kg,
        2 * (1 - kb), planar,
    };
    [encoder setFragmentBytes:p length:sizeof(p) atIndex:0];
}

static bool
submit(SCOutput *out, const AVFrame *frame, bool measure) {
    CVPixelBufferRef pixel = NULL;
    if (frame->format == AV_PIX_FMT_VIDEOTOOLBOX) {
        pixel = (CVPixelBufferRef) frame->data[3];
        const AVHWFramesContext *ctx = frame->hw_frames_ctx
            ? (const AVHWFramesContext *) frame->hw_frames_ctx->data : NULL;
        if (!pixel || !ctx || ctx->sw_format != AV_PIX_FMT_NV12
                || CVPixelBufferGetPlaneCount(pixel) != 2) {
            LOGE("Syphon requires a VideoToolbox NV12 pixel buffer");
            return false;
        }
    } else if (frame->format != AV_PIX_FMT_YUV420P
            && frame->format != AV_PIX_FMT_YUVJ420P) {
        LOGE("Unsupported Syphon frame format: %d", frame->format);
        return false;
    }

    id<MTLTexture> y = get_plane(out, frame, pixel, 0);
    id<MTLTexture> u = get_plane(out, frame, pixel, 1);
    id<MTLTexture> v = pixel ? u : get_plane(out, frame, NULL, 2);
    if (!y || !u || !v) {
        LOGE("Could not import Syphon YUV planes");
        return false;
    }

    id<MTLCommandBuffer> buffer = [out->queue commandBuffer];
    buffer.label = @"Scrcpy Lens Syphon";
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = out->target;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> encoder =
        [buffer renderCommandEncoderWithDescriptor:pass];
    if (!encoder) {
        LOGE("Could not create Syphon render encoder");
        return false;
    }

    [encoder setRenderPipelineState:out->pipeline];
    [encoder setVertexBuffer:out->vertices offset:0 atIndex:0];
    [encoder setFragmentTexture:y atIndex:0];
    [encoder setFragmentTexture:u atIndex:1];
    [encoder setFragmentTexture:v atIndex:2];
    set_color(encoder, frame, !pixel);
    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                       indexCount:out->mesh.indices.size
                        indexType:MTLIndexTypeUInt32
                      indexBuffer:out->indices indexBufferOffset:0];
    [encoder endEncoding];

    // Use one queue and command buffer for rendering and publication.
    NSRect region = NSMakeRect(0, 0, out->target.width, out->target.height);
    [out->server publishFrameTexture:out->target onCommandBuffer:buffer
                        imageRegion:region flipped:NO];
    if (pixel) {
        // Keep the decoder from recycling this IOSurface before GPU completion.
        CVPixelBufferRetain(pixel);
    }
    dispatch_semaphore_t slot = out->slots[out->next];
    [buffer addCompletedHandler:^(id<MTLCommandBuffer> done) {
        if (pixel) {
            CVPixelBufferRelease(pixel);
        }
        if (done.status == MTLCommandBufferStatusError) {
            LOGE("Syphon GPU error: %s", done.error.localizedDescription.UTF8String);
            atomic_store(&out->failed, true);
        } else if (measure) {
            double us = (done.GPUEndTime - done.GPUStartTime) * 1000000;
            atomic_fetch_add(&out->gpu_us, (unsigned) us);
            atomic_fetch_add(&out->completed, 1);
        }
        dispatch_semaphore_signal(slot);
    }];
    out->next = (out->next + 1) % SC_SYPHON_SLOTS;
    [buffer commit];
    return true;
}

bool
sc_syphon_publish(struct sc_syphon *syphon, const AVFrame *frame,
                  enum sc_orientation orientation, bool measure) {
    @autoreleasepool {
        SCOutput *out = (__bridge SCOutput *)syphon;
        if (atomic_load(&out->failed)) {
            return false;
        }
        bool connected = [out->server hasClients];
        if (connected != out->connected) {
            LOGI("Syphon client %s", connected ? "connected" : "disconnected");
            out->connected = connected;
            out->report = sc_tick_now();
            out->dropped = 0;
            atomic_store(&out->completed, 0);
            atomic_store(&out->gpu_us, 0);
        }
        if (!connected) {
            return true;
        }
        if (measure) {
            sc_tick now = sc_tick_now();
            if (now - out->report >= SC_TICK_FROM_SEC(1)) {
                unsigned n = atomic_exchange(&out->completed, 0);
                unsigned us = atomic_exchange(&out->gpu_us, 0);
                LOGI("Syphon: %.1f fps, %u dropped, GPU %.3f ms/frame",
                     (double) n * SC_TICK_FREQ / (now - out->report),
                     out->dropped, n ? us / (1000.0 * n) : 0);
                out->dropped = 0;
                out->report = now;
            }
        }
        dispatch_semaphore_t slot = out->slots[out->next];
        if (dispatch_semaphore_wait(slot, DISPATCH_TIME_NOW)) {
            ++out->dropped;
            return true;
        }
        struct sc_size size = {frame->width, frame->height};
        if (!prepare_target(out, size, orientation) || !submit(out, frame, measure)) {
            dispatch_semaphore_signal(slot);
            LOGE("Could not submit Syphon frame");
            return false;
        }
        return true;
    }
}

void
sc_syphon_destroy(struct sc_syphon *syphon) {
    if (syphon) {
        @autoreleasepool {
            SCOutput *out = (__bridge_transfer SCOutput *)syphon;
            [out->audio_panel orderOut:nil];
            out->audio_panel = nil;
            // Drain only at shutdown, before retiring the Syphon server.
            for (unsigned i = 0; i < SC_SYPHON_SLOTS; ++i) {
                dispatch_semaphore_wait(out->slots[i], DISPATCH_TIME_FOREVER);
                dispatch_semaphore_signal(out->slots[i]);
            }
            [out->server stop];
        }
    }
}
