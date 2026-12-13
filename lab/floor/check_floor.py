"""Offline Vulkan subset check. Exit 0 means inputs processed, never GPU compatibility.
iDroid 58d0b3e (PR 1376 merge), bde0c02 (main snapshot), metal2vulkan ea3ae5c.
See crates/metal2vulkan-runtime/src/floor.rs, iDroid patches 0012/0019/0039/0043.
"""
import argparse
import json
from pathlib import Path
import re

DEFAULT = Path(__file__).resolve().parents[1] / "results"
# REQUIRED in floor.rs after patches 0017, 0023, 0028, 0034 and 0041.
# Layer and 16-bit storage are added below according to the selected profile.
KEYS = """bufferDeviceAddress shaderInt64 runtimeDescriptorArray descriptorBindingPartiallyBound
descriptorBindingUpdateUnusedWhilePending descriptorBindingSampledImageUpdateAfterBind
descriptorBindingStorageImageUpdateAfterBind shaderSampledImageArrayDynamicIndexing
shaderStorageImageArrayDynamicIndexing shaderSampledImageArrayNonUniformIndexing
shaderStorageImageArrayNonUniformIndexing descriptorBindingUniformTexelBufferUpdateAfterBind
descriptorBindingStorageTexelBufferUpdateAfterBind shaderUniformTexelBufferArrayDynamicIndexing
shaderStorageTexelBufferArrayDynamicIndexing shaderUniformTexelBufferArrayNonUniformIndexing
shaderStorageTexelBufferArrayNonUniformIndexing shaderStorageImageWriteWithoutFormat
shaderStorageImageExtendedFormats samplerAnisotropy samplerMirrorClampToEdge shaderImageGatherExtended
shaderInt16 shaderInt8 scalarBlockLayout uniformBufferStandardLayout vulkanMemoryModel
vulkanMemoryModelDeviceScope subgroupSizeControl computeFullSubgroups robustImageAccess
independentBlend fragmentStoresAndAtomics bresenhamLines fullDrawIndexUint32 imageCubeArray
depthBiasClamp drawIndirectFirstInstance depthClamp tessellationShader largePoints sampleRateShading
occlusionQueryPrecise multiview shaderDrawParameters shaderSubgroupExtendedTypes
shaderDemoteToHelperInvocation shaderTerminateInvocation shaderZeroInitializeWorkgroupMemory
timelineSemaphore hostQueryReset synchronization2 maintenance4 dynamicRendering
pipelineCreationCacheControl standardSampleLocations timestampComputeAndGraphics""".split()
EXTENSIONS = "VK_KHR_swapchain VK_EXT_line_rasterization".split()
UNCHECKED = [
    "Portability subset, descriptor limits, subgroup operations, queue families and memory types",
    "Instance extensions, format/usage matrix, VkDevice creation, imports, synchronization and rendering",
    "Metal translation including Layer, indirect and size-sensitive dispatches; guest correctness",
    "Android API 29 host ABI, driver selection, small-floor activation and end-to-end iDroid GPU use",
]


def parse(path, backend):
    fields, extensions = {}, set()
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        if not line.strip():
            continue
        key, sep, value = line.strip().partition("=")
        if not sep or not value or key in fields:
            raise ValueError(f"{path.name}: bad or duplicate field {key}")
        if key == "extension":
            extensions.add(value)
        else:
            fields[key] = value
    for key, value in dict(backend=backend, loaded="1", vkCreateInstance="0",
                           enum="0 devices=1", completed="1").items():
        if fields.get(key) != value:
            raise ValueError(f"{path.name}: invalid or missing {key}")
    if not fields.get("name") or not re.fullmatch(r"\d+\.\d+\.\d+", fields.get("api", "")):
        raise ValueError(f"{path.name}: invalid device or API version")
    if "maxComputeWorkGroupSize" in fields:
        xyz = fields["maxComputeWorkGroupSize"].split(",")
        if len(xyz) != 3 or not all(v.isdecimal() for v in xyz):
            raise ValueError(f"{path.name}: expected three workgroup limits")
        for axis, value in enumerate(xyz):
            fields[f"maxComputeWorkGroupSize[{axis}]"] = value
    if fields.get("extensionCount") == str(len(extensions)):
        for name in EXTENSIONS:
            fields[name] = str(int(name in extensions))
    return fields


def evaluate(d, limit, exempt16=False):
    missing, blockers = [], []
    if tuple(map(int, d["api"].split(".")[:2])) < (1, 3):
        blockers.append("api=" + d["api"] + " < 1.3")
    flags = KEYS + EXTENSIONS
    if limit == 1024:
        flags.append("shaderOutputLayer")
    if not exempt16:
        flags.append("storageBuffer16BitAccess")
    minimum = dict.fromkeys(flags, 1)
    minimum.update(maxColorAttachments=8, maxFragmentOutputAttachments=8,
                   maxComputeWorkGroupInvocations=limit)
    for axis, n in enumerate((limit, limit, 64)):
        minimum[f"maxComputeWorkGroupSize[{axis}]"] = n
    for key, n in minimum.items():
        if key not in d:
            missing.append(key)
        elif not d[key].isdecimal() or (key in flags and d[key] not in ("0", "1")):
            raise ValueError("invalid field " + key)
        elif int(d[key]) < n:
            blockers.append(f"{key}={d[key]} < {n}")
    return dict(status="blocked" if blockers else "incomplete", blockers=blockers, unmeasured=missing)


def inspect(path, backend):
    d = parse(path, backend)
    report = {key: d.get(key) for key in ("backend", "name", "driver", "api",
              "maxComputeWorkGroupInvocations", "maxComputeWorkGroupSize", "shaderOutputLayer",
              "storageBuffer16BitAccess", "shaderFloat16")}
    report["profiles"] = {
        "full_1024": evaluate(d, 1024),
        "bde0c02_small_512": evaluate(d, 512),
        "58d0b3e_small_512": evaluate(d, 512, exempt16=True),
        "hypothetical_58d0b3e_small_384": evaluate(d, 384, exempt16=True),
    }
    return report


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--input-dir", type=Path, default=DEFAULT)
    args = cli.parse_args()
    try:
        result = {name: inspect(args.input_dir / (name + ".txt"), backend)
                  for name, backend in [("panvk", "panvk"), ("stock", "system")]}
    except (OSError, ValueError) as err:
        cli.error(str(err))
    print(json.dumps(dict(compatibility="not_verified", unchecked=UNCHECKED, **result), indent=2))
