import glob
import os
from contextlib import suppress
import tools.helpers.props

unsupported = []

def getMinor(args, dev):
    return tools.helpers.props.file_get(args, "/sys/class/drm/{}/uevent".format(dev), "MINOR")

def getKernelDriver(args, dev):
    return tools.helpers.props.file_get(args, "/sys/class/drm/{}/device/uevent".format(dev), "DRIVER")

def isNvidiaProprietary(args, dev):
    return getKernelDriver(args, dev) == "nvidia"

def hasNvidiaGbmSupport():
    gbm_paths = [
        "/usr/lib/gbm/nvidia-drm_gbm.so",
        "/usr/lib64/gbm/nvidia-drm_gbm.so",
        "/usr/lib/x86_64-linux-gnu/gbm/nvidia-drm_gbm.so",
    ]
    return any(os.path.exists(p) for p in gbm_paths)

def getCardFromRender(args, dev):
    try:
        return "/dev/dri/" + os.path.basename(sorted(glob.glob("/sys/class/drm/{}/device/drm/card*".format(dev)))[0])
    except IndexError:
        return ""

def getDriNode(args):
    cfg = tools.config.load(args)
    if cfg["linstack"].get("force_swiftshader", "False") == "True":
        return "", ""

    node = os.environ.get("LINSTACK_DRM_DEVICE") or cfg["linstack"].get("drm_device")
    if node:
        if not os.path.exists(node):
            raise OSError("The specified drm_device {} does not exist".format(node))
        renderDev = os.path.basename(node)
        drv = getKernelDriver(args, renderDev)
        if drv == "nvidia" and not hasNvidiaGbmSupport():
            return "", ""
        if drv not in unsupported:
            return node, getCardFromRender(args, renderDev)
        return "", ""

    nodes = sorted(glob.glob("/dev/dri/renderD*"))
    nvidia_fallback = None
    for n in nodes:
        renderDev = os.path.basename(n)
        drv = getKernelDriver(args, renderDev)
        if drv in unsupported:
            continue
        if drv == "nvidia":
            if hasNvidiaGbmSupport():
                nvidia_fallback = (n, getCardFromRender(args, renderDev))
            continue
        return n, getCardFromRender(args, renderDev)

    if nvidia_fallback:
        return nvidia_fallback
    return "", ""

def getVulkanDriver(args, dev):
    mapping = {
        "i915": "intel",
        "xe": "intel",
        "amdgpu": "radeon",
        "panfrost": "panfrost",
        "msm": "freedreno",
        "msm_dpu": "freedreno",
        "vc4": "broadcom",
        "nouveau": "nouveau",
        "nvidia": "nouveau",
    }
    kernel_driver = getKernelDriver(args, dev)

    if kernel_driver == "i915":
        with suppress(Exception):
            dev = os.path.basename(getCardFromRender(args, dev))
            gen = tools.helpers.run.user(args, ["awk", "/^graphics version:|^gen:/ {print $NF}",
                "/sys/kernel/debug/dri/{}/i915_capabilities".format(getMinor(args, dev))], output_return=True, check=False)
            if int(gen) < 9:
                return "intel_hasvk"

    if kernel_driver in mapping:
        return mapping[kernel_driver]
    return ""
