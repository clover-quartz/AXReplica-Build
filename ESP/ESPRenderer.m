//
//  ESPRenderer.m
//

#import "ESPRenderer.h"
#import "ESPMath.h"

// ── 顶点格式 ──
typedef struct {
    vector_float2 position;   // NDC (-1~1)
    vector_float4 color;
} ESPVertex;

// ── 着色器源码（运行时编译，免去 .metal 文件 + 构建脚本）──
static NSString *const kShaderSource =
    @"#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "\n"
    "struct VertexIn {\n"
    "    float2 position [[attribute(0)]];\n"
    "    float4 color    [[attribute(1)]];\n"
    "};\n"
    "\n"
    "struct VertexOut {\n"
    "    float4 position [[position]];\n"
    "    float4 color;\n"
    "};\n"
    "\n"
    "vertex VertexOut esp_vertex(VertexIn in [[stage_in]]) {\n"
    "    VertexOut out;\n"
    "    out.position = float4(in.position, 0.0, 1.0);\n"
    "    out.color    = in.color;\n"
    "    return out;\n"
    "}\n"
    "\n"
    "fragment float4 esp_fragment(VertexOut in [[stage_in]]) {\n"
    "    return in.color;\n"
    "}\n";

@interface ESPRenderer ()
{
    // 动态顶点缓冲（三缓冲，避免等待 GPU）
    // 注意：ObjC 属性不支持数组类型，所以用实例变量
    id<MTLBuffer> _vbuf[3];
}
@property (nonatomic, strong) CAMetalLayer          *layer;
@property (nonatomic, strong) id<MTLDevice>          device;
@property (nonatomic, strong) id<MTLCommandQueue>    queue;
@property (nonatomic, strong) id<MTLRenderPipelineState> pipeline;

@property (nonatomic, assign) NSUInteger             vbufIndex;
@property (nonatomic, assign) NSUInteger             vbufCapacity;   // 容纳多少个顶点

@property (nonatomic, assign) NSUInteger             lineCount;
@end

@implementation ESPRenderer

- (instancetype)initWithLayer:(CAMetalLayer *)layer
{
    if (!(self = [super init])) return nil;

    _layer  = layer;
    _device = layer.device ?: MTLCreateSystemDefaultDevice();
    if (!_device) {
        NSLog(@"[ESPRenderer] 没有 Metal 设备");
        return nil;
    }
    layer.device      = _device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = YES;
    layer.opaque      = NO;

    _queue        = [_device newCommandQueue];
    _vbufCapacity = 0;
    _vbufIndex    = 0;
    _lineCount    = 0;

    if (![self buildPipeline]) return nil;
    return self;
}

- (BOOL)buildPipeline
{
    NSError *err = nil;
    id<MTLLibrary> lib = [_device newLibraryWithSource:kShaderSource
                                               options:nil
                                                 error:&err];
    if (!lib) {
        NSLog(@"[ESPRenderer] 着色器编译失败: %@", err);
        return NO;
    }

    MTLVertexDescriptor *vd = [MTLVertexDescriptor vertexDescriptor];
    vd.attributes[0].format      = MTLVertexFormatFloat2;
    vd.attributes[0].offset      = offsetof(ESPVertex, position);
    vd.attributes[0].bufferIndex = 0;
    vd.attributes[1].format      = MTLVertexFormatFloat4;
    vd.attributes[1].offset      = offsetof(ESPVertex, color);
    vd.attributes[1].bufferIndex = 0;
    vd.layouts[0].stride         = sizeof(ESPVertex);
    vd.layouts[0].stepFunction   = MTLVertexStepFunctionPerVertex;

    MTLRenderPipelineDescriptor *pd = [MTLRenderPipelineDescriptor new];
    pd.vertexFunction   = [lib newFunctionWithName:@"esp_vertex"];
    pd.fragmentFunction = [lib newFunctionWithName:@"esp_fragment"];
    pd.vertexDescriptor = vd;
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;

    // 普通 alpha 混合（不预乘）
    pd.colorAttachments[0].blendingEnabled            = YES;
    pd.colorAttachments[0].sourceRGBBlendFactor       = MTLBlendFactorSourceAlpha;
    pd.colorAttachments[0].destinationRGBBlendFactor  = MTLBlendFactorOneMinusSourceAlpha;
    pd.colorAttachments[0].sourceAlphaBlendFactor     = MTLBlendFactorSourceAlpha;
    pd.colorAttachments[0].destinationAlphaBlendFactor= MTLBlendFactorOneMinusSourceAlpha;

    _pipeline = [_device newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!_pipeline) {
        NSLog(@"[ESPRenderer] 管线创建失败: %@", err);
        return NO;
    }
    return YES;
}

