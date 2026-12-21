import subprocess
from pathlib import Path

import torch
from torch import nn
from ultralytics.nn.modules import block, conv, head
from ultralytics.nn.tasks import DetectionModel

allowed = [
    DetectionModel, head.Detect, head.v10Detect, conv.Conv, conv.Concat,
    block.SPPF, block.C2f, block.DFL, block.Bottleneck, block.C2fCIB,
    block.CIB, block.SCDown, block.RepVGGDW, block.PSA, block.Attention,
    nn.ModuleList, nn.Sequential, nn.Conv2d, nn.BatchNorm2d, nn.Upsample,
    nn.Identity, nn.SiLU, nn.MaxPool2d,
]


@torch.no_grad()
def export(weights, name):
    with torch.serialization.safe_globals(allowed):
        checkpoint = torch.load(weights, map_location="cpu", weights_only=True)
    model = (checkpoint.get("ema") or checkpoint["model"]).float().eval()
    if name == "oiv7":
        assert [model.names[i] for i in (106, 307, 313)] == ["Cheetah", "Leopard", "Lion"]
    else:
        assert model.names == {0: "animal", 1: "person", 2: "vehicle"}
        model.end2end = False
    model.fuse()
    detect = model.model[-1]
    detect.export = True
    detect.format = "ncnn"
    sample = torch.zeros(1, 3, 416, 416)
    expected = (1, 605 if name == "oiv7" else 7, 3549)
    assert model(sample).shape == expected and not detect.end2end and not detect.xyxy
    path = f"{name}_416.torchscript"
    torch.jit.trace(model, sample, strict=False, check_trace=False).save(path)
    subprocess.run([Path("/venv/lib/python3.11/site-packages/pnnx/pnnx"),
                    path, "inputshape=[1,3,416,416]", "fp16=0"], check=True)


if __name__ == "__main__":
    export("yolov8n-oiv7.pt", "oiv7")
    export("MDV6-yolov10-c.pt", "mdv6")
