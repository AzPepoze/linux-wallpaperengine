#ifndef PASS_UTIL_H
#define PASS_UTIL_H

#include "sokol_gfx.h"

inline sg_pass colorPass(sg_view target, sg_load_action load, float clear_alpha = 0.0f) {
    sg_pass pass = {};
    pass.action.colors[0].load_action = load;
    pass.action.colors[0].store_action = SG_STOREACTION_STORE;
    pass.action.colors[0].clear_value = {0.0f, 0.0f, 0.0f, clear_alpha};
    pass.attachments.colors[0] = target;
    return pass;
}

// sokol keeps a valid id for an image it could not create; a pass drawing into one crashes the NVIDIA driver.
inline sg_image makeTargetImage(const sg_image_desc& desc) {
    const sg_image image = sg_make_image(&desc);
    if (sg_query_image_state(image) == SG_RESOURCESTATE_VALID) return image;
    sg_destroy_image(image);
    return {SG_INVALID_ID};
}

#endif  // PASS_UTIL_H
