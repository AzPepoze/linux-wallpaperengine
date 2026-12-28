#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "shared/core/host_api.h"

struct GpuDeviceInfo {
    uint32_t index = 0;
    std::array<uint8_t, VK_UUID_SIZE> device_uuid{};
    std::string name;
    std::string device_type;
    uint32_t vendor_id = 0;
    uint32_t device_id = 0;
    std::string pci_bus_id;
    std::string drm_render_node;
    std::string vaapi_driver;
    bool vaapi_supported = false;
    bool vaapi_checked = false;
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
};

class LWE_HOST_API GpuDeviceManager {
   public:
    static GpuDeviceManager& instance();

    void init();
    const std::vector<GpuDeviceInfo>& getDevices() const;
    // One selector per GPU for --gpu: its name, or its PCI id when two GPUs share a name.
    std::vector<std::string> selectors() const;
    bool selectGpu(const std::string& selector);
    const GpuDeviceInfo& getSelectedGpu() const;
    // Starts the video driver on the first call, which takes about 0.3 s, so keep it out of the start path.
    const GpuDeviceInfo& selectedGpuWithVaapi();
    const std::string& getSelectedDrmRenderNode() const;
    void printGpuList();

   private:
    GpuDeviceManager();
    ~GpuDeviceManager();

    void findDrmNode(GpuDeviceInfo& info);
    void checkVaapi(GpuDeviceInfo& info);
    void applyEnvironmentVars(bool explicit_selection = false);

    VkInstance instance_ = VK_NULL_HANDLE;
    std::vector<GpuDeviceInfo> devices_;
    int selected_index_ = 0;
    bool initialized_ = false;
};
