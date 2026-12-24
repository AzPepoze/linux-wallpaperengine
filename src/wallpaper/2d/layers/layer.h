#ifndef LAYER_H
#define LAYER_H

#include <stdint.h>

#include <string>
#include <vector>

#include "linmath.h"
#include "shared/core/interfaces.h"
#include "sokol_gfx.h"
#include "wallpaper/2d/effects/effect.h"
#include "wallpaper/2d/parser/scene_document.h"

class Layer : public ILayer {
   public:
    uint32_t scene_object_id = 0;
    std::string name;
    bool visible = true;
    // Hidden layers keep updating but skip GPU work such as effect chains.
    bool render_active = true;
    bool solo = false;
    vec3 origin = {0, 0, 0};
    vec2 size = {0, 0};
    vec3 scale = {1, 1, 1};
    float rotation = 0.0f;
    float tint[4] = {1, 1, 1, 1};
    vec2 parallax = {0, 0};
    std::string path;
    std::string asset_metadata;
    std::vector<Effect*> effects;

    Layer(const char* name) : name(name) {}
    virtual ~Layer() {
        for (auto eff : effects) delete eff;
        effects.clear();
    }

    Layer(const Layer&) = delete;
    Layer& operator=(const Layer&) = delete;

    virtual void update(float dt, EngineContext& ctx) override = 0;
    virtual void draw(EngineContext& ctx) override = 0;
    virtual void drawDebug(EngineContext&) override {}

    virtual const std::string& get_name() const override {
        return name;
    }
    virtual bool is_visible() const override {
        return visible;
    }
    virtual void setVisible(bool v) {
        if (visible != v) {
            visible = v;
            if (visible)
                start();
            else
                stop();
        }
    }
    virtual void setSolo(bool s) {
        solo = s;
    }

    virtual void start() {}
    virtual void stop() {}
    virtual void pause() {}
    virtual void resume() {}

    virtual bool usesTexture(sg_image /*img*/) const {
        return false;
    }
    virtual bool usesTexturePath(const std::string& /*path*/) const {
        return false;
    }
    // True for 3D layers, which draw with the scene depth buffer attached.
    virtual bool needsDepthBuffer() const {
        return false;
    }

    bool draw_debug_bounds = false;

    void initFromDocument(const wallpaper_engine::SceneObjectDocument& doc, EngineContext& ctx,
                          bool load_effects = true);
};

#endif  // LAYER_H
