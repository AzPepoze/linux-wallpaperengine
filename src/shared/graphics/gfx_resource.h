#ifndef GFX_RESOURCE_H
#define GFX_RESOURCE_H

#include "pipeline_variants.h"
#include "sokol_gfx.h"

// Move-only RAII wrappers for Sokol resources, implicitly convertible to the raw handles.

struct GfxImage {
    uint32_t id = SG_INVALID_ID;
    bool owned = true;  // a borrowed handle refers to an image whose owner destroys it
    GfxImage() = default;
    GfxImage(sg_image h) : id(h.id) {}
    ~GfxImage() {
        release();
    }
    static GfxImage borrow(sg_image h) {
        GfxImage borrowed(h);
        borrowed.owned = false;
        return borrowed;
    }
    GfxImage(GfxImage&& o) noexcept : id(o.id), owned(o.owned) {
        o.id = SG_INVALID_ID;
    }
    GfxImage& operator=(GfxImage&& o) noexcept {
        if (this != &o) {
            release();
            id = o.id;
            owned = o.owned;
            o.id = SG_INVALID_ID;
        }
        return *this;
    }
    void release() {
        if (owned && id != SG_INVALID_ID) sg_destroy_image({id});
    }
    GfxImage(const GfxImage&) = delete;
    GfxImage& operator=(const GfxImage&) = delete;
    operator sg_image() const {
        return {id};
    }
};

struct GfxView {
    uint32_t id = SG_INVALID_ID;
    bool owned = true;  // a borrowed handle refers to a view whose owner destroys it
    GfxView() = default;
    GfxView(sg_view h) : id(h.id) {}
    ~GfxView() {
        release();
    }
    static GfxView borrow(sg_view h) {
        GfxView borrowed(h);
        borrowed.owned = false;
        return borrowed;
    }
    GfxView(GfxView&& o) noexcept : id(o.id), owned(o.owned) {
        o.id = SG_INVALID_ID;
    }
    GfxView& operator=(GfxView&& o) noexcept {
        if (this != &o) {
            release();
            id = o.id;
            owned = o.owned;
            o.id = SG_INVALID_ID;
        }
        return *this;
    }
    void release() {
        if (owned && id != SG_INVALID_ID) sg_destroy_view({id});
    }
    GfxView(const GfxView&) = delete;
    GfxView& operator=(const GfxView&) = delete;
    operator sg_view() const {
        return {id};
    }
};

struct GfxPipeline {
    uint32_t id = SG_INVALID_ID;
    bool owned = true;  // borrowed handles belong to the shader cache and are never destroyed here
    GfxPipeline() = default;
    GfxPipeline(sg_pipeline h) : id(h.id) {}
    ~GfxPipeline() {
        release();
    }
    static GfxPipeline borrowed(sg_pipeline h) {
        GfxPipeline pipeline(h);
        pipeline.owned = false;
        return pipeline;
    }
    GfxPipeline(GfxPipeline&& o) noexcept : id(o.id), owned(o.owned) {
        o.id = SG_INVALID_ID;
    }
    GfxPipeline& operator=(GfxPipeline&& o) noexcept {
        if (this != &o) {
            release();
            id = o.id;
            owned = o.owned;
            o.id = SG_INVALID_ID;
        }
        return *this;
    }
    void release() {
        if (!owned || id == SG_INVALID_ID) return;
        pipeline_variants::forget(id);
        sg_destroy_pipeline({id});
    }
    GfxPipeline(const GfxPipeline&) = delete;
    GfxPipeline& operator=(const GfxPipeline&) = delete;
    operator sg_pipeline() const {
        return {id};
    }
};

struct GfxShader {
    uint32_t id = SG_INVALID_ID;
    bool owned = true;  // borrowed handles belong to the shader cache and are never destroyed here
    GfxShader() = default;
    GfxShader(sg_shader h) : id(h.id) {}
    ~GfxShader() {
        if (owned && id != SG_INVALID_ID) sg_destroy_shader({id});
    }
    static GfxShader borrowed(sg_shader h) {
        GfxShader shader(h);
        shader.owned = false;
        return shader;
    }
    GfxShader(GfxShader&& o) noexcept : id(o.id), owned(o.owned) {
        o.id = SG_INVALID_ID;
    }
    GfxShader& operator=(GfxShader&& o) noexcept {
        if (this != &o) {
            if (owned && id != SG_INVALID_ID) sg_destroy_shader({id});
            id = o.id;
            owned = o.owned;
            o.id = SG_INVALID_ID;
        }
        return *this;
    }
    GfxShader(const GfxShader&) = delete;
    GfxShader& operator=(const GfxShader&) = delete;
    operator sg_shader() const {
        return {id};
    }
};

struct GfxBuffer {
    uint32_t id = SG_INVALID_ID;
    GfxBuffer() = default;
    GfxBuffer(sg_buffer h) : id(h.id) {}
    ~GfxBuffer() {
        if (id != SG_INVALID_ID) sg_destroy_buffer({id});
    }
    GfxBuffer(GfxBuffer&& o) noexcept : id(o.id) {
        o.id = SG_INVALID_ID;
    }
    GfxBuffer& operator=(GfxBuffer&& o) noexcept {
        if (this != &o) {
            if (id != SG_INVALID_ID) sg_destroy_buffer({id});
            id = o.id;
            o.id = SG_INVALID_ID;
        }
        return *this;
    }
    GfxBuffer(const GfxBuffer&) = delete;
    GfxBuffer& operator=(const GfxBuffer&) = delete;
    operator sg_buffer() const {
        return {id};
    }
};

struct GfxSampler {
    uint32_t id = SG_INVALID_ID;
    GfxSampler() = default;
    GfxSampler(sg_sampler h) : id(h.id) {}
    ~GfxSampler() {
        if (id != SG_INVALID_ID) sg_destroy_sampler({id});
    }
    GfxSampler(GfxSampler&& o) noexcept : id(o.id) {
        o.id = SG_INVALID_ID;
    }
    GfxSampler& operator=(GfxSampler&& o) noexcept {
        if (this != &o) {
            if (id != SG_INVALID_ID) sg_destroy_sampler({id});
            id = o.id;
            o.id = SG_INVALID_ID;
        }
        return *this;
    }
    GfxSampler(const GfxSampler&) = delete;
    GfxSampler& operator=(const GfxSampler&) = delete;
    operator sg_sampler() const {
        return {id};
    }
};

#endif  // GFX_RESOURCE_H
