"""Check the saved P30 Pro observations offline. Does not run any device tests."""
from pathlib import Path
import re
import sys
root = Path(__file__).resolve().parent / "results"
def read(name):
    return (root / (name + ".txt")).read_text(encoding="utf8")
def check(expr, note):
    if not expr:
        sys.exit("FAIL " + note)
    print("PASS " + note)
check("PASS api29_compat" in read("01-compat"), "Android 10 compatibility unit checks")
for name, red, blue in [("02-stock-clear",0,4096),("03-stock-triangle",1152,2944),
                        ("04-panvk-clear",0,4096),("05-panvk-triangle",1152,2944)]:
    log=read(name)
    check(f"red={red} blue={blue} expected_red={red} mismatches=0" in log
          and "RESULT PASS" in log and "RESULT FAIL" not in log, name)
check("1.1.97, below 1.3" in read("host-stock"), "vendor Vulkan version refusal")
small=read("host-panvk512")
check(all(k+" 384, below 512" in small for k in
          ("maxComputeWorkGroupInvocations","maxComputeWorkGroupSize[0]","maxComputeWorkGroupSize[1]"))
      and "listening on" not in small, "three 384/512 shortfalls")
for name in ("host-panvk384","host-panvk384-window"):
    s=read(name)
    check("PanVK ICD interface 5, entry point available" in s and
          "device info version 3" in s and "gpu-host: listening on" in s and
          "gpu-host: SIGTERM:" in s and "no graphics device" not in s, name+" initialized")
    check(not re.search(r"\b[1-9]\d* frames to the app",s), name+" has no evidence of presentation")
check("the relay cannot run (/system/bin/false" in read("host-panvk384-window"),
      "window control used an intentionally inactive relay")
print("These results cover raw Vulkan and host initialization. For the later guest tests see evidence/UPSTREAM.md.")