// ── 顶点缓冲管理 ──
- (id<MTLBuffer>)ensureBufferForVertices:(NSUInteger)count
{
    if (count <= _vbufCapacity && _vbuf[_vbufIndex]) {
        return _vbuf[_vbufIndex];
    }
    // 扩容到 2 倍，减少重分配
    NSUInteger cap = MAX(count, _vbufCapacity ? _vbufCapacity * 2 : 8192);
    for (int i = 0; i < 3; i++) {
        _vbuf[i] = [_device newBufferWithLength:cap * sizeof(ESPVertex)
                                        options:MTLResourceStorageModeShared];
    }
    _vbufCapacity = cap;
    return _vbuf[_vbufIndex];
}

// ── 线段累加 ──
static inline void ESPPushLine(ESPVertex *v, NSUInteger *n,
                               simd_float2 a, simd_float2 b,
                               simd_float4 c)
{
    v[*n + 0] = (ESPVertex){ .position = a, .color = c };
    v[*n + 1] = (ESPVertex){ .position = b, .color = c };
    *n += 2;
}

// 屏幕像素 → NDC
static inline simd_float2 ESPToNDC(simd_float2 px, simd_float2 viewport)
{
    return (simd_float2){
        (px.x / viewport.x) * 2.0f - 1.0f,
        1.0f - (px.y / viewport.y) * 2.0f
    };
}

// 画一个粗矩形（用 4 条线拼，或直接用两个三角形不好做，这里用 4 条边框线 + 填充用粗线）
static inline void ESPPushRectOutline(ESPVertex *v, NSUInteger *n,
                                       simd_float2 tl, simd_float2 br,
                                       simd_float4 c)
{
    simd_float2 tr = (simd_float2){ br.x, tl.y };
    simd_float2 bl = (simd_float2){ tl.x, br.y };
    ESPPushLine(v, n, tl, tr, c);
    ESPPushLine(v, n, tr, br, c);
    ESPPushLine(v, n, br, bl, c);
    ESPPushLine(v, n, bl, tl, c);
}

// 实心矩形：拆成若干个细横条（简单但够用，血条只有几像素高）
static inline void ESPPushSolidRect(ESPVertex *v, NSUInteger *n,
                                     simd_float2 tl, simd_float2 br,
                                     simd_float4 c, int stripes)
{
    if (stripes < 1) stripes = 1;
    float h = (br.y - tl.y) / (float)stripes;
    for (int i = 0; i < stripes; i++) {
        float y0 = tl.y + h * i;
        float y1 = y0 + h;
        ESPPushLine(v, n, (simd_float2){tl.x, y0}, (simd_float2){br.x, y0}, c);
        ESPPushLine(v, n, (simd_float2){tl.x, y1}, (simd_float2){br.x, y1}, c);
    }
}

// ── 主入口 ──
- (void)renderFrame:(const ESPFrameData *)frame
{
    _lineCount = 0;
    if (!frame || !_pipeline) return;

    const ESPFrameData *f = frame;
    simd_float2 vp = f->viewportSize;
    if (vp.x < 1 || vp.y < 1) return;

    // 每条实体的最大线段数：
    //   方框4 + 血条(2条×stripes) + 射线1 + 距离文字用短横代理2 ≈ 20
    NSUInteger need = (NSUInteger)(f->entityCount * 32 + 64);
    NSUInteger vcount = need * 2;
    id<MTLBuffer> vbuf = [self ensureBufferForVertices:vcount];
    if (!vbuf) return;

    ESPVertex *verts = (ESPVertex *)vbuf.contents;
    NSUInteger n = 0;

    const ESPStyle *st = &f->style;
    simd_float2 vpNdc = vp;

    // 我方（自己）位置：射线起点用屏幕底部中点
    simd_float2 lineOrigin = (simd_float2){ vp.x * 0.5f, vp.y - 6.0f };

    for (int i = 0; i < f->entityCount && i < ESP_MAX_ENTITIES; i++) {
        const ESPEntity *e = &f->entities[i];

        // 距离过滤
        if (st->maxDistance > 0 && e->distance > st->maxDistance) continue;
        // 阵营过滤
        if (st->teamFilter == 1 && e->team != ESPTeamBlue) continue;
        if (st->teamFilter == 2 && e->team != ESPTeamRed)  continue;

        // 算头顶 + 脚底两个投影点
        simd_float3 headWorld = e->worldPos;
        headWorld.y += (e->worldHeight > 0 ? e->worldHeight : 1.8f);

        ESPMatrix4x4 mvp;
        memcpy(mvp.m, f->camera.viewProj, sizeof(mvp.m));

        ESPScreenPos feet = ESPProject(e->worldPos, &mvp, vp);
        ESPScreenPos head = ESPProject(headWorld,  &mvp, vp);
        if (!feet.visible || !head.visible) continue;

        // 颜色
        simd_float4 col;
        switch (e->kind) {
            case ESPEntitySelf:
                col = st->boxColorSelf; break;
            default:
                col = (e->team == ESPTeamRed) ? st->boxColorRed : st->boxColorBlue;
                break;
        }

        ESPBox2D box = ESPMakeBox(head, feet, st->boxWidthScale);

        // ── 方框 ──
        if (st->boxEnabled) {
            simd_float2 tl = ESPToNDC(box.topLeft,  vpNdc);
            simd_float2 tr = ESPToNDC(box.topRight, vpNdc);
            simd_float2 bl = ESPToNDC(box.botLeft,  vpNdc);
            simd_float2 br = ESPToNDC(box.botRight, vpNdc);
            ESPPushLine(verts, &n, tl, tr, col);
            ESPPushLine(verts, &n, tr, br, col);
            ESPPushLine(verts, &n, br, bl, col);
            ESPPushLine(verts, &n, bl, tl, col);
        }

        // ── 血条 ──
        if (st->healthEnabled && e->hpPercent >= 0.0f) {
            float hh = st->healthHeight > 0 ? st->healthHeight : 4.0f;
            simd_float2 htl = (simd_float2){ box.topLeft.x,  box.topLeft.y - hh - 3.0f };
            simd_float2 hbr = (simd_float2){ box.topRight.x, box.topLeft.y - 3.0f };
            // 背景
            ESPPushSolidRect(verts, &n,
                             ESPToNDC(htl, vpNdc), ESPToNDC(hbr, vpNdc),
                             st->healthBgColor, 2);
            // 前景
            float p = e->hpPercent;
            if (p < 0.f) p = 0.f;
            if (p > 1.f) p = 1.f;
            simd_float2 ftl = htl;
            simd_float2 fbr = (simd_float2){ htl.x + (hbr.x - htl.x) * p, hbr.y };
            if (fbr.x > ftl.x + 0.5f) {
                ESPPushSolidRect(verts, &n,
                                 ESPToNDC(ftl, vpNdc), ESPToNDC(fbr, vpNdc),
                                 st->healthFgColor, 2);
            }
        }

        // ── 射线（屏幕底部中点 → 敌人脚底）──
        if (st->lineEnabled) {
            ESPPushLine(verts, &n,
                        ESPToNDC(lineOrigin, vpNdc),
                        ESPToNDC(feet.screen, vpNdc),
                        st->lineColor);
        }

        // ── 距离指示（用一个小十字代理文字，真正的文字需要字体图集）──
        if (st->distanceEnabled && e->distance <= st->distanceMaxView) {
            float d = e->distance;
            // 每 10 米画一个刻度点，越远点越小
            int ticks = (int)(d / 10.0f);
            if (ticks >= 1) {
                for (int t = 1; t <= ticks && t <= 4; t++) {
                    float yy = box.botLeft.y + (float)t * 4.0f;
                    float half = 3.0f - (float)t * 0.4f;
                    ESPPushLine(verts, &n,
                                ESPToNDC((simd_float2){box.botLeft.x - half, yy}, vpNdc),
                                ESPToNDC((simd_float2){box.botLeft.x + half, yy}, vpNdc),
                                st->distanceColor);
                }
            }
        }
    }

    _lineCount = n / 2;
    if (n == 0) {
        // 没东西画，只清屏（clearColor 在 ESPFrameData 里，不在 ESPStyle）
        [self presentClearOnly:f->clearColor];
        return;
    }

    // ── 提交 ──
    id<CAMetalDrawable> drawable = [_layer nextDrawable];
    if (!drawable) return;

    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture     = drawable.texture;
    rp.colorAttachments[0].loadAction  = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor  = MTLClearColorMake(0, 0, 0, 0);

    id<MTLCommandBuffer> cb = [_queue commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];

    [enc setRenderPipelineState:_pipeline];
    [enc setVertexBuffer:vbuf offset:0 atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeLine vertexStart:0 vertexCount:n];
    [enc endEncoding];

    [cb presentDrawable:drawable];
    [cb commit];

    _vbufIndex = (_vbufIndex + 1) % 3;
}

- (void)presentClearOnly:(simd_float4)clearColor
{
    id<CAMetalDrawable> drawable = [_layer nextDrawable];
    if (!drawable) return;
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture     = drawable.texture;
    rp.colorAttachments[0].loadAction  = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor  = MTLClearColorMake(0, 0, 0, 0);
    id<MTLCommandBuffer> cb = [_queue commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
    [enc endEncoding];
    [cb presentDrawable:drawable];
    [cb commit];
}

- (void)clear
{
    [self presentClearOnly:(simd_float4){0,0,0,0}];
    _lineCount = 0;
}

- (NSUInteger)lastLineCount { return _lineCount; }

@end
